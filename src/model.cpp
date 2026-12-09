#include "model.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <functional>
#include <set>
#include <stdexcept>
#include <unordered_map>

namespace {
constexpr double EPS = 1e-9;


const std::vector<double> motorP = {0.37,0.55,0.75,1.1,1.5,2.2,3,4,5.5,7.5,11,15,18.5,22,30,37,45,55,75,90,110,132,160,200,250,315,355,400,450,500,560,630,710};
const std::vector<double> motorCos = {0.75,0.73,0.76,0.78,0.78,0.80,0.82,0.81,0.84,0.85,0.81,0.84,0.84,0.83,0.83,0.84,0.83,0.86,0.86,0.87,0.87,0.87,0.86,0.86,0.87,0.87,0.87,0.87,0.87,0.88,0.90,0.87,0.87};
const std::vector<double> motorEta = {0.708,0.75,0.763,0.785,0.805,0.825,0.845,0.86,0.874,0.89,0.903,0.911,0.923,0.924,0.929,0.936,0.942,0.946,0.95,0.952,0.956,0.958,0.96,0.962,0.965,0.967,0.967,0.968,0.968,0.968,0.969,0.969,0.969};

const std::vector<double> generadores = {4.8,6,8.2,10,11,14,20,25,33,34,41,48,62,68,78,93,110,135,145,170,200,225,275,300,330,355,400,450,500,550,600,630,660,700,730,800,880,915,1000,1100,1375,1650,1875,1925,2000,2200};
const std::vector<double> sai1f = {0.7,1,1.5,2,3,4,5,6,8,10,12,15,20};
const std::vector<double> sai3f = {10,15,20,25,30,40,50,60,80,100,120,160,200,250,300,400,500};

double interpolar(double x, const std::vector<double>& xs, const std::vector<double>& ys) {
    if (x <= xs.front()) return ys.front();
    if (x >= xs.back()) return ys.back();
    auto it = std::lower_bound(xs.begin(), xs.end(), x);
    size_t i = std::distance(xs.begin(), it);
    if (std::abs(xs[i] - x) < EPS) return ys[i];
    double x0=xs[i-1], x1=xs[i], y0=ys[i-1], y1=ys[i];
    return y0 + (y1-y0)*(x-x0)/(x1-x0);
}

std::optional<double> siguienteValor(double x, const std::vector<double>& tabla) {
    for (double v: tabla) if (v >= x-EPS) return v;
    return std::nullopt;
}

double tensionPorFases(const std::string& f) { return f == "1F+N" ? 230.0 : 400.0; }

void visitaCuadros(std::vector<Cuadro>& cuadros, const std::function<void(Cuadro&)>& fn) {
    for (Cuadro& c: cuadros) {
        fn(c);
        visitaCuadros(c.subcuadros, fn);
    }
}
}

const char* const TIPO_BATERIA = "BAT. COND.";

// Posición y tamaño del bloque en el diagrama de arquitectura: "diagrama": {x, y, w, h}
static void guardarPos(json& j, const std::optional<double>& x, const std::optional<double>& y,
                       const std::optional<double>& w, const std::optional<double>& h) {
    if (!(x && y)) return;
    j["diagrama"] = {{"x", *x}, {"y", *y}};
    if (w && h) { j["diagrama"]["w"] = *w; j["diagrama"]["h"] = *h; }
}
static void leerPos(const json& j, std::optional<double>& x, std::optional<double>& y,
                    std::optional<double>& w, std::optional<double>& h) {
    if (!j.contains("diagrama") || !j["diagrama"].is_object()) return;
    const json& d = j["diagrama"];
    if (d.contains("x") && d["x"].is_number() && d.contains("y") && d["y"].is_number()) { x = d["x"].get<double>(); y = d["y"].get<double>(); }
    if (d.contains("w") && d["w"].is_number() && d.contains("h") && d["h"].is_number()) { w = d["w"].get<double>(); h = d["h"].get<double>(); }
}

const std::vector<TipoCargaDef>& tiposCargaDeSerie() {
    static const std::vector<TipoCargaDef> tipos = {
        {"AL. EMER.", "AEM", "ALUMBRADO DE EMERGENCIA", 0.95, 0, std::nullopt, std::nullopt},
        {"ALUMB.", "AL", "ALUMBRADO", 0.95, 0, std::nullopt, std::nullopt},
        {"CCTV", "CCTV", "CÁMARAS DE VIDEOVIGILANCIA", 0.90, 0, std::nullopt, std::nullopt},
        {"CPD", "CPD", "CENTRO DE PROCESAMIENTO DE DATOS", 0.90, 0, std::nullopt, std::nullopt},
        {"FOTOVOLT.", "PV", "GENERADOR FOTOVOLTAICO", 1.00, 0, std::nullopt, std::nullopt},
        {"FUERZA", "TF", "TOMA DE FUERZA", 0.85, 0, std::nullopt, std::nullopt},
        {"GENERAL", "GEN", "GENERAL", 0.85, 0, std::nullopt, std::nullopt},
        {"GENSET", "G", "GENERADOR DE APOYO", 0.80, 0, std::nullopt, std::nullopt},
        {"HVAC", "HVAC", "CLIMATIZACIÓN GENERAL (HVAC)", std::nullopt, 1, std::nullopt, std::nullopt},
        {"I&C", "IC", "INSTRUMENTACIÓN Y CONTROL", 0.90, 0, std::nullopt, std::nullopt},
        {"M+VARIADOR", "VAR", "MOTOR CON VARIADOR DE FRECUENCIA", 0.95, 2, std::nullopt, std::nullopt},
        {"MOTOR", "M", "MOTOR", std::nullopt, 1, std::nullopt, std::nullopt},
        {"PUESTO OF.", "PT", "PUESTOS DE TRABAJO OFICINAS", 0.85, 0, std::nullopt, std::nullopt},
        {"RECARGA VE", "VE", "PUNTO DE RECARGA VEHÍCULO ELÉCTRICO", 1.00, 0, std::nullopt, std::nullopt},
        {"RESERVA", "RES", "RESERVA", 1.00, 0, std::nullopt, std::nullopt},
        {"SPLIT", "SPL", "SPLIT", 0.80, 0, std::nullopt, std::nullopt},
        {"SS.AA.", "SSAA", "SERVICIOS AUXILIARES", 0.85, 0, std::nullopt, std::nullopt},
        {"SUM. COMP.", "SUM", "SUMINISTRO COMPLEMENTARIO", 0.80, 0, std::nullopt, std::nullopt},
    };
    return tipos;
}

const TipoCargaDef* DatosGenerales::tipoCarga(const std::string& nombre) const {
    for (const TipoCargaDef& t: tiposCarga) if (t.nombre == nombre) return &t;
    return nullptr;
}

std::string DatosGenerales::descripcionTipo(const std::string& tipo) const {
    if (tipo == TIPO_BATERIA) return "BATERÍA DE CONDENSADORES";
    const TipoCargaDef* t = tipoCarga(tipo);
    return (t && !t->descripcion.empty()) ? t->descripcion : tipo;
}

bool DatosGenerales::usaRendimiento(const std::string& tipo) const {
    const TipoCargaDef* t = tipoCarga(tipo);
    return t && t->rendimiento != 0;
}

std::string DatosGenerales::prefijo(const std::string& tipo) const {
    if (tipo == TIPO_BATERIA) return prefijoBateria.empty() ? "CAP" : prefijoBateria;
    const TipoCargaDef* t = tipoCarga(tipo);
    return (t && !t->prefijo.empty()) ? t->prefijo : "GEN";
}

const Transformador* DatosGenerales::transformador(const std::string& tag) const {
    for (const auto& t: transformadores) if (t.tag == tag) return &t;
    return nullptr;
}

void Carga::calcular(const DatosGenerales& dg, const std::optional<std::string>& fasesEquipo) {
    avisos.clear(); nKw=qAbsKvar=pKw=qKvar=sKva=sEmerKva=0; etaPct=0;
    fases = configFases.value_or(fasesEquipo.value_or("3F+N"));
    tensionV = tensionPorFases(fases);
    if (fases == "1F+N" && pNomKw >= dg.pMin1F3FKw-EPS)
        avisos.push_back("carga monofásica con P >= " + std::to_string(dg.pMin1F3FKw));

    const TipoCargaDef* def = dg.tipoCarga(tipo);
    std::optional<double> fijo = def ? def->cosFijo : std::nullopt;
    int modoEta = def ? def->rendimiento : 0;
    double cos = cosPhi.value_or(0);
    if (!cosPhi) {
        if (dg.tablasAutomaticas) cos = fijo.value_or(interpolar(pNomKw,motorP,motorCos));
        else { cos=1; avisos.push_back("falta cos φ; tablas desactivadas, se usa 1,0"); }
    }
    cos = std::clamp(cos,1e-6,1.0); cosEfectivo=cos;

    if (modoEta != 0) {
        if (rendimientoPct) etaPct=*rendimientoPct;
        else if (dg.tablasAutomaticas) etaPct=interpolar(pNomKw,motorP,motorEta)*100.0;
        else if (modoEta == 1) { etaPct=100; avisos.push_back("falta η; se usa 100 %"); }
    }
    nKw = (modoEta == 1 && etaPct > EPS) ? pNomKw/(etaPct/100.0) : pNomKw;   // 1: P absorbida = P/η
    qAbsKvar=nKw*std::tan(std::acos(cos));
    double f=ku*ks;
    pKw=nKw*f; qKvar=qAbsKvar*f; sKva=std::hypot(pKw,qKvar); sEmerKva=sKva*ke;
    for(const std::string& a:cable.avisos(tipoLinea)) avisos.push_back(a);
}

double Bateria::tensionV() const {
    if (tensionManual) return *tensionManual;
    return tensionPorFases(configFases);
}
double Bateria::qKvar() const { return -std::abs(qKvarNominal); }

void Bateria::calcular(double p, double q) {
    avisos = cable.avisos(tipoLinea);
    double s = std::hypot(p, q);
    cosAntes = s > EPS ? p / s : 1;
    double objetivo = std::clamp(cosObjetivo, 0.5, 1.0);
    qNecesariaKvar = q - p * std::tan(std::acos(objetivo));
    if (qNecesariaKvar <= EPS) {
        qNecesariaKvar = 0; qKvarNominal = 0;   // el cos φ ya alcanza el objetivo
    } else {
        qKvarNominal = escalonKvar > EPS ? std::ceil(qNecesariaKvar / escalonKvar - 1e-9) * escalonKvar : qNecesariaKvar;
    }
    double s2 = std::hypot(p, q - qKvarNominal);
    cosDespues = s2 > EPS ? p / s2 : 1;
}

void Cuadro::calcular(const DatosGenerales& dg, const std::string& zonaPadre,
                      const std::string& trafoPadre,
                      const std::unordered_map<std::string,std::string>& fasesEquipos, bool origen) {
    avisos=cable.avisos(tipoLinea); zonaEfectiva=zona.empty()?zonaPadre:zona; trafoEfectivo=trafo.empty()?trafoPadre:trafo;
    const Transformador* t=dg.transformador(trafoEfectivo);
    tensionV=(t && configFases != "1F+N") ? t->uSecV : tensionPorFases(configFases);
    for (Carga& c: cargas) {
        std::optional<std::string> fe;
        if (c.tagEmer) { auto it=fasesEquipos.find(*c.tagEmer); if(it!=fasesEquipos.end()) fe=it->second; }
        c.calcular(dg,fe);
        c.zonaEfectiva=c.zona.empty()?zonaEfectiva:c.zona;
    }
    for (Cuadro& s: subcuadros) s.calcular(dg,zonaEfectiva,trafoEfectivo,fasesEquipos,false);

    pInstKw=pCargasKw=qCargasKvar=pKw=qKvar=sKva=sEmerKva=0;
    for(const Carga& c:cargas){pInstKw+=c.pNomKw;pCargasKw+=c.nKw;qCargasKvar+=c.qAbsKvar;pKw+=c.pKw;qKvar+=c.qKvar;sEmerKva+=c.sEmerKva;}
    for(const Cuadro& s:subcuadros){pInstKw+=s.pInstKw;pKw+=s.pKw;qKvar+=s.qKvar;sEmerKva+=s.sEmerKva;}
    for(Bateria& b:baterias){
        if(!origen){b.avisos.assign(1,"la batería de condensadores sólo puede instalarse en el CGBT");b.qKvarNominal=0;continue;}
        b.calcular(pKw,qKvar); qKvar+=b.qKvar();
    }
    sKva=std::hypot(pKw,qKvar); cosPhi=sKva>EPS?pKw/sKva:1;
    // Ks global del cuadro:
    //  · trafo sobrecargado (P > S admisible total del trafo): sin Ks («TR. SOBRE.») y sin P/Q/S
    //  · CGBT («GENERAL BT») dimensionado con el trafo: MIN(S admisible / P absorbida de las cargas propias; 1)
    //  · resto: P / (P absorbida de las cargas propias + P de los subcuadros)
    esOrigen=origen;
    trafoSobrecargado=t && pKw>t->sAdmTotal()+EPS;
    if(trafoSobrecargado){
        ksGlobal=0;
        avisos.push_back("transformador "+t->tag+" sobrecargado: P = "+std::to_string(int(std::round(pKw)))+" kW > S admisible = "+
                         std::to_string(int(std::round(t->sAdmTotal())))+" kVA");
    } else if(calcConTrafo && t && tipo=="GENERAL BT"){
        ksGlobal=pCargasKw>EPS?std::min(t->sAdmTotal()/pCargasKw,1.0):1;
    } else {
        double denom=pCargasKw;
        for(const Cuadro& s:subcuadros) denom+=s.pKw;
        ksGlobal=denom>EPS?pKw/denom:1;
    }
    if(!origen) sEmerKva*=ke;   // el cuadro de origen no tiene factor de emergencia
    sDimensionKva=(calcConTrafo&&t)?t->sAdmTotal():sKva;
    if(cosPhi<0.9&&sKva>EPS) avisos.push_back("cos φ bajo; revisar compensación");
}

void EquipoEmergencia::calcular(const DatosGenerales& dg,double sEmer,int n) {
    avisos=cable.avisos(tipoLinea); sEmerKva=sEmer;nConsumidores=n;
    bool tres=(sEmer>=dg.pMin1F3FKw-EPS)||forzarTrifasico;
    fases=tres?"3F+N":"1F+N"; tensionV=tensionPorFases(fases);
    sEspMinKva=sEmer*1.3;
    if(tipo=="G. ELEC.") {
        sDisenoKva=siguienteValor(sEmer,generadores);
        vDepositoAdL=std::max(0.0,consumoLH*horas-vDepositoInclL)*1.05;
    } else {
        sDisenoKva=siguienteValor(sEmer,fases=="1F+N"?sai1f:sai3f);
        capBateriaKwh=eficienciaPct>0?sEmer*horas/(eficienciaPct/100.0):0;
    }
    if(sEmer>0&&!sDisenoKva) avisos.push_back("S de emergencia por encima de la tabla");
    if(n==0) avisos.push_back("ninguna carga ni cuadro tiene asociado este equipo");
}

void Proyecto::asignarTagsAutomaticos() {
    std::unordered_map<std::string,int> cont;
    auto sig=[&](const std::string& zona,const std::string& pref){
        std::string key=zona+"|"+pref; int n=++cont[key];
        char num[16]; std::snprintf(num,sizeof num,"%02d",n);   // <zona>-<tipo>-<id de 2 dígitos>
        return (zona.empty()?"":zona+"-")+pref+"-"+num;
    };
    auto visita=[&](const auto& self,Cuadro& c,const std::string& zonaPadre)->void{
        std::string zona=c.zona.empty()?zonaPadre:c.zona;
        for(Carga& carga:c.cargas){carga.tag=sig(carga.zona.empty()?zona:carga.zona,datos.prefijo(carga.tipo));}
        for(Bateria& b:c.baterias)b.tag=sig(zona,datos.prefijo(TIPO_BATERIA));
        for(Cuadro& s:c.subcuadros)self(self,s,zona);
    };
    for(Cuadro& c:cuadros) visita(visita,c,"");
}

static void recorrerCuadros(const std::vector<Cuadro>& cs,const std::function<void(const Cuadro&)>& fn){for(const Cuadro& c:cs){fn(c);recorrerCuadros(c.subcuadros,fn);}}
static void recorrerCuadrosMut(std::vector<Cuadro>& cs,const std::function<void(Cuadro&)>& fn){for(Cuadro& c:cs){fn(c);recorrerCuadrosMut(c.subcuadros,fn);}}

static Cuadro* buscarCuadro(std::vector<Cuadro>& cs, const std::string& tag) {
    for (Cuadro& c: cs) {
        if (c.tag == tag) return &c;
        if (Cuadro* r = buscarCuadro(c.subcuadros, tag)) return r;
    }
    return nullptr;
}

// Cuadro padre (tag) del cuadro «tag»; "" si es de origen; std::nullopt si no existe
static std::optional<std::string> padreDeCuadro(const std::vector<Cuadro>& cs, const std::string& tag, const std::string& padre) {
    for (const Cuadro& c: cs) {
        if (c.tag == tag) return padre;
        if (auto r = padreDeCuadro(c.subcuadros, tag, c.tag)) return r;
    }
    return std::nullopt;
}

static bool extraerCuadro(std::vector<Cuadro>& cs, const std::string& tag, Cuadro& fuera) {
    for (size_t i = 0; i < cs.size(); i++) {
        if (cs[i].tag == tag) { fuera = std::move(cs[i]); cs.erase(cs.begin() + long(i)); return true; }
        if (extraerCuadro(cs[i].subcuadros, tag, fuera)) return true;
    }
    return false;
}

bool Proyecto::moverCuadro(const std::string& tag, const std::string& padreTag) {
    Cuadro* c = buscarCuadro(cuadros, tag);
    if (!c) return false;
    if (!padreTag.empty() && (padreTag == tag || buscarCuadro(c->subcuadros, padreTag))) return false;   // ciclo
    if (!padreTag.empty() && !buscarCuadro(cuadros, padreTag)) return false;
    Cuadro mov;
    if (!extraerCuadro(cuadros, tag, mov)) return false;
    if (padreTag.empty()) { cuadros.push_back(std::move(mov)); return true; }
    mov.trafo.clear();                    // un subcuadro no tiene transformador ni batería propios
    mov.baterias.clear(); mov.compensacion = false;
    buscarCuadro(cuadros, padreTag)->subcuadros.push_back(std::move(mov));
    return true;
}

void Proyecto::recalcular() {
    // Cuadros que cuelgan de un SAI: van debajo del cuadro que alimenta al SAI (así su potencia llega aguas
    // arriba) o como cuadros de origen si el SAI no tiene cuadro de alimentación. Si el SAI no existe, se sueltan.
    {
        std::vector<std::pair<std::string, std::string>> mover;   // cuadro, nuevo padre
        std::function<void(std::vector<Cuadro>&)> v = [&](std::vector<Cuadro>& cs) {
            for (Cuadro& c: cs) {
                if (!c.saiAlimentacion.empty()) {
                    const EquipoEmergencia* sai = nullptr;
                    for (const EquipoEmergencia& e: equipos) if (e.tag == c.saiAlimentacion && e.tipo == "UPS") sai = &e;
                    if (!sai) c.saiAlimentacion.clear();
                    else {
                        c.tagEmer = sai->tag;
                        auto actual = padreDeCuadro(cuadros, c.tag, "");
                        if (actual && *actual != sai->cuadroAlimentacion) mover.push_back({c.tag, sai->cuadroAlimentacion});
                    }
                }
                v(c.subcuadros);
            }
        };
        v(cuadros);
        for (auto& [t, padre]: mover)
            if (!moverCuadro(t, padre))
                if (Cuadro* c = buscarCuadro(cuadros, t)) c->saiAlimentacion.clear();   // imposible (ciclo): se suelta del SAI
    }

    // Batería de condensadores automática en cada CGBT (cuadro de origen) con compensación activada
    for(Cuadro& c:cuadros){
        if(c.compensacion&&c.baterias.empty()){Bateria b;b.nombre="BATERÍA DE CONDENSADORES";c.baterias.push_back(b);}
        if(!c.compensacion)c.baterias.clear();
    }
    if(datos.tagsAutomaticos) asignarTagsAutomaticos();
    std::unordered_map<std::string,std::string> fases;
    for(int pasada=0;pasada<2;pasada++){
        for(Cuadro& c:cuadros)c.calcular(datos,"","",fases);
        for(EquipoEmergencia& e:equipos){
            double s=0;int n=0;
            std::function<void(const std::vector<Cuadro>&)> visita=[&](const std::vector<Cuadro>& cs){
                for(const Cuadro& c:cs){
                    if(c.tagEmer&&*c.tagEmer==e.tag){s+=c.sEmerKva;n++;continue;}
                    for(const Carga& carga:c.cargas)if(carga.tagEmer&&*carga.tagEmer==e.tag){s+=carga.sEmerKva;n++;}
                    visita(c.subcuadros);
                }
            }; visita(cuadros); e.calcular(datos,s,n);
        }
        fases.clear();for(const EquipoEmergencia& e:equipos)fases[e.tag]=e.fases;
    }
    // SAI: el cuadro de alimentación debe existir
    for(EquipoEmergencia& e:equipos){
        if(e.cuadroAlimentacion.empty()) continue;
        bool existe=false;
        recorrerCuadros(cuadros,[&](const Cuadro& c){if(c.tag==e.cuadroAlimentacion)existe=true;});
        if(!existe) e.avisos.push_back("el cuadro de alimentación «"+e.cuadroAlimentacion+"» no existe");
    }

    // Fotovoltaica
    for(InstalacionFV& f:datos.fotovoltaica){
        f.avisos.clear();
        f.pAcKw=std::max(0,f.nInversores)*f.pInversorKw;
        f.ratioDcAc=f.pAcKw>EPS?f.pPicoKwp/f.pAcKw:0;
        if(f.pAcKw<=EPS) f.avisos.push_back("falta la potencia de los inversores");
        else if(f.ratioDcAc>1.3+EPS) f.avisos.push_back("ratio DC/AC > 1,3: campo FV sobredimensionado respecto a los inversores");
        else if(f.ratioDcAc<0.8-EPS) f.avisos.push_back("ratio DC/AC < 0,8: inversores sobredimensionados");
        if(f.configFases=="1F+N"&&f.pAcKw>=datos.pMin1F3FKw-EPS) f.avisos.push_back("instalación monofásica con P AC >= "+std::to_string(datos.pMin1F3FKw).substr(0,4)+" kW");
        if(f.cuadro.empty()) f.avisos.push_back("sin cuadro de conexión");
        else {
            const Cuadro* destino=nullptr;
            recorrerCuadros(cuadros,[&](const Cuadro& c){if(c.tag==f.cuadro)destino=&c;});
            if(!destino) f.avisos.push_back("el cuadro de conexión «"+f.cuadro+"» no existe");
            else if(const Transformador* t=datos.transformador(destino->trafoEfectivo))
                if(t->sAdmTotal()>EPS&&f.pAcKw>t->sAdmTotal()+EPS) f.avisos.push_back("P AC superior a la S admisible del transformador "+t->tag);
        }
    }

    calcularLineas();

    avisos.clear();
    recorrerCuadros(cuadros,[&](const Cuadro& c){
        for(const std::string& a:c.avisos)avisos.push_back("Cuadro "+c.tag+": "+a);
        for(const Carga& carga:c.cargas)for(const std::string& a:carga.avisos)avisos.push_back("Carga "+carga.tag+": "+a);
    });
    for(const EquipoEmergencia& e:equipos)for(const std::string& a:e.avisos)avisos.push_back("Equipo "+e.tag+": "+a);
    for(const InstalacionFV& f:datos.fotovoltaica)for(const std::string& a:f.avisos)avisos.push_back("Fotovoltaica "+f.tag+": "+a);
    recorrerCuadros(cuadros,[&](const Cuadro& c){for(const Bateria& b:c.baterias)for(const std::string& a:b.avisos)avisos.push_back("Batería "+b.tag+": "+a);});
    for(const Canalizacion& c:canalizaciones)for(const std::string& a:c.r.avisos)avisos.push_back("Canalización "+c.tag+": "+a);
}

Cuadro* Proyecto::cuadroPorRuta(const std::vector<size_t>& ruta) {
    std::vector<Cuadro>* nivel=&cuadros; Cuadro* c=nullptr;
    for(size_t i:ruta){ if(i>=nivel->size()) return nullptr; c=&(*nivel)[i]; nivel=&c->subcuadros; }
    return c;
}


const std::vector<std::string>& tiposLinea() {
    static const std::vector<std::string> t = {"Unipolar", "Multipolar"};
    return t;
}

// ── Cable (propiedades como en CIEBT → designación UNE) ──
const std::vector<std::string>& nivelesAislamiento() { static const std::vector<std::string> v = {"450/750 V", "0,6/1 kV"}; return v; }
const std::vector<std::string>& metalesCable() { static const std::vector<std::string> v = {"Cu", "Al"}; return v; }
const std::vector<std::string>& aislamientosCable() {
    static const std::vector<std::string> v = {"PVC", "Poliolefina", "XLPE", "EPR", "Silicona"};
    return v;
}

static bool esBajaTension450(const Cable& c) { return c.nivel == "450/750 V"; }

// Letra del aislamiento en la designación UNE: V = PVC, Z1 = poliolefina termoplástica, R = polietileno
// reticulado (XLPE), D = etileno-propileno (EPR), S = elastómero de silicona
static std::string letraAislamiento(const std::string& a) {
    if (a == "PVC") return "V";
    if (a == "Poliolefina") return "Z1";
    if (a == "EPR") return "D";
    if (a == "Silicona") return "S";
    return "R";
}

// 450/750 V (HD 361): H07 + aislamiento + -K (conductor flexible de cobre), p. ej. H07V-K, H07Z1-K (AS).
// 0,6/1 kV (UNE 21123): aislamiento [+ O pantalla] [+ cubierta interior + M armadura] + cubierta (V de PVC,
// Z1 de poliolefina si es AS) + -K (cobre flexible) o -Al (aluminio), p. ej. RV-K, RZ1-K (AS), RZ1MZ1-K (AS),
// ROZ1-K (AS), SZ1-K (AS+), RV-Al.
std::string Cable::designacion() const {
    bool as = libreHalogenos || resistenteFuego;
    std::string d;
    if (esBajaTension450(*this)) {
        d = "H07" + letraAislamiento(aislamiento);
    } else {
        std::string cubierta = as ? "Z1" : "V";
        d = letraAislamiento(aislamiento);
        if (apantallado) d += "O";
        if (armado) d += cubierta + "M";
        d += cubierta;
    }
    d += metal == "Al" ? "-Al" : "-K";
    if (as) d += resistenteFuego ? " (AS+)" : " (AS)";
    return d;
}

// Reacción al fuego (Reglamento de Productos de Construcción): los cables (AS) son Cca-s1b,d1,a1; el resto, Eca
std::string Cable::claseCpr() const { return (libreHalogenos || resistenteFuego) ? "Cca-s1b,d1,a1" : "Eca"; }

std::vector<std::string> Cable::avisos(const std::string& polaridad) const {
    std::vector<std::string> r;
    bool as = libreHalogenos || resistenteFuego;
    if (esBajaTension450(*this)) {
        if (aislamiento != "PVC" && aislamiento != "Poliolefina")
            r.push_back("cable de 450/750 V con aislamiento " + aislamiento + ": lo habitual es PVC o poliolefina");
        if (polaridad == "Multipolar") r.push_back("los cables de 450/750 V son unipolares (sin cubierta); para mangueras usar 0,6/1 kV");
        if (apantallado || armado) r.push_back("los cables de 450/750 V no se fabrican apantallados ni armados");
        if (as && aislamiento == "PVC") r.push_back("el PVC no es libre de halógenos: para (AS) usar poliolefina");
        if (!as && aislamiento == "Poliolefina") r.push_back("aislamiento de poliolefina sin (AS): lo habitual es H07Z1-K (AS)");
    } else {
        if (aislamiento == "PVC" || aislamiento == "Poliolefina")
            r.push_back("cable de 0,6/1 kV con aislamiento " + aislamiento + ": lo habitual es XLPE, EPR o silicona");
    }
    if (resistenteFuego && aislamiento != "XLPE" && aislamiento != "Silicona" && aislamiento != "EPR")
        r.push_back("los cables resistentes al fuego (AS+) llevan aislamiento de XLPE, EPR o silicona");
    if (resistenteFuego && metal == "Al") r.push_back("no hay cables resistentes al fuego (AS+) de aluminio");
    return r;
}

json Cable::toJson() const {
    return {{"nivel", nivel}, {"metal", metal}, {"aislamiento", aislamiento}, {"libre_halogenos", libreHalogenos},
            {"resistente_fuego", resistenteFuego}, {"apantallado", apantallado}, {"armado", armado},
            {"metodo", metodo}, {"temperatura", temperatura ? json(*temperatura) : json(nullptr)}, {"f_agrupamiento", fAgrupamiento},
            {"canalizaciones", canalizaciones}, {"riesgo_incendio", riesgoIncendio}, {"proteccion", proteccion}};
}

// Ficheros guardados con la versión que elegía el cable de una lista («tipo_cable»): se deducen las
// propiedades a partir de la designación (RZ1-K (AS), H07V-K, RVMV-K, AL XZ1 (S), ...)
static Cable cableDesdeDesignacion(std::string d) {
    Cable c;
    auto quitar = [&](const std::string& x) { auto p = d.find(x); if (p != std::string::npos) { d.erase(p, x.size()); return true; } return false; };
    c.resistenteFuego = quitar("(AS+)");
    c.libreHalogenos = c.resistenteFuego || quitar("(AS)") || quitar("(S)");
    if (quitar("AL ") || quitar("-Al")) c.metal = "Al";
    d.erase(std::remove(d.begin(), d.end(), ' '), d.end());
    d = d.substr(0, d.find('-'));   // sin el sufijo del conductor (-K, -U, -F...)
    if (d.rfind("H07", 0) == 0 || d.rfind("ES07", 0) == 0 || d.rfind("H05", 0) == 0) {
        c.nivel = "450/750 V";
        std::string a = d.substr(d.rfind("H05", 0) == 0 || d.rfind("H07", 0) == 0 ? 3 : 4);
        c.aislamiento = a.rfind("Z1", 0) == 0 ? "Poliolefina" : a.rfind("R", 0) == 0 ? "EPR" : "PVC";
        return c;
    }
    c.nivel = "0,6/1 kV";
    char a = d.empty() ? 'R' : d[0];
    c.aislamiento = a == 'D' ? "EPR" : a == 'S' ? "Silicona" : a == 'V' ? "PVC" : "XLPE";
    c.apantallado = d.find('O') != std::string::npos || d.find("C4") != std::string::npos;
    c.armado = d.find('M') != std::string::npos || d.find('F') != std::string::npos;
    return c;
}

Cable Cable::fromJson(const json& j) {
    Cable c;
    if (!j.is_object()) return c;
    c.nivel = j.value("nivel", c.nivel); c.metal = j.value("metal", c.metal); c.aislamiento = j.value("aislamiento", c.aislamiento);
    c.libreHalogenos = j.value("libre_halogenos", c.libreHalogenos); c.resistenteFuego = j.value("resistente_fuego", c.resistenteFuego);
    c.apantallado = j.value("apantallado", false); c.armado = j.value("armado", false);
    c.metodo = j.value("metodo", "");
    if (j.contains("temperatura") && j["temperatura"].is_number()) c.temperatura = j["temperatura"].get<double>();
    c.fAgrupamiento = j.value("f_agrupamiento", 1.0);
    c.riesgoIncendio = j.value("riesgo_incendio", false);
    c.proteccion = j.value("proteccion", "C");
    if (c.proteccion != "B" && c.proteccion != "C" && c.proteccion != "D" && c.proteccion != "gG") c.proteccion = "C";
    if (j.contains("canalizaciones") && j["canalizaciones"].is_array())
        for (const json& t: j["canalizaciones"]) if (t.is_string()) c.canalizaciones.push_back(t.get<std::string>());
    return c;
}

const std::vector<std::string>& configuracionesFases() {
    static const std::vector<std::string> fases = {"1F+N","3F","3F+N"};
    return fases;
}


const std::vector<TipoCuadro>& tiposCuadro() {
    static const std::vector<TipoCuadro> tipos = {
        {"GENERAL BT","CGBT","CUADRO GENERAL DE BAJA TENSIÓN"},
        {"GEN. DIST.","CGD","CUADRO GENERAL DE DISTRIBUCIÓN"},
        {"DIST. SEC.","CDS","CUADRO DE DISTRIBUCIÓN SECUNDARIO"},
        {"PROT. MED.","CPM","CUADRO DE PROTECCIÓN Y MEDIDA"},
        {"ALUM.","CA","CUADRO DE ALUMBRADO"},
        {"FUERZA","CF","CUADRO DE FUERZA"},
        {"F+AL","CFA","CUADRO DE FUERZA Y ALUMBRADO"},
    };
    return tipos;
}

const TipoCuadro& tipoCuadro(const std::string& tipo) {
    for(const TipoCuadro& t:tiposCuadro()) if(t.tipo==tipo) return t;
    return tiposCuadro().front();
}

std::string Proyecto::tagLibreCuadro(const std::string& tipo) const {
    std::unordered_map<std::string,bool> usados;
    recorrerCuadros(cuadros,[&](const Cuadro& c){usados[c.tag]=true;});
    std::string pref=tipoCuadro(tipo).prefijo, cand=pref;
    for(int n=2;usados.count(cand);n++) cand=pref+std::to_string(n);
    return cand;
}

void Proyecto::desasociarEmergencia(const std::string& tag) {
    visitaCuadros(cuadros,[&](Cuadro& c){if(c.saiAlimentacion==tag)c.saiAlimentacion.clear();if(c.tagEmer&&*c.tagEmer==tag)c.tagEmer.reset();for(Carga& carga:c.cargas)if(carga.tagEmer&&*carga.tagEmer==tag)carga.tagEmer.reset();});
}

json Carga::toJson() const {
    json j=json::object();
    j["tag"]=tag; j["nombre"]=nombre; j["tipo"]=tipo; j["p_nom_kw"]=pNomKw;
    j["config_fases"] = configFases ? json(*configFases) : json(nullptr);
    j["cos_phi"] = cosPhi ? json(*cosPhi) : json(nullptr);
    j["rendimiento_pct"] = rendimientoPct ? json(*rendimientoPct) : json(nullptr);
    j["ku"]=ku; j["ks"]=ks; j["ke"]=ke;
    j["tag_emer"] = tagEmer ? json(*tagEmer) : json(nullptr);
    j["longitud_m"] = longitudM ? json(*longitudM) : json(nullptr);
    j["tipo_linea"] = tipoLinea; j["cable"] = cable.toJson();
    j["zona"] = zona;
    if (!diferencial.empty()) j["diferencial"] = diferencial;
    return j;
}
Carga Carga::fromJson(const json& j){Carga c;c.tag=j.value("tag","");c.nombre=j.value("nombre","");c.tipo=j.value("tipo","GENERAL");c.pNomKw=j.value("p_nom_kw",0.0);if(j.contains("config_fases")&&!j["config_fases"].is_null())c.configFases=j["config_fases"].get<std::string>();if(j.contains("cos_phi")&&!j["cos_phi"].is_null())c.cosPhi=j["cos_phi"].get<double>();if(j.contains("rendimiento_pct")&&!j["rendimiento_pct"].is_null())c.rendimientoPct=j["rendimiento_pct"].get<double>();c.ku=j.value("ku",1.0);c.ks=j.value("ks",1.0);c.ke=j.value("ke",1.0);c.diferencial=j.value("diferencial","");if(j.contains("tag_emer")&&!j["tag_emer"].is_null())c.tagEmer=j["tag_emer"].get<std::string>();if(j.contains("longitud_m")&&j["longitud_m"].is_number())c.longitudM=j["longitud_m"].get<double>();if(j.contains("zona")&&j["zona"].is_string())c.zona=j["zona"].get<std::string>();{std::string pol=j.value("tipo_linea","");c.tipoLinea=pol=="Unipolar"?pol:"Multipolar";}if(j.contains("cable"))c.cable=Cable::fromJson(j["cable"]);else if(!j.value("tipo_cable","").empty())c.cable=cableDesdeDesignacion(j.value("tipo_cable",""));return c;}

json Bateria::toJson() const {
    json j=json::object(); j["tag"]=tag; j["nombre"]=nombre;
    j["q_kvar"]=qKvarNominal; j["config_fases"]=configFases;
    j["tipo_linea"]=tipoLinea; j["cable"]=cable.toJson();
    if(longitudM) j["longitud_m"]=*longitudM;
    j["cos_objetivo"]=cosObjetivo; j["escalon_kvar"]=escalonKvar;
    guardarPos(j,diagX,diagY,diagW,diagH);
    j["tension_v"] = tensionManual ? json(*tensionManual) : json(nullptr);
    return j;
}
Bateria Bateria::fromJson(const json& j){Bateria b;{std::string pol=j.value("tipo_linea","");b.tipoLinea=pol=="Unipolar"?pol:"Multipolar";}if(j.contains("longitud_m")&&j["longitud_m"].is_number())b.longitudM=j["longitud_m"].get<double>();if(j.contains("cable"))b.cable=Cable::fromJson(j["cable"]);b.tag=j.value("tag","");b.nombre=j.value("nombre","");b.qKvarNominal=j.value("q_kvar",0.0);b.configFases=j.value("config_fases","3F");b.cosObjetivo=j.value("cos_objetivo",0.95);b.escalonKvar=j.value("escalon_kvar",25.0);leerPos(j,b.diagX,b.diagY,b.diagW,b.diagH);if(j.contains("tension_v")&&!j["tension_v"].is_null())b.tensionManual=j["tension_v"].get<double>();return b;}

json Cuadro::toJson() const {
    json j=json::object();
    j["tag"]=tag; j["nombre"]=nombre; j["tipo"]=tipo; j["config_fases"]=configFases;
    j["zona"]=zona; j["trafo"]=trafo; j["calc_con_trafo"]=calcConTrafo; j["compensacion"]=compensacion;
    j["embarrado"]=embarrado.toJson();
    if (!diferencial.empty()) j["diferencial"]=diferencial;
    j["diferenciales"]=json::array(); for (const Diferencial& d: diferenciales) j["diferenciales"].push_back(d.toJson());
    j["tipo_linea"]=tipoLinea; j["cable"]=cable.toJson();
    if(longitudM) j["longitud_m"]=*longitudM;
    if(!saiAlimentacion.empty()) j["sai_alimentacion"]=saiAlimentacion;
    j["tag_emer"] = tagEmer ? json(*tagEmer) : json(nullptr); j["ke"]=ke;
    j["cargas"]=json::array(); j["baterias"]=json::array(); j["subcuadros"]=json::array();
    for(const Carga& c:cargas) j["cargas"].push_back(c.toJson());
    for(const Bateria& b:baterias) j["baterias"].push_back(b.toJson());
    for(const Cuadro& s:subcuadros) j["subcuadros"].push_back(s.toJson());
    guardarPos(j,diagX,diagY,diagW,diagH);
    return j;
}
Cuadro Cuadro::fromJson(const json& j){Cuadro c;if(j.contains("embarrado"))c.embarrado=Embarrado::fromJson(j["embarrado"]);c.diferencial=j.value("diferencial","");for(const json& x:j.value("diferenciales",json::array()))c.diferenciales.push_back(Diferencial::fromJson(x));{std::string pol=j.value("tipo_linea","");c.tipoLinea=pol=="Unipolar"?pol:"Multipolar";}if(j.contains("longitud_m")&&j["longitud_m"].is_number())c.longitudM=j["longitud_m"].get<double>();if(j.contains("cable"))c.cable=Cable::fromJson(j["cable"]);c.tag=j.value("tag","");c.nombre=j.value("nombre","");c.tipo=j.value("tipo","GENERAL BT");c.configFases=j.value("config_fases","3F+N");c.zona=j.value("zona","");c.trafo=j.value("trafo","");c.calcConTrafo=j.value("calc_con_trafo",false);c.saiAlimentacion=j.value("sai_alimentacion","");if(j.contains("tag_emer")&&!j["tag_emer"].is_null())c.tagEmer=j["tag_emer"].get<std::string>();c.ke=j.value("ke",1.0);for(const json& x:j.value("cargas",json::array()))c.cargas.push_back(Carga::fromJson(x));for(const json& x:j.value("baterias",json::array()))c.baterias.push_back(Bateria::fromJson(x));for(const json& x:j.value("subcuadros",json::array()))c.subcuadros.push_back(Cuadro::fromJson(x));c.compensacion=j.value("compensacion",!c.baterias.empty());leerPos(j,c.diagX,c.diagY,c.diagW,c.diagH);return c;}

json EquipoEmergencia::toJson() const {
    json j=json::object(); j["tag"]=tag; j["nombre"]=nombre; j["tipo"]=tipo;
    j["forzar_trifasico"]=forzarTrifasico; j["horas"]=horas;
    j["tipo_linea"]=tipoLinea; j["cable"]=cable.toJson();
    if(longitudM) j["longitud_m"]=*longitudM;
    j["v_deposito_incl_l"]=vDepositoInclL; j["consumo_l_h"]=consumoLH; j["eficiencia_pct"]=eficienciaPct;
    if(!cuadroAlimentacion.empty()) j["cuadro_alimentacion"]=cuadroAlimentacion;
    guardarPos(j,diagX,diagY,diagW,diagH);
    return j;
}
EquipoEmergencia EquipoEmergencia::fromJson(const json& j){EquipoEmergencia e;{std::string pol=j.value("tipo_linea","");e.tipoLinea=pol=="Unipolar"?pol:"Multipolar";}if(j.contains("longitud_m")&&j["longitud_m"].is_number())e.longitudM=j["longitud_m"].get<double>();if(j.contains("cable"))e.cable=Cable::fromJson(j["cable"]);e.tag=j.value("tag","");e.nombre=j.value("nombre","");e.tipo=j.value("tipo","UPS");e.forzarTrifasico=j.value("forzar_trifasico",false);e.horas=j.value("horas",1.0);e.vDepositoInclL=j.value("v_deposito_incl_l",0.0);e.consumoLH=j.value("consumo_l_h",0.0);e.eficienciaPct=j.value("eficiencia_pct",99.0);e.cuadroAlimentacion=j.value("cuadro_alimentacion","");leerPos(j,e.diagX,e.diagY,e.diagW,e.diagH);return e;}

json Proyecto::toJson() const {json dg={{"tags_automaticos",datos.tagsAutomaticos},{"tablas_automaticas",datos.tablasAutomaticas},{"p_min_1f_3f_kw",datos.pMin1F3FKw},{"transformadores",json::array()},{"zonas",json::array()},{"portada",{{"empresa",datos.portada.empresa},{"codigo_documento",datos.portada.codigoDocumento},{"titulo",datos.portada.titulo},{"escrito",datos.portada.escrito},{"comprobado",datos.portada.comprobado},{"verificado",datos.portada.verificado}}}};for(const Transformador& t:datos.transformadores){json jt={{"tag",t.tag},{"s_nom_kva",t.sNomKva},{"s_adm_kva",t.sAdmKva},{"u_sec_v",t.uSecV},{"n_paralelo",t.nParalelo}};if(t.uccPct)jt["ucc_pct"]=*t.uccPct;if(t.urccPct)jt["urcc_pct"]=*t.urccPct;guardarPos(jt,t.diagX,t.diagY,t.diagW,t.diagH);dg["transformadores"].push_back(jt);}dg["tipos_carga"]=json::array();for(const TipoCargaDef& t:datos.tiposCarga)dg["tipos_carga"].push_back({{"nombre",t.nombre},{"prefijo",t.prefijo},{"descripcion",t.descripcion},{"cos_fijo",t.cosFijo?json(*t.cosFijo):json(nullptr)},{"rendimiento",t.rendimiento},{"seccion_min_cu",t.seccionMinCu?json(*t.seccionMinCu):json(nullptr)},{"seccion_min_al",t.seccionMinAl?json(*t.seccionMinAl):json(nullptr)}});dg["prefijo_bateria"]=datos.prefijoBateria;dg["cdt_max_alumbrado_pct"]=datos.cdtMaxAlumbradoPct;dg["cdt_max_otros_pct"]=datos.cdtMaxOtrosPct;dg["scc_red_mva"]=datos.sccRedMva;dg["esquema_neutro"]=datos.esquemaNeutro;dg["resistencia_tierra_ohm"]=datos.resistenciaTierraOhm;dg["tension_contacto_v"]=datos.tensionContactoV;for(const Zona& z:datos.zonas)dg["zonas"].push_back({{"tag",z.tag},{"descripcion",z.descripcion}});dg["fotovoltaica"]=json::array();for(const InstalacionFV& f:datos.fotovoltaica){json jf={{"tag",f.tag},{"nombre",f.nombre},{"p_pico_kwp",f.pPicoKwp},{"p_inversor_kw",f.pInversorKw},{"n_inversores",f.nInversores},{"config_fases",f.configFases},{"cuadro",f.cuadro},{"tipo_linea",f.tipoLinea},{"cable",f.cable.toJson()}};if(f.longitudM)jf["longitud_m"]=*f.longitudM;guardarPos(jf,f.diagX,f.diagY,f.diagW,f.diagH);dg["fotovoltaica"].push_back(jf);}json j={{"formato","lista-cargas"},{"version",1},{"datos_generales",dg},{"cuadros",json::array()},{"equipos_emergencia",json::array()}};for(const Cuadro& c:cuadros)j["cuadros"].push_back(c.toJson());for(const EquipoEmergencia& e:equipos)j["equipos_emergencia"].push_back(e.toJson());
    json ea=json::object();
    for(const auto& [k,e]:estilosAristas){
        if(e.vacio()) continue;
        json x=json::object();
        if(e.codo) x["codo"]=*e.codo;
        if(e.ladoOrigen>=0) x["lado_origen"]=e.ladoOrigen;
        if(e.ladoDestino>=0) x["lado_destino"]=e.ladoDestino;
        if(e.fracOrigen!=0.5) x["frac_origen"]=e.fracOrigen;
        if(e.fracDestino!=0.5) x["frac_destino"]=e.fracDestino;
        ea[k]=x;
    }
    if(!ea.empty()) j["diagrama_flechas"]=ea;
    j["canalizaciones"]=json::array();
    for(const Canalizacion& c:canalizaciones) j["canalizaciones"].push_back(c.toJson());
    return j;}
Proyecto Proyecto::fromJson(const json& j){if(j.value("formato","")!="lista-cargas")throw std::runtime_error("El fichero no es una lista de cargas (formato desconocido).");if(j.value("version",0)>1)throw std::runtime_error("El fichero pertenece a una versión más reciente.");Proyecto p;const json& dg=j.value("datos_generales",json::object());p.datos.tagsAutomaticos=dg.value("tags_automaticos",true);p.datos.tablasAutomaticas=dg.value("tablas_automaticas",true);p.datos.pMin1F3FKw=dg.value("p_min_1f_3f_kw",5.0);p.datos.cdtMaxAlumbradoPct=dg.value("cdt_max_alumbrado_pct",4.5);p.datos.cdtMaxOtrosPct=dg.value("cdt_max_otros_pct",6.5);p.datos.sccRedMva=dg.value("scc_red_mva",500.0);p.datos.esquemaNeutro=dg.value("esquema_neutro","TT");p.datos.resistenciaTierraOhm=dg.value("resistencia_tierra_ohm",20.0);p.datos.tensionContactoV=dg.value("tension_contacto_v",50.0);for(const json& t:dg.value("transformadores",json::array())){Transformador x;x.tag=t.value("tag","");x.sNomKva=t.value("s_nom_kva",0.0);x.sAdmKva=t.value("s_adm_kva",0.0);x.uSecV=t.value("u_sec_v",400.0);x.nParalelo=std::max(1,t.value("n_paralelo",1));if(t.contains("ucc_pct")&&t["ucc_pct"].is_number())x.uccPct=t["ucc_pct"].get<double>();if(t.contains("urcc_pct")&&t["urcc_pct"].is_number())x.urccPct=t["urcc_pct"].get<double>();leerPos(t,x.diagX,x.diagY,x.diagW,x.diagH);p.datos.transformadores.push_back(x);}if(dg.contains("tipos_carga")&&dg["tipos_carga"].is_array()){
        p.datos.tiposCarga.clear();
        for(const json& t:dg["tipos_carga"]){
            TipoCargaDef x;x.nombre=t.value("nombre","");x.prefijo=t.value("prefijo","");x.descripcion=t.value("descripcion","");
            if(t.contains("cos_fijo")&&t["cos_fijo"].is_number())x.cosFijo=t["cos_fijo"].get<double>();
            x.rendimiento=t.value("rendimiento",0);
            if(t.contains("seccion_min_cu")&&t["seccion_min_cu"].is_number())x.seccionMinCu=t["seccion_min_cu"].get<double>();
            if(t.contains("seccion_min_al")&&t["seccion_min_al"].is_number())x.seccionMinAl=t["seccion_min_al"].get<double>();
            if(!x.nombre.empty())p.datos.tiposCarga.push_back(x);
        }
    }
    p.datos.prefijoBateria=dg.value("prefijo_bateria","CAP");
    // Ficheros anteriores: prefijos personalizados por tipo («prefijos_tag»)
    if(dg.contains("prefijos_tag")&&dg["prefijos_tag"].is_object())
        for(const auto& [k,v]:dg["prefijos_tag"].items()){
            if(!v.is_string()||v.get<std::string>().empty())continue;
            if(k==TIPO_BATERIA){p.datos.prefijoBateria=v.get<std::string>();continue;}
            for(TipoCargaDef& t:p.datos.tiposCarga)if(t.nombre==k)t.prefijo=v.get<std::string>();
        }for(const json& z:dg.value("zonas",json::array()))p.datos.zonas.push_back({z.value("tag",""),z.value("descripcion","")});for(const json& f:dg.value("fotovoltaica",json::array())){InstalacionFV x;x.tag=f.value("tag","");x.nombre=f.value("nombre","");x.pPicoKwp=f.value("p_pico_kwp",0.0);x.pInversorKw=f.value("p_inversor_kw",0.0);x.nInversores=f.value("n_inversores",1);x.configFases=f.value("config_fases","3F+N");x.cuadro=f.value("cuadro","");{std::string pol=f.value("tipo_linea","");x.tipoLinea=pol=="Unipolar"?pol:"Multipolar";}if(f.contains("cable"))x.cable=Cable::fromJson(f["cable"]);if(f.contains("longitud_m")&&f["longitud_m"].is_number())x.longitudM=f["longitud_m"].get<double>();leerPos(f,x.diagX,x.diagY,x.diagW,x.diagH);p.datos.fotovoltaica.push_back(x);}const json& po=dg.value("portada",json::object());p.datos.portada={po.value("empresa",""),po.value("codigo_documento",""),po.value("titulo","LISTA DE CARGA"),po.value("escrito",""),po.value("comprobado",""),po.value("verificado","")};for(const json& c:j.value("cuadros",json::array()))p.cuadros.push_back(Cuadro::fromJson(c));for(const json& e:j.value("equipos_emergencia",json::array()))p.equipos.push_back(EquipoEmergencia::fromJson(e));
    if(j.contains("diagrama_flechas")&&j["diagrama_flechas"].is_object())
        for(const auto& [k,x]:j["diagrama_flechas"].items()){
            if(!x.is_object()) continue;
            EstiloArista e;
            if(x.contains("codo")&&x["codo"].is_number()) e.codo=x["codo"].get<double>();
            e.ladoOrigen=x.value("lado_origen",-1); e.ladoDestino=x.value("lado_destino",-1);
            e.fracOrigen=x.value("frac_origen",0.5); e.fracDestino=x.value("frac_destino",0.5);
            if(!e.vacio()) p.estilosAristas[k]=e;
        }
    for(const json& c:j.value("canalizaciones",json::array())) p.canalizaciones.push_back(Canalizacion::fromJson(c));
    p.recalcular();return p;}

Proyecto abrirProyecto(const std::string& ruta){std::ifstream f(std::filesystem::u8path(ruta));if(!f)throw std::runtime_error("No se pudo abrir el fichero.");json j;f>>j;return Proyecto::fromJson(j);}
void guardarProyecto(const Proyecto& proyecto,const std::string& ruta){std::ofstream f(std::filesystem::u8path(ruta),std::ios::trunc);if(!f)throw std::runtime_error("No se pudo crear el fichero.");Proyecto copy=proyecto;copy.recalcular();f<<copy.toJson().dump(2)<<"\n";}

// ── Secciones de las líneas (como CIEBT) ──
// Cada línea se dimensiona por calentamiento y por caída de tensión acumulada desde el origen:
//  · cargas: Ib con su P instalada (P absorbida si el tipo aplica rendimiento); límite de alumbrado (tipos cuya
//    descripción contiene «ALUMBRADO») u otros usos
//  · cuadros, baterías y equipos de emergencia: Ib con su potencia demandada; límite de otros usos
// La caída de tensión de una carga se suma a la de su cuadro, y la de un cuadro a la de su cuadro padre.
static bool esAlumbrado(const std::string& tipo) {
    std::string t = tipo;
    for (char& c: t) c = char(std::toupper((unsigned char)c));
    return t.find("ALUMBRADO") != std::string::npos;
}

void Proyecto::calcularLineas() {
    // Las canalizaciones fijan el método y el Fc de sus líneas, y se dimensionan con las secciones de esas líneas:
    // se repite hasta que los tramos no cambian (normalmente 2 o 3 vueltas)
    // Después, si alguna protección no dispara con la Ikmin al final de su línea, se aumenta la sección de esa línea
    // y se repite todo (las secciones sólo crecen, así que termina)
    std::map<const Cable*, std::vector<Tramo>> tramos;
    minimosCc.clear();
    for (int ronda = 0; ronda < 8; ronda++) {
    for (int vuelta = 0; vuelta < 6; vuelta++) {
        calcularLineas(tramos, false);
        std::vector<LineaCanalizable> lineas;
        std::function<void(Cuadro&)> v = [&](Cuadro& c) {
            lineas.push_back({c.tag, &c.cable, c.tipoLinea, c.configFases, &c.linea});
            for (Carga& k: c.cargas) lineas.push_back({k.tag, &k.cable, k.tipoLinea, k.fases, &k.linea});
            for (Bateria& b: c.baterias) lineas.push_back({b.tag, &b.cable, b.tipoLinea, b.configFases, &b.linea});
            for (Cuadro& s: c.subcuadros) v(s);
        };
        for (Cuadro& c: cuadros) v(c);
        for (EquipoEmergencia& e: equipos) lineas.push_back({e.tag, &e.cable, e.tipoLinea, e.fases, &e.linea});
        for (InstalacionFV& f: datos.fotovoltaica) lineas.push_back({f.tag, &f.cable, f.tipoLinea, f.configFases, &f.linea});
        auto nuevos = dimensionarCanalizaciones(canalizaciones, lineas);
        if (nuevos == tramos) break;
        tramos = std::move(nuevos);
    }
        bool cambio = false;
        for (auto& [cable, sec]: calcularProtecciones(false))
            if (sec > 0 && sec > minimosCc[cable] + 1e-9) { minimosCc[cable] = sec; cambio = true; }
        if (!cambio) break;
    }
    calcularLineas(tramos, true);
    calcularProtecciones(true);
    // Canalizaciones inexistentes en alguna línea
    std::set<std::string> tags;
    for (const Canalizacion& c: canalizaciones) tags.insert(c.tag);
    auto comprobar = [&](const Cable& cable, std::vector<std::string>& avisosLinea) {
        for (const std::string& t: cable.canalizaciones)
            if (!tags.count(t)) avisosLinea.push_back("la canalización «" + t + "» no existe");
    };
    recorrerCuadrosMut(cuadros, [&](Cuadro& c) {
        comprobar(c.cable, c.avisos);
        for (Carga& k: c.cargas) comprobar(k.cable, k.avisos);
        for (Bateria& b: c.baterias) comprobar(b.cable, b.avisos);
    });
    for (EquipoEmergencia& e: equipos) comprobar(e.cable, e.avisos);
    for (InstalacionFV& f: datos.fotovoltaica) comprobar(f.cable, f.avisos);
}

void Proyecto::calcularLineas(const std::map<const Cable*, std::vector<Tramo>>& tramos, bool conAvisos) {
    auto aplicar = [conAvisos](ResultadoLinea r, ResultadoLinea& destino, std::vector<std::string>& avisos) {
        destino = std::move(r);
        if (conAvisos) for (const std::string& a: destino.avisos) avisos.push_back(a);
    };
    // Sección mínima: la del tipo de carga y la necesaria para que dispare la protección (la mayor)
    auto minimo = [&](const Cable& c, std::optional<double> base) -> std::optional<double> {
        auto it = minimosCc.find(&c);
        if (it == minimosCc.end() || it->second <= 0) return base;
        return std::max(base.value_or(0.0), it->second);
    };
    auto porCc = [&](const Cable& c, ResultadoLinea& r) {
        auto it = minimosCc.find(&c);
        r.seccionPorCc = it != minimosCc.end() && it->second > 0 && r.calculada && r.seccion <= it->second + 1e-9;
    };
    auto deTramos = [&](const Cable& c) {
        auto it = tramos.find(&c);
        return it == tramos.end() ? std::vector<Tramo>{} : it->second;
    };
    std::unordered_map<std::string, double> eCuadro;   // caída de tensión acumulada en cada cuadro
    std::function<void(Cuadro&, double)> visitar = [&](Cuadro& c, double eArriba) {
        DatosLinea d;
        d.ib = intensidadEmpleo(c.pKw, c.qKvar, c.tensionV, c.configFases);
        d.tensionV = c.tensionV; d.fases = c.configFases; d.cosPhi = c.cosPhi; d.longitudM = c.longitudM;
        d.eAguasArribaPct = eArriba; d.eMaxPct = datos.cdtMaxOtrosPct; d.tramos = deTramos(c.cable);
        d.proteccion = c.cable.proteccion;
        d.seccionMinima = minimo(c.cable, d.seccionMinima);
        aplicar(calcularLinea(c.cable, c.tipoLinea, d), c.linea, c.avisos);
        porCc(c.cable, c.linea);
        double e = c.linea.calculada ? c.linea.eTotalPct : eArriba;
        eCuadro[c.tag] = e;
        for (Carga& k: c.cargas) {
            DatosLinea dk;
            dk.ib = k.cosEfectivo > EPS ? intensidadEmpleo(k.nKw, k.nKw * std::tan(std::acos(k.cosEfectivo)), k.tensionV, k.fases) : 0;
            dk.tensionV = k.tensionV; dk.fases = k.fases; dk.cosPhi = k.cosEfectivo; dk.longitudM = k.longitudM;
            dk.eAguasArribaPct = e;
            dk.eMaxPct = esAlumbrado(datos.descripcionTipo(k.tipo)) ? datos.cdtMaxAlumbradoPct : datos.cdtMaxOtrosPct;
            dk.tramos = deTramos(k.cable);
            dk.proteccion = k.cable.proteccion;
            if (const TipoCargaDef* t = datos.tipoCarga(k.tipo)) dk.seccionMinima = k.cable.metal == "Al" ? t->seccionMinAl : t->seccionMinCu;
            dk.seccionMinima = minimo(k.cable, dk.seccionMinima);
            aplicar(calcularLinea(k.cable, k.tipoLinea, dk), k.linea, k.avisos);
            porCc(k.cable, k.linea);
        }
        for (Bateria& b: c.baterias) {
            DatosLinea db;
            db.ib = intensidadEmpleo(0, b.qKvar(), b.tensionV(), b.configFases);
            db.tensionV = b.tensionV(); db.fases = b.configFases; db.cosPhi = 0; db.longitudM = b.longitudM;
            db.eAguasArribaPct = e; db.eMaxPct = datos.cdtMaxOtrosPct; db.tramos = deTramos(b.cable);
            db.proteccion = b.cable.proteccion;
            db.seccionMinima = minimo(b.cable, db.seccionMinima);
            aplicar(calcularLinea(b.cable, b.tipoLinea, db), b.linea, b.avisos);
            porCc(b.cable, b.linea);
        }
        for (Cuadro& s: c.subcuadros) visitar(s, e);
    };
    for (Cuadro& c: cuadros) visitar(c, 0);
    for (EquipoEmergencia& e: equipos) {
        // SAI: su línea sale del cuadro que lo alimenta; grupo electrógeno: es un origen
        auto it = eCuadro.find(e.cuadroAlimentacion);
        DatosLinea d;
        d.ib = intensidadEmpleo(e.sEmerKva, 0, e.tensionV, e.fases);
        d.tensionV = e.tensionV; d.fases = e.fases; d.cosPhi = 1; d.longitudM = e.longitudM;
        d.eAguasArribaPct = (e.tipo == "UPS" && it != eCuadro.end()) ? it->second : 0;
        d.eMaxPct = datos.cdtMaxOtrosPct; d.tramos = deTramos(e.cable);
        d.proteccion = e.cable.proteccion;
        d.seccionMinima = minimo(e.cable, d.seccionMinima);
        aplicar(calcularLinea(e.cable, e.tipoLinea, d), e.linea, e.avisos);
        porCc(e.cable, e.linea);
    }
    // Fotovoltaica: línea desde el cuadro de centralización de inversores hasta el cuadro de conexión. ITC-BT-40:
    // dimensionada para el 125 % de la intensidad del generador y caída de tensión no superior al 1,5 %
    for (InstalacionFV& f: datos.fotovoltaica) {
        const Cuadro* destino = nullptr;
        recorrerCuadros(cuadros, [&](const Cuadro& c) { if (c.tag == f.cuadro) destino = &c; });
        double u = destino ? destino->tensionV : (f.configFases == "1F+N" ? 230 : 400);
        DatosLinea d;
        d.ib = intensidadEmpleo(f.pAcKw, 0, u, f.configFases);
        d.factorIb = 1.25;
        d.tensionV = u; d.fases = f.configFases; d.cosPhi = 1; d.longitudM = f.longitudM;
        d.eAguasArribaPct = 0; d.eMaxPct = 1.5; d.tramos = deTramos(f.cable);
        d.proteccion = f.cable.proteccion;
        d.seccionMinima = minimo(f.cable, d.seccionMinima);
        aplicar(calcularLinea(f.cable, f.tipoLinea, d), f.linea, f.avisos);
        porCc(f.cable, f.linea);
    }
}

json Embarrado::toJson() const {
    return {{"calcular", calcular}, {"pintadas", pintadas}, {"pletinas_por_fase", pletinasPorFase},
            {"separacion_pletinas_cm", separacionPletinasCm}, {"separacion_apoyos_cm", separacionApoyosCm}, {"tcc_s", tccS}};
}

Embarrado Embarrado::fromJson(const json& j) {
    Embarrado e;
    if (!j.is_object()) return e;
    e.calcular = j.value("calcular", false); e.pintadas = j.value("pintadas", false);
    e.pletinasPorFase = std::clamp(j.value("pletinas_por_fase", 1), 1, 2);
    e.separacionPletinasCm = j.value("separacion_pletinas_cm", 10.0); e.separacionApoyosCm = j.value("separacion_apoyos_cm", 25.0);
    e.tccS = j.value("tcc_s", 0.5);
    return e;
}

json Diferencial::toJson() const {
    return {{"tag", tag}, {"sensibilidad_ma", sensibilidadMa}, {"clase", clase}, {"selectivo", selectivo}, {"superinmunizado", superinmunizado}};
}

Diferencial Diferencial::fromJson(const json& j) {
    Diferencial d;
    if (!j.is_object()) return d;
    d.tag = j.value("tag", ""); d.sensibilidadMa = j.value("sensibilidad_ma", 30.0);
    d.clase = j.value("clase", "A"); d.selectivo = j.value("selectivo", false); d.superinmunizado = j.value("superinmunizado", false);
    return d;
}

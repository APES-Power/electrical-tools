#include "unifilar.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <functional>
#include <string>

namespace {

// Capas
const char* const L_ESQ = "UNIFILAR";      // conductores y aparamenta
const char* const L_TXT = "TEXTOS";
const char* const L_AUX = "AUXILIAR";      // accionamientos y enclavamientos (discontinuos)
const char* const L_CUA = "CUADROS";       // envolvente de los cuadros (discontinua)
const char* const L_AVI = "AVISOS";        // lo que no cumple

// Medidas [mm]
const double W = 38;            // ancho de cada salida
const double H_TXT = 1.8;       // textos de la aparamenta
const double PASO = 2.6;        // interlineado
const double Y_DIF = -5;        // diferencial común (contacto superior)
const double Y_SUB = -27;       // sub-barra de los diferenciales comunes
const double Y_Q = -32;         // protección de las salidas (contacto superior)
const double Y_FIN = -110;      // final de las líneas (receptor)
const double Y_CAJA = 26;       // borde superior de la envolvente del cuadro

std::string num(double v, int dec = 0) {
    char b[48];
    std::snprintf(b, sizeof b, "%.*f", dec, v);
    std::string s = b;
    if (dec > 0) {   // sin ceros sobrantes
        while (!s.empty() && s.back() == '0') s.pop_back();
        if (!s.empty() && s.back() == '.') s.pop_back();
    }
    for (char& c: s) if (c == '.') c = ',';
    return s;
}

int polos(const std::string& p) { return p == "Bipolar" ? 2 : p == "Tripolar" ? 3 : p == "Tetrapolar" ? 4 : 0; }
int conductoresActivos(const std::string& fases) { return fases == "1F+N" ? 2 : fases == "3F" ? 3 : 4; }

void discontinua(Dibujo& d, const std::string& capa, double x1, double y1, double x2, double y2, double guion = 1.6, double hueco = 1.0) {
    double l = std::hypot(x2 - x1, y2 - y1);
    if (l <= 0) return;
    double ux = (x2 - x1) / l, uy = (y2 - y1) / l;
    for (double s = 0; s < l; s += guion + hueco) {
        double e = std::min(l, s + guion);
        d.linea(capa, x1 + ux * s, y1 + uy * s, x1 + ux * e, y1 + uy * e);
    }
}

void rectDiscontinuo(Dibujo& d, const std::string& capa, double x0, double y0, double x1, double y1) {
    discontinua(d, capa, x0, y0, x1, y0, 4, 2); discontinua(d, capa, x1, y0, x1, y1, 4, 2);
    discontinua(d, capa, x1, y1, x0, y1, 4, 2); discontinua(d, capa, x0, y1, x0, y0, 4, 2);
}

void arco(Dibujo& d, const std::string& capa, double cx, double cy, double r, double a0, double a1, int n = 16) {
    std::vector<std::pair<double, double>> p;
    for (int i = 0; i <= n; i++) {
        double a = (a0 + (a1 - a0) * i / n) * M_PI / 180;
        p.push_back({cx + r * std::cos(a), cy + r * std::sin(a)});
    }
    d.polilinea(capa, p, false);
}

void elipse(Dibujo& d, const std::string& capa, double cx, double cy, double rx, double ry) {
    std::vector<std::pair<double, double>> p;
    for (int i = 0; i < 24; i++) {
        double a = 2 * M_PI * i / 24;
        p.push_back({cx + rx * std::cos(a), cy + ry * std::sin(a)});
    }
    d.polilinea(capa, p, true);
}

void textos(Dibujo& d, const std::vector<std::string>& ls, double x, double y, int alH = 0, double alto = H_TXT) {
    for (size_t i = 0; i < ls.size(); i++) d.texto(L_TXT, ls[i], x, y - double(i) * PASO, alto, alH);
}

void aviso(Dibujo& d, const std::string& t, double x, double y) { d.texto(L_AVI, t, x, y, H_TXT, 0); }

// Parte un texto en líneas que quepan en «ancho» (como mucho «max» líneas; la última se recorta con «…»)
std::vector<std::string> partir(const std::string& t, double ancho, double alto, size_t max = 2) {
    std::vector<std::string> ls;
    std::string actual, palabra;
    auto cabe = [&](const std::string& s) { return Dibujo::anchoTexto(s, alto) <= ancho; };
    std::vector<std::string> palabras;
    for (char c: t + " ") {
        if (c == ' ') { if (!palabra.empty()) palabras.push_back(palabra); palabra.clear(); }
        else palabra.push_back(c);
    }
    for (const std::string& p: palabras) {
        std::string prueba = actual.empty() ? p : actual + " " + p;
        if (cabe(prueba) || actual.empty()) actual = prueba;
        else { ls.push_back(actual); actual = p; }
    }
    if (!actual.empty()) ls.push_back(actual);
    if (ls.size() > max) {
        ls.resize(max);
        std::string& u = ls.back();
        while (!u.empty() && !cabe(u + "…")) {   // recorta por caracteres UTF-8 completos
            size_t i = u.size() - 1;
            while (i > 0 && (static_cast<unsigned char>(u[i]) & 0xC0) == 0x80) i--;
            u.erase(i);
        }
        u += "…";
    }
    return ls;
}

// ─── Símbolos (dibujan también el conductor que los atraviesa, de «arriba» a «arriba - alto») ───

// Interruptor automático (magnetotérmico) o fusible; devuelve la cota inferior
double proteccion(Dibujo& d, double x, double y, bool fusible) {
    if (fusible) {
        d.linea(L_ESQ, x, y, x, y - 10);
        d.rectangulo(L_ESQ, x - 1.2, y - 8.5, x + 1.2, y - 1.5);
        return y - 10;
    }
    double c = 0.9;
    d.linea(L_ESQ, x - c, y - c, x + c, y + c); d.linea(L_ESQ, x - c, y + c, x + c, y - c);   // aspa del contacto fijo
    d.linea(L_ESQ, x, y - 8, x - 3.2, y - 1.2);   // contacto móvil (abierto)
    discontinua(d, L_AUX, x - 1.6, y - 4.6, x - 6.5, y - 4.6, 1.0, 0.7);
    d.rectangulo(L_AUX, x - 9, y - 5.8, x - 6.5, y - 3.4);
    d.linea(L_AUX, x - 8.8, y - 4.6, x - 6.7, y - 4.6);
    d.linea(L_AUX, x - 7.75, y - 5.6, x - 7.75, y - 3.6);
    d.linea(L_ESQ, x, y - 8, x, y - 10);
    return y - 10;
}

// Diferencial: interruptor con su toroidal, o relé diferencial con toroidal (sin contacto propio)
double diferencial(Dibujo& d, double x, double y, bool rele) {
    double yt = y - (rele ? 4 : 12);
    if (!rele) {
        d.linea(L_ESQ, x, y - 8, x - 3.2, y - 1.2);
        d.linea(L_ESQ, x, y - 8, x, y - 16);
        discontinua(d, L_AUX, x - 1.6, y - 4.6, x - 6.5, y - 4.6, 1.0, 0.7);
        discontinua(d, L_AUX, x - 6.5, y - 4.6, x - 6.5, yt, 1.0, 0.7);
        discontinua(d, L_AUX, x - 6.5, yt, x - 2.6, yt, 1.0, 0.7);
    } else {
        d.linea(L_ESQ, x, y, x, y - 8);
        discontinua(d, L_AUX, x - 2.6, yt, x - 6.5, yt, 1.0, 0.7);
        d.rectangulo(L_AUX, x - 10.5, yt - 1.6, x - 6.5, yt + 1.6);
        d.texto(L_TXT, "ΔI", x - 8.5, yt, 1.4, 1, 0, 2);
    }
    elipse(d, L_ESQ, x, yt, 2.6, 1.1);
    return y - (rele ? 8 : 16);
}

// Tramo de línea con sus marcas de conductores y sus datos (texto girado a la izquierda del conductor)
void lineaCable(Dibujo& d, double x, double y0, double y1, int conductores, const std::vector<std::string>& ls) {
    d.linea(L_ESQ, x, y0, x, y1);
    double ym = y0 - 8;
    for (int i = 0; i < conductores; i++) {
        double yy = ym - i * 1.1;
        d.linea(L_ESQ, x - 1.4, yy - 0.9, x + 1.4, yy + 0.9);
    }
    for (size_t i = 0; i < ls.size(); i++)
        d.texto(L_TXT, ls[i], x - 2.2 - double(ls.size() - 1 - i) * PASO, y1 + 3, H_TXT, 0, 90);
}

enum class Receptor { Toma, Alumbrado, Motor, Bateria, Cuadro, SAI, FV, Reserva, Generico };

Receptor receptorDe(const std::string& tipo) {
    if (tipo == "ALUMB." || tipo == "AL. EMER.") return Receptor::Alumbrado;
    if (tipo == "MOTOR" || tipo == "M+VARIADOR" || tipo == "HVAC" || tipo == "SPLIT") return Receptor::Motor;
    if (tipo == "FUERZA" || tipo == "PUESTO OF." || tipo == "SUM. COMP." || tipo == "GENERAL") return Receptor::Toma;
    if (tipo == "FOTOVOLT.") return Receptor::FV;
    if (tipo == "RESERVA") return Receptor::Reserva;
    if (tipo == TIPO_BATERIA) return Receptor::Bateria;
    return Receptor::Generico;
}

// Receptor colgado en (x, y); devuelve la cota inferior del símbolo
double receptor(Dibujo& d, Receptor r, double x, double y, const std::string& tag, const std::string& fases) {
    switch (r) {
        case Receptor::Toma:
            d.linea(L_ESQ, x, y, x, y - 3);
            arco(d, L_ESQ, x, y - 6, 3, 0, 180);
            d.linea(L_ESQ, x - 4.2, y - 6, x - 3, y - 6); d.linea(L_ESQ, x + 3, y - 6, x + 4.2, y - 6);
            return y - 7;
        case Receptor::Alumbrado: {
            double cy = y - 3.5, k = 3 / std::sqrt(2.0);
            d.circulo(L_ESQ, x, cy, 3);
            d.linea(L_ESQ, x - k, cy - k, x + k, cy + k); d.linea(L_ESQ, x - k, cy + k, x + k, cy - k);
            d.linea(L_ESQ, x, y, x, y - 0.5);
            return y - 7;
        }
        case Receptor::Motor:
            d.circulo(L_ESQ, x, y - 4, 4);
            d.texto(L_TXT, "M", x, y - 3.4, 2.6, 1, 0, 2);
            d.texto(L_TXT, fases == "1F+N" ? "1~" : "3~", x, y - 6.4, 1.4, 1, 0, 2);
            return y - 8;
        case Receptor::Bateria:
            d.linea(L_ESQ, x, y, x, y - 3.2);
            d.linea(L_ESQ, x - 3, y - 3.2, x + 3, y - 3.2); d.linea(L_ESQ, x - 3, y - 4.6, x + 3, y - 4.6);
            d.linea(L_ESQ, x, y - 4.6, x, y - 7);
            d.linea(L_ESQ, x - 2, y - 7, x + 2, y - 7); d.linea(L_ESQ, x - 1.2, y - 7.8, x + 1.2, y - 7.8);
            d.linea(L_ESQ, x - 0.4, y - 8.6, x + 0.4, y - 8.6);
            return y - 9;
        case Receptor::Cuadro:
            d.rectangulo(L_ESQ, x - 9, y - 8, x + 9, y);
            d.texto(L_TXT, tag, x, y - 4, 2.0, 1, 0, 2);
            return y - 8;
        case Receptor::SAI: case Receptor::FV:
            d.rectangulo(L_ESQ, x - 5, y - 10, x + 5, y);
            d.linea(L_ESQ, x - 5, y - 10, x + 5, y);
            d.texto(L_TXT, "~", x - 2.6, y - 2.6, 2.2, 1, 0, 2);
            d.texto(L_TXT, r == Receptor::SAI ? "~" : "=", x + 2.6, y - 7.4, 2.2, 1, 0, 2);
            if (r == Receptor::SAI) d.texto(L_TXT, "=", x - 2.6, y - 7.4, 1.6, 1, 0, 2);
            return y - 10;
        case Receptor::Reserva:
            d.linea(L_ESQ, x - 1.5, y, x + 1.5, y);
            return y;
        case Receptor::Generico:
            d.linea(L_ESQ, x, y, x, y - 2);
            d.solido(L_ESQ, {{x - 2, y - 2}, {x + 2, y - 2}, {x, y - 6}});
            return y - 6;
    }
    return y;
}

// Textos de la protección de una línea
std::vector<std::string> textoProteccion(const std::string& tag, const ResultadoLinea& r) {
    bool fus = r.proteccion == "gG";
    std::string in = r.in > 0 ? num(r.in) + " A" : "– A";
    int p = polos(r.polos);
    std::vector<std::string> t;
    t.push_back((fus ? "F-" : "Q-") + tag);
    t.push_back(fus ? (p ? std::to_string(p) + " x " : "") + "Fusible gG " + in : (p ? std::to_string(p) + " x " : "") + in);
    t.push_back("P. de corte = " + (r.ccCalculado && r.pdcKa > 0 ? num(r.pdcKa) + " kA" : std::string("– kA")));
    if (!fus) t.push_back("Curva " + (r.proteccion.empty() ? std::string("–") : r.proteccion) + (r.in > 125 ? " (regulable)" : ""));
    return t;
}

std::vector<std::string> textoDiferencial(const Diferencial& x) {
    std::vector<std::string> t;
    t.push_back(x.tag);
    int p = polos(x.polos);
    t.push_back(x.inA > 0 ? (p ? std::to_string(p) + " x " : "") + num(x.inA) + " A" : "Relé + toroidal");
    t.push_back("IΔn = " + num(x.sensibilidadMa, 1) + " mA");
    std::string clase = "Clase " + x.clase;
    if (x.superinmunizado) clase += " SI";
    if (x.selectivo) clase += " · S";
    t.push_back(clase);
    return t;
}

std::vector<std::string> textoCable(const ResultadoLinea& r, const Cable& c, const std::optional<double>& l) {
    std::vector<std::string> t;
    t.push_back(r.texto.empty() ? "– mm² " + c.metal : r.texto + " mm² " + c.metal);
    t.push_back(c.nivel + " " + c.aislamiento + " · " + c.designacion() + " " + c.claseCpr());
    std::string u = (l ? num(*l, 1) : std::string("–")) + " m";
    if (r.calculada) u += " · ΔU " + num(r.eTotalPct, 2) + " %";
    if (!r.metodos.empty()) u += " · " + r.metodos;
    t.push_back(u);
    return t;
}

// Salida del embarrado
struct Salida {
    std::string tag, difTag;
    const ResultadoLinea* r = nullptr;
    const Cable* cable = nullptr;
    std::string fases;
    std::optional<double> longitud;
    Receptor receptor = Receptor::Generico;
    std::vector<std::string> rotulo;   // debajo del receptor
};

const Cuadro* buscarRuta(const Proyecto& p, const std::vector<size_t>& ruta, const Cuadro** padre) {
    const std::vector<Cuadro>* lista = &p.cuadros;
    const Cuadro* c = nullptr;
    *padre = nullptr;
    for (size_t i: ruta) {
        if (i >= lista->size()) return nullptr;
        *padre = c;
        c = &(*lista)[i];
        lista = &c->subcuadros;
    }
    return c;
}

const EquipoEmergencia* equipo(const Proyecto& p, const std::string& tag) {
    for (const EquipoEmergencia& e: p.equipos) if (e.tag == tag) return &e;
    return nullptr;
}

// Protección (y diferencial) de una salida, su línea y su receptor, colgando de (x, yArriba)
void dibujarSalida(Dibujo& d, const Salida& s, double x, double yArriba) {
    d.linea(L_ESQ, x, yArriba, x, Y_Q);
    const ResultadoLinea& r = *s.r;
    double y = proteccion(d, x, Y_Q, r.proteccion == "gG");
    textos(d, textoProteccion(s.tag, r), x + 3, Y_Q - 0.6);
    double ya = Y_Q - 0.6 - 4 * PASO;
    if (!r.protOk) { aviso(d, "⚠ Protección: revisar", x + 3, ya); ya -= PASO; }
    if (!r.contactosOk) aviso(d, "⚠ Contactos indirectos", x + 3, ya);
    lineaCable(d, x, y, Y_FIN, conductoresActivos(s.fases), textoCable(r, *s.cable, s.longitud));
    double yr = receptor(d, s.receptor, x, Y_FIN, s.tag, s.fases);
    std::vector<std::string> rot = s.rotulo;
    for (size_t i = 0; i < rot.size(); i++)
        d.texto(L_TXT, rot[i], x, yr - 3.5 - double(i) * PASO, i == 0 ? 2.0 : H_TXT, 1);
}

Dibujo dibujar(const Proyecto& p, const Cuadro& c, const Cuadro* padre) {
    Dibujo d;
    d.capa(L_ESQ, 7); d.capa(L_TXT, 7); d.capa(L_AUX, 8); d.capa(L_CUA, 8); d.capa(L_AVI, 1);
    const DatosGenerales& dg = p.datos;

    // ── Salidas del embarrado ──
    std::vector<Salida> salidas;
    auto rotuloNombre = [](std::vector<std::string>& v, const std::string& tag, const std::string& nombre, const std::string& extra) {
        v.push_back(tag);
        for (const std::string& l: partir(nombre, W - 4, H_TXT)) v.push_back(l);
        if (!extra.empty()) v.push_back(extra);
    };
    for (const Carga& k: c.cargas) {
        Salida s;
        s.tag = k.tag; s.difTag = k.diferencial; s.r = &k.linea; s.cable = &k.cable; s.fases = k.fases; s.longitud = k.longitudM;
        s.receptor = receptorDe(k.tipo);
        std::string nombre = k.nombre.empty() ? dg.descripcionTipo(k.tipo) : k.nombre;
        rotuloNombre(s.rotulo, k.tag, nombre, num(k.pNomKw, 2) + " kW · " + k.fases);
        salidas.push_back(s);
    }
    for (const Bateria& b: c.baterias) {
        Salida s;
        s.tag = b.tag; s.r = &b.linea; s.cable = &b.cable; s.fases = b.configFases; s.longitud = b.longitudM;
        s.receptor = Receptor::Bateria;
        rotuloNombre(s.rotulo, b.tag, b.nombre.empty() ? "BATERÍA DE CONDENSADORES" : b.nombre, num(std::fabs(b.qKvar()), 1) + " kVAr");
        salidas.push_back(s);
    }
    for (const Cuadro& sc: c.subcuadros) {
        if (!sc.saiAlimentacion.empty()) continue;   // cuelga del SAI (que es una salida de este cuadro)
        Salida s;
        s.tag = sc.tag; s.difTag = sc.diferencial; s.r = &sc.linea; s.cable = &sc.cable; s.fases = sc.configFases;
        s.longitud = sc.longitudM; s.receptor = Receptor::Cuadro;
        rotuloNombre(s.rotulo, "→ " + sc.tag, sc.nombre, num(sc.sKva, 1) + " kVA · " + sc.configFases);
        s.rotulo[0] = "CUADRO " + sc.tag;
        salidas.push_back(s);
    }
    for (const EquipoEmergencia& e: p.equipos) {
        if (e.tipo != "UPS" || e.cuadroAlimentacion != c.tag) continue;
        Salida s;
        s.tag = e.tag; s.r = &e.linea; s.cable = &e.cable; s.fases = e.fases; s.longitud = e.longitudM;
        s.receptor = Receptor::SAI;
        std::string alimenta;
        for (const Cuadro& sc: c.subcuadros) if (sc.saiAlimentacion == e.tag) alimenta += (alimenta.empty() ? "→ " : ", ") + sc.tag;
        rotuloNombre(s.rotulo, e.tag, e.nombre.empty() ? "SAI" : e.nombre, num(e.sDisenoKva.value_or(e.sEmerKva), 1) + " kVA");
        if (!alimenta.empty()) s.rotulo.push_back(alimenta);
        salidas.push_back(s);
    }
    for (const InstalacionFV& f: dg.fotovoltaica) {
        if (f.cuadro != c.tag) continue;
        Salida s;
        s.tag = f.tag; s.r = &f.linea; s.cable = &f.cable; s.fases = f.configFases; s.longitud = f.longitudM;
        s.receptor = Receptor::FV;
        rotuloNombre(s.rotulo, f.tag, f.nombre.empty() ? "INSTALACIÓN FOTOVOLTAICA" : f.nombre,
                     num(f.pPicoKwp, 1) + " kWp · " + num(f.pAcKw, 1) + " kW");
        salidas.push_back(s);
    }

    // Orden: las del mismo diferencial, juntas (donde aparece la primera)
    struct Bloque { const Diferencial* dif = nullptr; std::vector<size_t> salidas; };
    std::vector<Bloque> bloques;
    for (size_t i = 0; i < salidas.size(); i++) {
        const Diferencial* dif = nullptr;
        for (const Diferencial& x: c.diferenciales) if (!salidas[i].difTag.empty() && x.tag == salidas[i].difTag) dif = &x;
        if (dif) {
            auto it = std::find_if(bloques.begin(), bloques.end(), [&](const Bloque& b) { return b.dif == dif; });
            if (it != bloques.end()) { it->salidas.push_back(i); continue; }
        }
        bloques.push_back({dif, {i}});
    }

    // ── Alimentación ──
    const EquipoEmergencia* grupo = nullptr;
    if (c.tagEmer && c.saiAlimentacion.empty()) {
        const EquipoEmergencia* e = equipo(p, *c.tagEmer);
        if (e && e->tipo != "UPS" && !(padre && padre->tagEmer && *padre->tagEmer == e->tag)) grupo = e;
    }
    size_t nCol = 0;
    for (const Bloque& b: bloques) nCol += b.salidas.size();
    double xMin = 0, xMax = std::max<double>(0, double(nCol) - 1) * W;
    double xc = (xMin + xMax) / 2;
    // Las acometidas llegan al embarrado entre dos salidas (para no superponerse a ellas)
    int m = std::max(0, (int(nCol) - (grupo ? 3 : 2)) / 2);
    double xRed = nCol <= 1 && !grupo ? xc : double(m) * W + W / 2, xGrupo = xRed + W;
    double bIzq = std::min(xMin, xRed) - 12, bDer = std::max(grupo ? xGrupo : xc, xMax) + 30;
    bDer = std::max(bDer, bIzq + 70);

    // Embarrado
    d.linea(L_ESQ, bIzq, 0, bDer, 0);
    d.linea(L_ESQ, bIzq, 0.35, bDer, 0.35);
    std::string barra = "Embarrado " + num(c.tensionV) + " V " + c.configFases;
    if (c.embarrado.calculado) barra += " · pletina Cu " + c.embarrado.pletina + (c.embarrado.pletinasPorFase > 1 ? " (x2)" : "") + " mm";
    d.texto(L_TXT, barra, bIzq + 1, 1.4, H_TXT);

    // Interruptor general (dentro de la envolvente) y llegada desde arriba
    bool origen = padre == nullptr && c.saiAlimentacion.empty();
    auto general = [&](double x, const std::string& tag, const ResultadoLinea& r, bool conDatos) {
        double yq = Y_CAJA - 8;
        d.linea(L_ESQ, x, Y_CAJA, x, yq);
        double y = proteccion(d, x, yq, conDatos && r.proteccion == "gG");
        d.linea(L_ESQ, x, y, x, 0);
        if (conDatos) textos(d, textoProteccion(tag, r), x + 3, yq - 0.6);
        else textos(d, {"Q-" + tag, "Interruptor general", (polos(r.polos) ? std::to_string(polos(r.polos)) + " x " : "") +
                                                          (r.in > 0 ? num(r.in) + " A" : "– A")}, x + 3, yq - 0.6);
    };
    // En el origen, la protección de la línea del transformador está en la cabecera del propio cuadro
    general(xRed, c.tag, c.linea, origen);
    double yArriba = Y_CAJA;
    if (origen) {
        lineaCable(d, xRed, yArriba + 44, yArriba, conductoresActivos(c.configFases), textoCable(c.linea, c.cable, c.longitudM));
        double y = yArriba + 44;
        if (const Transformador* t = dg.transformador(c.trafoEfectivo)) {
            d.linea(L_ESQ, xRed, y, xRed, y + 2);
            d.circulo(L_ESQ, xRed, y + 6.5, 4.5); d.circulo(L_ESQ, xRed, y + 12.5, 4.5);
            d.linea(L_ESQ, xRed, y + 17, xRed, y + 22);
            textos(d, {t->tag, (t->nParalelo > 1 ? std::to_string(t->nParalelo) + " x " : "") + num(t->sNomKva) + " kVA",
                       "Secundario " + num(t->uSecV) + " V", "ucc = " + num(t->ucc(), 1) + " %"}, xRed + 6.5, y + 14);
            d.texto(L_TXT, "RED MT · Scc " + num(dg.sccRedMva) + " MVA", xRed, y + 24, H_TXT, 1);
        } else {
            d.solido(L_ESQ, {{xRed - 4, y + 7}, {xRed + 4, y + 7}, {xRed, y}});
            d.texto(L_TXT, "ACOMETIDA", xRed, y + 8.5, H_TXT, 1);
        }
    } else {
        // Protección en el cuadro aguas arriba (o en la salida del SAI), con su diferencial, y la línea
        const ResultadoLinea& r = c.linea;
        double y = yArriba + 44;
        lineaCable(d, xRed, y, yArriba, conductoresActivos(c.configFases), textoCable(r, c.cable, c.longitudM));
        const Diferencial* dif = nullptr;
        if (padre && c.saiAlimentacion.empty())
            for (const Diferencial& x: padre->diferenciales) if (x.tag == c.diferencial) dif = &x;
        if (dif) {
            double alto = dif->inA > 0 ? 16 : 8;
            diferencial(d, xRed, y + alto, dif->inA <= 0);
            textos(d, textoDiferencial(*dif), xRed + 3, y + alto - 0.6);
            y += alto;
        }
        d.linea(L_ESQ, xRed, y, xRed, y + 2);
        y += 12;
        proteccion(d, xRed, y, r.proteccion == "gG");
        textos(d, textoProteccion(c.tag, r), xRed + 3, y - 0.6);
        if (!r.protOk) aviso(d, "⚠ Protección: revisar", xRed + 3, y - 0.6 - 4 * PASO);
        d.linea(L_ESQ, xRed, y, xRed, y + 4);
        y += 4;
        std::string desde = !c.saiAlimentacion.empty() ? "DESDE SAI " + c.saiAlimentacion : padre ? "DESDE " + padre->tag : "";
        d.solido(L_ESQ, {{xRed - 4, y + 7}, {xRed + 4, y + 7}, {xRed, y}});
        d.texto(L_TXT, desde, xRed, y + 8.5, H_TXT, 1);
    }
    if (grupo) {
        general(xGrupo, grupo->tag, grupo->linea, true);
        double y = yArriba + 44;
        lineaCable(d, xGrupo, y, yArriba, conductoresActivos(grupo->fases.empty() ? "3F+N" : grupo->fases),
                   textoCable(grupo->linea, grupo->cable, grupo->longitudM));
        d.circulo(L_ESQ, xGrupo, y + 5, 5);
        d.texto(L_TXT, "G", xGrupo, y + 5.6, 2.8, 1, 0, 2);
        d.texto(L_TXT, "~", xGrupo, y + 2.6, 1.8, 1, 0, 2);
        textos(d, {grupo->tag, "Grupo electrógeno", num(grupo->sDisenoKva.value_or(grupo->sEmerKva), 1) + " kVA"}, xGrupo + 6.5, y + 8);
        // Enclavamiento de la conmutación red-grupo
        double ya = Y_CAJA - 8 - 5.8, ye = 5.5;
        discontinua(d, L_AUX, xRed - 7.75, ya, xRed - 7.75, ye, 1.0, 0.7);
        discontinua(d, L_AUX, xGrupo - 7.75, ya, xGrupo - 7.75, ye, 1.0, 0.7);
        discontinua(d, L_AUX, xRed - 7.75, ye, xGrupo - 7.75, ye, 1.0, 0.7);
        d.texto(L_TXT, "Conmutación red-grupo (enclavamiento)", (xRed + xGrupo) / 2 - 7.75, ye - 2.4, 1.5, 1);
    }

    // ── Salidas ──
    double x = 0;
    for (const Bloque& b: bloques) {
        double x0 = x, x1 = x + double(b.salidas.size() - 1) * W;
        if (b.dif) {
            double xd = x0;
            d.linea(L_ESQ, xd, 0, xd, Y_DIF);
            double y = diferencial(d, xd, Y_DIF, b.dif->inA <= 0);
            textos(d, textoDiferencial(*b.dif), xd + 3, Y_DIF - 0.6);
            if (!b.dif->problemas.empty()) aviso(d, "⚠ " + std::string("ver Protecciones"), xd + 3, Y_DIF - 0.6 - 4 * PASO);
            d.linea(L_ESQ, xd, y, xd, Y_SUB);
            d.linea(L_ESQ, x0 - 4, Y_SUB, std::max(x1, x0) + 4, Y_SUB);
            for (size_t i: b.salidas) { dibujarSalida(d, salidas[i], x, Y_SUB); x += W; }
        } else {
            for (size_t i: b.salidas) { dibujarSalida(d, salidas[i], x, 0); x += W; }
        }
    }
    if (salidas.empty()) d.texto(L_TXT, "Sin salidas", xc, -10, 2.2, 1);

    // ── Envolvente y título ──
    double yAbajo = Y_FIN - 30;
    rectDiscontinuo(d, L_CUA, bIzq - 4, yAbajo, bDer + 4, Y_CAJA);
    std::string nombre = c.nombre.empty() ? tipoCuadro(c.tipo).descripcion : c.nombre;
    d.texto(L_TXT, nombre, bDer + 4, Y_CAJA + 7.5, 3.5, 2);
    d.texto(L_TXT, "(" + c.tag + ")", bDer + 4, Y_CAJA + 2, 3.5, 2);
    d.texto(L_TXT, "P = " + num(c.pKw, 1) + " kW · S = " + num(c.sKva, 1) + " kVA · cos φ = " + num(c.cosPhi, 2) + " · " +
                   dg.esquemaNeutro, bIzq - 2, yAbajo + 2, H_TXT);
    return d;
}

void recorrer(const Proyecto& p, const std::vector<Cuadro>& cs, std::vector<size_t>& ruta,
              const std::function<void(const std::vector<size_t>&)>& f) {
    for (size_t i = 0; i < cs.size(); i++) {
        ruta.push_back(i);
        f(ruta);
        recorrer(p, cs[i].subcuadros, ruta, f);
        ruta.pop_back();
    }
}

}   // namespace

Dibujo dibujarUnifilar(const Proyecto& p, const std::vector<size_t>& ruta) {
    const Cuadro* padre = nullptr;
    const Cuadro* c = buscarRuta(p, ruta, &padre);
    return c ? dibujar(p, *c, padre) : Dibujo();
}

Dibujo dibujarUnifilares(const Proyecto& p) {
    Dibujo todo;
    double x = 0;
    std::vector<size_t> ruta;
    recorrer(p, p.cuadros, ruta, [&](const std::vector<size_t>& r) {
        Dibujo d = dibujarUnifilar(p, r);
        double x0, y0, x1, y1;
        if (!d.extension(x0, y0, x1, y1)) return;
        for (const Dibujo::Capa& c: d.capas) todo.capa(c.nombre, c.color);
        todo.anadir(d, x - x0, -y1);
        x += x1 - x0 + 60;
    });
    return todo;
}

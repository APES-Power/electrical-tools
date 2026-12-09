// Protecciones de las líneas y embarrados de los cuadros (como CIEBT).
//
// Cortocircuito (manual de CIEBT, apéndice técnico «Fórmulas Cortocircuito», UNE-EN 60909):
//   Ik3 = c·U / (√3·|ZQ + ZT + ZL|)                     máxima (trifásica), ρ a 20 °C y c = 1,05
//   Ik1 = c·U / (√3·|2/3·ZQ + ZT + ZL + ZN|)            mínima fase-neutro, ρ a la temperatura final de cc y c = 0,95
//   Ik2 = c·U / (2·|ZQ + ZT + ZL|)                      mínima fase-fase (líneas sin neutro)
//   ZQ = U²/Scc, XQ = 0,995·ZQ, RQ = 0,1·XQ             red de alta tensión
//   ZT = ucc·U²/Sn, RT = urcc·U²/Sn, XT = √(ZT² − RT²)  transformador
//   R = ρ·L/(S·n), X = Xu·L/n con Xu = 0,08 mΩ/m         líneas (las de aguas arriba se suman)
// Poder de corte: el normalizado ≥ Ikmax en el origen. Disparo: Ikmin al final ≥ Imag (curva B 5·In, C 10·In,
// D 20·In; automáticos regulables 10·In) o ≥ intensidad de fusión del fusible en 5 s. Si no dispara, se busca la
// sección con la que sí lo hace (la curva la elige el usuario).
//
// Embarrados (CIEBT, «Fórmulas Embarrados»):
//   σmax = Ipcc²·L² / (60·d·Wy·n) ≤ σadm (Cu: 1200 kg/cm²)     cálculo electrodinámico
//   Ical ≤ Iadm de la pletina                                   cálculo térmico
//   Icccs = Kc·S / (1000·√tcc) ≥ Ipcc (Kc Cu = 164)             solicitación térmica en cortocircuito

#include <cmath>
#include <map>

#include "model.hpp"

namespace {

struct Z {
    double r = 0, x = 0;
    Z operator+(const Z& o) const { return {r + o.r, x + o.x}; }
    Z operator*(double k) const { return {r * k, x * k}; }
    double mod() const { return std::hypot(r, x); }
};

// Impedancias en un punto de la instalación: para Ikmax (fase a 20 °C) y para Ikmin (bucle fase-neutro y fase,
// a la temperatura final del cortocircuito)
// «pe»: bucle de defecto fase-tierra por el conductor de protección (esquemas TN e IT)
struct Punto { Z max, bucle, fase, pe; double u = 400; bool valido = false; };

const double CMAX = 1.05, CMIN = 0.95;
const double XU = 0.08e-3;    // reactancia de los cables [Ω/m]
const double XD_GRUPO = 0.12; // reactancia subtransitoria típica de un grupo electrógeno (12 %)

double temperaturaFinalCc(const Cable& c) {   // UNE-HD 60364-4-43: termoplásticos 160 °C, termoestables 250 °C
    return (c.aislamiento == "PVC" || c.aislamiento == "Poliolefina") ? 160 : 250;
}

Z impedanciaLinea(const Cable& c, double seccion, int n, double l, double temp) {
    bool al = c.metal == "Al";
    double rho = (al ? 0.028264 : 0.017241) * (1 + (al ? 0.004032 : 0.003929) * (temp - 20));
    n = std::max(1, n);
    return {rho * l / (seccion * n), XU * l / n};
}

// Punto al final de una línea de sección «seccion» (el neutro, de la misma sección que las fases; el conductor de
// protección, de «seccionPE», uno solo aunque haya conductores de fase en paralelo)
Punto alFinal(const Punto& p, const Cable& c, double seccion, int n, const std::optional<double>& l, double seccionPE = 0) {
    double lon = l.value_or(0);
    Z z20 = impedanciaLinea(c, seccion, n, lon, 20);
    Z zcc = impedanciaLinea(c, seccion, n, lon, temperaturaFinalCc(c));
    Z zpe = seccionPE > 0 ? impedanciaLinea(c, seccionPE, 1, lon, temperaturaFinalCc(c)) : zcc;
    Punto f = p;
    f.max = p.max + z20;
    f.bucle = p.bucle + zcc * 2;
    f.fase = p.fase + zcc;
    f.pe = p.pe + zcc + zpe;
    return f;
}

Punto alFinal(const Punto& p, const Cable& c, const ResultadoLinea& r, const std::optional<double>& l) {
    return r.calculada ? alFinal(p, c, r.seccion, r.nParalelo, l, r.seccionPE) : p;
}

double ikMin(const Punto& fin, bool conNeutro) {
    return conNeutro ? CMIN * fin.u / std::sqrt(3.0) / fin.bucle.mod() : CMIN * fin.u / (2 * fin.fase.mod());
}

// Intensidad de fusión en 5 s de los fusibles gG [A] (valores típicos de las curvas de fabricante, UNE-EN 60269)
double fusion5s(double in) {
    static const std::map<double, double> T = {
        {2, 9}, {4, 18}, {6, 28}, {10, 46}, {16, 65}, {20, 85}, {25, 110}, {32, 150}, {40, 190}, {50, 250}, {63, 320},
        {80, 425}, {100, 580}, {125, 715}, {160, 950}, {200, 1250}, {250, 1650}, {315, 2200}, {400, 2840}, {500, 3800},
        {630, 5100}, {800, 7000}, {1000, 9500}, {1250, 13000}};
    auto it = T.find(in);
    return it != T.end() ? it->second : in * 6;
}

// Intensidad de fusión en 0,4 s de los fusibles gG [A] (circuitos finales hasta 32 A en TN; valores típicos)
double fusion04s(double in) {
    static const std::map<double, double> T = {{2, 16}, {4, 32}, {6, 47}, {10, 82}, {16, 107}, {20, 145}, {25, 180}, {32, 265}};
    auto it = T.find(in);
    return it != T.end() ? it->second : in * 8;
}

std::string num(double v, int dec = 0) {
    char b[32];
    std::snprintf(b, sizeof b, "%.*f", dec, v);
    std::string s = b;
    for (char& ch: s) if (ch == '.') ch = ',';
    return s;
}

struct Salida {   // lo que devuelve la protección de una línea
    double seccionNecesaria = 0;   // > 0: sección con la que dispararía; -1: ni con la mayor
    std::string problema;          // no resoluble automáticamente
};

// Protección de una línea que sale del punto «origen»
Salida proteger(ResultadoLinea& r, const Cable& c, const std::string& fases, const Punto& origen,
                const std::optional<double>& l, std::vector<std::string>* avisos) {
    Salida out;
    r.ccCalculado = false;
    r.protOk = true;
    r.lmaxM = 0;
    if (!r.calculada) { out.problema = "sin sección calculada (falta el método de instalación u otro dato)"; return out; }
    if (r.in <= 0) { out.problema = "no hay calibre de protección normalizado para su intensidad"; return out; }
    bool fusible = r.proteccion == "gG";
    bool conNeutro = fases != "3F";
    r.polos = fases == "1F+N" ? "Bipolar" : fases == "3F" ? "Tripolar" : "Tetrapolar";
    std::string polos = r.polos == "Bipolar" ? "bipolar" : r.polos == "Tripolar" ? "tripolar" : "tetrapolar";
    bool regulable = !fusible && r.in > 125;   // por encima de 125 A: interruptor automático regulable
    r.protTexto = fusible ? "Fusibles gG" : regulable ? "Interruptor automático " + polos + " regulable"
                                                      : "Magnetotérmico " + polos + " curva " + r.proteccion;
    if (!origen.valido) { out.problema = "sin datos de cortocircuito en su origen (falta el transformador)"; return out; }

    double u = origen.u;
    Punto fin = alFinal(origen, c, r, l);
    r.ikMaxOrigenKa = CMAX * u / (std::sqrt(3.0) * origen.max.mod()) / 1000;
    r.ikMaxFinKa = CMAX * u / (std::sqrt(3.0) * fin.max.mod()) / 1000;
    r.ikMinFinA = ikMin(fin, conNeutro);
    r.ccCalculado = true;

    // Poder de corte: el normalizado inmediatamente superior a la Ikmax en el origen
    static const std::vector<double> PDC_MODULAR = {4.5, 6, 10, 15, 25, 36, 50};
    static const std::vector<double> PDC_CAJA = {25, 36, 50, 70, 100, 150};
    static const std::vector<double> PDC_FUSIBLE = {50, 100};
    const auto& lista = fusible ? PDC_FUSIBLE : regulable ? PDC_CAJA : PDC_MODULAR;
    r.pdcKa = 0;
    for (double p: lista) if (p + 1e-9 >= r.ikMaxOrigenKa) { r.pdcKa = p; break; }
    if (r.pdcKa <= 0) {
        r.protOk = false;
        out.problema = "Ikmax en el origen (" + num(r.ikMaxOrigenKa, 1) + " kA) superior al mayor poder de corte disponible (" +
                       num(lista.back(), 0) + " kA)";
        if (avisos) avisos->push_back(out.problema);
    }

    // Disparo con la Ikmin al final de la línea; si no, sección con la que dispararía
    double k = r.proteccion == "B" ? 5 : r.proteccion == "D" ? 20 : 10;
    r.iaA = fusible ? fusion5s(r.in) : regulable ? 10 * r.in : k * r.in;
    r.curvaValida = num(r.in, 0) + (fusible ? ";gG" : regulable ? ";10 In" : ";" + r.proteccion);
    if (r.ikMinFinA + 1e-9 < r.iaA) {
        r.protOk = false;
        out.seccionNecesaria = -1;
        for (double s: seccionesNormalizadas()) {
            if (s <= r.seccion + 1e-9) continue;
            if (ikMin(alFinal(origen, c, s, r.nParalelo, l), conNeutro) + 1e-9 >= r.iaA) { out.seccionNecesaria = s; break; }
        }
        // Longitud máxima con la sección actual: la que hace Ikmin = Ia (|Z0 + L·z| = c·U'/Ia)
        Z z1 = impedanciaLinea(c, r.seccion, r.nParalelo, 1, temperaturaFinalCc(c)) * (conNeutro ? 2 : 1);
        Z z0 = conNeutro ? origen.bucle : origen.fase;
        double kk = conNeutro ? CMIN * u / std::sqrt(3.0) / r.iaA : CMIN * u / 2 / r.iaA;
        double qa = z1.r * z1.r + z1.x * z1.x, qb = 2 * (z0.r * z1.r + z0.x * z1.x), qc = z0.r * z0.r + z0.x * z0.x - kk * kk;
        double disc = qb * qb - 4 * qa * qc;
        r.lmaxM = (qa > 0 && disc >= 0) ? std::max(0.0, (-qb + std::sqrt(disc)) / (2 * qa)) : 0;
        if (out.seccionNecesaria < 0) {
            out.problema = "la protección no dispara con la Ikmin al final de la línea (" + num(r.ikMinFinA, 0) + " A < " + num(r.iaA, 0) +
                           " A) ni con la mayor sección" + (r.lmaxM > 0 ? "; longitud máxima " + num(r.lmaxM, 1) + " m" : "") +
                           ": cambia la curva, acorta la línea o revisa el origen";
            if (avisos) avisos->push_back(out.problema);
        }
    }
    return out;
}

// Pletinas de cobre: intensidad admisible en corriente alterna, 1 y 2 pletinas por fase, pintadas y desnudas.
// Fuente: «Carga de pletinas de cobre, según DIN 43671» (tabla comercial redondeada; es la que usa CIEBT: 40x5
// desnuda, 520 A), https://www.yumpu.com/es/document/view/31819021/carga-de-pletinas-de-cobre-segan-din-43671pdf-suministradora
// Corrección: 20x5 desnuda, 2 pletinas, figura «4590» (errata de la transcripción): 490 A, en proporción con las filas vecinas.
struct Pletina { double ancho, espesor, pintada1, pintada2, desnuda1, desnuda2; };
const Pletina PLETINAS[] = {
    {12, 2, 125, 225, 110, 200}, {15, 2, 155, 270, 140, 240}, {15, 3, 185, 330, 170, 300}, {20, 2, 205, 350, 185, 315},
    {20, 3, 245, 425, 220, 380}, {20, 5, 325, 550, 290, 490}, {25, 3, 300, 510, 270, 460}, {25, 5, 385, 670, 350, 600},
    {30, 3, 350, 600, 315, 540}, {30, 5, 450, 780, 400, 700}, {40, 3, 460, 780, 420, 710}, {40, 5, 600, 1000, 520, 900},
    {40, 10, 835, 1500, 750, 1350}, {50, 5, 700, 1200, 630, 1100}, {50, 10, 1025, 1800, 920, 1620}, {60, 5, 825, 1400, 750, 1300},
    {60, 10, 1200, 2100, 1100, 1860}, {80, 5, 1060, 1800, 950, 1650}, {80, 10, 1540, 2600, 1400, 2300},
    {100, 5, 1310, 2200, 1200, 2000}, {100, 10, 1880, 3100, 1700, 2700}};

// Elige la menor pletina que cumple las tres comprobaciones; false si ninguna
bool calcularEmbarrado(Embarrado& e, double ical, double ipccKa) {
    e.calculado = true;
    e.icalA = ical;
    e.ipccKa = ipccKa;
    e.sigmaAdm = 1200;   // cobre [kg/cm²]
    int n = std::clamp(e.pletinasPorFase, 1, 2);
    std::vector<const Pletina*> orden;
    for (const Pletina& p: PLETINAS) orden.push_back(&p);
    std::stable_sort(orden.begin(), orden.end(), [](const Pletina* a, const Pletina* b) { return a->ancho * a->espesor < b->ancho * b->espesor; });
    for (const Pletina* p: orden) {
        double iadm = e.pintadas ? (n == 1 ? p->pintada1 : p->pintada2) : (n == 1 ? p->desnuda1 : p->desnuda2);
        double s = p->ancho * p->espesor;
        double wy = p->ancho * p->espesor * p->espesor / 6 / 1000;   // cm³ (flexión según el eje de menor inercia)
        double sigma = ipccKa * ipccKa * std::pow(e.separacionApoyosCm, 2) / (60 * e.separacionPletinasCm * wy * n);
        double icccs = 164 * s * n / (1000 * std::sqrt(std::max(0.01, e.tccS)));
        e.pletina = num(p->ancho) + " x " + num(p->espesor);
        e.seccionMm2 = s; e.wyCm3 = wy; e.iadmA = iadm; e.sigmaMax = sigma; e.icccsKa = icccs;
        if (iadm + 1e-9 >= ical && sigma <= e.sigmaAdm + 1e-9 && icccs + 1e-9 >= ipccKa) { e.ok = true; return true; }
    }
    e.ok = false;   // ninguna: quedan los valores de la mayor
    return false;
}

// Calibres normalizados de los interruptores diferenciales [A] (por encima: relé diferencial con toroidal)
const double CALIBRES_ID[] = {25, 40, 63, 80, 100, 125};

std::string mA(double v) { return num(v, v < 1 ? 1 : 0) + " mA"; }

// Protección contra contactos indirectos de una línea sin diferencial en TN o IT: el magnetotérmico (o el fusible) debe
// despejar el defecto fase-tierra (ITC-BT-24: Zs·Ia ≤ U0; IT, segundo defecto: Zs·Ia ≤ U0/2)
void contactosPorMagnetotermico(ResultadoLinea& r, const Cable& c, const std::string& fases, const Punto& origen,
                                const std::optional<double>& l, bool it) {
    if (!r.ccCalculado || r.in <= 0) { r.contactos = "Sin datos de cortocircuito"; r.contactosOk = false; return; }
    bool conNeutro = fases != "3F";
    double u0 = origen.u / std::sqrt(3.0), uDef = it ? (conNeutro ? u0 : origen.u) / 2 : u0;
    Punto fin = alFinal(origen, c, r, l);
    r.ikPeA = CMIN * uDef / fin.pe.mod();
    double ia = r.proteccion == "gG" ? (r.in <= 32 ? fusion04s(r.in) : fusion5s(r.in)) : r.iaA;
    if (r.ikPeA + 1e-9 >= ia) {
        r.contactos = std::string(r.proteccion == "gG" ? "Fusible" : "Magnetotérmico") + " (Id " + num(r.ikPeA) + " A ≥ " + num(ia) + " A)";
        return;
    }
    r.contactosOk = false;
    Z z1 = impedanciaLinea(c, r.seccion, r.nParalelo, 1, temperaturaFinalCc(c)) +
           impedanciaLinea(c, r.seccionPE > 0 ? r.seccionPE : r.seccion, 1, 1, temperaturaFinalCc(c));
    Z z0 = origen.pe;
    double kk = CMIN * uDef / ia;
    double qa = z1.r * z1.r + z1.x * z1.x, qb = 2 * (z0.r * z1.r + z0.x * z1.x), qc = z0.r * z0.r + z0.x * z0.x - kk * kk;
    double disc = qb * qb - 4 * qa * qc;
    r.lmaxContactosM = (qa > 0 && disc >= 0) ? std::max(0.0, (-qb + std::sqrt(disc)) / (2 * qa)) : 0;
    r.contactos = "No despeja el defecto (Id " + num(r.ikPeA) + " A < " + num(ia) + " A)";
}

}   // namespace

double Transformador::ucc() const { return uccPct.value_or(sNomKva <= 630 ? 4.0 : 6.0); }

double Transformador::urcc() const {
    if (urccPct) return *urccPct;
    // Componente resistiva típica (pérdidas en carga / potencia) de los transformadores de distribución
    static const std::pair<double, double> T[] = {{100, 1.75}, {160, 1.47}, {250, 1.30}, {400, 1.15}, {630, 1.03},
                                                  {800, 1.10}, {1000, 1.05}, {1250, 1.00}, {1600, 0.95}, {2000, 0.90}, {2500, 0.85}};
    if (sNomKva <= T[0].first) return T[0].second;
    for (size_t i = 1; i < std::size(T); i++)
        if (sNomKva <= T[i].first)
            return T[i - 1].second + (T[i].second - T[i - 1].second) * (sNomKva - T[i - 1].first) / (T[i].first - T[i - 1].first);
    return T[std::size(T) - 1].second;
}

std::map<const Cable*, double> Proyecto::calcularProtecciones(bool final) {
    std::map<const Cable*, double> necesarias;
    if (final) problemas.clear();
    auto proteja = [&](const std::string& tag, ResultadoLinea& r, const Cable& c, const std::string& fases, const Punto& origen,
                       const std::optional<double>& l, std::vector<std::string>& avisos) {
        Salida s = proteger(r, c, fases, origen, l, final ? &avisos : nullptr);
        if (s.seccionNecesaria != 0) necesarias[&c] = s.seccionNecesaria;
        if (final && !s.problema.empty()) problemas.push_back(tag + ": " + s.problema);
    };
    std::map<std::string, Punto> barras;   // punto al final de la línea de cada cuadro (su embarrado)
    const DatosGenerales& dg = datos;
    bool tt = dg.esquemaNeutro == "TT", esIT = dg.esquemaNeutro == "IT";
    std::vector<std::string> sinDiferencial;   // TT: cargas sin protección diferencial
    // Contactos indirectos de una carga: diferencial (el suyo o el de aguas arriba) o, en TN e IT, el magnetotérmico
    auto contactos = [&](const std::string& tag, ResultadoLinea& r, const Cable& cab, const std::string& fases, const Punto& origen,
                         const std::optional<double>& l, const Diferencial* dif, const std::string& cuadroDif) {
        r.contactosOk = true; r.ikPeA = 0; r.lmaxContactosM = 0;
        r.diferencial = dif ? cuadroDif + " / " + dif->tag : "";
        bool tnc = dg.esquemaNeutro == "TN-C";   // en TN-C el diferencial no funciona: cuenta sólo el magnetotérmico
        if (dif && !tnc) { r.contactos = "Diferencial " + dif->tag + " (" + mA(dif->sensibilidadMa) + ")"; return; }
        if (tt) {
            r.contactosOk = false;
            r.contactos = "Sin diferencial";
            sinDiferencial.push_back(tag);
            return;
        }
        contactosPorMagnetotermico(r, cab, fases, origen, l, esIT);
        if (final && !r.contactosOk && r.ikPeA > 0)
            problemas.push_back(tag + ": esquema " + dg.esquemaNeutro + ", la protección no despeja el defecto a tierra (Id " + num(r.ikPeA) +
                                " A); longitud máxima " + num(r.lmaxContactosM, 1) + " m: " +
                                (tnc ? "cambia la curva o aumenta la sección" : "añade un diferencial, cambia la curva o aumenta la sección"));
    };
    // Diferenciales de un cuadro: calibre, polos y comprobaciones
    auto calcularDiferenciales = [&](Cuadro& c, const Diferencial* arriba) {
        // Referencias a diferenciales que ya no existen en el cuadro (p. ej. cargas pegadas o subcuadros movidos)
        auto existe = [&](const std::string& t) { return std::any_of(c.diferenciales.begin(), c.diferenciales.end(), [&](const Diferencial& d) { return d.tag == t; }); };
        for (Carga& k: c.cargas) if (!k.diferencial.empty() && !existe(k.diferencial)) k.diferencial.clear();
        for (Cuadro& s: c.subcuadros) if (!s.diferencial.empty() && !existe(s.diferencial)) s.diferencial.clear();
        for (Diferencial& d: c.diferenciales) {
            d.lineas.clear(); d.problemas.clear(); d.ibA = 0; d.inA = 0;
            double inMax = 0;
            bool todasMono = true;
            auto miembro = [&](const std::string& tag, const ResultadoLinea& r, const std::string& fases) {
                d.lineas.push_back(tag);
                d.ibA += r.ib;
                inMax = std::max(inMax, r.in);
                if (fases != "1F+N") todasMono = false;
            };
            for (const Carga& k: c.cargas) if (k.diferencial == d.tag) miembro(k.tag, k.linea, k.fases);
            for (const Cuadro& s: c.subcuadros) if (s.diferencial == d.tag) miembro(s.tag, s.linea, s.configFases);
            double necesaria = std::max(d.ibA, inMax);
            for (double x: CALIBRES_ID) if (x + 1e-9 >= necesaria) { d.inA = x; break; }
            d.polos = d.lineas.empty() || todasMono ? "Bipolar" : "Tetrapolar";
            std::string pol = d.polos == "Bipolar" ? "bipolar" : "tetrapolar";
            d.texto = d.inA > 0 ? "Interruptor diferencial " + pol + " " + num(d.inA) + " A " + mA(d.sensibilidadMa) + " clase " + d.clase
                                : "Relé diferencial " + pol + " con toroidal, " + mA(d.sensibilidadMa) + " clase " + d.clase;
            if (d.superinmunizado) d.texto += " superinmunizado";
            if (d.selectivo) d.texto += " tipo S";
            if (dg.esquemaNeutro == "TN-C")
                d.problemas.push_back("en TN-C no se pueden usar diferenciales (el conductor PEN no se separa): usa TN-C-S o TN-S");
            if (tt && dg.resistenciaTierraOhm * d.sensibilidadMa / 1000 > dg.tensionContactoV + 1e-9)
                d.problemas.push_back("Ra·IΔn = " + num(dg.resistenciaTierraOhm * d.sensibilidadMa / 1000, 1) + " V > " + num(dg.tensionContactoV) +
                                      " V: reduce la sensibilidad o la resistencia de tierra");
            if (arriba && !d.lineas.empty() && (!arriba->selectivo || arriba->sensibilidadMa + 1e-9 < 3 * d.sensibilidadMa))
                d.problemas.push_back("sin selectividad con " + arriba->tag + " aguas arriba: este debe ser tipo S y de IΔn ≥ 3 × " + mA(d.sensibilidadMa));
            if (final) for (const std::string& m: d.problemas) problemas.push_back(c.tag + " / " + d.tag + ": " + m);
        }
    };
    auto buscarDif = [](Cuadro& c, const std::string& tag) -> const Diferencial* {
        if (tag.empty()) return nullptr;
        for (const Diferencial& d: c.diferenciales) if (d.tag == tag) return &d;
        return nullptr;
    };
    // «arriba»: diferencial que protege la línea del cuadro (el suyo o uno de más arriba), con el cuadro donde está
    std::function<void(Cuadro&, const Punto&, const Diferencial*, const std::string&)> visitar =
        [&](Cuadro& c, const Punto& origen, const Diferencial* arriba, const std::string& cuadroArriba) {
        proteja(c.tag, c.linea, c.cable, c.configFases, origen, c.longitudM, c.avisos);
        c.linea.diferencial = arriba ? cuadroArriba + " / " + arriba->tag : "";
        c.linea.contactos.clear(); c.linea.contactosOk = true;
        Punto barra = alFinal(origen, c.cable, c.linea, c.longitudM);
        barras[c.tag] = barra;
        // Embarrado del cuadro: con la Ikmax en el propio embarrado y la intensidad del cuadro
        c.embarrado.calculado = false;
        if (final && c.embarrado.calcular) {
            if (!barra.valido) {
                problemas.push_back(c.tag + ": embarrado sin calcular (sin datos de cortocircuito)");
            } else {
                double ipcc = CMAX * barra.u / (std::sqrt(3.0) * barra.max.mod()) / 1000;
                double ical = intensidadEmpleo(c.pKw, c.qKvar, c.tensionV, c.configFases);
                if (!calcularEmbarrado(c.embarrado, ical, ipcc)) {
                    std::string m = "ninguna pletina de cobre normalizada cumple con " + std::to_string(c.embarrado.pletinasPorFase) +
                                    " pletina(s) por fase: aumenta las pletinas por fase o reduce la separación entre apoyos";
                    c.avisos.push_back("embarrado: " + m);
                    problemas.push_back(c.tag + " (embarrado): " + m);
                }
            }
        }
        calcularDiferenciales(c, arriba);
        for (Carga& k: c.cargas) {
            proteja(k.tag, k.linea, k.cable, k.fases, barra, k.longitudM, k.avisos);
            const Diferencial* propio = buscarDif(c, k.diferencial);
            contactos(k.tag, k.linea, k.cable, k.fases, barra, k.longitudM, propio ? propio : arriba, propio ? c.tag : cuadroArriba);
        }
        for (Bateria& b: c.baterias) proteja(b.tag, b.linea, b.cable, b.configFases, barra, b.longitudM, b.avisos);
        for (Cuadro& s: c.subcuadros) {
            const Diferencial* propio = buscarDif(c, s.diferencial);
            visitar(s, barra, propio ? propio : arriba, propio ? c.tag : cuadroArriba);
        }
    };
    for (Cuadro& c: cuadros) {
        Punto fuente;
        if (const Transformador* t = datos.transformador(c.trafoEfectivo)) {
            double u = t->uSecV, sn = t->sNomTotal() * 1000;
            double zq = u * u / (std::max(1.0, datos.sccRedMva) * 1e6);
            Z q{0.1 * 0.995 * zq, 0.995 * zq};
            double zt = t->ucc() / 100 * u * u / sn, rt = t->urcc() / 100 * u * u / sn;
            Z tr{rt, std::sqrt(std::max(0.0, zt * zt - rt * rt))};
            fuente.max = q + tr; fuente.fase = q + tr; fuente.bucle = q * (2.0 / 3) + tr; fuente.pe = fuente.bucle;
            fuente.u = u; fuente.valido = true;
        } else if (final) {
            c.avisos.push_back("sin transformador asignado: no se calcula el cortocircuito de este cuadro ni de sus líneas");
        }
        visitar(c, fuente, nullptr, "");
    }
    if (final && !sinDiferencial.empty()) {
        std::string lista;
        for (size_t i = 0; i < sinDiferencial.size() && i < 12; i++) lista += (i ? ", " : "") + sinDiferencial[i];
        if (sinDiferencial.size() > 12) lista += "… (" + std::to_string(sinDiferencial.size()) + " en total)";
        problemas.push_back("Esquema TT: " + std::string(sinDiferencial.size() == 1 ? "carga" : "cargas") +
                            " sin protección diferencial contra contactos indirectos (ITC-BT-24): " + lista +
                            ". Asígnales un diferencial en la pestaña Protecciones");
    }
    for (EquipoEmergencia& e: equipos) {
        Punto origen;
        if (e.tipo == "UPS") {   // la línea del SAI sale del cuadro que lo alimenta
            auto it = barras.find(e.cuadroAlimentacion);
            if (it != barras.end()) origen = it->second;
        } else {                 // grupo electrógeno: la fuente es el propio grupo
            double s = e.sDisenoKva.value_or(e.sEmerKva) * 1000, u = 400;
            if (s > 0) {
                double x = XD_GRUPO * u * u / s;
                Z g{0.1 * x, x};
                origen.max = g; origen.fase = g; origen.bucle = g; origen.pe = g; origen.u = u; origen.valido = true;
            }
        }
        proteja(e.tag, e.linea, e.cable, e.fases, origen, e.longitudM, e.avisos);
    }
    for (InstalacionFV& f: datos.fotovoltaica) {   // protegida en el cuadro de conexión (la red aporta la Icc)
        auto it = barras.find(f.cuadro);
        proteja(f.tag, f.linea, f.cable, f.configFases, it != barras.end() ? it->second : Punto{}, f.longitudM, f.avisos);
    }
    return necesarias;
}

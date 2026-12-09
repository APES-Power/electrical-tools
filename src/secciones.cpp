#include "secciones.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "model.hpp"

// ─────────────────────────────────────────────────────────────────────────────
//  Tablas de intensidades admisibles
// ─────────────────────────────────────────────────────────────────────────────
//
// Al aire (métodos A1, A2, B1, B2, C, E y F): tabla C.52-1 bis de UNE-HD 60364-5-52:2014, temperatura
// ambiente 40 °C. Fuente: resumen de la tabla publicado en
// https://www.tierrasinsolitas.com/wp-content/uploads/2017/01/tabla-intensidades-cables-UNE-HD-60364-5-52-2014.pdf
// (contrastado con los ejemplos de CIEBT: B1 XLPE3 10 mm² = 57 A, 70 mm² = 193 A; B1 PVC3 95 mm² = 180 A).
//
// Enterrados (métodos D1 y D2): tabla de UNE-HD 60364-5-52 para cables en el suelo, temperatura del terreno
// 25 °C, resistividad térmica 2,5 K·m/W y profundidad 0,7 m. Fuente: «Intensidades máximas admisibles» de
// Miguélez, https://www.miguelez.com/descargas/categoria14/intensidades-maximas-admisibles-es.pdf
// (no incluye aluminio con aislamiento termoplástico).

namespace {

const double NA = -1;   // «–» en la tabla: no aplica

const std::vector<double> SECCIONES_AIRE = {1.5, 2.5, 4, 6, 10, 16, 25, 35, 50, 70, 95, 120, 150, 185, 240};

// Columnas de la tabla C.52-1 bis, en este orden
enum ColAire { C2, C3, C4, C5a, C5b, C6a, C6b, C7a, C7b, C8a, C8b, C9a, C9b, C10a, C10b, C11, C12, C13, N_COL_AIRE };

const double AIRE_CU[15][N_COL_AIRE] = {
    /* 1,5 */ {11, 11.5, 12.5, 13.5, 14, 14.5, 15.5, 16, 16.5, 17, 17.5, 19, 20, 20, 20, 21, 23, NA},
    /* 2,5 */ {15, 15.5, 17, 18, 19, 20, 20, 21, 22, 23, 24, 26, 27, 26, 28, 30, 32, NA},
    /* 4   */ {20, 20, 22, 24, 25, 26, 28, 29, 30, 31, 32, 34, 36, 36, 38, 40, 44, NA},
    /* 6   */ {25, 26, 29, 31, 32, 34, 36, 37, 39, 40, 41, 44, 46, 46, 49, 52, 57, NA},
    /* 10  */ {33, 36, 40, 43, 45, 46, 49, 52, 54, 54, 57, 60, 63, 65, 68, 72, 78, NA},
    /* 16  */ {45, 48, 53, 59, 61, 63, 66, 69, 72, 73, 77, 81, 85, 87, 91, 97, 104, NA},
    /* 25  */ {59, 63, 69, 77, 80, 82, 86, 87, 91, 95, 100, 103, 108, 110, 115, 122, 135, 146},
    /* 35  */ {NA, NA, NA, 95, 100, 101, 106, 109, 114, 119, 124, 127, 133, 137, 143, 153, 168, 182},
    /* 50  */ {NA, NA, NA, 116, 121, 122, 128, 133, 139, 145, 151, 155, 162, 167, 174, 188, 204, 220},
    /* 70  */ {NA, NA, NA, 148, 155, 155, 162, 170, 178, 185, 193, 199, 208, 214, 223, 243, 262, 282},
    /* 95  */ {NA, NA, NA, 180, 188, 187, 196, 207, 216, 224, 234, 241, 252, 259, 271, 298, 320, 343},
    /* 120 */ {NA, NA, NA, 207, 217, 216, 226, 240, 251, 260, 272, 280, 293, 301, 314, 350, 373, 397},
    /* 150 */ {NA, NA, NA, NA, NA, 247, 259, 276, 289, 299, 313, 322, 337, 343, 359, 401, 430, 458},
    /* 185 */ {NA, NA, NA, NA, NA, 281, 294, 314, 329, 341, 356, 368, 385, 391, 409, 460, 493, 523},
    /* 240 */ {NA, NA, NA, NA, NA, 330, 345, 368, 385, 401, 419, 435, 455, 468, 489, 545, 583, 617},
};

const double AIRE_AL[15][N_COL_AIRE] = {
    /* 1,5 */ {NA, NA, NA, NA, NA, NA, NA, NA, NA, NA, NA, NA, NA, NA, NA, NA, NA, NA},
    /* 2,5 */ {11.5, 12, 13, 14, 15, 16, 16.5, 17, 17.5, 18, 19, 20, 20, 20, 21, 23, 25, NA},
    /* 4   */ {15, 16, 17, 19, 20, 21, 22, 22, 23, 24, 25, 26, 28, 27, 29, 31, 34, NA},
    /* 6   */ {20, 20, 22, 24, 25, 27, 29, 28, 30, 31, 32, 33, 35, 36, 38, 40, 44, NA},
    /* 10  */ {26, 27, 31, 33, 35, 38, 40, 40, 41, 42, 44, 46, 49, 50, 52, 56, 60, NA},
    /* 16  */ {35, 37, 41, 46, 48, 50, 52, 53, 55, 57, 60, 63, 66, 66, 70, 76, 82, NA},
    /* 25  */ {46, 49, 54, 60, 63, 63, 66, 67, 70, 72, 75, 78, 81, 84, 88, 91, 98, 110},
    /* 35  */ {NA, NA, NA, 74, 78, 78, 81, 83, 87, 89, 93, 97, 101, 104, 109, 114, 122, 136},
    /* 50  */ {NA, NA, NA, 90, 94, 95, 100, 101, 106, 108, 113, 118, 123, 127, 132, 140, 149, 167},
    /* 70  */ {NA, NA, NA, 115, 121, 121, 127, 130, 136, 139, 145, 151, 158, 162, 170, 180, 192, 215},
    /* 95  */ {NA, NA, NA, 140, 146, 147, 154, 159, 166, 169, 177, 183, 192, 197, 206, 219, 233, 262},
    /* 120 */ {NA, NA, NA, 161, 169, 171, 179, 184, 192, 196, 205, 213, 222, 228, 239, 254, 273, 306},
    /* 150 */ {NA, NA, NA, NA, NA, 196, 205, 213, 222, 227, 237, 246, 257, 264, 276, 294, 314, 353},
    /* 185 */ {NA, NA, NA, NA, NA, 222, 232, 243, 254, 259, 271, 281, 293, 301, 315, 337, 361, 406},
    /* 240 */ {NA, NA, NA, NA, NA, 261, 273, 287, 300, 306, 320, 332, 347, 355, 372, 399, 427, 482},
};

// Columna de la tabla C.52-1 bis según el método (tabla B.52-1): {PVC 2 cond., PVC 3 cond., XLPE 2 cond., XLPE 3 cond.}
struct ColumnasMetodo { const char* metodo; ColAire pvc2, pvc3, xlpe2, xlpe3; };
const ColumnasMetodo COLUMNAS[] = {
    {"A1", C4, C3, C7b, C6b},
    {"A2", C3, C2, C6b, C5b},
    {"B1", C6a, C5a, C10b, C8b},
    {"B2", C5a, C4, C8b, C7b},
    {"C", C8a, C6a, C11, C9b},
    {"E", C9a, C7a, C12, C10b},
    {"F", C10a, C8a, C13, C11},
};

const std::vector<double> SECCIONES_SUELO = {1.5, 2.5, 4, 6, 10, 16, 25, 35, 50, 70, 95, 120, 150, 185, 240, 300};
// {2 cond. termoplástico, 3 cond. termoplástico, 2 cond. termoestable, 3 cond. termoestable}
const double SUELO_CU[16][4] = {
    {20, 17, 24, 21}, {27, 22, 32, 27}, {36, 29, 42, 35}, {44, 37, 53, 44}, {59, 49, 70, 58}, {76, 63, 91, 75},
    {98, 81, 116, 96}, {118, 97, 140, 117}, {140, 115, 166, 138}, {173, 143, 204, 170}, {205, 170, 241, 202},
    {233, 192, 275, 230}, {264, 218, 311, 260}, {296, 245, 348, 291}, {342, 282, 402, 336}, {387, 319, 455, 380},
};
const double SUELO_AL[16][4] = {
    {NA, NA, NA, NA}, {NA, NA, NA, NA}, {NA, NA, NA, NA}, {NA, NA, NA, NA},
    {NA, NA, 53, 45}, {NA, NA, 70, 58}, {NA, NA, 89, 74}, {NA, NA, 107, 90}, {NA, NA, 126, 107}, {NA, NA, 156, 132},
    {NA, NA, 185, 157}, {NA, NA, 211, 178}, {NA, NA, 239, 201}, {NA, NA, 267, 226}, {NA, NA, 309, 261}, {NA, NA, 349, 295},
};

bool termoplastico(const Cable& c) { return c.aislamiento == "PVC" || c.aislamiento == "Poliolefina"; }
double temperaturaMaxima(const Cable& c) { return termoplastico(c) ? 70 : 90; }

// Intensidad admisible de la tabla (sin factores de corrección); NA si la sección no está tabulada
double izTabla(const Cable& c, const std::string& metodo, int cargados, size_t iSeccion, bool enterrado) {
    bool al = c.metal == "Al", pvc = termoplastico(c);
    if (enterrado) {
        int col = (pvc ? 0 : 2) + (cargados == 3 ? 1 : 0);
        return (al ? SUELO_AL : SUELO_CU)[iSeccion][col];
    }
    for (const ColumnasMetodo& m: COLUMNAS) {
        if (metodo != m.metodo) continue;
        ColAire col = pvc ? (cargados == 3 ? m.pvc3 : m.pvc2) : (cargados == 3 ? m.xlpe3 : m.xlpe2);
        return (al ? AIRE_AL : AIRE_CU)[iSeccion][col];
    }
    return NA;
}

// Sección del conductor de protección (ITC-BT-18, tabla 2) a partir de la sección de fase
double seccionProteccion(double sFase, const std::vector<double>& normalizadas) {
    double s = sFase <= 16 ? sFase : sFase <= 35 ? 16 : sFase / 2;
    for (double n: normalizadas) if (n >= s - 1e-9) return n;
    return normalizadas.back();
}

std::string numero(double v) {
    char b[32];
    std::snprintf(b, sizeof b, "%g", v);
    std::string s = b;
    for (char& ch: s) if (ch == '.') ch = ',';
    return s;
}

}   // namespace

const std::vector<double>& seccionesNormalizadas() { return SECCIONES_SUELO; }   // 1,5 … 300 mm²

// Calibres normalizados: magnetotérmicos modulares hasta 125 A y, por encima, interruptores automáticos de caja
// moldeada / bastidor abierto (regulables); fusibles gG
double calibreProteccion(double ib, const std::string& tipo) {
    static const std::vector<double> AUTOMATICOS = {6, 10, 16, 20, 25, 32, 40, 50, 63, 80, 100, 125, 160, 200, 250, 320, 400,
                                                    500, 630, 800, 1000, 1250, 1600, 2000, 2500, 3200, 4000};
    static const std::vector<double> FUSIBLES = {2, 4, 6, 10, 16, 20, 25, 32, 40, 50, 63, 80, 100, 125, 160, 200, 250, 315,
                                                 400, 500, 630, 800, 1000, 1250};
    for (double in: tipo == "gG" ? FUSIBLES : AUTOMATICOS) if (in + 1e-9 >= ib) return in;
    return 0;
}

const std::vector<MetodoInstalacion>& metodosInstalacion() {
    static const std::vector<MetodoInstalacion> m = {
        {"A1", "Conductores aislados en tubo en pared térmicamente aislante", false},
        {"A2", "Cable multiconductor en tubo en pared térmicamente aislante", false},
        {"B1", "Conductores aislados en tubo o canal sobre pared o empotrado en obra", false},
        {"B2", "Cable multiconductor en tubo o canal sobre pared o empotrado en obra", false},
        {"C", "Cables sobre pared o bandeja no perforada", false},
        {"D1", "Cables en tubo enterrado", true},
        {"D2", "Cables directamente enterrados", true},
        {"E", "Cable multiconductor al aire libre o en bandeja perforada", false},
        {"F", "Cables unipolares en contacto al aire libre o en bandeja perforada", false},
    };
    return m;
}

const MetodoInstalacion* metodoInstalacion(const std::string& codigo) {
    for (const MetodoInstalacion& m: metodosInstalacion()) if (m.codigo == codigo) return &m;
    return nullptr;
}

double temperaturaReferencia(const std::string& metodo) {
    const MetodoInstalacion* m = metodoInstalacion(metodo);
    return m && m->enterrado ? 25 : 40;
}

double intensidadEmpleo(double kw, double kvar, double tensionV, const std::string& fases) {
    if (tensionV <= 0) return 0;
    double s = std::hypot(kw, kvar) * 1000;
    return fases == "1F+N" ? s / tensionV : s / (std::sqrt(3.0) * tensionV);
}

ResultadoLinea calcularLinea(const Cable& cable, const std::string& polaridad, const DatosLinea& dEntrada) {
    DatosLinea d = dEntrada;
    d.ib *= d.factorIb;
    ResultadoLinea r;
    r.ib = d.ib;
    r.eMaxPct = d.eMaxPct;

    // Condiciones de instalación: los tramos por canalizaciones o, si no hay, la instalación indicada en el cable
    struct Condicion { const MetodoInstalacion* m; double ft, fc, tAmb; std::string canal; };
    std::vector<Condicion> conds;
    double tMax = temperaturaMaxima(cable);
    auto factorT = [&](double tAmb, bool enterrado) {
        double tRef = enterrado ? 25 : 40;
        return tAmb < tMax ? std::sqrt((tMax - tAmb) / (tMax - tRef)) : 0.0;   // UNE-HD 60364-5-52: √((θmax − θa)/(θmax − θref))
    };
    // Local con riesgo de incendio o explosión: intensidad admisible reducida un 15 % (ITC-BT-29, pto. 9.1)
    double fLocal = cable.riesgoIncendio ? 0.85 : 1.0;
    if (d.tramos.empty()) {
        const MetodoInstalacion* m = metodoInstalacion(cable.metodo);
        if (!m) { r.avisos.push_back("falta el método de instalación: no se calcula la sección"); return r; }
        double tAmb = cable.temperatura.value_or(m->enterrado ? 25 : 40);
        conds.push_back({m, factorT(tAmb, m->enterrado), std::clamp(cable.fAgrupamiento, 0.05, 1.5) * fLocal, tAmb, ""});
        // Coherencia entre el método y la polaridad (tabla B.52-1)
        const std::string& mc = m->codigo;
        if ((mc == "A1" || mc == "B1" || mc == "F") && polaridad == "Multipolar")
            r.avisos.push_back("el método " + mc + " es para conductores unipolares");
        if ((mc == "A2" || mc == "B2" || mc == "E") && polaridad == "Unipolar")
            r.avisos.push_back("el método " + mc + " es para cables multiconductores");
    } else {
        for (const Tramo& t: d.tramos) {
            const MetodoInstalacion* m = metodoInstalacion(t.metodo);
            if (!m) continue;
            double fRiesgo = (cable.riesgoIncendio || t.riesgoIncendio) ? 0.85 : 1.0;   // una sola vez por tramo
            conds.push_back({m, factorT(t.temperatura, m->enterrado), std::clamp(t.fc * t.fExtra, 0.05, 1.5) * fRiesgo, t.temperatura, t.canalizacion});
        }
        if (conds.empty()) { r.avisos.push_back("las canalizaciones de la línea no tienen método de instalación"); return r; }
    }
    std::vector<std::string> usados;   // métodos distintos, en el orden de los tramos
    for (const Condicion& c: conds)
        if (std::find(usados.begin(), usados.end(), c.m->codigo) == usados.end()) usados.push_back(c.m->codigo);
    for (const std::string& u: usados) r.metodos += (r.metodos.empty() ? "" : "+") + u;
    if (d.ib <= 0) return r;

    bool mono = d.fases == "1F+N";
    int cargados = mono ? 2 : 3;
    bool al = cable.metal == "Al";
    for (const Condicion& c: conds)
        if (c.m->enterrado && al && termoplastico(cable)) {
            r.avisos.push_back("no hay datos de cables de aluminio con aislamiento termoplástico enterrados");
            return r;
        }

    // Resistividad (CIEBT): ρ = ρ20·[1 + α·(T − 20)], con T = T0 + (Tmax − T0)·(I/Imax)²
    double rho20 = al ? 0.028264 : 0.017241, alfa = al ? 0.004032 : 0.003929;
    double cosPhi = std::clamp(d.cosPhi, 0.0, 1.0);   // sin reactancia (Xu = 0), como en los ejemplos de CIEBT
    double sMin = al ? 16 : 1.5;   // secciones mínimas habituales (ITC-BT-19 / CIEBT)
    if (d.seccionMinima) sMin = std::max(sMin, *d.seccionMinima);   // la del tipo de carga
    // Secciones posibles: las tabuladas en todas las condiciones
    bool algunaAire = std::any_of(conds.begin(), conds.end(), [](const Condicion& c) { return !c.m->enterrado; });
    const std::vector<double>& secciones = algunaAire ? SECCIONES_AIRE : SECCIONES_SUELO;

    // Protección a sobrecargas (UNE-HD 60364-4-43): Ib ≤ In ≤ Iz e I2 ≤ 1,45·Iz; con fusibles (I2 = 1,6·In),
    // 1,1·In ≤ Iz (CIEBT, «coeficiente de intensidad de fusión de fusibles»)
    bool fusible = d.proteccion == "gG";
    r.proteccion = d.proteccion;
    r.in = calibreProteccion(d.ib, d.proteccion);
    double izNecesaria = r.in > 0 ? r.in * (fusible ? 1.1 : 1.0) : d.ib;
    if (r.in <= 0) r.avisos.push_back("no hay calibre de protección normalizado para Ib = " + numero(std::round(d.ib)) + " A");

    struct Opcion { int n; size_t i; double iz, e; std::string canal; };
    auto evaluar = [&](int n, size_t i) -> std::optional<Opcion> {
        if (secciones[i] < sMin - 1e-9) return std::nullopt;
        double iz = 1e18, tAmb = 40;
        std::string canal;
        for (const Condicion& c: conds) {
            // índice de la sección en la tabla de la condición (aire y suelo comparten secciones hasta 240 mm²)
            const std::vector<double>& sc = c.m->enterrado ? SECCIONES_SUELO : SECCIONES_AIRE;
            auto it = std::find(sc.begin(), sc.end(), secciones[i]);
            if (it == sc.end()) return std::nullopt;
            double tab = izTabla(cable, c.m->codigo, cargados, size_t(it - sc.begin()), c.m->enterrado);
            if (tab <= 0) return std::nullopt;
            double v = tab * c.ft * c.fc * n;
            if (v < iz) { iz = v; tAmb = c.tAmb; canal = c.canal; }
        }
        if (iz < izNecesaria) return std::nullopt;
        double t = tAmb + (tMax - tAmb) * std::pow(d.ib / iz, 2);
        double rho = rho20 * (1 + alfa * (t - 20));
        double e = 0;
        if (d.longitudM && d.tensionV > 0) {
            double rLinea = rho * *d.longitudM / (secciones[i] * n);   // Ω de un conductor
            double dv = (mono ? 2 : std::sqrt(3.0)) * d.ib * rLinea * cosPhi;   // V entre los conductores activos
            e = 100 * dv / d.tensionV;
        }
        return Opcion{n, i, iz, e, canal};
    };

    // Primero la sección mínima por calentamiento; después la que además cumple la caída de tensión.
    // Varios conductores por fase sólo a partir de 120 mm².
    std::optional<Opcion> porCalentamiento, elegida;
    for (int n = 1; n <= 8 && !elegida; n++) {
        for (size_t i = 0; i < secciones.size(); i++) {
            if (n > 1 && secciones[i] < 120) continue;
            auto o = evaluar(n, i);
            if (!o) continue;
            if (!porCalentamiento) porCalentamiento = o;
            if (!d.longitudM || d.eAguasArribaPct + o->e <= d.eMaxPct + 1e-9) { elegida = o; break; }
        }
    }
    if (!porCalentamiento && sMin > secciones.back() + 1e-9) {
        r.avisos.push_back("la sección mínima indicada (" + numero(sMin) + " mm²) supera la mayor de la tabla (" + numero(secciones.back()) + " mm²)");
        return r;
    }
    if (!porCalentamiento) {
        r.avisos.push_back("ninguna sección admite Ib = " + numero(std::round(d.ib * 10) / 10) + " A con el método " + r.metodos);
        return r;
    }
    if (!elegida) {
        elegida = porCalentamiento;
        r.avisos.push_back("la caída de tensión supera el " + numero(d.eMaxPct) + " % con cualquier sección");
    }
    if (!d.longitudM) r.avisos.push_back("sin longitud: no se comprueba la caída de tensión");

    r.calculada = true;
    r.nParalelo = elegida->n;
    r.seccion = secciones[elegida->i];
    r.seccionPE = seccionProteccion(r.seccion * r.nParalelo, secciones);
    r.iz = elegida->iz;
    r.ePct = elegida->e;
    r.eTotalPct = d.eAguasArribaPct + elegida->e;
    if (conds.size() > 1) r.tramoLimitante = elegida->canal;

    int conductores = mono ? 2 : d.fases == "3F" ? 3 : 4;   // fases (y neutro)
    std::string fasesTxt = std::to_string(conductores) + " x " + numero(r.seccion);
    r.texto = (r.nParalelo > 1 ? std::to_string(r.nParalelo) + " x (" + fasesTxt + ")" : fasesTxt) + " + TT x " + numero(r.seccionPE);
    return r;
}

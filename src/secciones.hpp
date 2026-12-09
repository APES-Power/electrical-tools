#pragma once

// Cálculo de la sección de las líneas (como CIEBT): calentamiento según las intensidades admisibles de la
// norma UNE-HD 60364-5-52 y caída de tensión acumulada desde el origen de la instalación.

#include <optional>
#include <string>
#include <vector>

struct Cable;

// Métodos de instalación de referencia (tabla B.52-1 de UNE-HD 60364-5-52)
struct MetodoInstalacion { std::string codigo, descripcion; bool enterrado; };
const std::vector<MetodoInstalacion>& metodosInstalacion();
const MetodoInstalacion* metodoInstalacion(const std::string& codigo);
double temperaturaReferencia(const std::string& metodo);   // 40 °C al aire, 25 °C enterrado

// Resultado del cálculo de una línea
struct ResultadoLinea {
    bool calculada = false;
    int nParalelo = 0;            // conductores por fase
    double seccion = 0;           // mm² de cada conductor de fase
    double seccionPE = 0;         // mm² del conductor de protección
    double ib = 0, iz = 0;        // A; iz ya corregida (temperatura, agrupamiento y conductores en paralelo)
    double ePct = 0;              // caída de tensión de la línea [%]
    double eTotalPct = 0;         // caída de tensión acumulada desde el origen [%]
    double eMaxPct = 0;           // límite aplicado [%]
    std::string texto;            // p. ej. «4 x 70 + TT x 35»
    std::string metodos;          // métodos de instalación usados (p. ej. «E+D1» con canalizaciones)
    std::string tramoLimitante;   // canalización que fija la sección por calentamiento (si hay varias)
    // Protección (como CIEBT): sobrecargas Ib ≤ In ≤ Iz (fusibles: 1,1·In ≤ Iz) y cortocircuito
    double in = 0;                // calibre [A]
    std::string proteccion;       // «B», «C», «D» (automático) o «gG» (fusibles)
    std::string protTexto;        // p. ej. «Magnetotérmico tetrapolar curva C»
    std::string polos;            // Bipolar, Tripolar, Tetrapolar
    bool ccCalculado = false;
    double ikMaxOrigenKa = 0, pdcKa = 0, ikMaxFinKa = 0, ikMinFinA = 0;
    double iaA = 0;               // intensidad de disparo magnético (o de fusión en 5 s) que debe superar Ikmin
    std::string curvaValida;      // p. ej. «16;C», «160;10 In», «63;gG»
    double lmaxM = 0;             // longitud máxima para que dispare (si no dispara con la longitud real)
    bool protOk = true;
    bool seccionPorCc = false;    // la sección se ha aumentado para que la protección dispare con la Ikmin
    // Contactos indirectos (ITC-BT-24)
    std::string diferencial;      // diferencial que la protege (el suyo o el de un cuadro aguas arriba): «+CS / ID1»
    double ikPeA = 0;             // TN / IT: intensidad de defecto fase-PE al final de la línea [A]
    double lmaxContactosM = 0;    // TN / IT: longitud máxima para que el magnetotérmico despeje el defecto
    std::string contactos;        // cómo queda protegida, p. ej. «Diferencial ID1 (30 mA)» o «Magnetotérmico (Id 812 A ≥ 160 A)»
    bool contactosOk = true;
    std::vector<std::string> avisos;
};

// Tramo de una línea por una canalización: condiciones de instalación que impone (se calculan al dimensionar las
// canalizaciones). La sección debe valer en el tramo más desfavorable.
struct Tramo {
    std::string metodo;          // método de instalación de referencia
    double fc = 1;               // factor de agrupamiento
    double temperatura = 40;     // temperatura ambiente (o del terreno) [°C]
    double fExtra = 1;           // otros factores (profundidad de los tubos enterrados)
    std::string canalizacion;    // TAG de la canalización
    bool riesgoIncendio = false; // canalización en local con riesgo de incendio o explosión (ITC-BT-29: × 0,85)
    bool operator==(const Tramo& o) const {
        return metodo == o.metodo && fc == o.fc && temperatura == o.temperatura && fExtra == o.fExtra && canalizacion == o.canalizacion &&
               riesgoIncendio == o.riesgoIncendio;
    }
};

// Datos de la línea que se dimensiona
struct DatosLinea {
    double ib = 0;                         // intensidad de empleo [A]
    double tensionV = 400;
    std::string fases = "3F+N";            // 1F+N, 3F, 3F+N
    double cosPhi = 1;
    std::optional<double> longitudM;
    double eAguasArribaPct = 0;            // caída de tensión acumulada hasta el origen de la línea [%]
    double eMaxPct = 5;                    // caída de tensión máxima admisible al final de la línea [%]
    std::vector<Tramo> tramos;             // si hay canalizaciones; si no, se usa la instalación del cable
    std::optional<double> seccionMinima;   // la del tipo de carga (si no, 1,5 mm² en cobre y 16 mm² en aluminio)
    double factorIb = 1;                   // mayoración de la intensidad (p. ej. 1,25 en generadores, ITC-BT-40)
    std::string proteccion = "C";          // tipo de protección: «B», «C», «D» o «gG»
};

// Calibre normalizado de la protección (el menor ≥ ib); 0 si no hay ninguno
double calibreProteccion(double ib, const std::string& tipo);

// Secciones normalizadas de los conductores [mm²]
const std::vector<double>& seccionesNormalizadas();

// Intensidad de empleo a partir de la potencia
double intensidadEmpleo(double kw, double kvar, double tensionV, const std::string& fases);

ResultadoLinea calcularLinea(const Cable& cable, const std::string& polaridad, const DatosLinea& d);

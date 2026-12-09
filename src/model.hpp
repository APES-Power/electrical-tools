#pragma once

#include <algorithm>
#include <map>
#include <optional>
#include <string>
#include <vector>
#include <unordered_map>
#include <nlohmann/json.hpp>

#include "secciones.hpp"
#include "canalizaciones.hpp"

using json = nlohmann::json;

struct Portada {
    std::string empresa, codigoDocumento, titulo = "LISTA DE CARGA", escrito, comprobado, verificado;
};

// Transformador (o grupo de transformadores iguales en paralelo: misma potencia y tensión)
struct Transformador {
    std::string tag;
    double sNomKva = 0, sAdmKva = 0, uSecV = 400;   // por unidad
    int nParalelo = 1;
    std::optional<double> uccPct, urccPct;   // tensión de cortocircuito y su componente resistiva [%] (vacío = típicas)
    std::optional<double> diagX, diagY, diagW, diagH;   // posición en el diagrama de arquitectura
    double ucc() const;   // la indicada o la típica según la potencia (UNE 21428: 4 % hasta 630 kVA, 6 % por encima)
    double urcc() const;  // la indicada o la típica (pérdidas en carga de los transformadores de distribución)
    double sNomTotal() const { return sNomKva * std::max(1, nParalelo); }
    double sAdmTotal() const { return sAdmKva * std::max(1, nParalelo); }
};
struct Zona { std::string tag, descripcion; };

// Cable de la línea de una carga, definido por sus propiedades (como en CIEBT); la designación UNE y la
// clase de reacción al fuego (CPR) se deducen de ellas
struct Cable {
    std::string nivel = "0,6/1 kV";      // tensión asignada: «0,6/1 kV» o «450/750 V»
    std::string metal = "Cu";            // «Cu» o «Al»
    std::string aislamiento = "XLPE";    // PVC, Poliolefina, XLPE, EPR, Silicona
    bool libreHalogenos = true;          // no propagador del incendio y baja emisión de humos (AS)
    bool resistenteFuego = false;        // (AS+); implica (AS)
    bool apantallado = false, armado = false;   // sólo en 0,6/1 kV
    // Instalación de la línea (para calcular su sección)
    std::string metodo;                  // método de instalación de referencia (A1…F); vacío = sin especificar
    std::optional<double> temperatura;   // temperatura ambiente [°C]; vacío = la de referencia (40 aire / 25 enterrado)
    double fAgrupamiento = 1;            // factor de corrección por agrupamiento (Fc)
    bool riesgoIncendio = false;         // pasa por un local con riesgo de incendio o explosión (ITC-BT-29: Iz × 0,85)
    std::string proteccion = "C";        // protección de la línea: magnetotérmico curva «B», «C», «D» o fusibles «gG»
    std::vector<std::string> canalizaciones;   // TAG de las canalizaciones por las que pasa la línea (si hay,
                                               // fijan el método de instalación y el Fc)

    std::string designacion() const;     // p. ej. «RZ1-K (AS)»
    std::string claseCpr() const;        // p. ej. «Cca-s1b,d1,a1»
    std::vector<std::string> avisos(const std::string& polaridad) const;   // combinaciones no válidas
    json toJson() const;
    static Cable fromJson(const json& j);
};
const std::vector<std::string>& nivelesAislamiento();   // 450/750 V, 0,6/1 kV
const std::vector<std::string>& metalesCable();         // Cu, Al
const std::vector<std::string>& aislamientosCable();    // PVC, Poliolefina, XLPE, EPR, Silicona

// Instalación fotovoltaica conectada a un cuadro de la instalación
struct InstalacionFV {
    std::string tag, nombre;
    double pPicoKwp = 0;            // potencia pico del campo FV (DC)
    double pInversorKw = 0;         // potencia nominal AC de cada inversor
    int nInversores = 1;
    std::string configFases = "3F+N";
    std::string cuadro;             // TAG del cuadro donde se conecta
    std::optional<double> diagX, diagY, diagW, diagH;

    // Línea desde el cuadro de centralización de inversores hasta el cuadro de conexión
    std::string tipoLinea = "Multipolar";
    Cable cable;
    std::optional<double> longitudM;
    ResultadoLinea linea;

    double pAcKw = 0, ratioDcAc = 0;
    std::vector<std::string> avisos;
};

// Tipo de carga (editable en Datos generales)
struct TipoCargaDef {
    std::string nombre;                 // identificador interno (no se muestra), p. ej. «MOTOR»
    std::string prefijo;                // campo <tipo> del TAG, p. ej. «M»
    std::string descripcion;
    std::optional<double> cosFijo;      // vacío: cos φ según la tabla de motores
    int rendimiento = 0;                // 0: no aplica · 1: P absorbida = P/η · 2: η sólo informativo
    std::optional<double> seccionMinCu, seccionMinAl;   // sección mínima de las líneas [mm²] (vacío = 1,5 Cu / 16 Al)
};
const std::vector<TipoCargaDef>& tiposCargaDeSerie();

struct DatosGenerales {
    bool tagsAutomaticos = true;
    bool tablasAutomaticas = true;
    double pMin1F3FKw = 5.0;
    std::vector<Transformador> transformadores;
    std::vector<Zona> zonas;
    std::vector<InstalacionFV> fotovoltaica;
    std::vector<TipoCargaDef> tiposCarga = tiposCargaDeSerie();
    std::string prefijoBateria = "CAP";               // prefijo del TAG de las baterías de condensadores
    double cdtMaxAlumbradoPct = 4.5;                  // caída de tensión máxima (desde el origen) en alumbrado [%]
    double cdtMaxOtrosPct = 6.5;                      // caída de tensión máxima en los demás usos [%]
    double sccRedMva = 500;                           // potencia de cortocircuito de la red de alta tensión [MVA]
    // Esquema de conexión a tierra (ITC-BT-08) y protección contra contactos indirectos (ITC-BT-24)
    std::string esquemaNeutro = "TT";                 // TT, TN-S, TN-C, TN-C-S, IT
    double resistenciaTierraOhm = 20;                 // TT: resistencia de la toma de tierra de las masas Ra [Ω]
    double tensionContactoV = 50;                     // tensión de contacto límite UL [V] (24 V en locales mojados)
    bool esTN() const { return esquemaNeutro.rfind("TN", 0) == 0; }
    const TipoCargaDef* tipoCarga(const std::string& nombre) const;
    bool usaRendimiento(const std::string& tipo) const;
    std::string descripcionTipo(const std::string& tipo) const;   // lo que se muestra de un tipo de carga
    std::string prefijo(const std::string& tipo) const;   // del TAG (TIPO_BATERIA → prefijoBateria)
    Portada portada;   // se conserva en el fichero, pero se gestiona fuera de la aplicación
    const Transformador* transformador(const std::string& tag) const;
};

struct Carga {
    std::string tag, nombre, tipo;
    double pNomKw = 0;
    std::optional<std::string> configFases;
    std::optional<double> cosPhi;
    std::optional<double> rendimientoPct;
    double ku = 1, ks = 1, ke = 1;
    std::optional<std::string> tagEmer;
    std::string diferencial;            // TAG del diferencial del cuadro que la protege (vacío = ninguno)
    std::optional<double> longitudM;    // longitud del cable hasta el cuadro de alimentación
    std::string tipoLinea = "Multipolar";   // polaridad: «Unipolar» / «Multipolar»
    Cable cable;
    ResultadoLinea linea;               // sección calculada de su línea
    std::string zona;                   // vacía = la del cuadro de alimentación
    std::string zonaEfectiva;           // resultado: zona propia o heredada

    std::string fases;
    double tensionV = 0, cosEfectivo = 1, etaPct = 0;
    double nKw = 0, qAbsKvar = 0, pKw = 0, qKvar = 0, sKva = 0, sEmerKva = 0;
    std::vector<std::string> avisos;

    void calcular(const DatosGenerales& dg, const std::optional<std::string>& fasesEquipo);
    json toJson() const;
    static Carga fromJson(const json& j);
};

// Batería de condensadores: sólo en el CGBT. Se dimensiona con la P y Q demandadas del cuadro
// para alcanzar el cos φ objetivo, redondeando al escalón de regulación.
struct Bateria {
    std::string tag, nombre;
    double cosObjetivo = 0.95;
    double escalonKvar = 25;
    std::string configFases = "3F";
    std::optional<double> tensionManual;
    std::string tipoLinea = "Multipolar";   // polaridad de su línea de alimentación: «Unipolar» / «Multipolar»
    Cable cable;             // cable de su línea de alimentación
    std::optional<double> longitudM;   // longitud de su línea de alimentación
    ResultadoLinea linea;    // sección calculada de su línea
    std::optional<double> diagX, diagY, diagW, diagH;   // bloque en el diagrama de arquitectura

    double qKvarNominal = 0;             // resultado: potencia de la batería
    double qNecesariaKvar = 0, cosAntes = 1, cosDespues = 1;
    std::vector<std::string> avisos;
    void calcular(double pKw, double qKvar);

    double tensionV() const;
    double qKvar() const;
    json toJson() const;
    static Bateria fromJson(const json& j);
};

// Embarrado de un cuadro (pletinas de cobre), calculado como CIEBT
struct Embarrado {
    bool calcular = false;
    bool pintadas = false;           // pletinas pintadas (si no, desnudas)
    int pletinasPorFase = 1;         // 1 o 2
    double separacionPletinasCm = 10;   // d: entre fases
    double separacionApoyosCm = 25;     // L: entre apoyos
    double tccS = 0.5;               // duración del cortocircuito [s]
    // Resultado
    bool calculado = false, ok = false;
    std::string pletina;             // p. ej. «40 x 5»
    double seccionMm2 = 0, wyCm3 = 0, iadmA = 0, icalA = 0, ipccKa = 0, sigmaMax = 0, sigmaAdm = 1200, icccsKa = 0;
    nlohmann::json toJson() const;
    static Embarrado fromJson(const nlohmann::json& j);
};

// Interruptor diferencial de un cuadro: protege un grupo de líneas que salen de él (cargas y subcuadros)
struct Diferencial {
    std::string tag;
    double sensibilidadMa = 30;      // IΔn [mA]
    std::string clase = "A";         // AC, A, F, B
    bool selectivo = false;          // tipo S (retardado)
    bool superinmunizado = false;    // superinmunizado (SI): inmune a disparos intempestivos por armónicos y transitorios
    // Resultado
    double inA = 0;                  // calibre (0: relé diferencial con transformador toroidal)
    double ibA = 0;                  // suma de las intensidades de empleo de las líneas que protege
    std::string polos, texto;        // p. ej. «Interruptor diferencial tetrapolar 40 A 30 mA clase A»
    std::vector<std::string> lineas; // TAG de las líneas que protege
    std::vector<std::string> problemas;
    json toJson() const;
    static Diferencial fromJson(const json& j);
};

struct Cuadro {
    std::string tag, nombre, tipo = "GENERAL BT", configFases = "3F+N";
    std::string zona, trafo;
    bool calcConTrafo = false;
    bool compensacion = false;  // CGBT con batería de condensadores (se añade como equipo; su tamaño es automático)
    std::optional<std::string> tagEmer;
    std::string saiAlimentacion;   // TAG del SAI del que cuelga el cuadro (vacío = no cuelga de un SAI)
    std::string tipoLinea = "Multipolar";   // polaridad de su línea de alimentación: «Unipolar» / «Multipolar»
    Cable cable;             // cable de su línea de alimentación
    std::optional<double> longitudM;   // longitud de su línea de alimentación
    ResultadoLinea linea;    // sección calculada de su línea
    Embarrado embarrado;
    std::vector<Diferencial> diferenciales;   // los del cuadro (protegen líneas que salen de él)
    std::string diferencial;  // TAG del diferencial del cuadro aguas arriba que protege su línea (vacío = ninguno)
    double ke = 1;
    std::vector<Carga> cargas;
    std::vector<Bateria> baterias;
    std::vector<Cuadro> subcuadros;
    std::optional<double> diagX, diagY, diagW, diagH;   // posición del bloque en el diagrama de arquitectura

    std::string zonaEfectiva, trafoEfectivo;
    double tensionV = 0, pInstKw = 0, pCargasKw = 0, qCargasKvar = 0;
    bool trafoSobrecargado = false;   // P demandada > S admisible del trafo: Ks «TR. SOBRE.» y P/Q/S sin valor
    bool esOrigen = false;    // cuadro de origen (CGBT): no tiene factor de emergencia
    double pKw = 0, qKvar = 0, sKva = 0, cosPhi = 1, ksGlobal = 1;
    double sEmerKva = 0, sDimensionKva = 0;
    std::vector<std::string> avisos;

    void calcular(const DatosGenerales& dg, const std::string& zonaPadre,
                  const std::string& trafoPadre,
                  const std::unordered_map<std::string, std::string>& fasesEquipos, bool origen = true);
    json toJson() const;
    static Cuadro fromJson(const json& j);
};

struct EquipoEmergencia {
    std::string tag, nombre, tipo;
    bool forzarTrifasico = false;
    double horas = 1, vDepositoInclL = 0, consumoLH = 0, eficienciaPct = 99;
    std::string cuadroAlimentacion;   // SAI: TAG del cuadro que lo alimenta (vacío = sin definir)
    std::string tipoLinea = "Multipolar";   // polaridad de su línea de alimentación: «Unipolar» / «Multipolar»
    Cable cable;             // cable de su línea de alimentación
    std::optional<double> longitudM;   // longitud de su línea de alimentación
    ResultadoLinea linea;    // sección calculada de su línea
    std::optional<double> diagX, diagY, diagW, diagH;

    double sEmerKva = 0, tensionV = 0, sEspMinKva = 0;
    std::optional<double> sDisenoKva, vDepositoAdL, capBateriaKwh;
    std::string fases;
    int nConsumidores = 0;
    std::vector<std::string> avisos;

    void calcular(const DatosGenerales& dg, double sEmer, int n);
    json toJson() const;
    static EquipoEmergencia fromJson(const json& j);
};

// Trazado de una flecha del diagrama editado a mano (como en draw.io). Se identifica por los bloques
// que une. «codo»: coordenada del tramo intermedio (y si la flecha sale en vertical, x si sale en
// horizontal). Lados: 0 arriba, 1 derecha, 2 abajo, 3 izquierda; -1 = automático. «frac»: posición del
// nodo de conexión a lo largo del lado (de izquierda a derecha / de arriba abajo).
struct EstiloArista {
    std::optional<double> codo;
    int ladoOrigen = -1, ladoDestino = -1;
    double fracOrigen = 0.5, fracDestino = 0.5;   // nodo de conexión a lo largo del lado (0,25 / 0,5 / 0,75)
    bool vacio() const { return !codo && ladoOrigen < 0 && ladoDestino < 0 && fracOrigen == 0.5 && fracDestino == 0.5; }
};

struct Proyecto {
    DatosGenerales datos;
    std::vector<Cuadro> cuadros;
    std::vector<EquipoEmergencia> equipos;
    std::vector<std::string> avisos;
    std::map<std::string, EstiloArista> estilosAristas;   // clave: «<tipo>:<tag>><tipo>:<tag>»
    std::vector<Canalizacion> canalizaciones;

    void recalcular();
    void calcularLineas();   // secciones de las líneas y canalizaciones (tras recalcular las potencias)
    void calcularLineas(const std::map<const Cable*, std::vector<Tramo>>& tramos, bool conAvisos);
    // Cortocircuito, poder de corte y disparo (tras las secciones); devuelve, para cada línea que no dispara, la
    // sección con la que sí dispararía (-1 si ni con la mayor)
    std::map<const Cable*, double> calcularProtecciones(bool final);
    std::map<const Cable*, double> minimosCc;          // secciones mínimas para que disparen las protecciones
    std::vector<std::string> problemas;                // lo que no se ha podido dejar correcto (se avisa al usuario)
    json toJson() const;
    static Proyecto fromJson(const json& j);
    void asignarTagsAutomaticos();
    void desasociarEmergencia(const std::string& tag);
    // Cuadro identificado por su ruta de índices (cuadros[i].subcuadros[j]...); nullptr si no existe.
    Cuadro* cuadroPorRuta(const std::vector<size_t>& ruta);
    // Mueve el cuadro «tag» para que cuelgue de «padreTag» (vacío = cuadro de origen). false si no es posible.
    bool moverCuadro(const std::string& tag, const std::string& padreTag);
    // Primer TAG libre para un cuadro del tipo indicado (CGBT, CGBT2, ...)
    std::string tagLibreCuadro(const std::string& tipo) const;
};

// Catálogos para la interfaz
const std::vector<std::string>& configuracionesFases();
const std::vector<std::string>& tiposLinea();    // Unipolar, Multipolar
extern const char* const TIPO_BATERIA;              // «BAT. COND.»

struct TipoCuadro { std::string tipo, prefijo, descripcion; };
const std::vector<TipoCuadro>& tiposCuadro();
const TipoCuadro& tipoCuadro(const std::string& tipo);   // GENERAL BT si no se encuentra

Proyecto abrirProyecto(const std::string& ruta);
void guardarProyecto(const Proyecto& proyecto, const std::string& ruta);

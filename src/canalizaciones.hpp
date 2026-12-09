#pragma once

// Canalizaciones: bandejas (ciegas o perforadas) y canalizaciones enterradas bajo tubo (bajo vial o bajo
// terreno natural). Se les asignan líneas; se dimensionan con las secciones de esas líneas y, a su vez, fijan
// el método de instalación y el factor de agrupamiento con que se calculan las líneas.

#include <map>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "dibujo.hpp"
#include "secciones.hpp"

struct Cable;

// Una línea dentro de una canalización
struct CircuitoCanal {
    std::string tag;                 // TAG de la línea
    std::string seccionTxt;          // p. ej. «4 x 10 + TT x 10»
    std::string designacion;         // p. ej. «RZ1-K (AS)»
    std::vector<double> diametros;   // diámetro exterior de cada cable [mm]
    // Para dibujar cada cable (en paralelo con «diametros»)
    std::vector<int> nucleos;        // conductores del cable (1 = unipolar)
    std::vector<int> roles;          // unipolares: 0-2 fase, 3 neutro, 4 protección; mangueras: -1
    std::vector<int> grupos;         // conductores en paralelo: grupo (tubo) al que pertenece
    std::vector<bool> conPE;         // manguera que incluye el conductor de protección
    bool monofasico = false, conNeutro = true;
    bool cobre = true;
    bool sinCubierta = false;        // conductores de 450/750 V (sólo aislamiento)
    int colorCubierta = 3;           // ACI: verde (AS), naranja (AS+), negro (PVC)
    bool unipolar = false;
    bool estimado = false;           // algún diámetro no está en el catálogo y se ha estimado
    int nParalelo = 1;
    std::vector<double> tubos;       // enterrada: diámetro de cada tubo (uno por grupo en paralelo) [mm]
    int bandeja = 0, capa = 0;       // bandeja: en cuál va y en qué capa
    double fc = 1;                   // factor de agrupamiento que impone a la línea
    std::string metodo;              // método de instalación que impone a la línea
    double ancho() const;            // ancho que ocupa en la bandeja (cables uno al lado de otro) [mm]
};

struct ResultadoCanalizacion {
    std::vector<CircuitoCanal> circuitos;
    // Bandeja
    double anchoMm = 0, altoMm = 0;  // tamaño de cada bandeja
    int capas = 0;                   // capas de cables (1 o 2)
    bool noCabe = false;             // no caben con el nº de bandejas elegido
    int bandejasNecesarias = 0;      // nº mínimo de bandejas con la disposición elegida (0 = ni con 8)
    // Enterrada
    double zanjaAnchoMm = 0, zanjaProfMm = 0;
    int filas = 0, porFila = 0;
    double fProfundidad = 1;
    std::vector<std::string> avisos;
};

struct Canalizacion {
    std::string tag, nombre;
    std::string tipo = "BANDEJA";            // «BANDEJA» o «ENTERRADA»
    double temperaturaC = 40;                // ambiente (bandeja) o del terreno (enterrada) [°C]
    bool riesgoIncendio = false;             // en local con riesgo de incendio o explosión (ITC-BT-29: Iz × 0,85)
    // Bandeja
    bool perforada = true;                   // false: bandeja ciega
    double reservaPct = 30;                  // ancho libre que se deja de reserva [%]
    int nBandejas = 1;
    std::string disposicion = "SUPERPUESTAS";   // varias bandejas: «SUPERPUESTAS» o «PARALELO»
    double distanciaMm = 300;                // entre bandejas
    // Enterrada
    bool bajoVial = false;                   // bajo vial: tubos hormigonados; si no, bajo terreno natural (arena)
    double profundidadM = 0.6;               // hasta la parte superior de los tubos
    double separacionTubosM = 0;             // entre tubos (0 = en contacto)
    int tubosPorFila = 0;                    // 0: todos en una fila
    int tubosReserva = 0;

    ResultadoCanalizacion r;
    bool esBandeja() const { return tipo == "BANDEJA"; }
    std::string descripcionTipo() const;     // p. ej. «Bandeja perforada», «Enterrada bajo vial»
    nlohmann::json toJson() const;
    static Canalizacion fromJson(const nlohmann::json& j);
};

// Línea que pasa por canalizaciones (datos para dimensionarlas)
struct LineaCanalizable {
    std::string tag;
    const Cable* cable = nullptr;
    std::string polaridad, fases;
    const ResultadoLinea* r = nullptr;
};

// Dimensiona las canalizaciones con las secciones actuales de sus líneas y devuelve los tramos (método,
// factor de agrupamiento, temperatura…) que cada una impone a cada línea
std::map<const Cable*, std::vector<Tramo>> dimensionarCanalizaciones(std::vector<Canalizacion>& cs,
                                                                     const std::vector<LineaCanalizable>& lineas);

// Diámetro exterior de un cable según el catálogo Prysmian (0 si no hay dato)
double diametroCable(const Cable& c, int conductores, char tipo, double seccion);

// Sección transversal acotada de la canalización (en mm)
Dibujo dibujarCanalizacion(const Canalizacion& c);
// Todas las canalizaciones, una junto a otra
Dibujo dibujarCanalizaciones(const std::vector<Canalizacion>& cs);

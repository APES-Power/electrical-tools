#include "canalizaciones.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>
#include <set>

#include "model.hpp"

using json = nlohmann::json;

// ─────────────────────────────────────────────────────────────────────────────
//  Diámetros exteriores de los cables
// ─────────────────────────────────────────────────────────────────────────────
// Fuente: Prysmian, «Linking the future. El libro blanco de la instalación» (catálogo de productos de baja
// tensión, 2018), http://www.prysmianclub.es/wp-content/uploads/2018/05/2018_Prysmian_-CATALOGO-PRODUCTOS_Baja-Tensi%C3%B3n-ilovepdf-compressed.pdf
// Valores aproximados del fabricante. Correcciones: H07Z1-K (AS) 1x185 figura como 20,6 mm (errata, menor que
// el de 150 mm²): se usa 25,4 mm (interpolado); RVFV 1x«90» es la sección de 95 mm².
// «x»: conductores sin protección; «G»: incluye el conductor de protección (verde-amarillo).
namespace {

struct DiametroCatalogo { const char* familia; int conductores; char tipo; double seccion, diametro; };
const DiametroCatalogo DIAMETROS[] = {
    {"RZ1-K (AS)", 1, 'x', 1.5, 7},
    {"RZ1-K (AS)", 1, 'x', 2.5, 7.5},
    {"RZ1-K (AS)", 1, 'x', 4, 8},
    {"RZ1-K (AS)", 1, 'x', 6, 8.5},
    {"RZ1-K (AS)", 1, 'x', 10, 9.6},
    {"RZ1-K (AS)", 1, 'x', 16, 10.6},
    {"RZ1-K (AS)", 1, 'x', 25, 12.3},
    {"RZ1-K (AS)", 1, 'x', 35, 13.8},
    {"RZ1-K (AS)", 1, 'x', 50, 15.4},
    {"RZ1-K (AS)", 1, 'x', 70, 17.3},
    {"RZ1-K (AS)", 1, 'x', 95, 19.2},
    {"RZ1-K (AS)", 1, 'x', 120, 21.3},
    {"RZ1-K (AS)", 1, 'x', 150, 23.4},
    {"RZ1-K (AS)", 1, 'x', 185, 25.6},
    {"RZ1-K (AS)", 1, 'x', 240, 28.6},
    {"RZ1-K (AS)", 1, 'x', 300, 31.3},
    {"RZ1-K (AS)", 1, 'x', 400, 36},
    {"RZ1-K (AS)", 2, 'x', 1.5, 10},
    {"RZ1-K (AS)", 2, 'x', 2.5, 10.9},
    {"RZ1-K (AS)", 2, 'x', 4, 11.8},
    {"RZ1-K (AS)", 2, 'x', 6, 12.9},
    {"RZ1-K (AS)", 2, 'x', 10, 15.2},
    {"RZ1-K (AS)", 2, 'x', 16, 17.7},
    {"RZ1-K (AS)", 3, 'G', 1.5, 10.4},
    {"RZ1-K (AS)", 3, 'G', 2.5, 11.4},
    {"RZ1-K (AS)", 3, 'G', 4, 12.4},
    {"RZ1-K (AS)", 3, 'G', 6, 13.6},
    {"RZ1-K (AS)", 3, 'G', 10, 16},
    {"RZ1-K (AS)", 3, 'G', 16, 18.7},
    {"RZ1-K (AS)", 3, 'G', 25, 22.1},
    {"RZ1-K (AS)", 3, 'G', 35, 25.4},
    {"RZ1-K (AS)", 4, 'G', 1.5, 11.2},
    {"RZ1-K (AS)", 4, 'G', 2.5, 12.3},
    {"RZ1-K (AS)", 4, 'G', 4, 13.4},
    {"RZ1-K (AS)", 4, 'G', 6, 14.7},
    {"RZ1-K (AS)", 4, 'G', 10, 17.5},
    {"RZ1-K (AS)", 4, 'G', 16, 20.4},
    {"RZ1-K (AS)", 4, 'x', 25, 24.3},
    {"RZ1-K (AS)", 4, 'x', 35, 28.4},
    {"RZ1-K (AS)", 4, 'x', 50, 32.5},
    {"RZ1-K (AS)", 4, 'x', 70, 37.1},
    {"RZ1-K (AS)", 4, 'x', 95, 41.2},
    {"RZ1-K (AS)", 4, 'x', 120, 46.7},
    {"RZ1-K (AS)", 4, 'x', 150, 51.8},
    {"RZ1-K (AS)", 4, 'x', 185, 57.6},
    {"RZ1-K (AS)", 4, 'x', 240, 64.4},
    {"RZ1-K (AS)", 5, 'G', 1.5, 12},
    {"RZ1-K (AS)", 5, 'G', 2.5, 13.3},
    {"RZ1-K (AS)", 5, 'G', 4, 14.5},
    {"RZ1-K (AS)", 5, 'G', 6, 16},
    {"RZ1-K (AS)", 5, 'G', 10, 19},
    {"RZ1-K (AS)", 5, 'G', 16, 22.2},
    {"RZ1-K (AS)", 5, 'G', 25, 26.6},
    {"RZ1-K (AS)", 5, 'G', 35, 31.4},
    {"RZ1-K (AS)", 5, 'G', 50, 35.2},
    {"mRZ1-K (AS+)", 1, 'x', 1.5, 7},
    {"mRZ1-K (AS+)", 1, 'x', 2.5, 7.5},
    {"mRZ1-K (AS+)", 1, 'x', 4, 8},
    {"mRZ1-K (AS+)", 1, 'x', 6, 8.5},
    {"mRZ1-K (AS+)", 1, 'x', 10, 9.6},
    {"mRZ1-K (AS+)", 1, 'x', 16, 10.6},
    {"mRZ1-K (AS+)", 1, 'x', 25, 12.3},
    {"mRZ1-K (AS+)", 1, 'x', 35, 13.8},
    {"mRZ1-K (AS+)", 1, 'x', 50, 15.4},
    {"mRZ1-K (AS+)", 1, 'x', 70, 17.3},
    {"mRZ1-K (AS+)", 1, 'x', 95, 19.2},
    {"mRZ1-K (AS+)", 1, 'x', 120, 21.3},
    {"mRZ1-K (AS+)", 1, 'x', 150, 23.4},
    {"mRZ1-K (AS+)", 1, 'x', 185, 25.6},
    {"mRZ1-K (AS+)", 1, 'x', 240, 28.6},
    {"mRZ1-K (AS+)", 1, 'x', 300, 31.3},
    {"mRZ1-K (AS+)", 1, 'x', 400, 36},
    {"mRZ1-K (AS+)", 2, 'x', 1.5, 10},
    {"mRZ1-K (AS+)", 2, 'x', 2.5, 10.9},
    {"mRZ1-K (AS+)", 2, 'x', 4, 11.8},
    {"mRZ1-K (AS+)", 2, 'x', 6, 12.9},
    {"mRZ1-K (AS+)", 2, 'x', 10, 15.2},
    {"mRZ1-K (AS+)", 2, 'x', 16, 17.7},
    {"mRZ1-K (AS+)", 3, 'G', 1.5, 10.4},
    {"mRZ1-K (AS+)", 3, 'G', 2.5, 11.4},
    {"mRZ1-K (AS+)", 3, 'G', 4, 12.4},
    {"mRZ1-K (AS+)", 3, 'G', 6, 13.6},
    {"mRZ1-K (AS+)", 3, 'G', 10, 16},
    {"mRZ1-K (AS+)", 3, 'G', 16, 18.7},
    {"mRZ1-K (AS+)", 4, 'G', 4, 13.4},
    {"mRZ1-K (AS+)", 4, 'G', 10, 17.5},
    {"mRZ1-K (AS+)", 4, 'x', 25, 24.3},
    {"mRZ1-K (AS+)", 4, 'x', 70, 37.1},
    {"mRZ1-K (AS+)", 4, 'x', 95, 41.2},
    {"mRZ1-K (AS+)", 4, 'x', 150, 51.8},
    {"mRZ1-K (AS+)", 4, 'x', 185, 57.6},
    {"mRZ1-K (AS+)", 4, 'x', 240, 64.4},
    {"mRZ1-K (AS+)", 5, 'G', 1.5, 12},
    {"mRZ1-K (AS+)", 5, 'G', 6, 16},
    {"mRZ1-K (AS+)", 5, 'G', 35, 31.4},
    {"RZ1MZ1-K (AS)", 1, 'x', 16, 15.2},
    {"RZ1MZ1-K (AS)", 1, 'x', 25, 17.4},
    {"RZ1MZ1-K (AS)", 1, 'x', 35, 18.6},
    {"RZ1MZ1-K (AS)", 1, 'x', 50, 20.2},
    {"RZ1MZ1-K (AS)", 1, 'x', 70, 22},
    {"RZ1MZ1-K (AS)", 1, 'x', 95, 24.5},
    {"RZ1MZ1-K (AS)", 1, 'x', 120, 26.6},
    {"RZ1MZ1-K (AS)", 1, 'x', 150, 28.7},
    {"RZ1MZ1-K (AS)", 1, 'x', 185, 31.4},
    {"RZ1MZ1-K (AS)", 1, 'x', 240, 34.4},
    {"RZ1MZ1-K (AS)", 1, 'x', 300, 37.1},
    {"RZ1MZ1-K (AS)", 1, 'x', 400, 42.3},
    {"RZ1MZ1-K (AS)", 2, 'x', 1.5, 12.7},
    {"RZ1MZ1-K (AS)", 2, 'x', 2.5, 13.6},
    {"RZ1MZ1-K (AS)", 2, 'x', 4, 14.8},
    {"RZ1MZ1-K (AS)", 2, 'x', 6, 15.9},
    {"RZ1MZ1-K (AS)", 2, 'x', 10, 18.5},
    {"RZ1MZ1-K (AS)", 2, 'x', 16, 21.1},
    {"RZ1MZ1-K (AS)", 2, 'x', 25, 26},
    {"RZ1MZ1-K (AS)", 2, 'x', 35, 28.3},
    {"RZ1MZ1-K (AS)", 2, 'x', 50, 31.7},
    {"RZ1MZ1-K (AS)", 2, 'x', 70, 35.7},
    {"RZ1MZ1-K (AS)", 2, 'x', 95, 40.6},
    {"RZ1MZ1-K (AS)", 3, 'G', 2.5, 14.2},
    {"RZ1MZ1-K (AS)", 3, 'G', 4, 15.4},
    {"RZ1MZ1-K (AS)", 3, 'x', 1.5, 13.2},
    {"RZ1MZ1-K (AS)", 3, 'x', 6, 16.6},
    {"RZ1MZ1-K (AS)", 3, 'x', 10, 19.4},
    {"RZ1MZ1-K (AS)", 3, 'x', 16, 22.2},
    {"RZ1MZ1-K (AS)", 3, 'x', 25, 27.4},
    {"RZ1MZ1-K (AS)", 3, 'x', 35, 29.8},
    {"RZ1MZ1-K (AS)", 3, 'x', 50, 33.7},
    {"RZ1MZ1-K (AS)", 3, 'x', 70, 39},
    {"RZ1MZ1-K (AS)", 3, 'x', 95, 43.6},
    {"RZ1MZ1-K (AS)", 3, 'x', 120, 48.1},
    {"RZ1MZ1-K (AS)", 3, 'x', 185, 60.2},
    {"RZ1MZ1-K (AS)", 3, 'x', 240, 67.6},
    {"RZ1MZ1-K (AS)", 3, 'x', 300, 74.9},
    {"RZ1MZ1-K (AS)", 4, 'G', 25, 29.7},
    {"RZ1MZ1-K (AS)", 4, 'x', 1.5, 14.2},
    {"RZ1MZ1-K (AS)", 4, 'x', 2.5, 15.2},
    {"RZ1MZ1-K (AS)", 4, 'x', 4, 16.7},
    {"RZ1MZ1-K (AS)", 4, 'x', 6, 18.7},
    {"RZ1MZ1-K (AS)", 4, 'x', 10, 21},
    {"RZ1MZ1-K (AS)", 4, 'x', 16, 25.4},
    {"RZ1MZ1-K (AS)", 4, 'x', 35, 32.6},
    {"RZ1MZ1-K (AS)", 4, 'x', 50, 37.5},
    {"RZ1MZ1-K (AS)", 4, 'x', 70, 43},
    {"RZ1MZ1-K (AS)", 4, 'x', 95, 47.6},
    {"RZ1MZ1-K (AS)", 5, 'G', 1.5, 15.5},
    {"RZ1MZ1-K (AS)", 5, 'G', 2.5, 16.8},
    {"RZ1MZ1-K (AS)", 5, 'G', 4, 19.1},
    {"RZ1MZ1-K (AS)", 5, 'G', 6, 20.6},
    {"RZ1MZ1-K (AS)", 5, 'G', 10, 23.1},
    {"RZ1MZ1-K (AS)", 5, 'G', 16, 27.3},
    {"RZ1MZ1-K (AS)", 5, 'G', 25, 32.2},
    {"RZ1MZ1-K (AS)", 5, 'G', 35, 35.9},
    {"RZ1MZ1-K (AS)", 5, 'G', 50, 41.3},
    {"RZ1MZ1-K (AS)", 5, 'G', 70, 46.3},
    {"RZ1MZ1-K (AS)", 5, 'G', 95, 53.5},
    {"RV-K", 1, 'x', 1.5, 5.7},
    {"RV-K", 1, 'x', 2.5, 6.2},
    {"RV-K", 1, 'x', 4, 6.6},
    {"RV-K", 1, 'x', 6, 7.2},
    {"RV-K", 1, 'x', 10, 8.3},
    {"RV-K", 1, 'x', 16, 9.4},
    {"RV-K", 1, 'x', 25, 11},
    {"RV-K", 1, 'x', 35, 12.5},
    {"RV-K", 1, 'x', 50, 14.2},
    {"RV-K", 1, 'x', 70, 15.8},
    {"RV-K", 1, 'x', 95, 17.9},
    {"RV-K", 1, 'x', 120, 18.9},
    {"RV-K", 1, 'x', 150, 21.2},
    {"RV-K", 1, 'x', 185, 23.8},
    {"RV-K", 1, 'x', 240, 26.7},
    {"RV-K", 1, 'x', 300, 29.3},
    {"RV-K", 2, 'x', 1.5, 8.7},
    {"RV-K", 2, 'x', 2.5, 9.6},
    {"RV-K", 2, 'x', 4, 10.5},
    {"RV-K", 2, 'x', 6, 11.7},
    {"RV-K", 2, 'x', 10, 13.9},
    {"RV-K", 2, 'x', 16, 16.9},
    {"RV-K", 2, 'x', 25, 20.6},
    {"RV-K", 2, 'x', 35, 23.6},
    {"RV-K", 2, 'x', 50, 27},
    {"RV-K", 3, 'G', 1.5, 9.2},
    {"RV-K", 3, 'G', 2.5, 10.1},
    {"RV-K", 3, 'G', 4, 11.1},
    {"RV-K", 3, 'G', 6, 12.3},
    {"RV-K", 3, 'G', 10, 14.7},
    {"RV-K", 3, 'G', 16, 18},
    {"RV-K", 3, 'x', 25, 21.4},
    {"RV-K", 3, 'x', 35, 25.1},
    {"RV-K", 3, 'x', 50, 28.8},
    {"RV-K", 3, 'x', 70, 32.3},
    {"RV-K", 3, 'x', 95, 35.9},
    {"RV-K", 3, 'x', 120, 39.2},
    {"RV-K", 3, 'x', 150, 44.2},
    {"RV-K", 3, 'x', 185, 50.3},
    {"RV-K", 3, 'x', 240, 56.7},
    {"RV-K", 3, 'x', 300, 62.2},
    {"RV-K", 4, 'G', 1.5, 9.9},
    {"RV-K", 4, 'G', 2.5, 11},
    {"RV-K", 4, 'G', 4, 12.1},
    {"RV-K", 4, 'G', 6, 13.5},
    {"RV-K", 4, 'G', 10, 16.2},
    {"RV-K", 4, 'x', 16, 19.9},
    {"RV-K", 4, 'x', 25, 24},
    {"RV-K", 4, 'x', 35, 27.7},
    {"RV-K", 4, 'x', 50, 32.2},
    {"RV-K", 4, 'x', 70, 35.8},
    {"RV-K", 4, 'x', 95, 39.8},
    {"RV-K", 4, 'x', 120, 43.7},
    {"RV-K", 4, 'x', 150, 49.5},
    {"RV-K", 4, 'x', 185, 56.1},
    {"RV-K", 4, 'x', 240, 63.2},
    {"RV-K", 5, 'G', 1.5, 10.8},
    {"RV-K", 5, 'G', 2.5, 12},
    {"RV-K", 5, 'G', 4, 13.2},
    {"RV-K", 5, 'G', 6, 14.8},
    {"RV-K", 5, 'G', 10, 17.7},
    {"RV-K", 5, 'G', 16, 21.8},
    {"RV-K", 5, 'G', 25, 26.2},
    {"RV-K", 5, 'G', 35, 30.6},
    {"RVFV", 1, 'x', 16, 13.9},
    {"RVFV", 1, 'x', 25, 15.5},
    {"RVFV", 1, 'x', 35, 16.6},
    {"RVFV", 1, 'x', 50, 18.1},
    {"RVFV", 1, 'x', 70, 19.8},
    {"RVFV", 1, 'x', 95, 21.6},
    {"RVFV", 1, 'x', 120, 23.2},
    {"RVFV", 1, 'x', 150, 25},
    {"RVFV", 1, 'x', 185, 27.1},
    {"RVFV", 1, 'x', 240, 29.6},
    {"RVFV", 1, 'x', 300, 32.3},
    {"RVFV", 1, 'x', 400, 35.4},
    {"RVFV", 2, 'x', 1.5, 12.4},
    {"RVFV", 2, 'x', 2.5, 13.1},
    {"RVFV", 2, 'x', 4, 14},
    {"RVFV", 2, 'x', 6, 15.1},
    {"RVFV", 2, 'x', 10, 17.2},
    {"RVFV", 2, 'x', 16, 19.3},
    {"RVFV", 2, 'x', 25, 22.5},
    {"RVFV", 2, 'x', 35, 24.7},
    {"RVFV", 2, 'x', 50, 27.7},
    {"RVFV", 2, 'x', 70, 31.3},
    {"RVFV", 2, 'x', 95, 35.5},
    {"RVFV", 3, 'G', 1.5, 12.8},
    {"RVFV", 3, 'G', 2.5, 13.6},
    {"RVFV", 3, 'G', 4, 14.6},
    {"RVFV", 3, 'G', 6, 16.1},
    {"RVFV", 3, 'G', 10, 18},
    {"RVFV", 3, 'G', 16, 20.2},
    {"RVFV", 3, 'x', 10, 19.2},
    {"RVFV", 3, 'x', 16, 21.3},
    {"RVFV", 3, 'x', 25, 23.7},
    {"RVFV", 3, 'x', 35, 26.1},
    {"RVFV", 3, 'x', 50, 29.3},
    {"RVFV", 3, 'x', 70, 33.2},
    {"RVFV", 3, 'x', 95, 37.8},
    {"RVFV", 3, 'x', 120, 43},
    {"RVFV", 3, 'x', 150, 47.7},
    {"RVFV", 3, 'x', 185, 52.4},
    {"RVFV", 3, 'x', 240, 58.2},
    {"RVFV", 3, 'x', 300, 64.4},
    {"RVFV", 4, 'x', 1.5, 13.5},
    {"RVFV", 4, 'x', 2.5, 14.4},
    {"RVFV", 4, 'x', 4, 15.5},
    {"RVFV", 4, 'x', 6, 17.2},
    {"RVFV", 4, 'x', 10, 19.4},
    {"RVFV", 4, 'x', 16, 21.8},
    {"RVFV", 4, 'x', 25, 25.7},
    {"RVFV", 4, 'x', 35, 28.8},
    {"RVFV", 4, 'x', 50, 32.6},
    {"RVFV", 4, 'x', 70, 37.4},
    {"RVFV", 4, 'x', 95, 43.6},
    {"RC4V-K", 1, 'x', 70, 16.2},
    {"RC4V-K", 1, 'x', 120, 20.4},
    {"RC4V-K", 1, 'x', 185, 25.1},
    {"RC4V-K", 2, 'x', 1.5, 9.6},
    {"RC4V-K", 2, 'x', 4, 11.7},
    {"RC4V-K", 2, 'x', 6, 12.9},
    {"RC4V-K", 2, 'x', 10, 14.6},
    {"RC4V-K", 2, 'x', 16, 17.2},
    {"RC4V-K", 3, 'G', 1.5, 10.1},
    {"RC4V-K", 3, 'G', 2.5, 11.1},
    {"RC4V-K", 3, 'G', 4, 12.4},
    {"RC4V-K", 4, 'G', 1.5, 12.4},
    {"RC4V-K", 4, 'G', 2.5, 11.5},
    {"RC4V-K", 4, 'G', 4, 12.9},
    {"RC4V-K", 4, 'G', 6, 14.3},
    {"RC4V-K", 4, 'G', 10, 16.4},
    {"RC4V-K", 7, 'G', 1.5, 12.6},
    {"RC4V-K", 7, 'G', 2.5, 14},
    {"AL RZ1 (AS)", 1, 'x', 16, 9.9},
    {"AL RZ1 (AS)", 1, 'x', 25, 11.5},
    {"AL RZ1 (AS)", 1, 'x', 35, 12.4},
    {"AL RZ1 (AS)", 1, 'x', 50, 13.8},
    {"AL RZ1 (AS)", 1, 'x', 70, 16},
    {"AL RZ1 (AS)", 1, 'x', 95, 17.2},
    {"AL RZ1 (AS)", 1, 'x', 120, 18.8},
    {"AL RZ1 (AS)", 1, 'x', 150, 20.6},
    {"AL RZ1 (AS)", 1, 'x', 185, 23},
    {"AL RZ1 (AS)", 1, 'x', 240, 25.5},
    {"AL RZ1 (AS)", 1, 'x', 300, 28.2},
    {"AL XZ1 (S)", 1, 'x', 16, 8.3},
    {"AL XZ1 (S)", 1, 'x', 25, 9.9},
    {"AL XZ1 (S)", 1, 'x', 35, 10.8},
    {"AL XZ1 (S)", 1, 'x', 50, 12.5},
    {"AL XZ1 (S)", 1, 'x', 70, 14.5},
    {"AL XZ1 (S)", 1, 'x', 95, 15.8},
    {"AL XZ1 (S)", 1, 'x', 120, 17.4},
    {"AL XZ1 (S)", 1, 'x', 150, 19.3},
    {"AL XZ1 (S)", 1, 'x', 185, 21.4},
    {"AL XZ1 (S)", 1, 'x', 240, 24.2},
    {"AL XZ1 (S)", 1, 'x', 300, 26.7},
    {"H07Z1-K (AS)", 1, 'x', 1.5, 3.4},
    {"H07Z1-K (AS)", 1, 'x', 2.5, 4.1},
    {"H07Z1-K (AS)", 1, 'x', 4, 4.8},
    {"H07Z1-K (AS)", 1, 'x', 6, 5.3},
    {"H07Z1-K (AS)", 1, 'x', 10, 6.8},
    {"H07Z1-K (AS)", 1, 'x', 16, 8.1},
    {"H07Z1-K (AS)", 1, 'x', 25, 10.2},
    {"H07Z1-K (AS)", 1, 'x', 35, 11.7},
    {"H07Z1-K (AS)", 1, 'x', 50, 13.9},
    {"H07Z1-K (AS)", 1, 'x', 70, 16},
    {"H07Z1-K (AS)", 1, 'x', 95, 18.2},
    {"H07Z1-K (AS)", 1, 'x', 120, 20.2},
    {"H07Z1-K (AS)", 1, 'x', 150, 22.5},
    {"H07Z1-K (AS)", 1, 'x', 185, 25.4},
    {"H07Z1-K (AS)", 1, 'x', 240, 28.4},
    {"H07V-K", 1, 'x', 0.5, 2.5},
    {"H07V-K", 1, 'x', 0.75, 2.7},
    {"H07V-K", 1, 'x', 1, 2.8},
    {"H07V-K", 1, 'x', 1.5, 3.4},
    {"H07V-K", 1, 'x', 2.5, 4.1},
    {"H07V-K", 1, 'x', 4, 4.8},
    {"H07V-K", 1, 'x', 6, 5.3},
    {"H07V-K", 1, 'x', 10, 6.8},
    {"H07V-K", 1, 'x', 16, 8.1},
    {"H07V-K", 1, 'x', 25, 10.2},
    {"H07V-K", 1, 'x', 35, 11.7},
    {"H07V-K", 1, 'x', 50, 13.9},
    {"H07V-K", 1, 'x', 70, 16},
    {"H07V-K", 1, 'x', 95, 18.2},
};

// Familias del catálogo que corresponden a las propiedades del cable, de la más a la menos parecida
std::vector<std::string> familias(const Cable& c) {
    if (c.nivel == "450/750 V") return {c.aislamiento == "PVC" ? "H07V-K" : "H07Z1-K (AS)", "H07Z1-K (AS)", "H07V-K"};
    bool as = c.libreHalogenos || c.resistenteFuego;
    if (c.metal == "Al") return {as ? "AL RZ1 (AS)" : "AL XZ1 (S)", "AL RZ1 (AS)", "AL XZ1 (S)"};
    std::vector<std::string> f;
    if (c.armado) f.push_back(as ? "RZ1MZ1-K (AS)" : "RVFV");
    if (c.apantallado && !as) f.push_back("RC4V-K");
    if (c.resistenteFuego) f.push_back("mRZ1-K (AS+)");
    f.push_back(as ? "RZ1-K (AS)" : "RV-K");
    f.push_back("RZ1-K (AS)");
    return f;
}

double buscar(const std::string& familia, int conductores, char tipo, double seccion) {
    for (const DiametroCatalogo& d: DIAMETROS)
        if (familia == d.familia && d.conductores == conductores && d.tipo == tipo && std::abs(d.seccion - seccion) < 1e-6)
            return d.diametro;
    return 0;
}

}   // namespace

double diametroCable(const Cable& c, int conductores, char tipo, double seccion) {
    for (const std::string& f: familias(c)) {
        double d = buscar(f, conductores, tipo, seccion);
        if (d > 0) return d;
    }
    return 0;
}

namespace {

std::string num(double v, int dec = 0) {
    char b[32];
    std::snprintf(b, sizeof b, "%.*f", dec, v);
    std::string s = b;
    for (char& ch: s) if (ch == '.') ch = ',';
    return s;
}

// Diámetro de un cable unipolar; si no está en el catálogo, el del RZ1-K (AS) o una estimación
double diametroUnipolar(const Cable& c, double s, bool& estimado) {
    double d = diametroCable(c, 1, 'x', s);
    if (d > 0) return d;
    estimado = true;
    d = buscar("RZ1-K (AS)", 1, 'x', s);
    return d > 0 ? d : 2 * std::sqrt(s / M_PI) * 1.6 + 3;
}

// Cables de una línea (diámetros y datos para dibujarlos) según su polaridad, conductores activos y sección
CircuitoCanal circuitoDe(const LineaCanalizable& l) {
    CircuitoCanal k;
    const Cable& c = *l.cable;
    const ResultadoLinea& r = *l.r;
    k.tag = l.tag;
    k.seccionTxt = r.texto;
    k.designacion = c.designacion();
    k.nParalelo = std::max(1, r.nParalelo);
    k.monofasico = l.fases == "1F+N";
    k.conNeutro = l.fases != "3F";
    k.cobre = c.metal != "Al";
    k.sinCubierta = c.nivel == "450/750 V";
    k.colorCubierta = c.resistenteFuego ? 30 : c.libreHalogenos ? 3 : 250;   // naranja (AS+), verde (AS), negro
    int activos = k.monofasico ? 2 : k.conNeutro ? 4 : 3;
    k.unipolar = l.polaridad == "Unipolar" || k.sinCubierta;
    auto anadir = [&](double d, int nucleos, int rol, int grupo, bool pe) {
        k.diametros.push_back(d); k.nucleos.push_back(nucleos); k.roles.push_back(rol); k.grupos.push_back(grupo); k.conPE.push_back(pe);
    };
    for (int p = 0; p < k.nParalelo; p++) {
        if (k.unipolar) {
            for (int i = 0; i < activos; i++) {
                int rol = k.monofasico ? (i == 0 ? 0 : 3) : i;   // L1 L2 L3 (N)
                anadir(diametroUnipolar(c, r.seccion, k.estimado), 1, rol, p, false);
            }
            continue;
        }
        double d = diametroCable(c, activos + 1, 'G', r.seccion);   // manguera con el conductor de protección
        if (d > 0) { anadir(d, activos + 1, -1, p, true); continue; }
        d = diametroCable(c, activos, 'x', r.seccion);              // manguera sin él (protección aparte)
        if (d > 0) {
            anadir(d, activos, -1, p, false);
            if (p == 0) anadir(diametroUnipolar(c, r.seccionPE, k.estimado), 1, 4, 0, false);
            continue;
        }
        // Sin dato: la manguera con un conductor más del catálogo (queda del lado de la seguridad)
        for (int extra = 1; extra <= 2 && d <= 0; extra++) {
            d = diametroCable(c, activos + extra, 'x', r.seccion);
            if (d <= 0) d = diametroCable(c, activos + extra + 1, 'G', r.seccion);
        }
        if (d <= 0) {   // ni eso: estimación a partir del unipolar
            static const double factor[6] = {1, 1, 1.7, 1.8, 2.0, 2.15};
            d = diametroUnipolar(c, r.seccion, k.estimado) * factor[std::min(activos + 1, 5)];
            k.estimado = true;
        }
        anadir(d, activos + 1, -1, p, true);
    }
    if (k.unipolar) anadir(diametroUnipolar(c, r.seccionPE, k.estimado), 1, 4, 0, false);
    return k;
}

// ─────────────────────────────────────────────────────────────────────────────
//  Factores de agrupamiento
// ─────────────────────────────────────────────────────────────────────────────
// Fuente: Prysmian, «El libro blanco de la instalación. Manual técnico y práctico» (2018), tablas B.52.19,
// B.52.20 y B.52.21 de UNE-HD 60364-5-52 y apartado K (varias capas, tubos en varias capas),
// https://www.prysmianclub.es/wp-content/uploads/2018/05/2018_Prysmian_-GU%C3%8DA-TECNICA_Baja-Tensi%C3%B3n-ilovepdf-compressed.pdf

// B.52.20, cables multiconductores (método E/C). Filas: nº de bandejas 1, 2, 3, 6; columnas: nº de cables 1, 2, 3, 4, 6, 9
const double PERFORADA_E[4][6] = {
    {1.00, 0.88, 0.82, 0.79, 0.76, 0.73}, {1.00, 0.87, 0.80, 0.77, 0.73, 0.68},
    {1.00, 0.86, 0.79, 0.76, 0.71, 0.66}, {1.00, 0.84, 0.77, 0.73, 0.65, 0.64}};
const double CIEGA_C[4][6] = {
    {0.97, 0.84, 0.78, 0.75, 0.71, 0.68}, {0.97, 0.83, 0.76, 0.72, 0.68, 0.63},
    {0.97, 0.82, 0.75, 0.71, 0.66, 0.61}, {0.97, 0.81, 0.73, 0.69, 0.63, 0.58}};
// B.52.21, cables unipolares (método F) en bandeja perforada, en contacto. Filas: nº de bandejas 1, 2, 3; columnas: circuitos 1, 2, 3
const double PERFORADA_F[3][3] = {{0.98, 0.91, 0.87}, {0.96, 0.87, 0.81}, {0.95, 0.85, 0.78}};
const double DOS_CAPAS = 0.80;   // factor adicional por 2 capas en contacto (NF C 15-100, tabla 52O; Guía-BT 19)

// B.52.19 A: un circuito por tubo enterrado. Filas: nº de circuitos 2…20; columnas: tubos en contacto, a 0,25, 0,5 y 1 m
const double TUBOS_ENTERRADOS[19][4] = {
    {0.85, 0.90, 0.95, 0.95}, {0.75, 0.85, 0.90, 0.95}, {0.70, 0.80, 0.85, 0.90}, {0.65, 0.80, 0.85, 0.90},
    {0.60, 0.80, 0.80, 0.90}, {0.57, 0.76, 0.80, 0.88}, {0.54, 0.74, 0.78, 0.88}, {0.52, 0.73, 0.77, 0.87},
    {0.49, 0.72, 0.76, 0.86}, {0.47, 0.70, 0.75, 0.86}, {0.45, 0.69, 0.74, 0.85}, {0.44, 0.68, 0.73, 0.85},
    {0.42, 0.68, 0.72, 0.84}, {0.41, 0.67, 0.72, 0.84}, {0.39, 0.66, 0.71, 0.83}, {0.38, 0.65, 0.70, 0.83},
    {0.37, 0.65, 0.70, 0.83}, {0.35, 0.64, 0.69, 0.82}, {0.34, 0.63, 0.68, 0.82}};
// Tubos enterrados en varias capas (Guía técnica Prysmian, apartado K, pto. 2; Guía-BT 19, 2.2.3).
// Filas: tubos en vertical 2…6; columnas: tubos en horizontal 1…6
const double TUBOS_CAPAS[5][6] = {
    {0.87, 0.71, 0.62, 0.57, 0.53, 0.50}, {0.77, 0.62, 0.53, 0.48, 0.45, 0.42}, {0.72, 0.57, 0.48, 0.44, 0.40, 0.38},
    {0.68, 0.53, 0.45, 0.40, 0.37, 0.35}, {0.65, 0.50, 0.42, 0.38, 0.35, 0.32}};
// Profundidad de los conductos enterrados (UNE-HD 60364-5-52; resumen de Miguélez)
const double PROF_M[] = {0.5, 0.6, 0.7, 0.8, 1.0, 1.25, 1.5, 1.75, 2.0, 2.5};
const double PROF_F[] = {1.03, 1.01, 1.00, 0.99, 0.97, 0.96, 0.95, 0.94, 0.93, 0.91};

// ITC-BT-21, tabla 9: diámetro exterior mínimo de los tubos enterrados según la sección y el nº de conductores
// (columnas: hasta 6, 7, 8, 9 y 10 conductores). Más de 10 conductores o secciones distintas: sección interior
// al menos 4 veces la ocupada por los cables.
const double T9_SECCION[] = {1.5, 2.5, 4, 6, 10, 16, 25, 35, 50, 70, 95, 120, 150, 185, 240};
const double T9_TUBO[15][5] = {
    {25, 32, 32, 32, 32}, {32, 32, 40, 40, 40}, {40, 40, 40, 40, 50}, {50, 50, 50, 63, 63}, {63, 63, 63, 75, 75},
    {63, 75, 75, 75, 90}, {90, 90, 90, 110, 110}, {90, 110, 110, 110, 125}, {110, 110, 125, 125, 140},
    {125, 125, 140, 160, 160}, {140, 140, 160, 160, 180}, {160, 160, 180, 180, 200}, {180, 180, 200, 200, 225},
    {180, 200, 225, 225, 250}, {225, 225, 250, 250, 0}};
const double TUBOS_NORMALIZADOS[] = {25, 32, 40, 50, 63, 75, 90, 110, 125, 140, 160, 180, 200, 225, 250};

const double ANCHOS_BANDEJA[] = {60, 100, 150, 200, 300, 400, 500, 600};
const double ALTOS_BANDEJA[] = {60, 100};

int columna(int n, const std::vector<int>& valores) {   // primera columna con valor ≥ n (la última si no hay)
    for (size_t i = 0; i < valores.size(); i++) if (n <= valores[i]) return int(i);
    return int(valores.size()) - 1;
}

double factorProfundidad(double m) {
    const size_t n = std::size(PROF_M);
    if (m <= PROF_M[0]) return PROF_F[0];
    for (size_t i = 1; i < n; i++)
        if (m <= PROF_M[i]) return PROF_F[i - 1] + (PROF_F[i] - PROF_F[i - 1]) * (m - PROF_M[i - 1]) / (PROF_M[i] - PROF_M[i - 1]);
    return PROF_F[n - 1];
}

// ─────────────────────────────────────────────────────────────────────────────
//  Bandejas
// ─────────────────────────────────────────────────────────────────────────────

struct Colocacion { bool ok = false; double ancho = 0, alto = 0; int capas = 1; std::vector<int> bandeja, capa; };

// Reparte los circuitos en «n» bandejas iguales de la gama normalizada, en una capa o (si no cabe) en dos
Colocacion colocar(const std::vector<CircuitoCanal>& cs, int n, double reservaPct) {
    Colocacion col;
    std::vector<size_t> orden(cs.size());
    for (size_t i = 0; i < cs.size(); i++) orden[i] = i;
    std::stable_sort(orden.begin(), orden.end(), [&](size_t a, size_t b) { return cs[a].ancho() > cs[b].ancho(); });
    std::vector<int> bandeja(cs.size(), 0);
    std::vector<double> carga(size_t(std::max(1, n)), 0);
    for (size_t i: orden) {   // los más anchos primero, a la bandeja menos cargada
        size_t t = size_t(std::min_element(carga.begin(), carga.end()) - carga.begin());
        bandeja[i] = int(t);
        carga[t] += cs[i].ancho();
    }
    for (int capas = 1; capas <= 2; capas++) {
        for (double ancho: ANCHOS_BANDEJA) {
            double util = ancho * (1 - std::clamp(reservaPct, 0.0, 90.0) / 100);
            std::vector<int> capa(cs.size(), 0);
            double altoNecesario = 0;
            bool ok = true;
            for (int t = 0; t < std::max(1, n) && ok; t++) {
                double l1 = 0, l2 = 0, d1 = 0, d2 = 0;
                for (size_t i: orden) {
                    if (bandeja[i] != t) continue;
                    double a = cs[i].ancho(), d = *std::max_element(cs[i].diametros.begin(), cs[i].diametros.end());
                    if (l1 + a <= util + 1e-9) { l1 += a; d1 = std::max(d1, d); capa[i] = 0; }
                    else if (capas == 2 && l2 + a <= util + 1e-9) { l2 += a; d2 = std::max(d2, d); capa[i] = 1; }
                    else { ok = false; break; }
                }
                altoNecesario = std::max(altoNecesario, d1 + d2);
            }
            if (!ok) continue;
            double alto = 0;
            for (double h: ALTOS_BANDEJA) if (h + 1e-9 >= altoNecesario) { alto = h; break; }
            if (alto <= 0) continue;
            col.ok = true; col.ancho = ancho; col.alto = alto; col.bandeja = bandeja; col.capa = capa;
            col.capas = 1;
            for (int c: capa) if (c == 1) col.capas = 2;
            return col;
        }
    }
    return col;
}

void dimensionarBandeja(Canalizacion& c) {
    ResultadoCanalizacion& r = c.r;
    int n = std::max(1, c.nBandejas);
    Colocacion col = colocar(r.circuitos, n, c.reservaPct);
    r.bandejasNecesarias = 0;
    for (int k = 1; k <= 8 && !r.bandejasNecesarias; k++)
        if (colocar(r.circuitos, k, c.reservaPct).ok) r.bandejasNecesarias = k;
    if (!col.ok) {
        r.noCabe = true;
        r.anchoMm = ANCHOS_BANDEJA[std::size(ANCHOS_BANDEJA) - 1];
        r.altoMm = ALTOS_BANDEJA[std::size(ALTOS_BANDEJA) - 1];
        r.capas = 2;
        r.avisos.push_back(n == 1 ? "las líneas no caben en una bandeja de " + num(r.anchoMm) + " mm en dos capas: indica cómo disponerlas"
                                  : "las líneas no caben en " + std::to_string(n) + " bandejas de " + num(r.anchoMm) + " mm");
        // Para dibujarlas igualmente: repartidas sin límite de ancho
        col = colocar(r.circuitos, n, -1e6);
        for (size_t i = 0; i < r.circuitos.size(); i++) {
            r.circuitos[i].bandeja = i < col.bandeja.size() ? col.bandeja[i] : 0;
            r.circuitos[i].capa = 0;
        }
    } else {
        r.anchoMm = col.ancho; r.altoMm = col.alto; r.capas = col.capas;
        for (size_t i = 0; i < r.circuitos.size(); i++) { r.circuitos[i].bandeja = col.bandeja[i]; r.circuitos[i].capa = col.capa[i]; }
    }
    if (r.capas == 2 && !r.noCabe) r.avisos.push_back("cables en dos capas: factor de agrupamiento × 0,80");

    // Factor de agrupamiento de cada línea: según el nº de cables o circuitos de su bandeja y el nº de bandejas
    // superpuestas (con bandejas en paralelo cada una se considera aislada)
    int filasBandejas = c.disposicion == "SUPERPUESTAS" ? n : 1;
    if (c.disposicion == "SUPERPUESTAS" && n > 1 && c.distanciaMm < 300)
        r.avisos.push_back("los factores de agrupamiento son para bandejas separadas 300 mm; con menos distancia deberían reducirse");
    if (filasBandejas > 6) r.avisos.push_back("más de 6 bandejas superpuestas: se usa el factor de 6");
    std::set<int> muchos;   // bandejas con más de 9 cables o circuitos
    for (CircuitoCanal& k: r.circuitos) {
        int cuenta = 0;
        for (const CircuitoCanal& o: r.circuitos) if (o.bandeja == k.bandeja) cuenta += o.nParalelo;
        k.metodo = !c.perforada ? "C" : k.unipolar ? "F" : "E";
        int fila = columna(filasBandejas, {1, 2, 3, 6});
        if (!c.perforada) k.fc = CIEGA_C[fila][columna(cuenta, {1, 2, 3, 4, 6, 9})];
        else if (k.unipolar && cuenta <= 3) k.fc = PERFORADA_F[std::min(filasBandejas, 3) - 1][cuenta - 1];
        else k.fc = PERFORADA_E[fila][columna(cuenta, {1, 2, 3, 4, 6, 9})];   // unipolares con más de 3 circuitos: como multiconductores (Guía técnica Prysmian)
        if (r.capas == 2) k.fc *= DOS_CAPAS;
        if (cuenta > 9) muchos.insert(k.bandeja);
    }
    for (int t: muchos)
        r.avisos.push_back("más de 9 cables en la bandeja " + std::to_string(t + 1) + " (la tabla B.52.20 llega a 9): se usa el factor de 9");
}

// ─────────────────────────────────────────────────────────────────────────────
//  Canalización enterrada bajo tubo (un circuito por tubo)
// ─────────────────────────────────────────────────────────────────────────────

double tuboPara(const CircuitoCanal& k, int conductores, double seccion, bool& porArea) {
    porArea = false;
    if (conductores <= 10)
        for (size_t i = 0; i < std::size(T9_SECCION); i++)
            if (std::abs(T9_SECCION[i] - seccion) < 1e-6) {
                double d = T9_TUBO[i][std::max(0, conductores - 6)];
                if (d > 0) return d;
            }
    // Sección interior ≥ 4 veces la ocupada por los cables (se toma el diámetro exterior del tubo)
    porArea = true;
    double suma = 0;
    for (double d: k.diametros) suma += d * d;
    double minimo = 2 * std::sqrt(suma / std::max(1, k.nParalelo));
    for (double d: TUBOS_NORMALIZADOS) if (d + 1e-9 >= minimo) return d;
    return minimo;
}

void dimensionarEnterrada(Canalizacion& c, const std::vector<LineaCanalizable>& lineas) {
    ResultadoCanalizacion& r = c.r;
    int calientes = 0;
    double dMax = 0;
    for (size_t i = 0; i < r.circuitos.size(); i++) {
        CircuitoCanal& k = r.circuitos[i];
        const LineaCanalizable& l = lineas[i];
        int activos = l.fases == "1F+N" ? 2 : l.fases == "3F" ? 3 : 4;
        bool porArea = false;
        double d = tuboPara(k, activos + 1, l.r->seccion, porArea);
        if (d > 250) r.avisos.push_back("la línea " + k.tag + " necesita un tubo de más de 250 mm");
        k.tubos.assign(size_t(k.nParalelo), d);
        k.metodo = "D1";
        calientes += k.nParalelo;
        dMax = std::max(dMax, d);
    }
    if (dMax <= 0) dMax = 110;
    int total = calientes + std::max(0, c.tubosReserva);
    r.porFila = c.tubosPorFila > 0 ? std::min(c.tubosPorFila, std::max(1, total)) : std::max(1, total);
    r.filas = (total + r.porFila - 1) / r.porFila;
    double sep = std::max(0.0, c.separacionTubosM) * 1000;
    r.zanjaAnchoMm = r.porFila * dMax + (r.porFila - 1) * sep + 2 * 50;                  // 50 mm a cada lado
    r.zanjaProfMm = c.profundidadM * 1000 + r.filas * dMax + (r.filas - 1) * sep + 50;   // cama de 50 mm bajo los tubos
    r.fProfundidad = factorProfundidad(c.profundidadM);

    double fc = 1;
    if (r.filas <= 1) {
        if (calientes >= 2) {
            int col = c.separacionTubosM >= 1 - 1e-9 ? 3 : c.separacionTubosM >= 0.5 - 1e-9 ? 2 : c.separacionTubosM >= 0.25 - 1e-9 ? 1 : 0;
            fc = TUBOS_ENTERRADOS[std::min(calientes, 20) - 2][col];
            if (calientes > 20) r.avisos.push_back("más de 20 tubos: se usa el factor de 20");
        }
    } else {
        fc = TUBOS_CAPAS[std::min(r.filas, 6) - 2][std::min(r.porFila, 6) - 1];
        if (r.filas > 6 || r.porFila > 6) r.avisos.push_back("más de 6 tubos por fila o columna: se usa el factor de 6");
    }
    for (CircuitoCanal& k: r.circuitos) k.fc = fc;
}

}   // namespace

double CircuitoCanal::ancho() const {
    double a = 0;
    for (double d: diametros) a += d;
    return a;
}

std::string Canalizacion::descripcionTipo() const {
    if (esBandeja()) return perforada ? "Bandeja perforada" : "Bandeja ciega";
    return bajoVial ? "Enterrada bajo tubo, bajo vial" : "Enterrada bajo tubo, bajo terreno natural";
}

json Canalizacion::toJson() const {
    return {{"tag", tag}, {"nombre", nombre}, {"tipo", tipo}, {"temperatura_c", temperaturaC}, {"perforada", perforada},
            {"reserva_pct", reservaPct}, {"n_bandejas", nBandejas}, {"disposicion", disposicion}, {"distancia_mm", distanciaMm},
            {"bajo_vial", bajoVial}, {"profundidad_m", profundidadM}, {"separacion_tubos_m", separacionTubosM},
            {"tubos_por_fila", tubosPorFila}, {"tubos_reserva", tubosReserva}, {"riesgo_incendio", riesgoIncendio}};
}

Canalizacion Canalizacion::fromJson(const json& j) {
    Canalizacion c;
    c.tag = j.value("tag", ""); c.nombre = j.value("nombre", ""); c.tipo = j.value("tipo", "BANDEJA");
    c.temperaturaC = j.value("temperatura_c", c.esBandeja() ? 40.0 : 25.0);
    c.perforada = j.value("perforada", true); c.reservaPct = j.value("reserva_pct", 30.0);
    c.nBandejas = std::max(1, j.value("n_bandejas", 1)); c.disposicion = j.value("disposicion", "SUPERPUESTAS");
    c.distanciaMm = j.value("distancia_mm", 300.0);
    c.bajoVial = j.value("bajo_vial", false); c.profundidadM = j.value("profundidad_m", c.bajoVial ? 0.8 : 0.6);
    c.separacionTubosM = j.value("separacion_tubos_m", 0.0); c.tubosPorFila = j.value("tubos_por_fila", 0);
    c.tubosReserva = j.value("tubos_reserva", 0);
    c.riesgoIncendio = j.value("riesgo_incendio", false);
    return c;
}

std::map<const Cable*, std::vector<Tramo>> dimensionarCanalizaciones(std::vector<Canalizacion>& cs,
                                                                     const std::vector<LineaCanalizable>& lineas) {
    std::map<const Cable*, std::vector<Tramo>> tramos;
    for (Canalizacion& c: cs) {
        c.r = ResultadoCanalizacion();
        std::vector<LineaCanalizable> suyas;
        for (const LineaCanalizable& l: lineas)
            if (std::find(l.cable->canalizaciones.begin(), l.cable->canalizaciones.end(), c.tag) != l.cable->canalizaciones.end())
                suyas.push_back(l);
        bool sinSeccion = false;
        for (const LineaCanalizable& l: suyas) {
            if (!l.r->calculada) { sinSeccion = true; continue; }
            c.r.circuitos.push_back(circuitoDe(l));
        }
        if (sinSeccion) c.r.avisos.push_back("alguna línea no tiene sección calculada y no se tiene en cuenta");
        std::vector<LineaCanalizable> calculadas;
        for (const LineaCanalizable& l: suyas) if (l.r->calculada) calculadas.push_back(l);
        if (std::any_of(c.r.circuitos.begin(), c.r.circuitos.end(), [](const CircuitoCanal& k) { return k.estimado; }))
            c.r.avisos.push_back("algún diámetro de cable no está en el catálogo y se ha estimado");
        if (c.esBandeja()) { if (!c.r.circuitos.empty()) dimensionarBandeja(c); }
        else dimensionarEnterrada(c, calculadas);
        // Las líneas sin sección todavía se calculan con el método de la canalización (sin agrupamiento)
        for (const LineaCanalizable& l: suyas) {
            Tramo t;
            t.canalizacion = c.tag;
            t.temperatura = c.temperaturaC;
            t.metodo = c.esBandeja() ? (!c.perforada ? "C" : (l.polaridad == "Unipolar" ? "F" : "E")) : "D1";
            if (!c.esBandeja()) t.fExtra = factorProfundidad(c.profundidadM);
            t.riesgoIncendio = c.riesgoIncendio;   // ITC-BT-29, pto. 9.1: intensidad admisible reducida un 15 %
            for (const CircuitoCanal& k: c.r.circuitos) if (k.tag == l.tag) { t.fc = k.fc; t.metodo = k.metodo; }
            tramos[l.cable].push_back(t);
        }
    }
    return tramos;
}

// ─────────────────────────────────────────────────────────────────────────────
//  Dibujo de las secciones transversales
// ─────────────────────────────────────────────────────────────────────────────
// Como un plano de detalle: capas con su trama, rótulos con directriz a la izquierda, cotas (objetos de cota) a la
// derecha y debajo, el título de la sección y una tabla con los resultados.

namespace {

// Generador pseudoaleatorio determinista (el dibujo sale igual cada vez)
struct Azar {
    unsigned s;
    explicit Azar(unsigned semilla) : s(semilla) {}
    double operator()() { s = s * 1103515245u + 12345u; return double((s >> 8) & 0xFFFF) / 65535.0; }
};

// Zonas (tubos) que las tramas dejan libres
struct Hueco { double x, y, r; };
std::vector<Hueco> g_huecos;
bool enHueco(double x, double y, double margen) {
    for (const Hueco& h: g_huecos) if (std::hypot(x - h.x, y - h.y) < h.r + margen) return true;
    return false;
}

// Tramas de los materiales dentro del rectángulo (x0, y0)-(x1, y1); «u»: tamaño de referencia del dibujo
void tramaHormigon(Dibujo& d, double x0, double y0, double x1, double y1, double u, unsigned semilla) {
    Azar r(semilla);
    int n = int((x1 - x0) * (y1 - y0) / (u * u * 9));
    for (int k = 0; k < n; k++) {
        double x = x0 + u + r() * (x1 - x0 - 2 * u), y = y0 + u + r() * (y1 - y0 - 2 * u);
        if (enHueco(x, y, u * 1.2)) continue;
        if (k % 6 == 0) {   // árido: triangulito
            double a = u * (0.55 + 0.35 * r()), g = r() * 2 * M_PI;
            d.polilinea("HORMIGON", {{x + a * std::cos(g), y + a * std::sin(g)}, {x + a * std::cos(g + 2.1), y + a * std::sin(g + 2.1)},
                                     {x + a * std::cos(g + 4.2), y + a * std::sin(g + 4.2)}}, true);
        } else {
            d.circulo("HORMIGON", x, y, u * 0.12);
        }
    }
}

void tramaPuntos(Dibujo& d, const std::string& capa, double x0, double y0, double x1, double y1, double u, double densidad, unsigned semilla) {
    Azar r(semilla);
    int n = int((x1 - x0) * (y1 - y0) / (u * u) * densidad);
    for (int k = 0; k < n; k++) {
        double x = x0 + u * 0.3 + r() * (x1 - x0 - u * 0.6), y = y0 + u * 0.3 + r() * (y1 - y0 - u * 0.6);
        if (!enHueco(x, y, u * 0.5)) d.circulo(capa, x, y, u * 0.12);
    }
}

void tramaTierra(Dibujo& d, double x0, double y0, double x1, double y1, double u, unsigned semilla) {
    Azar r(semilla);
    int n = int((x1 - x0) * (y1 - y0) / (u * u * 14));
    for (int k = 0; k < n; k++) {
        double x = x0 + u + r() * (x1 - x0 - 3 * u), y = y0 + u + r() * (y1 - y0 - 2 * u);
        d.linea("TIERRA", x, y, x + u * 1.2, y + u * 0.5);
    }
}

std::string mm(double v) { return num(v, std::abs(v - std::round(v)) < 1e-6 ? 0 : 1); }

// Colores ACI: aislamiento de los conductores (UNE: marrón, negro y gris las fases; azul el neutro;
// verde-amarillo la protección) y del metal (cobre o aluminio)
const int MARRON = 34, NEGRO = 250, GRIS = 8, AZUL = 5, AMARILLO = 2, VERDE = 3, COBRE = 32, ALUMINIO = 9;

int colorRol(int rol) {
    static const int c[5] = {MARRON, NEGRO, GRIS, AZUL, AMARILLO};
    return rol >= 0 && rol < 5 ? c[rol] : GRIS;
}

// Conductor: aislamiento (circunferencia del color de la fase; el de protección, amarilla y verde) y metal
// (circunferencia color cobre o aluminio). Sin rellenos: sólo el color de la línea.
void conductor(Dibujo& d, double x, double y, double r, int rol, int metal) {
    d.circulo("CABLES", x, y, r, colorRol(rol));
    if (rol == 4) d.circulo("CABLES", x, y, r * 0.86, VERDE);
    d.circulo("CABLES", x, y, r * 0.64, metal);
}

// Cable i de la línea, centrado en (x, y): cubierta del color habitual y sus conductores
void dibujarCable(Dibujo& d, const CircuitoCanal& k, size_t i, double x, double y) {
    double R = k.diametros[i] / 2;
    int metal = k.cobre ? COBRE : ALUMINIO;
    int n = i < k.nucleos.size() ? k.nucleos[i] : 1;
    if (n <= 1) {
        int rol = i < k.roles.size() ? k.roles[i] : 0;
        if (k.sinCubierta) conductor(d, x, y, R, rol, metal);                    // 450/750 V: sólo aislamiento
        else { d.circulo("CABLES", x, y, R, k.colorCubierta); conductor(d, x, y, R * 0.72, rol, metal); }
    } else {
        // Manguera: cubierta y los conductores dentro (fases, neutro y protección con sus colores)
        d.circulo("CABLES", x, y, R, k.colorCubierta);
        std::vector<int> roles;
        int fases = k.monofasico ? 1 : 3;
        for (int f = 0; f < fases; f++) roles.push_back(f);
        if (k.conNeutro) roles.push_back(3);
        if (i < k.conPE.size() && k.conPE[i]) roles.push_back(4);
        while (int(roles.size()) < n) roles.push_back(2);
        roles.resize(size_t(n));
        double ri = R * 0.80;
        double rc = n == 2 ? ri / 2 : ri / (1 + 1 / std::sin(M_PI / n));
        double rho = n == 2 ? rc : rc / std::sin(M_PI / n);
        for (int j = 0; j < n; j++) {
            double a = M_PI / 2 + 2 * M_PI * j / n;
            conductor(d, x + rho * std::cos(a), y + rho * std::sin(a), rc * 0.97, roles[size_t(j)], metal);
        }
    }
}

// Título de la sección (subrayado) y debajo la descripción; devuelve la y por debajo
double titulo(Dibujo& d, const Canalizacion& c, double xc, double y, double h) {
    std::string t = "SECCIÓN " + c.tag;
    double w = Dibujo::anchoTexto(t, h * 1.4);
    d.texto("TEXTOS", t, xc, y, h * 1.4, 1);
    d.linea("TEXTOS", xc - w / 2, y - h * 0.5, xc + w / 2, y - h * 0.5);
    std::string sub = c.nombre.empty() ? c.descripcionTipo() : c.nombre + " · " + c.descripcionTipo();
    d.texto("TEXTOS", sub, xc, y - h * 2.2, h * 0.9, 1);
    return y - h * 3.6;
}

// Tabla de resultados de la canalización; devuelve su ancho
double tablaResultados(Dibujo& d, const Canalizacion& c, double xc, double y, double h) {
    const ResultadoCanalizacion& r = c.r;
    std::vector<std::vector<std::string>> filas;
    for (size_t i = 0; i < r.circuitos.size(); i++) {
        const CircuitoCanal& k = r.circuitos[i];
        std::string diam;
        if (c.esBandeja()) {
            std::vector<double> distintos;
            for (double dc: k.diametros) if (std::find(distintos.begin(), distintos.end(), dc) == distintos.end()) distintos.push_back(dc);
            for (size_t j = 0; j < distintos.size(); j++) diam += (j ? " / " : "") + mm(distintos[j]);
            if (k.estimado) diam += " (est.)";
        } else {
            diam = k.tubos.empty() ? "" : "Ø " + mm(k.tubos.front()) + (k.tubos.size() > 1 ? " (x " + std::to_string(k.tubos.size()) + ")" : "");
        }
        filas.push_back({std::to_string(i + 1), k.tag, k.designacion, k.seccionTxt, diam, k.metodo, num(k.fc, 2)});
    }
    if (!c.esBandeja()) {
        double dRes = 0;
        for (const CircuitoCanal& k: r.circuitos) for (double t: k.tubos) dRes = std::max(dRes, t);
        for (int k = 0; k < c.tubosReserva; k++) filas.push_back({"R", "Reserva", "", "", "Ø " + mm(dRes > 0 ? dRes : 110), "", ""});
    }
    if (filas.empty()) filas.push_back({"", "Sin líneas", "", "", "", "", ""});
    double a = h * 0.85;
    // Anchos de columna según el texto más largo de cada una
    std::vector<std::string> titulos = {"Nº", "LÍNEA", "CABLE", "SECCIÓN [mm²]", c.esBandeja() ? "Ø EXT. [mm]" : "TUBO [mm]", "MÉTODO", "Fc"};
    std::vector<Dibujo::Columna> cols;
    double total = 0;
    for (size_t j = 0; j < titulos.size(); j++) {
        double w = Dibujo::anchoTexto(titulos[j], a);
        for (const auto& f: filas) if (j < f.size()) w = std::max(w, Dibujo::anchoTexto(f[j], a));
        cols.push_back({titulos[j], w + a * 1.6});
        total += w + a * 1.6;
    }
    d.tabla("TABLA", xc - total / 2, y, cols, filas, a);
    return total;
}

Dibujo dibujarBandeja(const Canalizacion& c) {
    Dibujo d;
    d.capa("BANDEJAS", 7); d.capa("CABLES", 250); d.capa("COTAS", 7); d.capa("TEXTOS", 7); d.capa("TABLA", 7);
    const ResultadoCanalizacion& r = c.r;
    int n = std::max(1, c.nBandejas);
    double W = r.anchoMm > 0 ? r.anchoMm : 100, H = r.altoMm > 0 ? r.altoMm : 60;
    if (r.noCabe)   // dibujo orientativo: bandejas tan anchas como haga falta
        for (int t = 0; t < n; t++) {
            double a = 0;
            for (const CircuitoCanal& k: r.circuitos) if (k.bandeja == t) a += k.ancho();
            W = std::max(W, a + 10);
        }
    double h = std::max(W, 150.0) / 26;   // altura de texto
    double e = std::max(1.5, W / 150);    // espesor de la chapa
    bool paralelo = c.disposicion == "PARALELO";
    double xMax = 0;
    for (int t = 0; t < n; t++) {
        double ox = paralelo ? t * (W + c.distanciaMm) : 0, oy = paralelo ? 0 : t * (H + c.distanciaMm);
        // Bandeja: sección en U con el espesor de la chapa y las pestañas
        d.polilinea("BANDEJAS", {{ox - e, oy + H}, {ox - e, oy - e}, {ox + W + e, oy - e}, {ox + W + e, oy + H}, {ox + W - 2 * e, oy + H},
                                 {ox + W - 2 * e, oy + H - e}, {ox + W, oy + H - e}, {ox + W, oy}, {ox, oy}, {ox, oy + H - e},
                                 {ox + 2 * e, oy + H - e}, {ox + 2 * e, oy + H}}, true);
        if (c.perforada)   // perforaciones del fondo
            for (double x = ox + W / 14; x < ox + W - W / 28; x += W / 7) d.solido("BANDEJAS", {{x, oy - e}, {x + W / 28, oy - e}, {x + W / 28, oy}, {x, oy}});
        // Cables: capa inferior apoyada en el fondo y capa superior sobre ella
        double x1 = ox, x2 = ox, d1 = 0;
        for (const CircuitoCanal& k: r.circuitos)
            if (k.bandeja == t && k.capa == 0) for (double dc: k.diametros) d1 = std::max(d1, dc);
        double xCable = ox + W / 2, yCable = oy + H / 2;
        for (size_t i = 0; i < r.circuitos.size(); i++) {
            const CircuitoCanal& k = r.circuitos[i];
            if (k.bandeja != t) continue;
            double& x = k.capa == 0 ? x1 : x2;
            double base = k.capa == 0 ? oy : oy + d1;
            double xi = x;
            for (size_t j = 0; j < k.diametros.size(); j++) {
                double dc = k.diametros[j];
                dibujarCable(d, k, j, x + dc / 2, base + dc / 2);
                x += dc;
            }
            double dmax = *std::max_element(k.diametros.begin(), k.diametros.end());
            d.texto("TEXTOS", std::to_string(i + 1), (xi + x) / 2, base + dmax + h * 0.35, h * 0.75, 1);
            xCable = (xi + x) / 2; yCable = base + dmax / 2;
        }
        // Cotas: ancho (debajo) y alto (a la derecha)
        d.cota("COTAS", ox - e, oy - e, ox + W + e, oy - e, oy - e - h * 2.2, false, mm(W), h * 0.85);
        d.cota("COTAS", ox + W + e, oy - e, ox + W + e, oy + H, ox + W + e + h * 2.2, true, mm(H), h * 0.85);
        if (t == 0) {
            std::string tipo = std::string(c.perforada ? "BANDEJA PERFORADA" : "BANDEJA CIEGA") + " DE " + mm(W) + " x " + mm(H) + " mm";
            double xr = ox - Dibujo::anchoTexto(tipo, h) - h * 6;
            d.rotulo("TEXTOS", {tipo}, xr, oy + H + h * 2.5, h, ox - e, oy + H * 0.6);
            if (!r.circuitos.empty()) d.rotulo("TEXTOS", {"CABLES SEGÚN TABLA"}, xr, oy - h * 1.5, h, xCable, yCable);
        }
        xMax = std::max(xMax, ox + W + e);
    }
    if (n > 1) {
        if (paralelo) d.cota("COTAS", W + e, H, W + c.distanciaMm - e, H, H + h * 2, false, mm(c.distanciaMm), h * 0.85);
        else d.cota("COTAS", W + e, H, W + e, H + c.distanciaMm - e, W + e + h * 5, true, mm(c.distanciaMm), h * 0.85);
    }
    double y = titulo(d, c, xMax / 2, -h * 7, h);
    if (r.noCabe) { d.texto("TEXTOS", "NO CABEN: indica cómo disponerlas (dibujo orientativo)", xMax / 2, y, h * 0.9, 1); y -= h * 2; }
    tablaResultados(d, c, xMax / 2, y - h, h);
    return d;
}

Dibujo dibujarEnterrada(const Canalizacion& c) {
    Dibujo d;
    d.capa("ZANJA", 7); d.capa("ASFALTO", 8); d.capa("HORMIGON", 8); d.capa("ZAHORRA", 30); d.capa("ARENA", 41);
    d.capa("TIERRA", 33); d.capa("CINTA", 2); d.capa("TUBOS", 1); d.capa("CABLES", 250); d.capa("COTAS", 7); d.capa("TEXTOS", 7); d.capa("TABLA", 7);
    const ResultadoCanalizacion& r = c.r;
    double zw = r.zanjaAnchoMm > 0 ? r.zanjaAnchoMm : 300;
    double prof = c.profundidadM * 1000;
    double zp = r.zanjaProfMm > 0 ? r.zanjaProfMm : prof + 160;
    double h = std::max({zw, zp, 400.0}) / 50;   // altura de texto (según el tamaño de la sección)
    double u = std::max({zw, zp, 400.0}) / 110;  // tamaño de las tramas
    // Origen: superficie, borde izquierdo de la zanja; la profundidad hacia abajo (y negativa). Capas desde arriba:
    //  · bajo vial: mezcla bituminosa (60), hormigón HNE-15/B/20 (250), zahorra hasta 100 mm sobre los tubos y
    //    hormigón envolviendo los tubos (100 por encima y 50 de cama)
    //  · bajo terreno natural: tierra de la excavación compactada y arena envolviendo los tubos (100 + 50)
    struct CapaZanja { std::string nombre; double grosor; };
    std::vector<CapaZanja> capas;
    double envolvente = 100;   // relleno sobre los tubos (hormigón o arena)
    if (c.bajoVial) {
        double firme = std::max(0.0, prof - envolvente);
        double asfalto = std::min(60.0, firme), hormigon = std::min(250.0, firme - asfalto);
        capas = {{"ASFALTO", asfalto}, {"HORMIGON", hormigon}, {"ZAHORRA", firme - asfalto - hormigon}, {"ENVOLVENTE", zp - firme}};
    } else {
        capas = {{"TIERRA", std::max(0.0, prof - envolvente)}, {"ENVOLVENTE", zp - std::max(0.0, prof - envolvente)}};
    }
    // Posición de los tubos (antes de las tramas: el interior de los tubos queda sin trama)
    struct TuboPos { double x, y, d; int circuito, grupo; };   // circuito -1: de reserva
    std::vector<TuboPos> tubos;
    double dMax = 0;
    for (const CircuitoCanal& k: r.circuitos) for (double t: k.tubos) dMax = std::max(dMax, t);
    if (dMax <= 0) dMax = 110;
    double sep = std::max(0.0, c.separacionTubosM) * 1000;
    {
        int porFila = std::max(1, r.porFila), k = 0;
        auto poner = [&](double dt, int circ, int grupo) {
            int fila = k / porFila, col = k % porFila;
            tubos.push_back({50 + dMax / 2 + col * (dMax + sep), -(prof + dMax / 2 + fila * (dMax + sep)), dt, circ, grupo});
            k++;
        };
        for (size_t i = 0; i < r.circuitos.size(); i++)
            for (size_t g = 0; g < r.circuitos[i].tubos.size(); g++) poner(r.circuitos[i].tubos[g], int(i), int(g));
        for (int n = 0; n < c.tubosReserva; n++) poner(dMax, -1, 0);
    }
    g_huecos.clear();
    for (const TuboPos& t: tubos) g_huecos.push_back({t.x, t.y, t.d / 2});

    double y = 0;
    std::vector<double> limites = {0};   // profundidad de los límites entre capas (desde la superficie)
    std::map<std::string, std::pair<double, double>> zona;   // capa → (y superior, y inferior)
    bool primera = true;
    for (const CapaZanja& k: capas) {
        if (k.grosor <= 0.5) continue;
        double y0 = y, y1 = y - k.grosor;
        zona[k.nombre] = {y0, y1};
        if (k.nombre == "ASFALTO") d.solido("ASFALTO", {{0, y1}, {zw, y1}, {zw, y0}, {0, y0}});
        else if (k.nombre == "HORMIGON") tramaHormigon(d, 0, y1, zw, y0, u, 11);
        else if (k.nombre == "ZAHORRA") tramaPuntos(d, "ZAHORRA", 0, y1, zw, y0, u, 0.9, 23);
        else if (k.nombre == "TIERRA") tramaTierra(d, 0, y1, zw, y0, u, 37);
        else if (c.bajoVial) tramaHormigon(d, 0, y1, zw, y0, u, 41);
        else tramaPuntos(d, "ARENA", 0, y1, zw, y0, u, 0.35, 53);
        if (!primera) d.linea("ZANJA", 0, y0, zw, y0);
        primera = false;
        y = y1;
        limites.push_back(-y1);
    }
    d.rectangulo("ZANJA", 0, -zp, zw, 0);
    // Cinta de señalización: 100 mm por debajo del comienzo del relleno (zahorra o tierra)
    double yCinta = 0;
    {
        auto it = zona.find(c.bajoVial ? "ZAHORRA" : "TIERRA");
        if (it != zona.end() && it->second.first - it->second.second > 150) {
            yCinta = it->second.first - 100;
            double w = zw * 0.16, hc = std::max(4.0, u * 2);
            d.solido("CINTA", {{zw * 0.38, yCinta - hc / 2}, {zw * 0.38 + w, yCinta - hc / 2}, {zw * 0.38 + w, yCinta + hc / 2}, {zw * 0.38, yCinta + hc / 2}});
            d.rectangulo("ZANJA", zw * 0.38, yCinta - hc / 2, zw * 0.38 + w, yCinta + hc / 2);
        }
    }
    // Tubos de polietileno (PEAD) con su pared, y los cables de su circuito dentro
    for (const TuboPos& t: tubos) {
        d.circulo("TUBOS", t.x, t.y, t.d / 2);
        d.circulo("TUBOS", t.x, t.y, t.d / 2 * 0.86);
        double ri = t.d / 2 * 0.86;
        if (t.circuito < 0) { d.texto("TEXTOS", "R", t.x, t.y, std::min(h * 0.7, t.d * 0.3), 1, 0, 2); continue; }
        const CircuitoCanal& k = r.circuitos[size_t(t.circuito)];
        std::vector<size_t> suyos;
        for (size_t j = 0; j < k.diametros.size(); j++) if (k.grupos[j] == t.grupo) suyos.push_back(j);
        double dmax = 0;
        for (size_t j: suyos) dmax = std::max(dmax, k.diametros[j]);
        size_t n = suyos.size();
        double alto = std::min(h * 0.7, std::max(t.d * 0.3, h * 0.4));
        d.texto("TEXTOS", std::to_string(t.circuito + 1), t.x, t.y + t.d / 2 + alto * 0.35, alto, 1);   // nº, encima del tubo
        if (n <= 2) {   // apoyados en el fondo del tubo
            double ancho = 0;
            for (size_t j: suyos) ancho += k.diametros[j];
            double x = t.x - ancho / 2;
            for (size_t j: suyos) {
                double dc = k.diametros[j];
                dibujarCable(d, k, j, x + dc / 2, t.y - ri + dc / 2 + 0.3);
                x += dc;
            }
        } else {        // en corona
            double rho = std::max(dmax / 2 / std::sin(M_PI / double(n)), 0.0);
            rho = std::min(rho, ri - dmax / 2);
            for (size_t m = 0; m < n; m++) {
                double a = -M_PI / 2 + 2 * M_PI * double(m) / double(n);
                dibujarCable(d, k, suyos[m], t.x + rho * std::cos(a), t.y + rho * std::sin(a));
            }
        }
    }
    g_huecos.clear();
    double xTubo = zw / 2, yTubo = -prof;
    if (!tubos.empty()) { xTubo = tubos[0].x - tubos[0].d / 2 * 0.7; yTubo = tubos[0].y - tubos[0].d / 2 * 0.7; }
    // Rótulos con directriz, en una columna a la izquierda: cada uno lo más cerca posible de la altura de lo que
    // señala y sin solaparse con el anterior
    struct Rotulo { std::vector<std::string> lineas; double px, py; };
    std::vector<Rotulo> rotulos;
    auto centro = [&](const std::string& nm) { auto z = zona[nm]; return (z.first + z.second) / 2; };
    if (c.bajoVial) {
        if (zona.count("ASFALTO")) rotulos.push_back({{"MEZCLA BITUMINOSA EN CALIENTE"}, zw * 0.2, centro("ASFALTO")});
        if (zona.count("HORMIGON")) rotulos.push_back({{"HORMIGÓN DE LIMPIEZA", "HNE-15/B/20"}, zw * 0.15, centro("HORMIGON")});
        if (zona.count("ZAHORRA")) rotulos.push_back({{"ZAHORRA RECICLADA", "COMPACTADA AL 95 % PM"}, zw * 0.12, centro("ZAHORRA")});
    } else if (zona.count("TIERRA")) {
        rotulos.push_back({{"TIERRA DE LA EXCAVACIÓN", "COMPACTADA"}, zw * 0.12, centro("TIERRA")});
    }
    if (yCinta < 0) rotulos.push_back({{"CINTA DE SEÑALIZACIÓN"}, zw * 0.38, yCinta});
    if (c.bajoVial) rotulos.push_back({{"HORMIGÓN DE LIMPIEZA", "HNE-15/B/20"}, zw * 0.06, -prof + envolvente * 0.6});
    else rotulos.push_back({{"ARENA DE RÍO"}, zw * 0.06, -prof + envolvente * 0.6});
    {
        std::map<double, int> cuenta;
        for (const TuboPos& t: tubos) cuenta[t.d]++;
        std::string lista;
        for (auto& [dt, nt]: cuenta) lista += (lista.empty() ? "" : " + ") + std::to_string(nt) + " x Ø " + mm(dt) + " mm";
        rotulos.push_back({{"TUBO DE POLIETILENO DE ALTA", "DENSIDAD (PEAD) PARA BAJA TENSIÓN", lista}, xTubo, yTubo});
    }
    std::sort(rotulos.begin(), rotulos.end(), [](const Rotulo& a, const Rotulo& b) { return a.py > b.py; });
    double anchoRotulos = 0;
    for (const Rotulo& ro: rotulos) for (const std::string& l: ro.lineas) anchoRotulos = std::max(anchoRotulos, Dibujo::anchoTexto(l, h));
    double xr = -anchoRotulos - std::max(zw * 0.25, h * 8);
    double limite = h * 3;   // borde inferior del rótulo anterior
    for (const Rotulo& ro: rotulos) {
        double alto = double(ro.lineas.size() - 1) * h * 1.7 + h;
        double arriba = std::min(ro.py + alto / 2, limite - h * 1.2);
        double base = arriba - alto;   // línea base de la última línea
        d.rotulo("TEXTOS", ro.lineas, xr, base, h, ro.px, ro.py);
        limite = base - h * 0.6;
    }
    // Cotas a la derecha: grosor de cada capa (y de la fila de tubos), profundidad hasta los tubos y total
    double xc1 = zw + h * 2, xc2 = zw + h * 4.6, xc3 = zw + h * 7.2;
    std::vector<double> cadena = limites;
    double fondoTubos = prof + std::max(1, r.filas) * dMax + (std::max(1, r.filas) - 1) * sep;
    cadena.push_back(prof);
    cadena.push_back(fondoTubos);
    cadena.push_back(zp);
    std::sort(cadena.begin(), cadena.end());
    cadena.erase(std::unique(cadena.begin(), cadena.end(), [](double a, double b) { return std::abs(a - b) < 0.5; }), cadena.end());
    for (size_t k = 1; k < cadena.size(); k++)
        d.cota("COTAS", zw, -cadena[k - 1], zw, -cadena[k], xc1, true, mm(cadena[k] - cadena[k - 1]), h * 0.85);
    d.cota("COTAS", zw, 0, zw, -prof, xc2, true, mm(prof), h * 0.85);
    d.cota("COTAS", zw, 0, zw, -zp, xc3, true, mm(zp), h * 0.85);
    // Cotas debajo: márgenes laterales y ancho de la zanja
    d.cota("COTAS", 0, -zp, 50, -zp, -zp - h * 2, false, "≥ 50", h * 0.85);
    d.cota("COTAS", zw - 50, -zp, zw, -zp, -zp - h * 2, false, "≥ 50", h * 0.85);
    d.cota("COTAS", 0, -zp, zw, -zp, -zp - h * 4.4, false, mm(zw), h * 0.85);
    double yt = titulo(d, c, zw / 2, -zp - h * 8, h);
    tablaResultados(d, c, zw / 2, yt - h, h);
    return d;
}

}   // namespace

Dibujo dibujarCanalizacion(const Canalizacion& c) { return c.esBandeja() ? dibujarBandeja(c) : dibujarEnterrada(c); }

Dibujo dibujarCanalizaciones(const std::vector<Canalizacion>& cs) {
    Dibujo todo;
    double x = 0;
    for (const Canalizacion& c: cs) {
        Dibujo d = dibujarCanalizacion(c);
        double x0, y0, x1, y1;
        if (!d.extension(x0, y0, x1, y1)) continue;
        todo.anadir(d, x - x0, -y1);   // alineadas por arriba
        x += (x1 - x0) + std::max(200.0, (x1 - x0) * 0.15);
    }
    return todo;
}

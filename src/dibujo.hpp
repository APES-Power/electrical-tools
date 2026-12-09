#pragma once

// Dibujo vectorial sencillo (en mm, eje Y hacia arriba) que se puede pintar en pantalla con cairo y exportar
// a DXF (R12) o a DWG (convirtiendo el DXF con ODA File Converter o LibreDWG, si están instalados).
// Todos los textos van en Arial. Las cotas se exportan como objetos de cota (DIMENSION) del DXF.

#include <functional>
#include <string>
#include <vector>

#include <cairo.h>

struct Dibujo {
    struct Capa { std::string nombre; int color; };   // color ACI de AutoCAD
    struct Elemento {
        enum Tipo { Linea, Polilinea, Circulo, Texto, Solido, Cota, Disco } tipo = Linea;
        std::string capa;
        std::vector<std::pair<double, double>> puntos;   // Linea: 2; Polilinea: n; Solido: 3 o 4; Circulo/Texto: 1;
                                                         // Cota: los dos puntos medidos y un punto de la línea de cota
        double radio = 0;
        double radioInterior = 0;   // disco: 0 = círculo relleno; si no, corona (anillo)
        int color = 256;            // color ACI propio (256 = el de la capa)
        bool cerrada = false;
        std::string texto;
        double alto = 2.5;      // altura del texto
        int alH = 0;            // texto: 0 izquierda, 1 centro, 2 derecha
        int alV = 0;            // texto: 0 línea base, 2 centrado en vertical
        double giro = 0;        // texto: grados en sentido antihorario
        bool vertical = false;  // cota vertical (si no, horizontal)
    };
    std::vector<Capa> capas;
    std::vector<Elemento> elementos;

    void capa(const std::string& nombre, int color);
    void linea(const std::string& capa, double x1, double y1, double x2, double y2);
    void polilinea(const std::string& capa, std::vector<std::pair<double, double>> pts, bool cerrada);
    void rectangulo(const std::string& capa, double x0, double y0, double x1, double y1);
    void solido(const std::string& capa, std::vector<std::pair<double, double>> pts);   // relleno macizo (3 o 4 vértices)
    void circulo(const std::string& capa, double x, double y, double r, int color = 256);   // color ACI (256 = el de la capa)
    // Círculo relleno (o corona, con radio interior > 0) del color ACI indicado
    void disco(const std::string& capa, double x, double y, double r, int color, double rInterior = 0);
    void texto(const std::string& capa, const std::string& t, double x, double y, double alto, int alH = 0, double giro = 0, int alV = 0);
    // Cota lineal entre (x1, y1) y (x2, y2); horizontal: la línea de cota a la altura «pos»; vertical: en x = «pos»
    void cota(const std::string& capa, double x1, double y1, double x2, double y2, double pos, bool vertical,
              const std::string& texto, double alto);
    // Rótulo con directriz: líneas de texto (la última subrayada) que empiezan en (x, y) y una flecha a (px, py)
    void rotulo(const std::string& capa, const std::vector<std::string>& lineas, double x, double y, double alto, double px, double py);
    // Tabla: columnas (título y ancho) y filas de texto; (x, y) esquina superior izquierda
    struct Columna { std::string titulo; double ancho; };
    double tabla(const std::string& capa, double x, double y, const std::vector<Columna>& cols,
                 const std::vector<std::vector<std::string>>& filas, double alto);   // devuelve la altura
    // Copia otro dibujo desplazado
    void anadir(const Dibujo& otro, double dx, double dy);

    static double anchoTexto(const std::string& t, double alto);   // ancho aproximado en Arial
    bool extension(double& x0, double& y0, double& x1, double& y1) const;
    // Pinta el dibujo encajado en el rectángulo (ancho × alto) de cairo, con un margen
    void pintar(cairo_t* cr, double ancho, double alto, double margen, double rgbFondo[3], double rgbTinta[3]) const;
    bool exportarDXF(const std::string& ruta, std::string& error) const;
};

// Exporta a DWG: escribe el DXF con «escribirDxf» en una carpeta temporal y lo convierte. Si no hay conversor,
// guarda el DXF junto a la ruta pedida y lo explica en «error» (devuelve false).
bool exportarDWG(const std::function<bool(const std::string& rutaDxf, std::string& error)>& escribirDxf,
                 const std::string& ruta, std::string& error);

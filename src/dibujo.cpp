#include "dibujo.hpp"

#include <glib.h>
#include <pango/pangocairo.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <locale>
#include <sstream>

namespace {

Dibujo::Elemento elemento(Dibujo::Elemento::Tipo t, const std::string& capa, std::vector<std::pair<double, double>> pts) {
    Dibujo::Elemento e;
    e.tipo = t; e.capa = capa; e.puntos = std::move(pts);
    return e;
}

// Geometría de una cota: líneas de referencia y de cota, flechas y posición del texto
struct GeomCota {
    std::vector<std::array<double, 4>> lineas;
    std::vector<std::array<double, 6>> flechas;   // triángulos rellenos
    double tx = 0, ty = 0, giro = 0;              // centro del texto
};

GeomCota geometriaCota(const Dibujo::Elemento& e) {
    GeomCota g;
    double h = e.alto, a = h * 0.8, w = a * 0.28, sep = h * 0.4, sobra = h * 0.6;
    // Se trabaja en coordenadas (u, v): u a lo largo de la cota, v perpendicular; se deshace al final
    auto [x1, y1] = e.puntos[0];
    auto [x2, y2] = e.puntos[1];
    double pos = e.vertical ? e.puntos[2].first : e.puntos[2].second;
    double u1 = e.vertical ? y1 : x1, v1 = e.vertical ? x1 : y1;
    double u2 = e.vertical ? y2 : x2, v2 = e.vertical ? x2 : y2;
    auto xy = [&](double u, double v) { return e.vertical ? std::pair<double, double>{v, u} : std::pair<double, double>{u, v}; };
    auto lin = [&](double ua, double va, double ub, double vb) {
        auto [ax, ay] = xy(ua, va);
        auto [bx, by] = xy(ub, vb);
        g.lineas.push_back({ax, ay, bx, by});
    };
    auto flecha = [&](double uPunta, double dir) {   // dir: +1 la flecha apunta hacia +u
        auto [px, py] = xy(uPunta, pos);
        auto [bx1, by1] = xy(uPunta - dir * a, pos + w);
        auto [bx2, by2] = xy(uPunta - dir * a, pos - w);
        g.flechas.push_back({px, py, bx1, by1, bx2, by2});
    };
    for (auto [u, v]: {std::pair<double, double>{u1, v1}, {u2, v2}}) {   // líneas de referencia
        double s = pos >= v ? 1 : -1;
        if (std::abs(pos - v) > sep) lin(u, v + s * sep, u, pos + s * sobra);
        else lin(u, pos - sobra, u, pos + sobra);
    }
    double ua = std::min(u1, u2), ub = std::max(u1, u2);
    bool dentro = ub - ua >= 2.6 * a;
    if (dentro) {
        lin(ua, pos, ub, pos);
        flecha(ua, -1); flecha(ub, +1);
    } else {   // poco espacio: flechas por fuera, apuntando hacia dentro
        lin(ua - 2 * a, pos, ub + 2 * a, pos);
        flecha(ua, +1); flecha(ub, -1);
    }
    // Texto encima de la línea de cota (a su izquierda en las verticales, girado 90°)
    double um = (ua + ub) / 2, vt = pos + (e.vertical ? -1 : 1) * (h * 0.35 + h / 2);
    auto [tx, ty] = xy(um, vt);
    g.tx = tx; g.ty = ty; g.giro = e.vertical ? 90 : 0;
    return g;
}

// Colores ACI aproximados (para la vista previa); el 7 es el color de la tinta
void colorAci(int aci, const double tinta[3], double rgb[3]) {
    struct C { int aci; double r, g, b; };
    static const C tabla[] = {{1, 0.90, 0.10, 0.10}, {2, 0.95, 0.80, 0.05}, {3, 0.10, 0.62, 0.22}, {4, 0.0, 0.62, 0.70},
                              {5, 0.15, 0.35, 0.85}, {6, 0.80, 0.10, 0.80}, {8, 0.45, 0.45, 0.45}, {9, 0.75, 0.75, 0.75},
                              {30, 1.0, 0.50, 0.0}, {32, 0.80, 0.45, 0.20}, {33, 0.55, 0.35, 0.15}, {34, 0.50, 0.28, 0.08},
                              {41, 0.80, 0.68, 0.38}, {250, 0.18, 0.18, 0.18}};
    for (const C& c: tabla) if (c.aci == aci) { rgb[0] = c.r; rgb[1] = c.g; rgb[2] = c.b; return; }
    rgb[0] = tinta[0]; rgb[1] = tinta[1]; rgb[2] = tinta[2];
}

}   // namespace

void Dibujo::capa(const std::string& nombre, int color) {
    for (const Capa& c: capas) if (c.nombre == nombre) return;
    capas.push_back({nombre, color});
}

void Dibujo::linea(const std::string& c, double x1, double y1, double x2, double y2) {
    elementos.push_back(elemento(Elemento::Linea, c, {{x1, y1}, {x2, y2}}));
}

void Dibujo::polilinea(const std::string& c, std::vector<std::pair<double, double>> pts, bool cerrada) {
    Elemento e = elemento(Elemento::Polilinea, c, std::move(pts));
    e.cerrada = cerrada;
    elementos.push_back(e);
}

void Dibujo::rectangulo(const std::string& c, double x0, double y0, double x1, double y1) {
    polilinea(c, {{x0, y0}, {x1, y0}, {x1, y1}, {x0, y1}}, true);
}

void Dibujo::solido(const std::string& c, std::vector<std::pair<double, double>> pts) {
    elementos.push_back(elemento(Elemento::Solido, c, std::move(pts)));
}

void Dibujo::circulo(const std::string& c, double x, double y, double r, int color) {
    Elemento e = elemento(Elemento::Circulo, c, {{x, y}});
    e.radio = r; e.color = color;
    elementos.push_back(e);
}

void Dibujo::disco(const std::string& c, double x, double y, double r, int color, double rInterior) {
    Elemento e = elemento(Elemento::Disco, c, {{x, y}});
    e.radio = r; e.radioInterior = std::clamp(rInterior, 0.0, r); e.color = color;
    elementos.push_back(e);
}

void Dibujo::texto(const std::string& c, const std::string& t, double x, double y, double alto, int alH, double giro, int alV) {
    Elemento e = elemento(Elemento::Texto, c, {{x, y}});
    e.texto = t; e.alto = alto; e.alH = alH; e.giro = giro; e.alV = alV;
    elementos.push_back(e);
}

void Dibujo::cota(const std::string& c, double x1, double y1, double x2, double y2, double pos, bool vertical,
                  const std::string& t, double alto) {
    Elemento e = elemento(Elemento::Cota, c, {{x1, y1}, {x2, y2}, {vertical ? pos : x2, vertical ? y2 : pos}});
    e.vertical = vertical; e.texto = t; e.alto = alto;
    elementos.push_back(e);
}

double Dibujo::anchoTexto(const std::string& t, double alto) {
    double a = 0;
    for (const char* p = t.c_str(); *p; p = g_utf8_next_char(p)) {
        gunichar c = g_utf8_get_char(p);
        if (c == ' ') a += 0.39;
        else if (g_unichar_isupper(c)) a += 0.93;
        else if (g_unichar_isdigit(c)) a += 0.78;
        else if (c == '.' || c == ',' || c == '(' || c == ')' || c == '/' || c == '-') a += 0.40;
        else a += 0.72;
    }
    return a * alto;
}

void Dibujo::rotulo(const std::string& c, const std::vector<std::string>& lineas, double x, double y, double alto, double px, double py) {
    double ancho = 0;
    for (const std::string& l: lineas) ancho = std::max(ancho, anchoTexto(l, alto));
    for (size_t i = 0; i < lineas.size(); i++)
        texto(c, lineas[i], x, y + double(lineas.size() - 1 - i) * alto * 1.7, alto, 0);
    double ys = y - alto * 0.45;
    linea(c, x, ys, x + ancho, ys);
    double xs = px >= x + ancho / 2 ? x + ancho : x;   // la directriz sale del extremo del subrayado más cercano
    linea(c, xs, ys, px, py);
    double ang = std::atan2(py - ys, px - xs), a = alto * 0.9, w = a * 0.28;
    double bx = px - a * std::cos(ang), by = py - a * std::sin(ang);
    solido(c, {{px, py}, {bx + w * std::sin(ang), by - w * std::cos(ang)}, {bx - w * std::sin(ang), by + w * std::cos(ang)}});
}

double Dibujo::tabla(const std::string& c, double x, double y, const std::vector<Columna>& cols,
                     const std::vector<std::vector<std::string>>& filas, double alto) {
    double hCab = alto * 2.4, hFila = alto * 2.0, total = 0;
    for (const Columna& k: cols) total += k.ancho;
    double alturaTabla = hCab + hFila * double(filas.size());
    rectangulo(c, x, y - alturaTabla, x + total, y);
    linea(c, x, y - hCab, x + total, y - hCab);
    for (size_t i = 1; i < filas.size(); i++) linea(c, x, y - hCab - hFila * double(i), x + total, y - hCab - hFila * double(i));
    double cx = x;
    for (size_t j = 0; j < cols.size(); j++) {
        if (j) linea(c, cx, y, cx, y - alturaTabla);
        texto(c, cols[j].titulo, cx + cols[j].ancho / 2, y - hCab / 2, alto, 1, 0, 2);
        for (size_t i = 0; i < filas.size(); i++) {
            if (j >= filas[i].size()) continue;
            double yc = y - hCab - hFila * (double(i) + 0.5);
            if (j == 0) texto(c, filas[i][j], cx + cols[j].ancho / 2, yc, alto, 1, 0, 2);
            else texto(c, filas[i][j], cx + alto * 0.6, yc, alto, 0, 0, 2);
        }
        cx += cols[j].ancho;
    }
    return alturaTabla;
}

void Dibujo::anadir(const Dibujo& otro, double dx, double dy) {
    for (const Capa& c: otro.capas) capa(c.nombre, c.color);
    for (Elemento e: otro.elementos) {
        for (auto& p: e.puntos) { p.first += dx; p.second += dy; }
        elementos.push_back(e);
    }
}

bool Dibujo::extension(double& x0, double& y0, double& x1, double& y1) const {
    bool hay = false;
    auto ampliar = [&](double x, double y) {
        if (!hay) { x0 = x1 = x; y0 = y1 = y; hay = true; return; }
        x0 = std::min(x0, x); x1 = std::max(x1, x); y0 = std::min(y0, y); y1 = std::max(y1, y);
    };
    auto ampliarTexto = [&](const std::string& t, double x, double y, double alto, int alH, int alV, double giro) {
        double w = anchoTexto(t, alto);
        double ix = alH == 0 ? 0 : alH == 1 ? -w / 2 : -w, iy = alV == 2 ? -alto / 2 : 0;
        double ca = std::cos(giro * M_PI / 180), sa = std::sin(giro * M_PI / 180);
        for (auto [u, v]: {std::pair<double, double>{ix, iy}, {ix + w, iy}, {ix, iy + alto}, {ix + w, iy + alto}})
            ampliar(x + u * ca - v * sa, y + u * sa + v * ca);
    };
    for (const Elemento& e: elementos) {
        if (e.tipo == Elemento::Circulo || e.tipo == Elemento::Disco) {
            ampliar(e.puntos[0].first - e.radio, e.puntos[0].second - e.radio);
            ampliar(e.puntos[0].first + e.radio, e.puntos[0].second + e.radio);
        } else if (e.tipo == Elemento::Texto) {
            ampliarTexto(e.texto, e.puntos[0].first, e.puntos[0].second, e.alto, e.alH, e.alV, e.giro);
        } else if (e.tipo == Elemento::Cota) {
            GeomCota g = geometriaCota(e);
            for (auto& l: g.lineas) { ampliar(l[0], l[1]); ampliar(l[2], l[3]); }
            ampliarTexto(e.texto, g.tx, g.ty, e.alto, 1, 2, g.giro);
        } else {
            for (auto [x, y]: e.puntos) ampliar(x, y);
        }
    }
    return hay;
}

void Dibujo::pintar(cairo_t* cr, double ancho, double alto, double margen, double fondo[3], double tinta[3]) const {
    cairo_set_source_rgb(cr, fondo[0], fondo[1], fondo[2]);
    cairo_paint(cr);
    double x0, y0, x1, y1;
    if (!extension(x0, y0, x1, y1)) return;
    double w = std::max(x1 - x0, 1.0), h = std::max(y1 - y0, 1.0);
    double esc = std::min((ancho - 2 * margen) / w, (alto - 2 * margen) / h);
    if (esc <= 0) return;
    double ox = (ancho - w * esc) / 2, oy = (alto - h * esc) / 2;
    auto X = [&](double x) { return ox + (x - x0) * esc; };
    auto Y = [&](double y) { return oy + (y1 - y) * esc; };   // el eje Y del dibujo va hacia arriba
    auto color = [&](const std::string& capa, int propio = 256) {
        int aci = 7;
        for (const Capa& c: capas) if (c.nombre == capa) aci = c.color;
        if (propio != 256) aci = propio;
        double rgb[3];
        colorAci(aci, tinta, rgb);
        cairo_set_source_rgb(cr, rgb[0], rgb[1], rgb[2]);
    };
    auto pintarTexto = [&](const std::string& t, double x, double y, double altoT, int alH, int alV, double giro) {
        double px = altoT * esc / 0.716;   // tamaño de letra para que la mayúscula mida «altoT» (Arial)
        if (px < 3.5) return;              // demasiado pequeño para leerse
        PangoLayout* l = pango_cairo_create_layout(cr);
        PangoFontDescription* fd = pango_font_description_from_string("Arial, Liberation Sans, Sans");
        pango_font_description_set_absolute_size(fd, px * PANGO_SCALE);
        pango_layout_set_font_description(l, fd);
        pango_font_description_free(fd);
        pango_layout_set_text(l, t.c_str(), -1);
        int tw, th;
        pango_layout_get_pixel_size(l, &tw, &th);
        double base = pango_layout_get_baseline(l) / double(PANGO_SCALE);
        double dx = alH == 0 ? 0 : alH == 1 ? -tw / 2.0 : -tw;
        double dy = alV == 2 ? -base + altoT * esc / 2 : -base;   // desde la esquina superior de la caja de texto
        cairo_save(cr);
        cairo_translate(cr, X(x), Y(y));
        cairo_rotate(cr, -giro * M_PI / 180);
        cairo_move_to(cr, dx, dy);
        pango_cairo_show_layout(cr, l);
        cairo_restore(cr);
        g_object_unref(l);
    };

    cairo_set_line_width(cr, 1.0);
    cairo_set_line_join(cr, CAIRO_LINE_JOIN_ROUND);
    for (const Elemento& e: elementos) {
        color(e.capa, e.color);
        switch (e.tipo) {
            case Elemento::Linea: case Elemento::Polilinea:
                cairo_move_to(cr, X(e.puntos[0].first), Y(e.puntos[0].second));
                for (size_t i = 1; i < e.puntos.size(); i++) cairo_line_to(cr, X(e.puntos[i].first), Y(e.puntos[i].second));
                if (e.cerrada) cairo_close_path(cr);
                cairo_stroke(cr);
                break;
            case Elemento::Solido:
                cairo_move_to(cr, X(e.puntos[0].first), Y(e.puntos[0].second));
                for (size_t i = 1; i < e.puntos.size(); i++) cairo_line_to(cr, X(e.puntos[i].first), Y(e.puntos[i].second));
                cairo_close_path(cr);
                cairo_fill(cr);
                break;
            case Elemento::Circulo:
                cairo_new_sub_path(cr);
                cairo_arc(cr, X(e.puntos[0].first), Y(e.puntos[0].second), std::max(0.4, e.radio * esc), 0, 2 * M_PI);
                cairo_stroke(cr);
                break;
            case Elemento::Disco:
                cairo_save(cr);
                cairo_set_fill_rule(cr, CAIRO_FILL_RULE_EVEN_ODD);
                cairo_new_sub_path(cr);
                cairo_arc(cr, X(e.puntos[0].first), Y(e.puntos[0].second), e.radio * esc, 0, 2 * M_PI);
                if (e.radioInterior > 0) {
                    cairo_new_sub_path(cr);
                    cairo_arc(cr, X(e.puntos[0].first), Y(e.puntos[0].second), e.radioInterior * esc, 0, 2 * M_PI);
                }
                cairo_fill(cr);
                cairo_restore(cr);
                break;
            case Elemento::Texto:
                pintarTexto(e.texto, e.puntos[0].first, e.puntos[0].second, e.alto, e.alH, e.alV, e.giro);
                break;
            case Elemento::Cota: {
                GeomCota g = geometriaCota(e);
                for (auto& l: g.lineas) { cairo_move_to(cr, X(l[0]), Y(l[1])); cairo_line_to(cr, X(l[2]), Y(l[3])); cairo_stroke(cr); }
                for (auto& f: g.flechas) {
                    cairo_move_to(cr, X(f[0]), Y(f[1])); cairo_line_to(cr, X(f[2]), Y(f[3])); cairo_line_to(cr, X(f[4]), Y(f[5]));
                    cairo_close_path(cr);
                    cairo_fill(cr);
                }
                pintarTexto(e.texto, g.tx, g.ty, e.alto, 1, 2, g.giro);
                break;
            }
        }
    }
}

namespace {

// Escritor de DXF ASCII R12 (AC1009)
struct Dxf {
    std::ostringstream o;
    Dxf() { o.imbue(std::locale::classic()); o.precision(10); }
    void g(int codigo, const std::string& v) { o << codigo << "\n" << v << "\n"; }
    void g(int codigo, double v) { o << codigo << "\n" << v << "\n"; }
    void gi(int codigo, int v) { o << codigo << "\n" << v << "\n"; }
    void p(int codigo, double x, double y) { g(codigo, x); g(codigo + 10, y); g(codigo + 20, 0.0); }
    // Texto en Windows-1252 (declarado en $DWGCODEPAGE); lo que no existe en ella se escribe como \U+XXXX
    static std::string texto(const std::string& s) {
        std::string r;
        for (const char* q = s.c_str(); *q; q = g_utf8_next_char(q)) {
            gunichar c = g_utf8_get_char(q);
            if (c < 128) { r.push_back(char(c)); continue; }
            char u[8] = {0};
            int n = g_unichar_to_utf8(c, u);
            gsize leidos = 0, escritos = 0;
            gchar* cp = g_convert(u, n, "WINDOWS-1252", "UTF-8", &leidos, &escritos, nullptr);
            if (cp && escritos == 1) r.push_back(cp[0]);
            else { char b[16]; std::snprintf(b, sizeof b, "\\U+%04X", unsigned(c)); r += b; }
            g_free(cp);
        }
        return r;
    }
    void linea(const std::string& capa, double x1, double y1, double x2, double y2) {
        g(0, "LINE"); g(8, capa); p(10, x1, y1); p(11, x2, y2);
    }
    void solido(const std::string& capa, const std::vector<std::pair<double, double>>& v) {
        // SOLID: el orden de los vértices es 1-2-4-3; con 3 vértices se repite el último
        auto q = v;
        if (q.size() == 3) q.push_back(q[2]);
        else if (q.size() == 4) std::swap(q[2], q[3]);
        if (q.size() != 4) return;
        g(0, "SOLID"); g(8, capa);
        for (int i = 0; i < 4; i++) p(10 + i, q[size_t(i)].first, q[size_t(i)].second);
    }
    void texto(const std::string& capa, const std::string& t, double x, double y, double alto, int alH, int alV, double giro) {
        g(0, "TEXT"); g(8, capa); p(10, x, y); g(40, alto); g(1, texto(t)); g(7, "ARIAL");
        if (giro != 0) g(50, giro);
        if (alH != 0 || alV != 0) { gi(72, alH); p(11, x, y); gi(73, alV); }
    }
};

}   // namespace

bool Dibujo::exportarDXF(const std::string& ruta, std::string& error) const {
    double x0 = 0, y0 = 0, x1 = 1, y1 = 1;
    if (!extension(x0, y0, x1, y1)) { error = "No hay nada que dibujar."; return false; }
    double altoCota = 2.5;
    for (const Elemento& e: elementos) if (e.tipo == Elemento::Cota) { altoCota = e.alto; break; }
    Dxf d;
    d.g(0, "SECTION"); d.g(2, "HEADER");
    d.g(9, "$ACADVER"); d.g(1, "AC1009");
    d.g(9, "$DWGCODEPAGE"); d.g(3, "ANSI_1252");
    d.g(9, "$INSUNITS"); d.gi(70, 4);   // milímetros
    d.g(9, "$EXTMIN"); d.p(10, x0, y0);
    d.g(9, "$EXTMAX"); d.p(10, x1, y1);
    d.g(9, "$TEXTSTYLE"); d.g(7, "ARIAL");
    d.g(9, "$DIMSTYLE"); d.g(2, "STANDARD");
    d.g(9, "$DIMTXT"); d.g(40, altoCota);
    d.g(9, "$DIMASZ"); d.g(40, altoCota * 0.8);
    d.g(0, "ENDSEC");

    d.g(0, "SECTION"); d.g(2, "TABLES");
    d.g(0, "TABLE"); d.g(2, "LTYPE"); d.gi(70, 1);
    d.g(0, "LTYPE"); d.g(2, "CONTINUOUS"); d.gi(70, 0); d.g(3, "Solid line"); d.gi(72, 65); d.gi(73, 0); d.g(40, 0.0);
    d.g(0, "ENDTAB");
    d.g(0, "TABLE"); d.g(2, "LAYER"); d.gi(70, int(capas.size()) + 1);
    d.g(0, "LAYER"); d.g(2, "0"); d.gi(70, 0); d.gi(62, 7); d.g(6, "CONTINUOUS");
    for (const Capa& c: capas) { d.g(0, "LAYER"); d.g(2, c.nombre); d.gi(70, 0); d.gi(62, c.color); d.g(6, "CONTINUOUS"); }
    d.g(0, "ENDTAB");
    d.g(0, "TABLE"); d.g(2, "STYLE"); d.gi(70, 2);
    for (const char* estilo: {"STANDARD", "ARIAL"}) {
        d.g(0, "STYLE"); d.g(2, estilo); d.gi(70, 0); d.g(40, 0.0); d.g(41, 1.0); d.g(50, 0.0); d.gi(71, 0);
        d.g(42, 2.5); d.g(3, "arial.ttf"); d.g(4, "");
    }
    d.g(0, "ENDTAB");
    // Estilo de cota: texto Arial de la altura de las cotas, flechas cerradas
    d.g(0, "TABLE"); d.g(2, "DIMSTYLE"); d.gi(70, 1);
    d.g(0, "DIMSTYLE"); d.g(2, "STANDARD"); d.gi(70, 0);
    d.g(3, ""); d.g(4, ""); d.g(5, ""); d.g(6, ""); d.g(7, "");
    d.g(40, 1.0); d.g(41, altoCota * 0.8); d.g(42, altoCota * 0.4); d.g(43, 0.0); d.g(44, altoCota * 0.6);
    d.g(45, 0.0); d.g(46, 0.0); d.g(47, 0.0); d.g(48, 0.0);
    d.g(140, altoCota); d.g(141, 0.0); d.g(142, 0.0); d.g(143, 25.4); d.g(144, 1.0); d.g(145, 0.0); d.g(146, 1.0); d.g(147, altoCota * 0.35);
    d.gi(71, 0); d.gi(72, 0); d.gi(73, 0); d.gi(74, 0); d.gi(75, 0); d.gi(76, 0); d.gi(77, 1); d.gi(78, 0);
    d.gi(170, 0); d.gi(171, 2); d.gi(172, 0); d.gi(173, 0); d.gi(174, 0); d.gi(175, 0); d.gi(176, 0); d.gi(177, 0); d.gi(178, 0);
    d.g(0, "ENDTAB");
    d.g(0, "ENDSEC");

    // Bloques anónimos con la geometría de cada cota (*D1, *D2…), como los genera AutoCAD
    d.g(0, "SECTION"); d.g(2, "BLOCKS");
    int nCota = 0;
    for (const Elemento& e: elementos) {
        if (e.tipo != Elemento::Cota) continue;
        std::string nombre = "*D" + std::to_string(++nCota);
        d.g(0, "BLOCK"); d.g(8, "0"); d.g(2, nombre); d.gi(70, 1); d.p(10, 0, 0); d.g(3, nombre);
        GeomCota g = geometriaCota(e);
        for (auto& l: g.lineas) d.linea(e.capa, l[0], l[1], l[2], l[3]);
        for (auto& f: g.flechas) d.solido(e.capa, {{f[0], f[1]}, {f[2], f[3]}, {f[4], f[5]}});
        d.texto(e.capa, e.texto, g.tx, g.ty, e.alto, 1, 2, g.giro);
        d.g(0, "ENDBLK"); d.g(8, "0");
    }
    d.g(0, "ENDSEC");

    d.g(0, "SECTION"); d.g(2, "ENTITIES");
    nCota = 0;
    for (const Elemento& e: elementos) {
        switch (e.tipo) {
            case Elemento::Linea:
                d.linea(e.capa, e.puntos[0].first, e.puntos[0].second, e.puntos[1].first, e.puntos[1].second);
                break;
            case Elemento::Polilinea:
                d.g(0, "POLYLINE"); d.g(8, e.capa); d.gi(66, 1); d.p(10, 0, 0); d.gi(70, e.cerrada ? 1 : 0);
                for (auto [x, y]: e.puntos) { d.g(0, "VERTEX"); d.g(8, e.capa); d.p(10, x, y); }
                d.g(0, "SEQEND"); d.g(8, e.capa);
                break;
            case Elemento::Solido:
                d.solido(e.capa, e.puntos);
                break;
            case Elemento::Circulo:
                d.g(0, "CIRCLE"); d.g(8, e.capa); if (e.color != 256) d.gi(62, e.color);
                d.p(10, e.puntos[0].first, e.puntos[0].second); d.g(40, e.radio);
                break;
            case Elemento::Disco: {   // como la orden ARANDELA (DONUT): polilínea cerrada de dos arcos con grosor
                double rm = (e.radio + e.radioInterior) / 2, w = e.radio - e.radioInterior;
                auto [x, y] = e.puntos[0];
                d.g(0, "POLYLINE"); d.g(8, e.capa); if (e.color != 256) d.gi(62, e.color);
                d.gi(66, 1); d.p(10, 0, 0); d.gi(70, 1); d.g(40, w); d.g(41, w);
                for (double sx: {-1.0, 1.0}) { d.g(0, "VERTEX"); d.g(8, e.capa); d.p(10, x + sx * rm, y); d.g(42, 1.0); }
                d.g(0, "SEQEND"); d.g(8, e.capa);
                break;
            }
            case Elemento::Texto:
                d.texto(e.capa, e.texto, e.puntos[0].first, e.puntos[0].second, e.alto, e.alH, e.alV, e.giro);
                break;
            case Elemento::Cota: {
                // Cota lineal girada (0° horizontal, 90° vertical) con el texto fijado por el usuario
                GeomCota g = geometriaCota(e);
                auto [x1, y1] = e.puntos[0];
                auto [x2, y2] = e.puntos[1];
                double pos = e.vertical ? e.puntos[2].first : e.puntos[2].second;
                d.g(0, "DIMENSION"); d.g(8, e.capa); d.g(2, "*D" + std::to_string(++nCota));
                d.p(10, e.vertical ? pos : x2, e.vertical ? y2 : pos);   // punto de definición (en la línea de cota)
                d.p(11, g.tx, g.ty);                                     // centro del texto
                d.gi(70, 128);                                           // lineal, texto en posición de usuario
                d.g(1, Dxf::texto(e.texto));
                d.g(3, "STANDARD");
                d.p(13, x1, y1);
                d.p(14, x2, y2);
                d.g(50, e.vertical ? 90.0 : 0.0);
                break;
            }
        }
    }
    d.g(0, "ENDSEC");
    d.g(0, "EOF");
    std::ofstream f(std::filesystem::u8path(ruta), std::ios::binary | std::ios::trunc);
    if (!f) { error = "No se pudo crear el fichero «" + ruta + "»."; return false; }
    f << d.o.str();
    if (!f) { error = "Error al escribir «" + ruta + "»."; return false; }
    return true;
}

bool exportarDWG(const std::function<bool(const std::string&, std::string&)>& escribirDxf,
                 const std::string& ruta, std::string& error) {
    namespace fs = std::filesystem;
    // Conversores conocidos: ODA File Converter (gratuito, de Open Design Alliance) y LibreDWG (dxf2dwg)
    gchar* oda = nullptr;
    for (const char* nombre: {"ODAFileConverter", "ODAFileConverter.AppImage", "odafileconverter"})
        if (!oda) oda = g_find_program_in_path(nombre);
    gchar* libredwg = g_find_program_in_path("dxf2dwg");

    if (!oda && !libredwg) {
        fs::path dxf = fs::u8path(ruta).replace_extension(".dxf");
        std::string e2;
        if (!escribirDxf(dxf.u8string(), e2)) { error = e2; return false; }
        error = "No hay ningún conversor a DWG instalado (ODA File Converter o LibreDWG «dxf2dwg»), así que se ha "
                "guardado el dibujo en formato DXF:\n\n" + dxf.u8string() +
                "\n\nAutoCAD y el resto de programas de CAD abren el DXF directamente y pueden guardarlo como DWG.";
        return false;
    }

    gchar* tmp = g_dir_make_tmp("electrical-tools-XXXXXX", nullptr);
    if (!tmp) { g_free(oda); g_free(libredwg); error = "No se pudo crear una carpeta temporal."; return false; }
    fs::path dirTmp = fs::u8path(tmp), entrada = dirTmp / "entrada", salida = dirTmp / "salida";
    g_free(tmp);
    std::error_code ec;
    fs::create_directories(entrada, ec);
    fs::create_directories(salida, ec);
    std::string base = fs::u8path(ruta).stem().u8string();
    if (base.empty()) base = "dibujo";
    fs::path dxf = entrada / fs::u8path(base + ".dxf");

    bool ok = escribirDxf(dxf.u8string(), error);
    fs::path generado = salida / fs::u8path(base + ".dwg");
    if (ok) {
        std::vector<std::string> args;
        if (oda) args = {oda, entrada.u8string(), salida.u8string(), "ACAD2018", "DWG", "0", "1", "*.DXF"};
        else args = {libredwg, "-y", "-o", generado.u8string(), dxf.u8string()};
        std::vector<char*> argv;
        for (std::string& a: args) argv.push_back(a.data());
        argv.push_back(nullptr);
        gchar *out = nullptr, *err = nullptr;
        gint estado = 0;
        GError* gerr = nullptr;
        bool lanzado = g_spawn_sync(nullptr, argv.data(), nullptr, G_SPAWN_DEFAULT, nullptr, nullptr, &out, &err, &estado, &gerr);
        if (!lanzado) { error = std::string("No se pudo ejecutar el conversor: ") + (gerr ? gerr->message : "?"); ok = false; }
        else if (!fs::exists(generado)) {
            error = "El conversor no generó el DWG.";
            if (err && *err) error += std::string("\n\n") + err;
            ok = false;
        } else {
            fs::copy_file(generado, fs::u8path(ruta), fs::copy_options::overwrite_existing, ec);
            if (ec) { error = "No se pudo copiar el DWG a «" + ruta + "»: " + ec.message(); ok = false; }
        }
        if (gerr) g_error_free(gerr);
        g_free(out); g_free(err);
    }
    fs::remove_all(dirTmp, ec);
    g_free(oda); g_free(libredwg);
    return ok;
}

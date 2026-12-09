#include <adwaita.h>
#include <gtk/gtk.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <filesystem>
#include <iomanip>
#include <map>
#include <memory>
#include <set>
#include <sstream>
#include <unordered_map>

#include "diagrama.hpp"
#include "unifilar.hpp"
#include "iconos.h"
#include "logo_svg.h"
#include "excel.hpp"
#include "model.hpp"

struct DlgCuadro;

struct AppState {
    GtkApplication* app = nullptr;
    GtkWidget* window = nullptr;
    GtkWidget* status = nullptr;
    GtkWidget* nombreArchivo = nullptr;   // barra de título: nombre del fichero…
    GtkWidget* puntoSinGuardar = nullptr; // …y punto que indica cambios sin guardar
    GtkWidget* summary = nullptr;
    // Pestaña «General»
    GtkWidget* listaTrafos = nullptr;
    GtkWidget* listaGE = nullptr;
    GtkWidget* listaSAI = nullptr;
    GtkWidget* listaFV = nullptr;
    GtkWidget* listaZonas = nullptr;
    GtkWidget* tablaTipos = nullptr;    // GtkColumnView con los tipos de carga (sólo con su ventana abierta)
    AdwToastOverlay* toastsTipos = nullptr;
    GtkWidget* resumenTipos = nullptr;  // fila de Datos generales con el nº de tipos
    AdwSpinRow *cdtAlumbrado = nullptr, *cdtOtros = nullptr;   // caída de tensión máxima [%]
    AdwSpinRow* sccRed = nullptr;                               // potencia de cortocircuito de la red de AT [MVA]
    AdwComboRow *esquema = nullptr, *ulContacto = nullptr;      // esquema de conexión a tierra y tensión de contacto límite
    AdwSpinRow* raTierra = nullptr;                             // TT: resistencia de la toma de tierra [Ω]
    bool ajustandoGeneral = false;      // valores de Datos generales puestos desde el proyecto (no son cambios)
    DlgCuadro* dlgCuadro = nullptr;     // diálogo de cuadro abierto (para refrescar su lista de cargas)
    // Pestaña «Cuadros y cargas»
    GtkWidget* archView = nullptr;      // GtkColumnView con el árbol
    GtkWidget* archStack = nullptr;     // GtkStack: «arbol» / «vacio»
    GtkWidget* archResumen = nullptr;   // línea de resumen sobre el árbol
    GtkWidget* bEditar = nullptr;       // «Editar»: sólo con una carga o un cuadro seleccionado
    // Pestaña «Arquitectura eléctrica»
    DiagramaCuadros* diagrama = nullptr;
    // Pestaña «Protecciones»
    GtkWidget *tablaProt = nullptr, *resumenProt = nullptr, *gridEmb = nullptr, *gridDif = nullptr;
    std::vector<struct FilaProt> filasProt;
    std::set<std::string> problemasMostrados;   // claves de los problemas ya avisados con la ventana emergente
    bool avisoProgramado = false;
    // Pestaña «Canalizaciones»
    GtkWidget *listaCanal = nullptr, *dibujoCanal = nullptr, *detalleCanal = nullptr;
    int canalSel = -1;                       // canalización mostrada
    bool actualizandoCanal = false;
    std::set<std::string> canalPreguntadas;
    // Pestaña «Esquema unifilar»
    GtkWidget *listaUni = nullptr, *dibujoUni = nullptr;
    std::vector<std::vector<size_t>> rutasUni;   // cuadros de la lista (ruta de índices)
    int uniSel = -1;
    bool actualizandoUni = false;
    double zoomUni = 0;                          // píxeles por mm (0 = ajustado a la ventana)  // bandejas sin espacio por las que ya se ha preguntado
    bool preguntaProgramada = false;
    AdwToastOverlay* toasts = nullptr;
    std::vector<size_t> rutaSeleccionada;   // cuadro de destino por defecto para nuevas cargas
    std::string ultimoTipoCarga = "MOTOR";
    // Copiar / pegar cargas: copia interna (por si no se puede leer el portapapeles del sistema) y
    // cargas recién pegadas que se seleccionan al reconstruir la lista
    std::vector<Carga> cargasCopiadas;
    std::vector<std::pair<std::vector<size_t>, int>> cargasPorSeleccionar;
    bool desplazarASeleccion = false;   // tras pegar: llevar la vista a las cargas pegadas
    // Desplazamiento vertical de la lista que se recupera tras reconstruirla (al editar no debe saltar)
    std::optional<double> scrollPendiente;
    // Deshacer / rehacer: instantáneas del proyecto (JSON)
    std::vector<std::string> deshacer, rehacer;
    std::string estadoActual;
    bool restaurando = false;
    Proyecto proyecto;
    std::string ruta;
    std::string rutaInicial;
    bool modificado = false;
};

static std::string fmt(double v, int decimals = 2) {
    std::ostringstream s;
    s << std::fixed << std::setprecision(decimals) << v;
    std::string r = s.str();
    for (char& c: r) if (c == '.') c = ',';
    return r;
}

static std::string trim(const std::string& s) {
    size_t a = s.find_first_not_of(" \t\r\n"), b = s.find_last_not_of(" \t\r\n");
    return a == std::string::npos ? "" : s.substr(a, b - a + 1);
}

// «GE1 — Nombre (grupo electrógeno)» / «UPS1 — Nombre (SAI)»
static std::string etiqueta_equipo(const EquipoEmergencia& e) {
    std::string t = e.tipo == "UPS" ? "SAI" : e.tipo == "G. ELEC." ? "grupo electrógeno" : e.tipo;
    return e.tag + (e.nombre.empty() ? "" : " — " + e.nombre) + " (" + t + ")";
}

static std::string unir(const std::vector<std::string>& v, const char* sep = "\n") {
    std::string r;
    for (size_t i = 0; i < v.size(); i++) { if (i) r += sep; r += v[i]; }
    return r;
}

static void recompute(AppState* a) {
    a->proyecto.recalcular();
    if (a->summary) {
        std::ostringstream s;
        s << "RESUMEN ELÉCTRICO\n\n";
        for (const Cuadro& c: a->proyecto.cuadros) {
            s << c.tag << "  -  " << c.nombre << "\n"
              << "  P demandada: " << fmt(c.pKw) << " kW\n"
              << "  Q demandada: " << fmt(c.qKvar) << " kVAr\n"
              << "  S demandada: " << fmt(c.sKva) << " kVA\n"
              << "  cos φ: " << fmt(c.cosPhi,3) << "\n\n";
        }
        s << "AVISOS (" << a->proyecto.avisos.size() << ")\n";
        for (const std::string& aviso: a->proyecto.avisos) s << "• " << aviso << "\n";
        gtk_label_set_text(GTK_LABEL(a->summary), s.str().c_str());
    }
}

static void show_error(AppState* a, const std::string& message) {
    AdwAlertDialog* dialog = ADW_ALERT_DIALOG(adw_alert_dialog_new("Error", message.c_str()));
    adw_alert_dialog_add_response(dialog, "close", "Cerrar");
    adw_alert_dialog_set_default_response(dialog, "close");
    adw_alert_dialog_set_close_response(dialog, "close");
    adw_dialog_present(ADW_DIALOG(dialog), a->window);
}

static void show_toast(AdwToastOverlay* overlay, const std::string& message) {
    if (!overlay) return;
    char* esc = g_markup_escape_text(message.c_str(), -1);
    adw_toast_overlay_add_toast(overlay, adw_toast_new(esc));
    g_free(esc);
}

// ─────────────────────────────────────────────────────────────────────────────
//  Pestaña «Cuadros y cargas»: árbol CGBT (origen) → subcuadros → cargas
// ─────────────────────────────────────────────────────────────────────────────

enum class Nodo { Grupo, Cuadro, Carga, Bateria, Equipo, FV };

enum Col { C_ELEMENTO, C_DESCRIPCION, C_TIPO, C_FASES, C_LINEA, C_CABLE, C_LONG, C_PINST, C_PDEM, C_QDEM, C_SDEM, C_COS, C_ETA, C_KU, C_KS, C_KE, C_EMER, C_METODO, C_SECCION, C_CDT, C_CANAL, C_AVISOS, N_COLS };

struct ArchNode {
    Nodo tipo = Nodo::Grupo;
    std::vector<size_t> ruta;            // cuadro al que pertenece (o que es) el nodo
    int idx = -1;                        // índice de la carga dentro de su cuadro
    std::string icono;
    std::array<std::string, N_COLS> col;
    std::string avisos;
    unsigned errores = 0;                // columnas en rojo (bit = columna): Ks con trafo sobrecargado, caída de tensión excesiva
    std::string detalleLinea;            // información de la sección calculada (tooltip de la celda)
};

static GObject* nuevo_nodo(ArchNode* n) {
    GObject* o = G_OBJECT(g_object_new(G_TYPE_OBJECT, nullptr));
    g_object_set_data_full(o, "nodo", n, [](gpointer p) { delete static_cast<ArchNode*>(p); });
    return o;
}

static void anadir_hijo(GObject* padre, GObject* hijo) {
    GListStore* s = static_cast<GListStore*>(g_object_get_data(padre, "hijos"));
    if (!s) {
        s = g_list_store_new(G_TYPE_OBJECT);
        g_object_set_data_full(padre, "hijos", s, g_object_unref);
    }
    g_list_store_append(s, hijo);
    g_object_unref(hijo);
}

static GListModel* crear_hijos(gpointer item, gpointer) {
    GListStore* s = static_cast<GListStore*>(g_object_get_data(G_OBJECT(item), "hijos"));
    if (!s || g_list_model_get_n_items(G_LIST_MODEL(s)) == 0) return nullptr;
    return G_LIST_MODEL(g_object_ref(s));
}

static ArchNode* nodo_de_fila(gpointer treeRow) {
    if (!treeRow) return nullptr;
    GObject* item = G_OBJECT(gtk_tree_list_row_get_item(GTK_TREE_LIST_ROW(treeRow)));
    if (!item) return nullptr;
    ArchNode* n = static_cast<ArchNode*>(g_object_get_data(item, "nodo"));
    g_object_unref(item);   // el nodo sigue vivo: lo retiene el modelo
    return n;
}

static ArchNode* nodo_vacio(Nodo tipo, const std::string& icono) {
    ArchNode* n = new ArchNode;
    n->tipo = tipo; n->icono = icono;
    n->col.fill("");
    return n;
}

static bool es_sai(const EquipoEmergencia& e) { return e.tipo == "UPS"; }

// Equipo de emergencia como fila del árbol (idx: índice en proyecto.equipos)
// Columnas de la línea de alimentación de un elemento: polaridad, cable, instalación, longitud y sección calculada
static void columnas_linea(ArchNode* n, const std::string& polaridad, const Cable& cable,
                           const std::optional<double>& longitud, const ResultadoLinea& r) {
    n->col[C_LINEA] = polaridad;
    n->col[C_CABLE] = cable.designacion();
    n->col[C_METODO] = cable.canalizaciones.empty() ? cable.metodo : r.metodos;   // con canalizaciones, el que resulta de ellas
    for (size_t i = 0; i < cable.canalizaciones.size(); i++) n->col[C_CANAL] += (i ? ", " : "") + cable.canalizaciones[i];
    n->col[C_LONG] = longitud ? fmt(*longitud, 1) : "";
    n->col[C_SECCION] = r.texto;
    n->col[C_CDT] = r.calculada && longitud ? fmt(r.eTotalPct, 2) : "";
    if (r.calculada) {
        n->detalleLinea = "Ib = " + fmt(r.ib, 1) + " A · Iz = " + fmt(r.iz, 1) + " A" +
                          (longitud ? "\nCaída de tensión: parcial " + fmt(r.ePct, 2) + " % · total " + fmt(r.eTotalPct, 2) +
                                      " % (máx. " + fmt(r.eMaxPct, 1) + " %)" : std::string("\nSin longitud: no se comprueba la caída de tensión"));
        if (longitud && r.eTotalPct > r.eMaxPct + 1e-9) n->errores |= 1u << C_CDT;
    } else {
        n->detalleLinea = unir(r.avisos);
    }
}

static GObject* nodo_equipo(const EquipoEmergencia& e, size_t idx) {
    bool sai = es_sai(e);
    ArchNode* n = nodo_vacio(Nodo::Equipo, sai ? "uninterruptible-power-supply-symbolic" : "network-cellular-gprs-symbolic");
    n->idx = int(idx);
    std::string desc = e.nombre + (e.nombre.empty() ? "" : " · ") + std::to_string(e.nConsumidores) + " consumidor(es)";
    if (e.sDisenoKva) desc += " · " + std::string(sai ? "SAI de " : "grupo de ") + fmt(*e.sDisenoKva, 1) + " kVA";
    if (sai && e.capBateriaKwh) desc += " · baterías " + fmt(*e.capBateriaKwh) + " kWh";
    n->col[C_ELEMENTO] = e.tag;
    n->col[C_DESCRIPCION] = desc;
    n->col[C_TIPO] = sai ? "SAI" : e.tipo == "G. ELEC." ? "GRUPO ELECTRÓGENO" : e.tipo;
    n->col[C_FASES] = e.fases + " / " + fmt(e.tensionV, 0) + " V";
    n->col[C_SDEM] = fmt(e.sEmerKva);
    columnas_linea(n, e.tipoLinea, e.cable, e.longitudM, e.linea);
    n->avisos = unir(e.avisos);
    return nuevo_nodo(n);
}

// Cuadros en los que se muestra un equipo de emergencia: el SAI, en el cuadro que lo alimenta; el grupo
// electrógeno (o un SAI sin cuadro de alimentación), en los cuadros a los que se conecta
static std::vector<std::string> cuadros_de_equipo(const Proyecto& p, const EquipoEmergencia& e) {
    if (es_sai(e) && !e.cuadroAlimentacion.empty()) return {e.cuadroAlimentacion};
    std::vector<std::string> r, porCargas;
    std::function<void(const std::vector<Cuadro>&)> v = [&](const std::vector<Cuadro>& cs) {
        for (const Cuadro& c: cs) {
            if (c.tagEmer && *c.tagEmer == e.tag) r.push_back(c.tag);
            else if (std::any_of(c.cargas.begin(), c.cargas.end(), [&](const Carga& k) { return k.tagEmer && *k.tagEmer == e.tag; }))
                porCargas.push_back(c.tag);
            v(c.subcuadros);
        }
    };
    v(p.cuadros);
    return r.empty() ? porCargas : r;
}

static GObject* nodo_cuadro(const Cuadro& c, const std::vector<size_t>& ruta, const Proyecto& p) {
    const DatosGenerales& dg = p.datos;
    ArchNode* n = nodo_vacio(Nodo::Cuadro, "view-grid-symbolic");
    n->ruta = ruta;
    n->col[C_ELEMENTO] = c.tag; n->col[C_DESCRIPCION] = c.nombre; n->col[C_TIPO] = c.tipo;
    n->col[C_FASES] = c.configFases + " / " + fmt(c.tensionV, 0) + " V";
    n->col[C_PINST] = fmt(c.pInstKw); n->col[C_PDEM] = fmt(c.pKw); n->col[C_QDEM] = fmt(c.qKvar);
    n->col[C_SDEM] = fmt(c.sKva); n->col[C_COS] = fmt(c.cosPhi, 3);
    n->col[C_KS] = fmt(c.ksGlobal, 2);   // simultaneidad global del cuadro
    if (c.trafoSobrecargado) {           // sin Ks ni potencias hasta que se resuelva
        n->errores |= 1u << C_KS;
        n->col[C_KS] = "TR. SOBRE.";
        n->col[C_PDEM] = n->col[C_QDEM] = n->col[C_SDEM] = "-";
    }
    n->col[C_KE] = c.esOrigen ? "" : fmt(c.ke, 2);
    columnas_linea(n, c.tipoLinea, c.cable, c.longitudM, c.linea);
    n->col[C_EMER] = c.tagEmer.value_or("");
    n->avisos = unir(c.avisos);
    GObject* o = nuevo_nodo(n);

    for (size_t k = 0; k < c.cargas.size(); k++) {
        const Carga& carga = c.cargas[k];
        ArchNode* h = nodo_vacio(Nodo::Carga, "plug-symbolic");
        h->ruta = ruta; h->idx = int(k);
        h->col[C_ELEMENTO] = carga.tag; h->col[C_DESCRIPCION] = carga.nombre; h->col[C_TIPO] = dg.descripcionTipo(carga.tipo);
        h->col[C_FASES] = carga.fases + " / " + fmt(carga.tensionV, 0) + " V";
        columnas_linea(h, carga.tipoLinea, carga.cable, carga.longitudM, carga.linea);
        h->col[C_PINST] = fmt(carga.pNomKw); h->col[C_PDEM] = fmt(carga.pKw); h->col[C_QDEM] = fmt(carga.qKvar);
        h->col[C_SDEM] = fmt(carga.sKva); h->col[C_COS] = fmt(carga.cosEfectivo, 3);
        h->col[C_ETA] = dg.usaRendimiento(carga.tipo) ? fmt(carga.etaPct, 1) : "-";
        h->col[C_KU] = fmt(carga.ku, 2); h->col[C_KS] = fmt(carga.ks, 2); h->col[C_KE] = fmt(carga.ke, 2);
        h->col[C_EMER] = carga.tagEmer.value_or("");
        h->avisos = unir(carga.avisos);
        anadir_hijo(o, nuevo_nodo(h));
    }
    // Equipos del cuadro (batería de condensadores y equipos de emergencia), en un desplegable aparte
    GObject* equipos = nullptr;
    auto grupoEquipos = [&]() {
        if (!equipos) {
            ArchNode* g = nodo_vacio(Nodo::Grupo, "applications-system-symbolic");
            g->ruta = ruta;
            g->col[C_ELEMENTO] = "Equipos";
            g->col[C_DESCRIPCION] = "Batería de condensadores, equipos de emergencia y fotovoltaica";
            equipos = nuevo_nodo(g);
        }
        return equipos;
    };
    for (const Bateria& b: c.baterias) {
        ArchNode* h = nodo_vacio(Nodo::Bateria, "charge-symbolic");
        h->ruta = ruta;
        h->col[C_ELEMENTO] = b.tag; h->col[C_DESCRIPCION] = b.nombre; h->col[C_TIPO] = dg.descripcionTipo(TIPO_BATERIA);
        h->col[C_FASES] = b.configFases + " / " + fmt(b.tensionV(), 0) + " V";
        h->col[C_QDEM] = fmt(b.qKvar());
        h->col[C_COS] = b.qKvarNominal > 0 ? "→ " + fmt(b.cosDespues, 3) : "";
        columnas_linea(h, b.tipoLinea, b.cable, b.longitudM, b.linea);
        h->avisos = unir(b.avisos);
        anadir_hijo(grupoEquipos(), nuevo_nodo(h));
    }
    // Equipos de emergencia conectados a este cuadro
    for (size_t k = 0; k < p.equipos.size(); k++) {
        auto tags = cuadros_de_equipo(p, p.equipos[k]);
        if (std::find(tags.begin(), tags.end(), c.tag) != tags.end()) anadir_hijo(grupoEquipos(), nodo_equipo(p.equipos[k], k));
    }
    for (size_t i = 0; i < c.subcuadros.size(); i++) {
        std::vector<size_t> r = ruta; r.push_back(i);
        anadir_hijo(o, nodo_cuadro(c.subcuadros[i], r, p));
    }
    // Instalaciones fotovoltaicas conectadas a este cuadro
    for (size_t k = 0; k < p.datos.fotovoltaica.size(); k++) {
        const InstalacionFV& f = p.datos.fotovoltaica[k];
        if (f.cuadro != c.tag) continue;
        ArchNode* h = nodo_vacio(Nodo::FV, "weather-clear-symbolic");
        h->idx = int(k);
        h->col[C_ELEMENTO] = f.tag;
        h->col[C_DESCRIPCION] = f.nombre + (f.nombre.empty() ? "" : " · ") + fmt(f.pPicoKwp, 1) + " kWp · " +
                                std::to_string(f.nInversores) + " inversor(es)";
        h->col[C_TIPO] = "FOTOVOLTAICA";
        h->col[C_FASES] = f.configFases;
        h->col[C_PINST] = fmt(f.pAcKw);
        columnas_linea(h, f.tipoLinea, f.cable, f.longitudM, f.linea);
        h->avisos = unir(f.avisos);
        anadir_hijo(grupoEquipos(), nuevo_nodo(h));
    }
    if (equipos) anadir_hijo(o, equipos);   // los equipos, al final: después de cargas y subcuadros
    return o;
}

static AppState* g_app = nullptr;   // la aplicación tiene un único estado
static void refresh_all(AppState* a);

// Filas seleccionadas en la lista de cuadros y cargas, en el orden de la lista
static std::vector<ArchNode*> nodos_seleccionados(GtkSelectionModel* m) {
    std::vector<ArchNode*> r;
    if (!m) return r;
    GtkBitset* b = gtk_selection_model_get_selection(m);
    GtkBitsetIter it;
    guint pos;
    for (bool ok = gtk_bitset_iter_init_first(&it, b, &pos); ok; ok = gtk_bitset_iter_next(&it, &pos)) {
        GObject* row = G_OBJECT(g_list_model_get_item(G_LIST_MODEL(m), pos));
        if (ArchNode* n = nodo_de_fila(row)) r.push_back(n);   // el nodo lo retiene el modelo
        if (row) g_object_unref(row);
    }
    gtk_bitset_unref(b);
    return r;
}
static std::vector<ArchNode*> nodos_seleccionados(AppState* a) {
    return nodos_seleccionados(a->archView ? gtk_column_view_get_model(GTK_COLUMN_VIEW(a->archView)) : nullptr);
}

// «Editar» sólo tiene sentido con una única carga o un único cuadro seleccionado
static ArchNode* nodo_editable(const std::vector<ArchNode*>& sel) {
    if (sel.size() != 1) return nullptr;
    return sel[0]->tipo == Nodo::Carga || sel[0]->tipo == Nodo::Cuadro ? sel[0] : nullptr;
}

static void on_arch_selection(GtkSelectionModel* sel, guint, guint, gpointer data) {
    AppState* a = static_cast<AppState*>(data);
    std::vector<ArchNode*> nodos = nodos_seleccionados(sel);
    if (!nodos.empty()) {
        ArchNode* n = nodos.front();
        if (n->tipo == Nodo::Cuadro || n->tipo == Nodo::Carga || n->tipo == Nodo::Bateria)
            a->rutaSeleccionada = n->ruta;
    }
    if (a->bEditar) gtk_widget_set_sensitive(a->bEditar, nodo_editable(nodos) != nullptr);
}

// Carga a la que corresponde una celda de la lista: «cuadro/ruta/|índice»
static std::string clave_carga(const std::vector<size_t>& ruta, int idx) {
    std::string r;
    for (size_t i: ruta) r += std::to_string(i) + "/";
    return r + "|" + std::to_string(idx);
}
static void leer_clave_carga(const std::string& clave, std::vector<size_t>& ruta, int& idx) {
    std::string r = clave.substr(0, clave.find('|'));
    idx = std::atoi(clave.substr(clave.find('|') + 1).c_str());
    ruta.clear();
    for (size_t i = 0, j; (j = r.find('/', i)) != std::string::npos; i = j + 1) ruta.push_back(size_t(std::atol(r.substr(i, j - i).c_str())));
}

static void conectar_clic(gpointer boton, std::function<void()> fn, const char* senal = "clicked") {
    g_signal_connect_data(boton, senal,
        G_CALLBACK(+[](GtkButton*, gpointer f) { (*static_cast<std::function<void()>*>(f))(); }),
        new std::function<void()>(std::move(fn)),
        [](gpointer f, GClosure*) { delete static_cast<std::function<void()>*>(f); }, GConnectFlags(0));
}

// Igual que conectar_clic, para señales «notify::…» (cuyo manejador recibe además el GParamSpec)
static void conectar_notify(gpointer obj, const char* senal, std::function<void()> fn) {
    g_signal_connect_data(obj, senal,
        G_CALLBACK(+[](GObject*, GParamSpec*, gpointer f) { (*static_cast<std::function<void()>*>(f))(); }),
        new std::function<void()>(std::move(fn)),
        [](gpointer f, GClosure*) { delete static_cast<std::function<void()>*>(f); }, GConnectFlags(0));
}

// Fila de lista de solo lectura (título, subtítulo, valores a la derecha y avisos)
static GtkWidget* fila_info(const std::string& titulo, const std::string& subtitulo,
                            const std::string& valores, const std::string& avisos) {
    GtkWidget* r = adw_action_row_new();
    adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(r), FALSE);
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(r), titulo.c_str());
    if (!subtitulo.empty()) adw_action_row_set_subtitle(ADW_ACTION_ROW(r), subtitulo.c_str());
    if (!avisos.empty()) {
        GtkWidget* img = gtk_image_new_from_icon_name("dialog-warning-symbolic");
        gtk_widget_add_css_class(img, "warning");
        gtk_widget_set_tooltip_text(img, avisos.c_str());
        adw_action_row_add_prefix(ADW_ACTION_ROW(r), img);
    }
    if (!valores.empty()) {
        GtkWidget* lbl = gtk_label_new(valores.c_str());
        gtk_widget_add_css_class(lbl, "numeric");
        gtk_widget_add_css_class(lbl, "dim-label");
        adw_action_row_add_suffix(ADW_ACTION_ROW(r), lbl);
    }
    return r;
}

static GtkWidget* fila_vacia(const char* texto) {
    GtkWidget* r = adw_action_row_new();
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(r), texto);
    gtk_widget_add_css_class(r, "dim-label");
    return r;
}

static void vaciar_lista(GtkWidget* lista) {
    while (GtkWidget* c = gtk_widget_get_first_child(lista)) gtk_list_box_remove(GTK_LIST_BOX(lista), c);
}

static GtkWidget* nueva_lista() {
    GtkWidget* l = gtk_list_box_new();
    gtk_list_box_set_selection_mode(GTK_LIST_BOX(l), GTK_SELECTION_NONE);
    gtk_widget_add_css_class(l, "boxed-list");
    return l;
}

static void refresh_cuadros(AppState* a) {
    if (!a->archView) return;
    const Proyecto& p = a->proyecto;
    GListStore* raiz = g_list_store_new(G_TYPE_OBJECT);

    // Los cuadros raíz (CGBT) son los orígenes de la instalación
    for (size_t i = 0; i < p.cuadros.size(); i++) {
        GObject* o = nodo_cuadro(p.cuadros[i], {i}, p);
        g_list_store_append(raiz, o);
        g_object_unref(o);
    }

    // Equipos de emergencia que no están conectados a ningún cuadro
    {
        GObject* g = nullptr;
        for (size_t k = 0; k < p.equipos.size(); k++) {
            if (!cuadros_de_equipo(p, p.equipos[k]).empty()) continue;
            if (!g) {
                ArchNode* gn = nodo_vacio(Nodo::Grupo, "dialog-question-symbolic");
                gn->col[C_ELEMENTO] = "SIN CONECTAR";
                gn->col[C_DESCRIPCION] = "Equipos de emergencia sin cuadro asociado";
                g = nuevo_nodo(gn);
            }
            anadir_hijo(g, nodo_equipo(p.equipos[k], k));
        }
        if (g) { g_list_store_append(raiz, g); g_object_unref(g); }
    }

    GtkTreeListModel* tree = gtk_tree_list_model_new(G_LIST_MODEL(raiz), FALSE, TRUE, crear_hijos, nullptr, nullptr);
    GtkMultiSelection* sel = gtk_multi_selection_new(G_LIST_MODEL(tree));   // varias cargas: Ctrl/Mayús + clic

    // Seleccionar las cargas recién pegadas o, si no, mantener seleccionado el cuadro de trabajo
    int primera = -1;   // primera carga pegada: se lleva a la vista
    if (!a->cargasPorSeleccionar.empty()) {
        guint n = g_list_model_get_n_items(G_LIST_MODEL(tree));
        for (guint i = 0; i < n; i++) {
            GObject* row = G_OBJECT(g_list_model_get_item(G_LIST_MODEL(tree), i));
            ArchNode* nodo = nodo_de_fila(row);
            g_object_unref(row);
            if (!nodo || nodo->tipo != Nodo::Carga) continue;
            if (std::find(a->cargasPorSeleccionar.begin(), a->cargasPorSeleccionar.end(),
                          std::make_pair(nodo->ruta, nodo->idx)) == a->cargasPorSeleccionar.end()) continue;
            gtk_selection_model_select_item(GTK_SELECTION_MODEL(sel), i, FALSE);
            if (primera < 0) primera = int(i);
        }
        a->cargasPorSeleccionar.clear();
    } else if (!a->rutaSeleccionada.empty()) {
        guint n = g_list_model_get_n_items(G_LIST_MODEL(tree));
        for (guint i = 0; i < n; i++) {
            GObject* row = G_OBJECT(g_list_model_get_item(G_LIST_MODEL(tree), i));
            ArchNode* nodo = nodo_de_fila(row);
            g_object_unref(row);
            if (nodo && nodo->tipo == Nodo::Cuadro && nodo->ruta == a->rutaSeleccionada) {
                gtk_selection_model_select_item(GTK_SELECTION_MODEL(sel), i, TRUE);
                break;
            }
        }
    }
    g_signal_connect(sel, "selection-changed", G_CALLBACK(on_arch_selection), a);
    // Al cambiar el modelo la lista vuelve arriba: se conserva la posición, salvo tras pegar
    GtkAdjustment* vadj = gtk_scrollable_get_vadjustment(GTK_SCROLLABLE(a->archView));
    double scrollY = vadj ? gtk_adjustment_get_value(vadj) : 0;
    gtk_column_view_set_model(GTK_COLUMN_VIEW(a->archView), GTK_SELECTION_MODEL(sel));
    g_object_unref(sel);
    if (primera >= 0 && a->desplazarASeleccion) {
        gtk_column_view_scroll_to(GTK_COLUMN_VIEW(a->archView), guint(primera), nullptr, GTK_LIST_SCROLL_FOCUS, nullptr);
    } else if (vadj && scrollY > 0) {
        // La lista se coloca arriba al distribuir el nuevo modelo (en el siguiente fotograma); la posición
        // se recupera en el fotograma posterior, cuando eso ya ha ocurrido
        bool yaPendiente = a->scrollPendiente.has_value();
        a->scrollPendiente = scrollY;
        if (!yaPendiente)
            gtk_widget_add_tick_callback(a->archView, [](GtkWidget* w, GdkFrameClock*, gpointer d) -> gboolean {
                AppState* a = static_cast<AppState*>(d);
                int& fotogramas = *static_cast<int*>(g_object_get_data(G_OBJECT(w), "fotogramas-scroll"));
                if (++fotogramas < 2) return G_SOURCE_CONTINUE;
                fotogramas = 0;
                if (a->scrollPendiente)
                    gtk_adjustment_set_value(gtk_scrollable_get_vadjustment(GTK_SCROLLABLE(w)), *a->scrollPendiente);
                a->scrollPendiente.reset();
                return G_SOURCE_REMOVE;
            }, a, nullptr);
    }
    a->desplazarASeleccion = false;

    size_t nCuadros = 0, nCargas = 0;
    double pk = 0, qk = 0;
    std::function<void(const std::vector<Cuadro>&)> contar = [&](const std::vector<Cuadro>& cs) {
        for (const Cuadro& c: cs) { nCuadros++; nCargas += c.cargas.size(); contar(c.subcuadros); }
    };
    contar(p.cuadros);
    bool sobrecarga = false;
    for (const Cuadro& c: p.cuadros) { pk += c.pKw; qk += c.qKvar; sobrecarga = sobrecarga || c.trafoSobrecargado; }
    std::string resumen = std::to_string(p.cuadros.size()) + " origen(es) · " +
                          std::to_string(nCuadros) + " cuadro(s) · " + std::to_string(nCargas) + " carga(s) · " +
                          (sobrecarga ? std::string("P = - · S = - (transformador sobrecargado)")
                                      : "P = " + fmt(pk) + " kW · S = " + fmt(std::hypot(pk, qk)) + " kVA");
    gtk_label_set_text(GTK_LABEL(a->archResumen), resumen.c_str());
    gtk_stack_set_visible_child_name(GTK_STACK(a->archStack), p.cuadros.empty() ? "vacio" : "arbol");
    if (a->bEditar) gtk_widget_set_sensitive(a->bEditar, nodo_editable(nodos_seleccionados(a)) != nullptr);
}

// ── Edición de las cargas directamente en la lista (doble clic sobre la celda) ──
// Cada celda es un GtkStack: «ver» (la etiqueta) y, mientras se edita, «editar» (un campo de texto).
// Las columnas con valores de una lista (tipo, fases, emergencia) usan un desplegable.
static void recoger_tags(const std::vector<Cuadro>& cs, std::set<std::string>& tags);

static void recorrer_cuadros(std::vector<Cuadro>& cs, const std::function<void(Cuadro&)>& fn);

// Equipos (de emergencia: idx = índice del equipo; batería: ruta = su CGBT): datos de su fila editables en la lista
struct FilaEquipo {
    std::string* tag = nullptr;          // nulo: el TAG no se edita (batería: TAG automático)
    std::string* nombre = nullptr;
    std::string* tipoLinea = nullptr;
    Cable* cable = nullptr;
    std::optional<double>* longitud = nullptr;
    EquipoEmergencia* equipo = nullptr;  // sólo en equipos de emergencia
};
static std::optional<FilaEquipo> fila_equipo(AppState* a, Nodo tipo, const std::vector<size_t>& ruta, int idx) {
    FilaEquipo f;
    if (tipo == Nodo::Equipo) {
        if (idx < 0 || size_t(idx) >= a->proyecto.equipos.size()) return std::nullopt;
        EquipoEmergencia& e = a->proyecto.equipos[size_t(idx)];
        f.tag = &e.tag; f.nombre = &e.nombre; f.tipoLinea = &e.tipoLinea; f.cable = &e.cable; f.longitud = &e.longitudM; f.equipo = &e;
        return f;
    }
    if (tipo == Nodo::FV) {   // el TAG no se edita en la lista (se usa en el diagrama)
        if (idx < 0 || size_t(idx) >= a->proyecto.datos.fotovoltaica.size()) return std::nullopt;
        InstalacionFV& fv = a->proyecto.datos.fotovoltaica[size_t(idx)];
        f.nombre = &fv.nombre; f.tipoLinea = &fv.tipoLinea; f.cable = &fv.cable; f.longitud = &fv.longitudM;
        return f;
    }
    if (tipo == Nodo::Bateria) {
        Cuadro* cu = a->proyecto.cuadroPorRuta(ruta);
        if (!cu || cu->baterias.empty()) return std::nullopt;
        Bateria& b = cu->baterias.front();
        f.nombre = &b.nombre; f.tipoLinea = &b.tipoLinea; f.cable = &b.cable; f.longitud = &b.longitudM;
        return f;
    }
    return std::nullopt;
}

// ¿Se puede editar la celda «col» de la fila? Cargas (idx >= 0: carga idx del cuadro «ruta»), cuadros (idx < 0)
// y equipos (ver fila_equipo). Las columnas calculadas (P, Q y S demandadas; en los cuadros también P inst.,
// cos φ, Ks…) no se editan.
static bool celda_editable(const AppState* a, Nodo tipo, const std::vector<size_t>& ruta, int idx, int col) {
    if (tipo == Nodo::Equipo || tipo == Nodo::Bateria || tipo == Nodo::FV) {
        auto f = fila_equipo(const_cast<AppState*>(a), tipo, ruta, idx);
        if (!f) return false;
        switch (col) {
            case C_ELEMENTO: return f->tag != nullptr;
            case C_DESCRIPCION: case C_LINEA: case C_LONG: return true;
            case C_METODO: return f->cable->canalizaciones.empty();   // con canalizaciones es automático
            default: return false;
        }
    }
    const Cuadro* cu = const_cast<Proyecto&>(a->proyecto).cuadroPorRuta(ruta);
    if (!cu) return false;
    if (idx < 0) {
        switch (col) {
            case C_ELEMENTO: case C_DESCRIPCION: case C_TIPO: case C_FASES: case C_LINEA: case C_LONG:
            case C_EMER: return true;
            case C_METODO: return cu->cable.canalizaciones.empty();
            case C_KE: return ruta.size() > 1;   // el cuadro de origen no tiene Ke
            default: return false;
        }
    }
    if (size_t(idx) >= cu->cargas.size()) return false;
    switch (col) {
        case C_ELEMENTO: return !a->proyecto.datos.tagsAutomaticos;   // con TAG automáticos no se elige
        case C_ETA: return a->proyecto.datos.usaRendimiento(cu->cargas[size_t(idx)].tipo);   // «-»: no aplica
        case C_METODO: return cu->cargas[size_t(idx)].cable.canalizaciones.empty();
        case C_DESCRIPCION: case C_TIPO: case C_FASES: case C_LINEA: case C_LONG: case C_PINST:
        case C_KU: case C_KS: case C_KE: case C_COS: case C_EMER: return true;
        default: return false;
    }
}

static bool columna_desplegable(int col) { return col == C_TIPO || col == C_FASES || col == C_LINEA || col == C_METODO || col == C_EMER; }

// Número tal como se escribe en el campo de edición: coma decimal y sin ceros sobrantes
static std::string num_texto(double v) {
    std::string s = fmt(v, 4);
    while (!s.empty() && s.back() == '0') s.pop_back();
    if (!s.empty() && s.back() == ',') s.pop_back();
    return s;
}

static bool leer_num(std::string s, double& v) {
    s = trim(s);
    for (char& c: s) if (c == ',') c = '.';
    if (s.empty()) return false;
    char* fin = nullptr;
    v = g_ascii_strtod(s.c_str(), &fin);
    return fin && *fin == '\0' && std::isfinite(v);
}

// Edición de un cuadro en la lista: los mismos criterios que su diálogo
static bool aplicar_edicion_cuadro(AppState* a, Cuadro& c, int col, const std::string& t) {
    auto error = [a](const std::string& m) { show_toast(a->toasts, m); return false; };
    switch (col) {
        case C_ELEMENTO: {
            if (t.empty()) return error("El TAG del cuadro es obligatorio.");
            bool repetido = false;
            std::function<void(const std::vector<Cuadro>&)> buscar = [&](const std::vector<Cuadro>& cs) {
                for (const Cuadro& x: cs) { if (&x != &c && x.tag == t) repetido = true; buscar(x.subcuadros); }
            };
            buscar(a->proyecto.cuadros);
            if (repetido) return error("Ya existe otro cuadro con el TAG «" + t + "».");
            // Se mantienen las referencias por TAG (SAI alimentados desde el cuadro, fotovoltaica)
            for (EquipoEmergencia& e: a->proyecto.equipos) if (e.cuadroAlimentacion == c.tag) e.cuadroAlimentacion = t;
            for (InstalacionFV& f: a->proyecto.datos.fotovoltaica) if (f.cuadro == c.tag) f.cuadro = t;
            c.tag = t;
            break;
        }
        case C_DESCRIPCION: c.nombre = t; break;
        case C_TIPO:   // si el nombre era la descripción por defecto del tipo anterior, se actualiza
            if (c.nombre.empty() || c.nombre == tipoCuadro(c.tipo).descripcion) c.nombre = tipoCuadro(t).descripcion;
            c.tipo = t;
            break;
        case C_FASES: c.configFases = t; break;
        case C_LINEA: c.tipoLinea = t; break;
        case C_METODO: c.cable.metodo = t; break;
        case C_LONG: {
            double v = 0;
            if (t.empty()) { c.longitudM.reset(); break; }
            if (!leer_num(t, v) || v < 0) return error("La longitud debe ser un número mayor o igual que 0.");
            if (v == 0) c.longitudM.reset(); else c.longitudM = v;
            break;
        }
        case C_KE: {
            double v = 0;
            if (!leer_num(t, v) || v < 0 || v > 1) return error("El factor Ke debe estar entre 0 y 1.");
            c.ke = v;
            break;
        }
        case C_EMER:
            if (t.empty()) c.tagEmer.reset(); else c.tagEmer = t;
            if (!c.saiAlimentacion.empty() && (!c.tagEmer || *c.tagEmer != c.saiAlimentacion))
                c.saiAlimentacion.clear();   // otro equipo de emergencia: deja de colgar del SAI
            break;
        default: return false;
    }
    return true;
}

// Edición de un equipo de emergencia o de la batería en la lista
static bool aplicar_edicion_equipo(AppState* a, FilaEquipo f, int col, const std::string& t) {
    auto error = [a](const std::string& m) { show_toast(a->toasts, m); return false; };
    switch (col) {
        case C_ELEMENTO: {
            if (t.empty()) return error("El TAG es obligatorio.");
            for (const EquipoEmergencia& x: a->proyecto.equipos)
                if (&x != f.equipo && x.tag == t) return error("Ya existe un equipo de emergencia «" + t + "».");
            std::string viejo = *f.tag;
            *f.tag = t;
            recorrer_cuadros(a->proyecto.cuadros, [&](Cuadro& c) {   // referencias al equipo por su TAG
                if (c.tagEmer && *c.tagEmer == viejo) c.tagEmer = t;
                if (c.saiAlimentacion == viejo) c.saiAlimentacion = t;
                for (Carga& k: c.cargas) if (k.tagEmer && *k.tagEmer == viejo) k.tagEmer = t;
            });
            break;
        }
        case C_DESCRIPCION: *f.nombre = t; break;
        case C_LINEA: *f.tipoLinea = t; break;
        case C_METODO: f.cable->metodo = t; break;
        case C_LONG: {
            double v = 0;
            if (t.empty()) { f.longitud->reset(); break; }
            if (!leer_num(t, v) || v < 0) return error("La longitud debe ser un número mayor o igual que 0.");
            if (v == 0) f.longitud->reset(); else *f.longitud = v;
            break;
        }
        default: return false;
    }
    return true;
}

// Aplica el valor editado en la celda «col» de la fila (carga, cuadro o equipo); false (y un aviso) si no es válido
static bool aplicar_edicion(AppState* a, Nodo tipo, const std::vector<size_t>& ruta, int idx, int col, const std::string& valor) {
    if (!celda_editable(a, tipo, ruta, idx, col)) return false;
    if (auto f = fila_equipo(a, tipo, ruta, idx)) return aplicar_edicion_equipo(a, *f, col, trim(valor));
    Cuadro* cu = a->proyecto.cuadroPorRuta(ruta);
    if (!cu) return false;
    if (idx < 0) return aplicar_edicion_cuadro(a, *cu, col, trim(valor));
    Carga& c = cu->cargas[size_t(idx)];
    auto error = [a](const std::string& m) { show_toast(a->toasts, m); return false; };
    std::string t = trim(valor);
    double v = 0;
    bool vacio = t.empty();
    bool numero = !vacio && leer_num(t, v);
    if (col >= C_LONG && col <= C_KE && !vacio && !numero) return error("«" + t + "» no es un número válido.");
    switch (col) {
        case C_ELEMENTO: {
            if (vacio) return error("El TAG es obligatorio.");
            std::set<std::string> usados;
            recoger_tags(a->proyecto.cuadros, usados);
            if (t != c.tag && usados.count(t)) return error("Ya existe una carga con el TAG «" + t + "».");
            c.tag = t;
            break;
        }
        case C_DESCRIPCION: c.nombre = t; break;
        case C_TIPO: c.tipo = t; a->ultimoTipoCarga = t; break;
        case C_FASES: if (vacio) c.configFases.reset(); else c.configFases = t; break;
        case C_EMER: if (vacio) c.tagEmer.reset(); else c.tagEmer = t; break;
        case C_LINEA: c.tipoLinea = t; break;
        case C_METODO: c.cable.metodo = t; break;
        case C_LONG:
            if (numero && v < 0) return error("La longitud no puede ser negativa.");
            if (vacio || v == 0) c.longitudM.reset(); else c.longitudM = v;
            break;
        case C_PINST:
            if (vacio || v < 0) return error("La potencia nominal debe ser un número mayor o igual que 0 kW.");
            if (v == 0 && c.tipo != "RESERVA") return error("La potencia nominal debe ser mayor que 0 kW.");
            c.pNomKw = v;
            break;
        case C_KU: case C_KS: case C_KE: {
            if (vacio || v < 0 || v > 1) return error("Los factores Ku, Ks y Ke deben estar entre 0 y 1.");
            (col == C_KU ? c.ku : col == C_KS ? c.ks : c.ke) = v;
            break;
        }
        case C_COS:   // vacío = automático (tipo de carga o tabla de motores)
            if (vacio) { c.cosPhi.reset(); break; }
            if (v <= 0 || v > 1) return error("El cos φ debe ser mayor que 0 y no mayor que 1 (vacío = automático).");
            c.cosPhi = v;
            break;
        case C_ETA:   // vacío = automático (tabla de motores)
            if (vacio) { c.rendimientoPct.reset(); break; }
            if (v <= 0 || v > 100) return error("El rendimiento η debe ser mayor que 0 y no mayor que 100 % (vacío = automático).");
            c.rendimientoPct = v;
            break;
        default: return false;
    }
    return true;
}

struct EditorCelda {
    AppState* a = nullptr;
    GtkWidget* stack = nullptr;
    GtkWidget* editor = nullptr;      // campo de texto o desplegable, en la página «editar» del stack
    int col = 0;
    Nodo tipo = Nodo::Carga;            // carga, cuadro, equipo o batería
    std::vector<size_t> ruta;
    int idx = -1;
    std::string inicial;
    std::vector<std::string> valores;   // desplegable: valor interno de cada opción
    std::optional<std::string> elegido;
    bool terminado = false;
};

struct AplicarEdicion { AppState* a; Nodo tipo; std::vector<size_t> ruta; int idx; int col; std::string valor; };

// Termina la edición de una celda; con valor (y distinto del inicial) lo aplica al proyecto
static void terminar_edicion(EditorCelda* e, std::optional<std::string> valor) {
    if (e->terminado) return;
    e->terminado = true;
    // La celda queda libre en el acto: un nuevo doble clic ya puede abrir otro editor
    if (g_object_get_data(G_OBJECT(e->stack), "editor") == e->editor) g_object_set_data(G_OBJECT(e->stack), "editor", nullptr);
    if (valor && *valor != e->inicial) {
        // Se aplica fuera del manejador: refresh_all reconstruye la lista (y destruye esta celda)
        g_idle_add_full(G_PRIORITY_DEFAULT, [](gpointer p) -> gboolean {
            auto* c = static_cast<AplicarEdicion*>(p);
            if (aplicar_edicion(c->a, c->tipo, c->ruta, c->idx, c->col, c->valor)) {
                if (c->tipo == Nodo::Carga) c->a->cargasPorSeleccionar = {{c->ruta, c->idx}};   // un cuadro se reselecciona por su ruta
                if (!c->ruta.empty()) c->a->rutaSeleccionada = c->ruta;
                c->a->modificado = true;
                refresh_all(c->a);
            }
            return G_SOURCE_REMOVE;
        }, new AplicarEdicion{e->a, e->tipo, e->ruta, e->idx, e->col, *valor}, [](gpointer p) { delete static_cast<AplicarEdicion*>(p); });
    }
    gtk_stack_set_visible_child_name(GTK_STACK(e->stack), "ver");
    // El editor se retira después: ahora podría estar emitiendo la señal que ha llegado hasta aquí
    g_object_ref(e->stack);
    g_object_ref(e->editor);
    g_idle_add([](gpointer p) -> gboolean {
        auto* e = static_cast<EditorCelda*>(p);
        GtkWidget* stack = e->stack;
        GtkWidget* editor = e->editor;   // al retirarlo se libera «e» (va asociado al editor)
        if (gtk_widget_get_parent(editor) == stack) gtk_stack_remove(GTK_STACK(stack), editor);
        g_object_unref(editor);
        g_object_unref(stack);
        return G_SOURCE_REMOVE;
    }, e);
}

static void editor_tecla_escape(GtkWidget* w, EditorCelda* e) {
    GtkEventController* k = gtk_event_controller_key_new();
    g_signal_connect(k, "key-pressed", G_CALLBACK(+[](GtkEventControllerKey*, guint key, guint, GdkModifierType, gpointer d) -> gboolean {
        if (key != GDK_KEY_Escape) return FALSE;
        terminar_edicion(static_cast<EditorCelda*>(d), std::nullopt);
        return TRUE;
    }), e);
    gtk_widget_add_controller(w, k);
}

// Etiquetas de las opciones de un desplegable; «recortar»: con puntos suspensivos si no caben
static GtkListItemFactory* fabrica_etiquetas(bool recortar) {
    GtkListItemFactory* f = gtk_signal_list_item_factory_new();
    g_signal_connect(f, "setup", G_CALLBACK(+[](GtkSignalListItemFactory*, GObject* o, gpointer r) {
        GtkWidget* l = gtk_label_new("");
        gtk_label_set_xalign(GTK_LABEL(l), 0.0f);
        if (r) gtk_label_set_ellipsize(GTK_LABEL(l), PANGO_ELLIPSIZE_END);
        gtk_list_item_set_child(GTK_LIST_ITEM(o), l);
    }), GINT_TO_POINTER(recortar));
    g_signal_connect(f, "bind", G_CALLBACK(+[](GtkSignalListItemFactory*, GObject* o, gpointer) {
        GtkListItem* li = GTK_LIST_ITEM(o);
        gtk_label_set_text(GTK_LABEL(gtk_list_item_get_child(li)),
                           gtk_string_object_get_string(GTK_STRING_OBJECT(gtk_list_item_get_item(li))));
    }), nullptr);
    return f;
}

// Coloca el editor en la celda; la edición («e») queda asociada al editor y se libera con él
static void conectar_editor(EditorCelda* e, const char* nombre) {
    g_object_set_data_full(G_OBJECT(e->editor), "edicion", e, [](gpointer p) { delete static_cast<EditorCelda*>(p); });
    g_object_set_data(G_OBJECT(e->stack), "editor", e->editor);
    gtk_stack_add_named(GTK_STACK(e->stack), e->editor, nombre);
    gtk_stack_set_visible_child(GTK_STACK(e->stack), e->editor);
}

// Empieza a editar la celda (de una carga o de un cuadro, si la columna se puede editar); true si lo hace
static bool empezar_edicion(AppState* a, GtkWidget* stack) {
    const char* clave = static_cast<const char*>(g_object_get_data(G_OBJECT(stack), "fila"));
    int col = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(stack), "col"));
    if (!clave) return false;
    if (g_object_get_data(G_OBJECT(stack), "editor")) return true;   // ya se está editando
    std::vector<size_t> ruta;
    int idx = -1;
    leer_clave_carga(clave, ruta, idx);
    Nodo tipo = Nodo(GPOINTER_TO_INT(g_object_get_data(G_OBJECT(stack), "nodo")) - 1);
    if (!celda_editable(a, tipo, ruta, idx, col)) return false;
    auto* e = new EditorCelda;
    e->a = a; e->stack = stack; e->col = col; e->tipo = tipo; e->ruta = ruta; e->idx = idx;
    std::optional<FilaEquipo> eq = fila_equipo(a, tipo, ruta, idx);
    Cuadro* cu = eq ? nullptr : a->proyecto.cuadroPorRuta(ruta);
    const bool esCuadro = !eq && tipo == Nodo::Cuadro;
    static const Carga sinCarga;
    const Carga& c = (eq || esCuadro) ? sinCarga : cu->cargas[size_t(idx)];
    const DatosGenerales& dg = a->proyecto.datos;

    if (columna_desplegable(col)) {
        std::vector<std::string> etiquetas;
        auto opcion = [&](const std::string& valor, const std::string& etiqueta) { e->valores.push_back(valor); etiquetas.push_back(etiqueta); };
        if (eq) {
            if (col == C_LINEA) {
                e->inicial = *eq->tipoLinea;
                for (const std::string& t: tiposLinea()) opcion(t, t);
            } else {
                e->inicial = eq->cable->metodo;
                opcion("", "Sin especificar");
                for (const MetodoInstalacion& m: metodosInstalacion()) opcion(m.codigo, m.codigo + " — " + m.descripcion);
            }
        } else if (esCuadro) {
            if (col == C_TIPO) {
                e->inicial = cu->tipo;
                for (const TipoCuadro& t: tiposCuadro()) opcion(t.tipo, t.tipo + " — " + t.descripcion);
            } else if (col == C_LINEA) {
                e->inicial = cu->tipoLinea;
                for (const std::string& t: tiposLinea()) opcion(t, t);
            } else if (col == C_METODO) {
                e->inicial = cu->cable.metodo;
                opcion("", "Sin especificar");
                for (const MetodoInstalacion& m: metodosInstalacion()) opcion(m.codigo, m.codigo + " — " + m.descripcion);
            } else if (col == C_FASES) {
                e->inicial = cu->configFases;
                for (const std::string& f: configuracionesFases()) opcion(f, f);
            } else {
                e->inicial = cu->tagEmer.value_or("");
                opcion("", "No aplica");
                for (const EquipoEmergencia& eq: a->proyecto.equipos) opcion(eq.tag, etiqueta_equipo(eq));
            }
        } else if (col == C_TIPO) {
            e->inicial = c.tipo;
            for (const TipoCargaDef& t: dg.tiposCarga) opcion(t.nombre, dg.descripcionTipo(t.nombre));
            if (std::find(e->valores.begin(), e->valores.end(), c.tipo) == e->valores.end()) opcion(c.tipo, dg.descripcionTipo(c.tipo));
        } else if (col == C_LINEA) {
            e->inicial = c.tipoLinea;
            for (const std::string& t: tiposLinea()) opcion(t, t);
        } else if (col == C_METODO) {
            e->inicial = c.cable.metodo;
            opcion("", "Sin especificar");
            for (const MetodoInstalacion& m: metodosInstalacion()) opcion(m.codigo, m.codigo + " — " + m.descripcion);
        } else if (col == C_FASES) {
            e->inicial = c.configFases.value_or("");
            opcion("", "Automática (según equipo de emergencia)");
            for (const std::string& f: configuracionesFases()) opcion(f, f);
        } else {
            e->inicial = c.tagEmer.value_or("");
            opcion("", "No aplica");
            for (const EquipoEmergencia& eq: a->proyecto.equipos) opcion(eq.tag, etiqueta_equipo(eq));
        }
        GtkStringList* modelo = gtk_string_list_new(nullptr);
        guint actual = GTK_INVALID_LIST_POSITION;
        for (size_t i = 0; i < etiquetas.size(); i++) {
            gtk_string_list_append(modelo, etiquetas[i].c_str());
            if (e->valores[i] == e->inicial) actual = guint(i);
        }
        GtkWidget* dd = gtk_drop_down_new(G_LIST_MODEL(modelo), nullptr);
        // En la celda, el texto se recorta (no ensancha la columna); en la lista se ve entero
        gtk_drop_down_set_factory(GTK_DROP_DOWN(dd), fabrica_etiquetas(true));
        gtk_drop_down_set_list_factory(GTK_DROP_DOWN(dd), fabrica_etiquetas(false));
        gtk_widget_add_css_class(dd, "celda-editor");
        e->editor = dd;
        gtk_drop_down_set_selected(GTK_DROP_DOWN(dd), actual);
        conectar_editor(e, "editar");
        g_signal_connect(dd, "notify::selected", G_CALLBACK(+[](GObject* dd, GParamSpec*, gpointer d) {
            auto* e = static_cast<EditorCelda*>(d);
            guint i = gtk_drop_down_get_selected(GTK_DROP_DOWN(dd));
            if (i < e->valores.size()) e->elegido = e->valores[i];
        }), e);
        // Al cerrarse la lista de opciones termina la edición (con la opción elegida, si se eligió alguna).
        // Se hace en diferido: el desplegable cierra la lista ANTES de cambiar la opción seleccionada, y
        // ocultarlo mientras GTK aún procesa el clic en la lista hace que el programa se cierre
        for (GtkWidget* w = gtk_widget_get_first_child(dd); w; w = gtk_widget_get_next_sibling(w))
            if (GTK_IS_POPOVER(w))
                g_signal_connect(w, "closed", G_CALLBACK(+[](GtkPopover*, gpointer d) {
                    GtkWidget* editor = static_cast<EditorCelda*>(d)->editor;
                    g_idle_add([](gpointer p) -> gboolean {
                        GtkWidget* editor = static_cast<GtkWidget*>(p);   // retiene la edición asociada
                        auto* e = static_cast<EditorCelda*>(g_object_get_data(G_OBJECT(editor), "edicion"));
                        if (e) terminar_edicion(e, e->elegido);
                        g_object_unref(editor);
                        return G_SOURCE_REMOVE;
                    }, g_object_ref(editor));
                }), e);
        editor_tecla_escape(dd, e);
        gtk_widget_grab_focus(dd);
        // La lista se despliega cuando el desplegable ya tiene tamaño y posición
        g_idle_add([](gpointer p) -> gboolean {
            GtkWidget* dd = static_cast<GtkWidget*>(p);
            if (gtk_widget_get_parent(dd) && gtk_widget_get_mapped(dd)) g_signal_emit_by_name(dd, "activate");
            g_object_unref(dd);
            return G_SOURCE_REMOVE;
        }, g_object_ref(dd));
        return true;
    }

    if (eq) switch (col) {
        case C_ELEMENTO: e->inicial = *eq->tag; break;
        case C_DESCRIPCION: e->inicial = *eq->nombre; break;
        case C_LONG: e->inicial = *eq->longitud ? num_texto(**eq->longitud) : ""; break;
    } else if (esCuadro) switch (col) {
        case C_ELEMENTO: e->inicial = cu->tag; break;
        case C_DESCRIPCION: e->inicial = cu->nombre; break;
        case C_KE: e->inicial = num_texto(cu->ke); break;
        case C_LONG: e->inicial = cu->longitudM ? num_texto(*cu->longitudM) : ""; break;
    } else switch (col) {
        case C_ELEMENTO: e->inicial = c.tag; break;
        case C_DESCRIPCION: e->inicial = c.nombre; break;
        case C_LONG: e->inicial = c.longitudM ? num_texto(*c.longitudM) : ""; break;
        case C_PINST: e->inicial = num_texto(c.pNomKw); break;
        case C_KU: e->inicial = num_texto(c.ku); break;
        case C_KS: e->inicial = num_texto(c.ks); break;
        case C_KE: e->inicial = num_texto(c.ke); break;
        case C_COS: e->inicial = c.cosPhi ? num_texto(*c.cosPhi) : ""; break;
        case C_ETA: e->inicial = c.rendimientoPct ? num_texto(*c.rendimientoPct) : ""; break;
    }
    GtkWidget* entry = gtk_entry_new();
    gtk_editable_set_width_chars(GTK_EDITABLE(entry), 1);   // ocupa el ancho de la celda, sin ensancharla
    gtk_widget_add_css_class(entry, "celda-editor");
    e->editor = entry;
    gtk_editable_set_text(GTK_EDITABLE(entry), e->inicial.c_str());
    if (!esCuadro && col == C_COS) gtk_entry_set_placeholder_text(GTK_ENTRY(entry), ("auto (" + fmt(c.cosEfectivo, 3) + ")").c_str());
    if (!esCuadro && col == C_ETA) gtk_entry_set_placeholder_text(GTK_ENTRY(entry), ("auto (" + fmt(c.etaPct, 1) + ")").c_str());
    if (col == C_LONG) gtk_entry_set_placeholder_text(GTK_ENTRY(entry), "sin definir");
    if (col >= C_LONG && col <= C_KE) gtk_entry_set_alignment(GTK_ENTRY(entry), 1.0f);
    g_signal_connect(entry, "activate", G_CALLBACK(+[](GtkEntry* en, gpointer d) {
        terminar_edicion(static_cast<EditorCelda*>(d), std::string(gtk_editable_get_text(GTK_EDITABLE(en))));
    }), e);
    editor_tecla_escape(entry, e);
    GtkEventController* foco = gtk_event_controller_focus_new();   // al salir del campo se guarda
    g_signal_connect(foco, "leave", G_CALLBACK(+[](GtkEventControllerFocus*, gpointer d) {
        auto* e = static_cast<EditorCelda*>(d);
        terminar_edicion(e, std::string(gtk_editable_get_text(GTK_EDITABLE(e->editor))));
    }), e);
    gtk_widget_add_controller(entry, foco);
    conectar_editor(e, "editar");
    gtk_widget_grab_focus(entry);
    return true;
}

// Celda de la lista: etiqueta dentro de un stack que admite edición con doble clic
static GtkWidget* celda_nueva(int col, float xalign) {
    GtkWidget* lbl = gtk_label_new("");
    gtk_label_set_xalign(GTK_LABEL(lbl), xalign);
    gtk_label_set_ellipsize(GTK_LABEL(lbl), PANGO_ELLIPSIZE_END);
    GtkWidget* stack = gtk_stack_new();
    gtk_stack_set_hhomogeneous(GTK_STACK(stack), FALSE);
    gtk_stack_set_interpolate_size(GTK_STACK(stack), FALSE);
    gtk_stack_add_named(GTK_STACK(stack), lbl, "ver");
    gtk_widget_set_hexpand(stack, TRUE);
    g_object_set_data(G_OBJECT(stack), "col", GINT_TO_POINTER(col));
    GtkGesture* g = gtk_gesture_click_new();
    gtk_gesture_single_set_button(GTK_GESTURE_SINGLE(g), GDK_BUTTON_PRIMARY);
    g_signal_connect(g, "pressed", G_CALLBACK(+[](GtkGestureClick* g, int n, double, double, gpointer) {
        if (n != 2 || !g_app) return;
        GtkWidget* stack = gtk_event_controller_get_widget(GTK_EVENT_CONTROLLER(g));
        // Si la celda se edita, el doble clic no llega a la fila (que abriría el diálogo de la carga)
        if (empezar_edicion(g_app, stack)) gtk_gesture_set_state(GTK_GESTURE(g), GTK_EVENT_SEQUENCE_CLAIMED);
    }), nullptr);
    gtk_widget_add_controller(stack, GTK_EVENT_CONTROLLER(g));
    return stack;
}

static GtkWidget* celda_etiqueta(GtkWidget* stack) { return gtk_stack_get_child_by_name(GTK_STACK(stack), "ver"); }

// Al reutilizar la celda para otra fila se abandona la edición en curso
static void celda_vincular(GtkWidget* stack, const ArchNode* n, int col) {
    if (GtkWidget* ed = static_cast<GtkWidget*>(g_object_get_data(G_OBJECT(stack), "editor")))
        if (auto* e = static_cast<EditorCelda*>(g_object_get_data(G_OBJECT(ed), "edicion"))) terminar_edicion(e, std::nullopt);
    // Filas editables: cargas y cuadros («fila»: ruta del cuadro e índice de la carga, -1 para el cuadro)
    bool editable = n->tipo == Nodo::Carga || n->tipo == Nodo::Cuadro || n->tipo == Nodo::Equipo || n->tipo == Nodo::Bateria ||
                    n->tipo == Nodo::FV;
    int idx = (n->tipo == Nodo::Carga || n->tipo == Nodo::Equipo || n->tipo == Nodo::FV) ? n->idx : -1;
    g_object_set_data_full(G_OBJECT(stack), "fila", editable ? g_strdup(clave_carga(n->ruta, idx).c_str()) : nullptr, g_free);
    g_object_set_data(G_OBJECT(stack), "nodo", GINT_TO_POINTER(int(n->tipo) + 1));
    GtkWidget* lbl = celda_etiqueta(stack);
    gtk_label_set_text(GTK_LABEL(lbl), n->col[col].c_str());
    std::string tip = n->col[col];
    if (col == C_SECCION || col == C_CDT) tip = n->detalleLinea;
    else if ((n->errores >> col) & 1u) tip = n->avisos;
    else if (editable && g_app && celda_editable(g_app, n->tipo, n->ruta, idx, col)) tip += (tip.empty() ? "" : "\n") + std::string("Doble clic para editar");
    gtk_widget_set_tooltip_text(lbl, tip.empty() ? nullptr : tip.c_str());
}

// Fondo de la celda: filas de cuadro con el color de resalte; valores calculados de las cargas, en gris
static void estilo_celda(GtkWidget* child, const ArchNode* n, int col) {
    GtkWidget* celda = gtk_widget_get_parent(child);   // celda de la GtkColumnView que contiene el widget
    if (!celda) return;
    bool cuadro = n->tipo == Nodo::Cuadro || n->tipo == Nodo::Grupo;   // cuadros y grupos («Equipos»)
    bool calculada = !cuadro && (col == C_PDEM || col == C_QDEM || col == C_SDEM || col == C_CABLE || col == C_SECCION || col == C_CDT);
    if (cuadro) gtk_widget_add_css_class(celda, "celda-cuadro"); else gtk_widget_remove_css_class(celda, "celda-cuadro");
    if (calculada) gtk_widget_add_css_class(celda, "celda-calculada"); else gtk_widget_remove_css_class(celda, "celda-calculada");
    if ((n->errores >> col) & 1u) gtk_widget_add_css_class(celda, "celda-error"); else gtk_widget_remove_css_class(celda, "celda-error");
}

static void col_setup(GtkSignalListItemFactory*, GObject* obj, gpointer data) {
    int col = GPOINTER_TO_INT(data);
    GtkListItem* li = GTK_LIST_ITEM(obj);
    if (col == C_ELEMENTO) {
        GtkWidget* exp = gtk_tree_expander_new();
        GtkWidget* box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
        GtkWidget* img = gtk_image_new();
        gtk_box_append(GTK_BOX(box), img);
        gtk_box_append(GTK_BOX(box), celda_nueva(col, 0.0f));
        gtk_tree_expander_set_child(GTK_TREE_EXPANDER(exp), box);
        gtk_list_item_set_child(li, exp);
    } else if (col == C_AVISOS) {
        GtkWidget* img = gtk_image_new_from_icon_name("dialog-warning-symbolic");
        gtk_widget_add_css_class(img, "warning");
        gtk_list_item_set_child(li, img);
    } else {
        bool numerica = (col >= C_LONG && col <= C_KE) || col == C_CDT;
        GtkWidget* stack = celda_nueva(col, numerica ? 1.0f : 0.0f);
        if (numerica) gtk_widget_add_css_class(celda_etiqueta(stack), "numeric");
        gtk_list_item_set_child(li, stack);
    }
}

static void col_bind(GtkSignalListItemFactory*, GObject* obj, gpointer data) {
    int col = GPOINTER_TO_INT(data);
    GtkListItem* li = GTK_LIST_ITEM(obj);
    GtkTreeListRow* row = GTK_TREE_LIST_ROW(gtk_list_item_get_item(li));
    ArchNode* n = nodo_de_fila(row);
    if (!n) return;
    bool destacado = n->tipo == Nodo::Grupo || n->tipo == Nodo::Cuadro;
    GtkWidget* child = gtk_list_item_get_child(li);
    estilo_celda(child, n, col);

    if (col == C_ELEMENTO) {
        gtk_tree_expander_set_list_row(GTK_TREE_EXPANDER(child), row);
        GtkWidget* box = gtk_tree_expander_get_child(GTK_TREE_EXPANDER(child));
        GtkWidget* img = gtk_widget_get_first_child(box);
        GtkWidget* stack = gtk_widget_get_next_sibling(img);
        gtk_image_set_from_icon_name(GTK_IMAGE(img), n->icono.c_str());
        celda_vincular(stack, n, col);
        GtkWidget* lbl = celda_etiqueta(stack);
        if (destacado) gtk_widget_add_css_class(lbl, "heading"); else gtk_widget_remove_css_class(lbl, "heading");
    } else if (col == C_AVISOS) {
        gtk_widget_set_visible(child, !n->avisos.empty());
        gtk_widget_set_tooltip_text(child, n->avisos.empty() ? nullptr : n->avisos.c_str());
    } else {
        celda_vincular(child, n, col);
        GtkWidget* lbl = celda_etiqueta(child);
        if (destacado && col >= C_PINST && col <= C_KE) gtk_widget_add_css_class(lbl, "heading");
        else gtk_widget_remove_css_class(lbl, "heading");
    }
}

// ── Preferencias del programa (~/.config/electrical-tools/preferencias.ini) ──
// De momento, los anchos de las columnas de la lista de cargas (grupo «columnas», clave = nombre de la columna)
static const char* const CLAVE_COLUMNA[N_COLS] = {
    "elemento", "descripcion", "tipo", "fases", "linea", "cable", "longitud", "p_inst", "p_dem", "q_dem", "s_dem",
    "cos_phi", "rendimiento", "ku", "ks", "ke", "emergencia", "metodo", "seccion", "cdt", "canalizacion", "avisos"};

static std::string ruta_preferencias() {
    return (std::filesystem::u8path(g_get_user_config_dir()) / "electrical-tools" / "preferencias.ini").u8string();
}

static GKeyFile* preferencias() {
    static GKeyFile* kf = nullptr;
    if (!kf) {
        kf = g_key_file_new();
        g_key_file_load_from_file(kf, ruta_preferencias().c_str(), G_KEY_FILE_KEEP_COMMENTS, nullptr);   // puede no existir
    }
    return kf;
}

// Se escribe un momento después del último cambio (al arrastrar una columna llegan muchos)
static void guardar_preferencias_diferido() {
    static guint pendiente = 0;
    if (pendiente) g_source_remove(pendiente);
    pendiente = g_timeout_add(500, [](gpointer) -> gboolean {
        pendiente = 0;
        std::error_code ec;
        std::filesystem::create_directories(std::filesystem::u8path(ruta_preferencias()).parent_path(), ec);
        g_key_file_save_to_file(preferencias(), ruta_preferencias().c_str(), nullptr);
        return G_SOURCE_REMOVE;
    }, nullptr);
}

static GtkColumnViewColumn* nueva_columna(GtkColumnView* cv, const char* titulo, int col, int ancho, bool expandir = false) {
    GtkListItemFactory* f = gtk_signal_list_item_factory_new();
    g_signal_connect(f, "setup", G_CALLBACK(col_setup), GINT_TO_POINTER(col));
    g_signal_connect(f, "bind", G_CALLBACK(col_bind), GINT_TO_POINTER(col));
    GtkColumnViewColumn* c = gtk_column_view_column_new(titulo, f);
    gtk_column_view_column_set_resizable(c, TRUE);
    // Ancho guardado en las preferencias (si lo hay); al cambiarlo arrastrando se vuelve a guardar
    GError* err = nullptr;
    int guardado = g_key_file_get_integer(preferencias(), "columnas", CLAVE_COLUMNA[col], &err);
    if (!err && guardado > 10) ancho = guardado;
    g_clear_error(&err);
    if (ancho > 0) gtk_column_view_column_set_fixed_width(c, ancho);
    g_signal_connect(c, "notify::fixed-width", G_CALLBACK(+[](GtkColumnViewColumn* c, GParamSpec*, gpointer d) {
        int w = gtk_column_view_column_get_fixed_width(c);
        if (w <= 0) return;
        g_key_file_set_integer(preferencias(), "columnas", CLAVE_COLUMNA[GPOINTER_TO_INT(d)], w);
        guardar_preferencias_diferido();
    }), GINT_TO_POINTER(col));
    gtk_column_view_column_set_expand(c, expandir);
    gtk_column_view_append_column(cv, c);
    g_object_unref(c);
    return c;
}

// ─────────────────────────────────────────────────────────────────────────────
//  Diálogo «Nueva carga»
// ─────────────────────────────────────────────────────────────────────────────

static void refresh_all(AppState* a);
static void refresh_general(AppState* a);
static void dlgc_refrescar(DlgCuadro* d);

// Sección «Cable» de un diálogo (cargas, cuadros y equipos): polaridad y propiedades del cable, como en
// CIEBT; la designación UNE se deduce de ellas y se muestra al momento
struct SeccionCable {
    AdwComboRow *polaridad = nullptr, *nivel = nullptr, *metal = nullptr, *aislamiento = nullptr;
    AdwSwitchRow *libreHalogenos = nullptr, *resistenteFuego = nullptr, *apantallado = nullptr, *armado = nullptr;
    GtkWidget* designacion = nullptr;
    // Instalación de la línea (para el cálculo de la sección)
    AdwComboRow* metodo = nullptr;              // índice 0 = sin especificar
    AdwSpinRow *temperatura = nullptr, *fAgrupamiento = nullptr;
    AdwSwitchRow* riesgoIncendio = nullptr;     // local con riesgo de incendio o explosión
    AdwComboRow* proteccion = nullptr;          // B, C, D o gG
    AdwSpinRow* longitudRow = nullptr;          // sólo si la longitud no está ya en el diálogo (cuadros y equipos)
    std::vector<std::pair<AdwSwitchRow*, std::string>> canalizaciones;   // canalizaciones del proyecto (marcadas = la línea pasa)
    std::vector<std::string> canalizacionesOtras;   // asignadas pero que ya no existen (se conservan)
    GtkWidget* expCanal = nullptr;
    double tempRefMostrada = 40;                // temperatura de referencia del método mostrado
    bool actualizando = false;
    std::function<void()> alCambiar;   // aviso al diálogo (p. ej. para recalcular sus resultados)
    void leer(Cable& c, std::string& pol) const;
    std::optional<double> longitud() const;
    void actualizar();
};

struct DlgCarga {
    AppState* a = nullptr;
    AdwDialog* dialog = nullptr;
    AdwToastOverlay* toasts = nullptr;
    std::vector<std::vector<size_t>> rutas;
    std::vector<std::string> equipos;
    AdwComboRow *cuadro = nullptr, *tipo = nullptr, *fases = nullptr, *emer = nullptr, *zona = nullptr;
    std::vector<std::string> zonas;     // TAG de las zonas, en el orden del combo
    bool zonaElegida = false;           // el usuario ha cambiado la zona: ya no sigue a la del cuadro
    bool ajustandoZona = false;
    std::vector<std::string> tipos;     // nombres de los tipos de carga del proyecto (orden del combo)
    AdwEntryRow *nombre = nullptr, *tag = nullptr;
    AdwSpinRow *cantidad = nullptr, *pNom = nullptr, *cos = nullptr, *eta = nullptr, *ku = nullptr, *ks = nullptr, *ke = nullptr;
    AdwSpinRow* longitud = nullptr;
    SeccionCable* cable = nullptr;                      // polaridad y cable de la línea
    AdwSwitchRow *cosAuto = nullptr, *etaAuto = nullptr;
    // Modo edición: carga existente (cuadro de origen e índice); editIdx < 0 = nueva carga
    std::vector<size_t> rutaOrigen;
    int editIdx = -1;
    std::string tagOriginal;
    GtkWidget *rFases = nullptr, *rCos = nullptr, *rEta = nullptr, *rPabs = nullptr, *rPdem = nullptr,
              *rSdem = nullptr, *rSemer = nullptr, *rAvisos = nullptr;
    bool actualizando = false;
};

static void recoger_cuadros(const std::vector<Cuadro>& cs, std::vector<size_t> base, int nivel,
                            std::vector<std::vector<size_t>>& rutas, std::vector<std::string>& etiquetas) {
    for (size_t i = 0; i < cs.size(); i++) {
        std::vector<size_t> r = base; r.push_back(i);
        std::string sangria;
        for (int k = 0; k < nivel; k++) sangria += "    ";
        etiquetas.push_back(sangria + (nivel ? "↳ " : "") + cs[i].tag + " — " + cs[i].nombre);
        rutas.push_back(r);
        recoger_cuadros(cs[i].subcuadros, r, nivel + 1, rutas, etiquetas);
    }
}

static void recoger_tags(const std::vector<Cuadro>& cs, std::set<std::string>& tags) {
    for (const Cuadro& c: cs) {
        for (const Carga& x: c.cargas) tags.insert(x.tag);
        for (const Bateria& b: c.baterias) tags.insert(b.tag);
        recoger_tags(c.subcuadros, tags);
    }
}

static std::string tipo_sel(DlgCarga* d) {
    guint i = adw_combo_row_get_selected(d->tipo);
    return i < d->tipos.size() ? d->tipos[i] : "GENERAL";
}

static Carga dlg_leer(DlgCarga* d) {
    Carga c;
    c.tipo = tipo_sel(d);
    c.nombre = trim(gtk_editable_get_text(GTK_EDITABLE(d->nombre)));
    c.pNomKw = adw_spin_row_get_value(d->pNom);
    guint f = adw_combo_row_get_selected(d->fases);
    if (f > 0 && f <= configuracionesFases().size()) c.configFases = configuracionesFases()[f - 1];
    if (!adw_switch_row_get_active(d->cosAuto)) c.cosPhi = adw_spin_row_get_value(d->cos);
    if (d->a->proyecto.datos.usaRendimiento(c.tipo) && !adw_switch_row_get_active(d->etaAuto)) c.rendimientoPct = adw_spin_row_get_value(d->eta);
    c.ku = adw_spin_row_get_value(d->ku);
    c.ks = adw_spin_row_get_value(d->ks);
    c.ke = adw_spin_row_get_value(d->ke);
    guint e = adw_combo_row_get_selected(d->emer);
    if (e > 0 && e <= d->equipos.size()) c.tagEmer = d->equipos[e - 1];
    double l = adw_spin_row_get_value(d->longitud);
    if (l > 0) c.longitudM = l;
    d->cable->leer(c.cable, c.tipoLinea);
    guint z = adw_combo_row_get_selected(d->zona);
    if (z < d->zonas.size()) c.zona = d->zonas[z];
    return c;
}

static void set_resultado(GtkWidget* lbl, const std::string& s) { gtk_label_set_text(GTK_LABEL(lbl), s.c_str()); }

static void dlg_actualizar(DlgCarga* d) {
    if (d->actualizando) return;
    d->actualizando = true;

    std::string tipo = tipo_sel(d);
    bool conEta = d->a->proyecto.datos.usaRendimiento(tipo);
    gtk_widget_set_visible(GTK_WIDGET(d->etaAuto), conEta);
    gtk_widget_set_visible(GTK_WIDGET(d->eta), conEta);
    bool cosAuto = adw_switch_row_get_active(d->cosAuto);
    bool etaAuto = adw_switch_row_get_active(d->etaAuto);
    gtk_widget_set_sensitive(GTK_WIDGET(d->cos), !cosAuto);
    gtk_widget_set_sensitive(GTK_WIDGET(d->eta), !etaAuto);

    Carga c = dlg_leer(d);
    std::optional<std::string> fasesEquipo;
    if (c.tagEmer)
        for (const EquipoEmergencia& e: d->a->proyecto.equipos)
            if (e.tag == *c.tagEmer) fasesEquipo = e.fases;
    c.calcular(d->a->proyecto.datos, fasesEquipo);

    // Con «automático» activo, el campo muestra el valor que se usará en el cálculo
    if (cosAuto) adw_spin_row_set_value(d->cos, c.cosEfectivo);
    if (conEta && etaAuto) adw_spin_row_set_value(d->eta, c.etaPct);

    int n = int(adw_spin_row_get_value(d->cantidad));
    auto conTotal = [&](double v, const char* unidad) {
        std::string s = fmt(v) + " " + unidad;
        if (n > 1) s += "  (×" + std::to_string(n) + " = " + fmt(v * n) + " " + unidad + ")";
        return s;
    };
    set_resultado(d->rFases, c.fases + " / " + fmt(c.tensionV, 0) + " V");
    set_resultado(d->rCos, fmt(c.cosEfectivo, 3));
    set_resultado(d->rEta, conEta ? fmt(c.etaPct, 1) + " %" : "—");
    set_resultado(d->rPabs, conTotal(c.nKw, "kW"));
    set_resultado(d->rPdem, conTotal(c.pKw, "kW"));
    set_resultado(d->rSdem, conTotal(c.sKva, "kVA"));
    set_resultado(d->rSemer, conTotal(c.sEmerKva, "kVA"));
    set_resultado(d->rAvisos, c.avisos.empty() ? "Ninguno" : unir(c.avisos, "; "));

    d->actualizando = false;
}

static void dlg_on_notify(GObject*, GParamSpec*, gpointer data) { dlg_actualizar(static_cast<DlgCarga*>(data)); }
static void dlg_on_changed(GtkEditable*, gpointer data) { dlg_actualizar(static_cast<DlgCarga*>(data)); }

static void dlg_on_cancel(GtkButton*, gpointer data) { adw_dialog_close(static_cast<DlgCarga*>(data)->dialog); }

static void dlg_on_delete(GtkButton*, gpointer data) {
    DlgCarga* d = static_cast<DlgCarga*>(data);
    {
        AdwAlertDialog* al = ADW_ALERT_DIALOG(adw_alert_dialog_new(("¿Eliminar la carga " + d->tagOriginal + "?").c_str(), nullptr));
        adw_alert_dialog_add_response(al, "cancelar", "Cancelar");
        adw_alert_dialog_add_response(al, "eliminar", "Eliminar");
        adw_alert_dialog_set_response_appearance(al, "eliminar", ADW_RESPONSE_DESTRUCTIVE);
        adw_alert_dialog_set_close_response(al, "cancelar");
        g_signal_connect(al, "response", G_CALLBACK(+[](AdwAlertDialog*, const char* resp, gpointer data) {
            if (g_strcmp0(resp, "eliminar") != 0) return;
            DlgCarga* d = static_cast<DlgCarga*>(data);
            Cuadro* c = d->a->proyecto.cuadroPorRuta(d->rutaOrigen);
            if (c && d->editIdx >= 0 && size_t(d->editIdx) < c->cargas.size()) {
                c->cargas.erase(c->cargas.begin() + d->editIdx);
                d->a->modificado = true;
                std::string msg = "Carga " + d->tagOriginal + " eliminada";
                AppState* a = d->a;
                adw_dialog_close(d->dialog);
                refresh_all(a);
                show_toast(a->toasts, msg);
            }
        }), d);
        adw_dialog_present(ADW_DIALOG(al), GTK_WIDGET(d->dialog));
    }
}

static void dlg_on_add(GtkButton*, gpointer data) {
    DlgCarga* d = static_cast<DlgCarga*>(data);
    AppState* a = d->a;

    guint ic = adw_combo_row_get_selected(d->cuadro);
    Cuadro* cu = ic < d->rutas.size() ? a->proyecto.cuadroPorRuta(d->rutas[ic]) : nullptr;
    if (!cu) { show_toast(d->toasts, "Selecciona el cuadro donde conectar la carga."); return; }

    Carga base = dlg_leer(d);
    if (base.pNomKw <= 0 && base.tipo != "RESERVA") {
        show_toast(d->toasts, "La potencia nominal debe ser mayor que 0 kW.");
        gtk_widget_grab_focus(GTK_WIDGET(d->pNom));
        return;
    }
    if (d->editIdx >= 0) {
        Cuadro* origen = a->proyecto.cuadroPorRuta(d->rutaOrigen);
        if (!origen || size_t(d->editIdx) >= origen->cargas.size()) { adw_dialog_close(d->dialog); return; }
        base.tag = d->tagOriginal;
        if (!a->proyecto.datos.tagsAutomaticos) {
            std::string t = trim(gtk_editable_get_text(GTK_EDITABLE(d->tag)));
            if (t.empty()) { show_toast(d->toasts, "El TAG es obligatorio."); return; }
            std::set<std::string> usados;
            recoger_tags(a->proyecto.cuadros, usados);
            if (t != d->tagOriginal && usados.count(t)) { show_toast(d->toasts, "Ya existe una carga con el TAG «" + t + "»."); return; }
            base.tag = t;
        }
        if (d->rutas[ic] == d->rutaOrigen) {
            origen->cargas[size_t(d->editIdx)] = base;
        } else {   // se cambia de cuadro
            origen->cargas.erase(origen->cargas.begin() + d->editIdx);
            a->proyecto.cuadroPorRuta(d->rutas[ic])->cargas.push_back(base);
        }
        a->rutaSeleccionada = d->rutas[ic];
        a->modificado = true;
        refresh_all(a);
        adw_dialog_close(d->dialog);
        return;
    }

    int n = std::max(1, int(adw_spin_row_get_value(d->cantidad)));

    std::vector<std::string> tags(n);
    if (!a->proyecto.datos.tagsAutomaticos) {
        std::string t = trim(gtk_editable_get_text(GTK_EDITABLE(d->tag)));
        if (t.empty()) { show_toast(d->toasts, "El TAG es obligatorio (los TAG automáticos están desactivados)."); gtk_widget_grab_focus(GTK_WIDGET(d->tag)); return; }
        std::set<std::string> usados;
        recoger_tags(a->proyecto.cuadros, usados);
        for (int i = 0; i < n; i++) {
            tags[i] = n > 1 ? t + "-" + std::to_string(i + 1) : t;
            if (usados.count(tags[i])) { show_toast(d->toasts, "Ya existe una carga con el TAG «" + tags[i] + "»."); return; }
        }
    }

    for (int i = 0; i < n; i++) {
        Carga c = base;
        c.tag = tags[i];
        cu->cargas.push_back(c);
    }
    a->ultimoTipoCarga = base.tipo;
    a->rutaSeleccionada = d->rutas[ic];
    a->modificado = true;
    std::string msg = (n > 1 ? std::to_string(n) + " cargas añadidas a " : "Carga añadida a ") + cu->tag;
    refresh_all(a);
    show_toast(a->toasts, msg);
    adw_dialog_close(d->dialog);
}

// Página de preferencias el doble de ancha que la de serie (libadwaita limita el contenido a 600 px)
static AdwPreferencesPage* pagina_ancha() {
    AdwPreferencesPage* p = ADW_PREFERENCES_PAGE(adw_preferences_page_new());
    std::function<void(GtkWidget*)> rec = [&](GtkWidget* w) {
        if (ADW_IS_CLAMP(w)) {
            adw_clamp_set_maximum_size(ADW_CLAMP(w), 1200);
            adw_clamp_set_tightening_threshold(ADW_CLAMP(w), 800);
        }
        for (GtkWidget* c = gtk_widget_get_first_child(w); c; c = gtk_widget_get_next_sibling(c)) rec(c);
    };
    rec(GTK_WIDGET(p));
    return p;
}

static AdwSpinRow* spin_row(AdwPreferencesGroup* g, const char* titulo, const char* sub,
                            double min, double max, double paso, int digitos, double valor) {
    AdwSpinRow* r = ADW_SPIN_ROW(adw_spin_row_new_with_range(min, max, paso));
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(r), titulo);
    if (sub) adw_action_row_set_subtitle(ADW_ACTION_ROW(r), sub);
    adw_spin_row_set_digits(r, digitos);
    adw_spin_row_set_value(r, valor);
    adw_preferences_group_add(g, GTK_WIDGET(r));
    return r;
}

// Etiquetas de un desplegable de los diálogos sin recortar con «…»: en la lista de opciones cada texto se ve
// entero (la lista se ensancha hasta la opción más larga); el valor elegido, si es largo, pasa a otra línea en
// lugar de cortarse, para que el título de la fila siga leyéndose.
// «valor»: fábrica del valor elegido (alineado a la derecha); si no, la de la lista de opciones.
static GtkListItemFactory* fabrica_opciones(bool valor) {
    GtkListItemFactory* f = gtk_signal_list_item_factory_new();
    g_signal_connect(f, "setup", G_CALLBACK(+[](GtkSignalListItemFactory*, GObject* o, gpointer d) {
        GtkWidget* l = gtk_label_new("");
        if (d) {
            gtk_label_set_wrap(GTK_LABEL(l), TRUE);
            gtk_label_set_wrap_mode(GTK_LABEL(l), PANGO_WRAP_WORD_CHAR);
            gtk_label_set_max_width_chars(GTK_LABEL(l), 64);
            gtk_label_set_xalign(GTK_LABEL(l), 1.0f);
            gtk_label_set_justify(GTK_LABEL(l), GTK_JUSTIFY_RIGHT);
        } else {
            gtk_label_set_xalign(GTK_LABEL(l), 0.0f);   // sin recortar ni partir: la lista toma el ancho del texto
        }
        gtk_list_item_set_child(GTK_LIST_ITEM(o), l);
    }), GINT_TO_POINTER(valor));
    g_signal_connect(f, "bind", G_CALLBACK(+[](GtkSignalListItemFactory*, GObject* o, gpointer) {
        GtkListItem* li = GTK_LIST_ITEM(o);
        gtk_label_set_text(GTK_LABEL(gtk_list_item_get_child(li)),
                           gtk_string_object_get_string(GTK_STRING_OBJECT(gtk_list_item_get_item(li))));
    }), nullptr);
    return f;
}

static AdwComboRow* combo_row(AdwPreferencesGroup* g, const char* titulo, const char* sub,
                              const std::vector<std::string>& items, guint sel) {
    GtkStringList* lista = gtk_string_list_new(nullptr);
    for (const std::string& s: items) gtk_string_list_append(lista, s.c_str());
    AdwComboRow* r = ADW_COMBO_ROW(adw_combo_row_new());
    adw_combo_row_set_model(r, G_LIST_MODEL(lista));
    g_object_unref(lista);
    GtkListItemFactory* fv = fabrica_opciones(true);
    GtkListItemFactory* fl = fabrica_opciones(false);
    adw_combo_row_set_factory(r, fv);
    adw_combo_row_set_list_factory(r, fl);
    g_object_unref(fv);
    g_object_unref(fl);
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(r), titulo);
    if (sub) adw_action_row_set_subtitle(ADW_ACTION_ROW(r), sub);
    if (sel < items.size()) adw_combo_row_set_selected(r, sel);
    adw_preferences_group_add(g, GTK_WIDGET(r));
    return r;
}

// Búsqueda en un desplegable de cadenas: necesita saber qué texto comparar (la cadena de cada elemento)
static void habilitar_busqueda(AdwComboRow* r) {
    adw_combo_row_set_expression(r, gtk_property_expression_new(GTK_TYPE_STRING_OBJECT, nullptr, "string"));
    adw_combo_row_set_enable_search(r, TRUE);
    adw_combo_row_set_search_match_mode(r, GTK_STRING_FILTER_MATCH_MODE_SUBSTRING);
}

static AdwEntryRow* entry_row(AdwPreferencesGroup* g, const char* titulo) {
    AdwEntryRow* r = ADW_ENTRY_ROW(adw_entry_row_new());
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(r), titulo);
    adw_preferences_group_add(g, GTK_WIDGET(r));
    return r;
}

static AdwSwitchRow* switch_row(AdwPreferencesGroup* g, const char* titulo, const char* sub, bool activo) {
    AdwSwitchRow* r = ADW_SWITCH_ROW(adw_switch_row_new());
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(r), titulo);
    if (sub) adw_action_row_set_subtitle(ADW_ACTION_ROW(r), sub);
    adw_switch_row_set_active(r, activo);
    adw_preferences_group_add(g, GTK_WIDGET(r));
    return r;
}

static GtkWidget* resultado_row(AdwPreferencesGroup* g, const char* titulo, bool multilinea = false) {
    GtkWidget* r = adw_action_row_new();
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(r), titulo);
    GtkWidget* lbl = gtk_label_new("");
    gtk_widget_add_css_class(lbl, "numeric");
    gtk_label_set_xalign(GTK_LABEL(lbl), 1.0);
    if (multilinea) {
        gtk_label_set_wrap(GTK_LABEL(lbl), TRUE);
        gtk_label_set_width_chars(GTK_LABEL(lbl), 30);
        gtk_label_set_max_width_chars(GTK_LABEL(lbl), 45);
    }
    adw_action_row_add_suffix(ADW_ACTION_ROW(r), lbl);
    adw_preferences_group_add(g, r);
    return lbl;
}

static std::string metodo_elegido(AdwComboRow* r) {
    guint i = adw_combo_row_get_selected(r);
    return i > 0 && i <= metodosInstalacion().size() ? metodosInstalacion()[i - 1].codigo : "";
}

void SeccionCable::leer(Cable& c, std::string& pol) const {
    guint p = adw_combo_row_get_selected(polaridad);
    pol = p < tiposLinea().size() ? tiposLinea()[p] : "Multipolar";
    auto elegido = [](AdwComboRow* r, const std::vector<std::string>& v, const std::string& def) {
        guint i = adw_combo_row_get_selected(r);
        return i < v.size() ? v[i] : def;
    };
    c.nivel = elegido(nivel, nivelesAislamiento(), c.nivel);
    c.metal = elegido(metal, metalesCable(), c.metal);
    c.aislamiento = elegido(aislamiento, aislamientosCable(), c.aislamiento);
    c.resistenteFuego = adw_switch_row_get_active(resistenteFuego);
    c.libreHalogenos = adw_switch_row_get_active(libreHalogenos) || c.resistenteFuego;
    bool baja = c.nivel == "450/750 V";   // en 450/750 V no hay cables apantallados ni armados
    c.apantallado = !baja && adw_switch_row_get_active(apantallado);
    c.armado = !baja && adw_switch_row_get_active(armado);
    c.metodo = metodo_elegido(metodo);
    double t = adw_spin_row_get_value(temperatura);
    if (std::abs(t - temperaturaReferencia(c.metodo)) < 1e-9) c.temperatura.reset(); else c.temperatura = t;   // la de referencia no se guarda
    c.fAgrupamiento = adw_spin_row_get_value(fAgrupamiento);
    c.riesgoIncendio = adw_switch_row_get_active(riesgoIncendio);
    static const char* PROT[4] = {"B", "C", "D", "gG"};
    guint ip = adw_combo_row_get_selected(proteccion);
    c.proteccion = ip < 4 ? PROT[ip] : "C";
    c.canalizaciones.clear();
    for (auto& [r, tag]: canalizaciones) if (adw_switch_row_get_active(r)) c.canalizaciones.push_back(tag);
    for (const std::string& t: canalizacionesOtras) c.canalizaciones.push_back(t);
}

std::optional<double> SeccionCable::longitud() const {
    if (!longitudRow) return std::nullopt;
    double l = adw_spin_row_get_value(longitudRow);
    return l > 0 ? std::optional<double>(l) : std::nullopt;
}

// AS+ implica AS; en 450/750 V no hay apantallados ni armados; designación y avisos del cable. Al cambiar entre
// un método al aire y uno enterrado, la temperatura de referencia pasa de 40 °C a 25 °C (si no se había cambiado).
void SeccionCable::actualizar() {
    if (actualizando) return;
    actualizando = true;
    bool rf = adw_switch_row_get_active(resistenteFuego);
    if (rf) adw_switch_row_set_active(libreHalogenos, TRUE);
    gtk_widget_set_sensitive(GTK_WIDGET(libreHalogenos), !rf);
    double ref = temperaturaReferencia(metodo_elegido(metodo));
    if (std::abs(adw_spin_row_get_value(temperatura) - tempRefMostrada) < 1e-9) adw_spin_row_set_value(temperatura, ref);
    tempRefMostrada = ref;
    Cable c;
    std::string pol;
    leer(c, pol);
    bool baja = c.nivel == "450/750 V";
    gtk_widget_set_sensitive(GTK_WIDGET(apantallado), !baja);
    gtk_widget_set_sensitive(GTK_WIDGET(armado), !baja);
    // Con canalizaciones, el método, la temperatura y el Fc salen de ellas
    bool canalizada = !c.canalizaciones.empty();
    for (GtkWidget* w: {GTK_WIDGET(metodo), GTK_WIDGET(temperatura), GTK_WIDGET(fAgrupamiento)}) gtk_widget_set_sensitive(w, !canalizada);
    if (expCanal) {
        std::string t = canalizada ? "Por: " : "Ninguna: método, temperatura y Fc manuales";
        for (size_t i = 0; i < c.canalizaciones.size(); i++) t += (i ? ", " : "") + c.canalizaciones[i];
        if (canalizada) t += " (método, temperatura y Fc automáticos)";
        adw_expander_row_set_subtitle(ADW_EXPANDER_ROW(expCanal), t.c_str());
    }
    std::string txt = c.designacion() + "   " + c.claseCpr();
    std::vector<std::string> av = c.avisos(pol);
    if (!av.empty()) txt += "\n⚠ " + unir(av, "\n⚠ ");
    set_resultado(designacion, txt);
    actualizando = false;
    if (alCambiar) alCambiar();
}

// Añade a la página la sección «Cable» (y la instalación de la línea); vive mientras viva su grupo.
// «longitud»: si no es nulo, la sección incluye también la longitud de la línea con ese valor inicial.
static SeccionCable* seccion_cable(AdwPreferencesPage* page, const Cable& def, const std::string& pol,
                                   const char* titulo, const char* descripcion,
                                   const std::optional<double>* longitud = nullptr) {
    auto* sc = new SeccionCable;
    AdwPreferencesGroup* g = ADW_PREFERENCES_GROUP(adw_preferences_group_new());
    g_object_set_data_full(G_OBJECT(g), "seccion-cable", sc, [](gpointer p) { delete static_cast<SeccionCable*>(p); });
    adw_preferences_group_set_title(g, titulo);
    if (descripcion) adw_preferences_group_set_description(g, descripcion);
    auto indice = [](const std::vector<std::string>& v, const std::string& x) {
        auto it = std::find(v.begin(), v.end(), x);
        return guint(it == v.end() ? 0 : it - v.begin());
    };
    guint selPol = pol == "Unipolar" ? 0 : 1;
    sc->polaridad = combo_row(g, "Polaridad", "Cables unipolares o un único cable multiconductor (manguera)", tiposLinea(), selPol);
    sc->nivel = combo_row(g, "Tensión asignada (nivel de aislamiento)", nullptr, nivelesAislamiento(), indice(nivelesAislamiento(), def.nivel));
    sc->metal = combo_row(g, "Metal del conductor", nullptr, {"Cobre (Cu)", "Aluminio (Al)"}, indice(metalesCable(), def.metal));
    sc->aislamiento = combo_row(g, "Material de aislamiento", nullptr,
                                {"PVC (policloruro de vinilo)", "Poliolefina", "XLPE (polietileno reticulado)",
                                 "EPR (etileno-propileno)", "Silicona (elastómero de silicona)"},
                                indice(aislamientosCable(), def.aislamiento));
    sc->libreHalogenos = switch_row(g, "No propagador del incendio (AS)", "Libre de halógenos, baja emisión de humos y opacidad reducida", def.libreHalogenos);
    sc->resistenteFuego = switch_row(g, "Resistente al fuego (AS+)", "Mantiene el servicio durante un incendio (implica AS)", def.resistenteFuego);
    sc->apantallado = switch_row(g, "Apantallado", "Sólo en cables de 0,6/1 kV", def.apantallado);
    sc->armado = switch_row(g, "Armado", "Sólo en cables de 0,6/1 kV", def.armado);
    sc->designacion = resultado_row(g, "Designación UNE", true);
    adw_preferences_page_add(page, g);

    // Instalación: datos para calcular la sección (UNE-HD 60364-5-52)
    AdwPreferencesGroup* gi = ADW_PREFERENCES_GROUP(adw_preferences_group_new());
    adw_preferences_group_set_title(gi, "Instalación de la línea");
    adw_preferences_group_set_description(gi, "Para calcular la sección por calentamiento y caída de tensión (UNE-HD 60364-5-52)");
    std::vector<std::string> metodos = {"Sin especificar"};
    guint selM = 0;
    for (size_t k = 0; k < metodosInstalacion().size(); k++) {
        const MetodoInstalacion& m = metodosInstalacion()[k];
        metodos.push_back(m.codigo + " — " + m.descripcion);
        if (m.codigo == def.metodo) selM = guint(k + 1);
    }
    sc->metodo = combo_row(gi, "Método de instalación", "Tabla B.52-1", metodos, selM);
    adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(sc->metodo), FALSE);
    sc->tempRefMostrada = temperaturaReferencia(def.metodo);
    sc->temperatura = spin_row(gi, "Temperatura ambiente [°C]", "Referencia: 40 °C al aire, 25 °C en el terreno",
                               -20, 80, 1, 0, def.temperatura.value_or(sc->tempRefMostrada));
    sc->fAgrupamiento = spin_row(gi, "Factor de agrupamiento Fc", "Varios circuitos en la misma canalización (1 = sin agrupar)",
                                 0.3, 1, 0.01, 2, def.fAgrupamiento);
    sc->riesgoIncendio = switch_row(gi, "Local con riesgo de incendio o explosión",
                                    "ITC-BT-29: intensidad admisible reducida un 15 % (× 0,85)", def.riesgoIncendio);
    if (longitud)
        sc->longitudRow = spin_row(gi, "Longitud de la línea [m]", "0 = sin definir (no se comprueba la caída de tensión)",
                                   0, 10000, 1, 1, longitud->value_or(0));
    // Canalizaciones por las que pasa la línea
    if (g_app && !g_app->proyecto.canalizaciones.empty()) {
        sc->expCanal = adw_expander_row_new();
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(sc->expCanal), "Canalizaciones");
        for (const Canalizacion& k: g_app->proyecto.canalizaciones) {
            AdwSwitchRow* r = ADW_SWITCH_ROW(adw_switch_row_new());
            adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(r), FALSE);
            adw_preferences_row_set_title(ADW_PREFERENCES_ROW(r), (k.tag + (k.nombre.empty() ? "" : " — " + k.nombre)).c_str());
            adw_action_row_set_subtitle(ADW_ACTION_ROW(r), k.descripcionTipo().c_str());
            adw_switch_row_set_active(r, std::find(def.canalizaciones.begin(), def.canalizaciones.end(), k.tag) != def.canalizaciones.end());
            adw_expander_row_add_row(ADW_EXPANDER_ROW(sc->expCanal), GTK_WIDGET(r));
            sc->canalizaciones.push_back({r, k.tag});
        }
        adw_preferences_group_add(gi, sc->expCanal);
    }
    for (const std::string& t: def.canalizaciones) {
        bool existe = g_app && std::any_of(g_app->proyecto.canalizaciones.begin(), g_app->proyecto.canalizaciones.end(),
                                           [&](const Canalizacion& k) { return k.tag == t; });
        if (!existe) sc->canalizacionesOtras.push_back(t);
    }
    adw_preferences_page_add(page, gi);

    // Protección de la línea (sobrecargas y cortocircuito; resultados en la pestaña «Protecciones»)
    AdwPreferencesGroup* gp = ADW_PREFERENCES_GROUP(adw_preferences_group_new());
    adw_preferences_group_set_title(gp, "Protección");
    adw_preferences_group_set_description(gp, "El calibre, el poder de corte y la comprobación del disparo se calculan: ver la pestaña «Protecciones»");
    guint selP = def.proteccion == "B" ? 0 : def.proteccion == "D" ? 2 : def.proteccion == "gG" ? 3 : 1;
    sc->proteccion = combo_row(gp, "Tipo de protección", "Por encima de 125 A, interruptor automático regulable (disparo a 10·In)",
                               {"Magnetotérmico curva B (5·In)", "Magnetotérmico curva C (10·In)", "Magnetotérmico curva D (20·In)",
                                "Fusibles gG"}, selP);
    adw_preferences_page_add(page, gp);

    for (AdwComboRow* r: {sc->polaridad, sc->nivel, sc->metal, sc->aislamiento, sc->metodo})
        g_signal_connect(r, "notify::selected", G_CALLBACK(+[](GObject*, GParamSpec*, gpointer p) { static_cast<SeccionCable*>(p)->actualizar(); }), sc);
    for (AdwSwitchRow* r: {sc->libreHalogenos, sc->resistenteFuego, sc->apantallado, sc->armado})
        g_signal_connect(r, "notify::active", G_CALLBACK(+[](GObject*, GParamSpec*, gpointer p) { static_cast<SeccionCable*>(p)->actualizar(); }), sc);
    for (auto& [r, tag]: sc->canalizaciones)
        g_signal_connect(r, "notify::active", G_CALLBACK(+[](GObject*, GParamSpec*, gpointer p) { static_cast<SeccionCable*>(p)->actualizar(); }), sc);
    sc->actualizar();
    return sc;
}

// editIdx >= 0: editar la carga nº editIdx del cuadro a->rutaSeleccionada
static void abrir_dialogo_carga(AppState* a, int editIdx = -1) {
    if (a->proyecto.cuadros.empty()) {
        show_error(a, "Añade primero un cuadro eléctrico donde conectar la carga.");
        return;
    }
    a->proyecto.recalcular();
    const Carga* edit = nullptr;
    if (editIdx >= 0) {
        const Cuadro* c = a->proyecto.cuadroPorRuta(a->rutaSeleccionada);
        if (!c || size_t(editIdx) >= c->cargas.size()) return;
        edit = &c->cargas[size_t(editIdx)];
    }

    DlgCarga* d = new DlgCarga;
    d->a = a;
    d->editIdx = editIdx;
    d->rutaOrigen = a->rutaSeleccionada;
    if (edit) d->tagOriginal = edit->tag;
    d->dialog = adw_dialog_new();
    g_object_set_data_full(G_OBJECT(d->dialog), "dlg", d, [](gpointer p) { delete static_cast<DlgCarga*>(p); });
    adw_dialog_set_title(d->dialog, edit ? ("Carga " + edit->tag).c_str() : "Nueva carga");
    adw_dialog_set_content_width(d->dialog, 1200);
    adw_dialog_set_content_height(d->dialog, 760);

    AdwToolbarView* tv = ADW_TOOLBAR_VIEW(adw_toolbar_view_new());
    AdwHeaderBar* hb = ADW_HEADER_BAR(adw_header_bar_new());
    adw_header_bar_set_show_start_title_buttons(hb, FALSE);
    adw_header_bar_set_show_end_title_buttons(hb, FALSE);
    GtkWidget* cancel = gtk_button_new_with_label("Cancelar");
    GtkWidget* add = gtk_button_new_with_label(edit ? "Aplicar" : "Añadir");
    gtk_widget_add_css_class(add, "suggested-action");
    g_signal_connect(cancel, "clicked", G_CALLBACK(dlg_on_cancel), d);
    g_signal_connect(add, "clicked", G_CALLBACK(dlg_on_add), d);
    adw_header_bar_pack_start(hb, cancel);
    adw_header_bar_pack_end(hb, add);
    adw_toolbar_view_add_top_bar(tv, GTK_WIDGET(hb));

    AdwPreferencesPage* page = pagina_ancha();
    const Proyecto& p = a->proyecto;

    // Ubicación e identificación
    AdwPreferencesGroup* gId = ADW_PREFERENCES_GROUP(adw_preferences_group_new());
    adw_preferences_group_set_title(gId, "Identificación");
    std::vector<std::string> etiquetas;
    recoger_cuadros(p.cuadros, {}, 0, d->rutas, etiquetas);
    guint selCuadro = 0;
    for (size_t i = 0; i < d->rutas.size(); i++) if (d->rutas[i] == a->rutaSeleccionada) selCuadro = guint(i);
    d->cuadro = combo_row(gId, "Cuadro de alimentación", "Cuadro o subcuadro al que se conecta la carga", etiquetas, selCuadro);
    habilitar_busqueda(d->cuadro);
    std::vector<std::string> zonas;
    for (const Zona& z: p.datos.zonas) {
        d->zonas.push_back(z.tag);
        zonas.push_back(z.tag + (z.descripcion.empty() ? "" : " — " + z.descripcion));
    }
    if (zonas.empty()) zonas.push_back("Sin zonas definidas");
    d->zona = combo_row(gId, "Zona", "Primer campo del TAG: <zona>-<tipo>-<nº>", zonas, 0);
    adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(d->zona), FALSE);
    gtk_widget_set_sensitive(GTK_WIDGET(d->zona), !p.datos.zonas.empty());
    // Por defecto, la zona del cuadro de alimentación; sigue al cuadro elegido hasta que se cambie a mano
    auto zonaDelCuadro = [d]() {
        if (d->zonaElegida || d->zonas.empty()) return;
        guint ic = adw_combo_row_get_selected(d->cuadro);
        const Cuadro* cu = ic < d->rutas.size() ? d->a->proyecto.cuadroPorRuta(d->rutas[ic]) : nullptr;
        if (!cu) return;
        auto it = std::find(d->zonas.begin(), d->zonas.end(), cu->zonaEfectiva);
        if (it == d->zonas.end()) return;
        d->ajustandoZona = true;
        adw_combo_row_set_selected(d->zona, guint(it - d->zonas.begin()));
        d->ajustandoZona = false;
    };
    zonaDelCuadro();
    conectar_notify(d->cuadro, "notify::selected", zonaDelCuadro);
    conectar_notify(d->zona, "notify::selected", [d] { if (!d->ajustandoZona) d->zonaElegida = true; });

    for (const TipoCargaDef& t: p.datos.tiposCarga) d->tipos.push_back(t.nombre);
    if (edit && !p.datos.tipoCarga(edit->tipo)) d->tipos.push_back(edit->tipo);   // tipo ya no definido
    const auto& tipos = d->tipos;
    std::vector<std::string> etiquetasTipo;
    for (const std::string& t: tipos) etiquetasTipo.push_back(p.datos.descripcionTipo(t));   // se elige por la descripción
    guint selTipo = guint(std::find(tipos.begin(), tipos.end(), a->ultimoTipoCarga) - tipos.begin());
    d->tipo = combo_row(gId, "Tipo de carga", "Se elige por su descripción", etiquetasTipo, selTipo < tipos.size() ? selTipo : 0);
    habilitar_busqueda(d->tipo);
    d->nombre = entry_row(gId, "Nombre / descripción");
    d->tag = entry_row(gId, p.datos.tagsAutomaticos ? "TAG (se asigna automáticamente)" : "TAG");
    gtk_widget_set_sensitive(GTK_WIDGET(d->tag), !p.datos.tagsAutomaticos);
    d->cantidad = spin_row(gId, "Cantidad", "Número de cargas iguales a añadir", 1, 500, 1, 0, 1);
    gtk_widget_set_visible(GTK_WIDGET(d->cantidad), edit == nullptr);
    adw_preferences_page_add(page, gId);

    // Datos eléctricos
    AdwPreferencesGroup* gEl = ADW_PREFERENCES_GROUP(adw_preferences_group_new());
    adw_preferences_group_set_title(gEl, "Datos eléctricos");
    d->pNom = spin_row(gEl, "Potencia activa nominal [kW]", nullptr, 0, 100000, 0.1, 2, 1.0);
    std::vector<std::string> fases = {"Automática (según equipo de emergencia)"};
    for (const std::string& f: configuracionesFases()) fases.push_back(f);
    d->fases = combo_row(gEl, "Configuración de fases", nullptr, fases, 0);
    d->cosAuto = switch_row(gEl, "cos φ automático", "Valor fijo del tipo de carga o tabla de motores", true);
    d->cos = spin_row(gEl, "cos φ", nullptr, 0.01, 1.0, 0.01, 3, 0.85);
    d->etaAuto = switch_row(gEl, "Rendimiento automático", "Según la tabla de motores", true);
    d->eta = spin_row(gEl, "Rendimiento η [%]", nullptr, 1, 100, 0.5, 1, 90);
    d->longitud = spin_row(gEl, "Longitud hasta el cuadro [m]", "Longitud de la línea desde el cuadro de alimentación (0 = sin definir)",
                           0, 10000, 1, 1, 0);
    adw_preferences_page_add(page, gEl);

    d->cable = seccion_cable(page, edit ? edit->cable : Cable{}, edit ? edit->tipoLinea : "", "Cable",
                             "Línea desde el cuadro de alimentación hasta la carga");

    // Coeficientes
    AdwPreferencesGroup* gF = ADW_PREFERENCES_GROUP(adw_preferences_group_new());
    adw_preferences_group_set_title(gF, "Coeficientes");
    d->ku = spin_row(gF, "Factor de utilización Ku", nullptr, 0, 1, 0.05, 2, 1.0);
    d->ks = spin_row(gF, "Factor de simultaneidad Ks", nullptr, 0, 1, 0.05, 2, 1.0);
    d->ke = spin_row(gF, "Factor de emergencia Ke", "Fracción de la carga alimentada en emergencia", 0, 1, 0.05, 2, 0.0);
    std::vector<std::string> equipos = {"No aplica"};
    for (const EquipoEmergencia& e: p.equipos) {
        d->equipos.push_back(e.tag);
        equipos.push_back(etiqueta_equipo(e));
    }
    d->emer = combo_row(gF, "Equipo de emergencia", nullptr, equipos, 0);
    gtk_widget_set_sensitive(GTK_WIDGET(d->emer), !p.equipos.empty());
    adw_preferences_page_add(page, gF);

    // Vista previa del cálculo
    AdwPreferencesGroup* gR = ADW_PREFERENCES_GROUP(adw_preferences_group_new());
    adw_preferences_group_set_title(gR, "Resultado del cálculo");
    adw_preferences_group_set_description(gR, "Se actualiza al modificar los datos");
    d->rFases = resultado_row(gR, "Fases / tensión");
    d->rCos = resultado_row(gR, "cos φ efectivo");
    d->rEta = resultado_row(gR, "Rendimiento efectivo");
    d->rPabs = resultado_row(gR, "P absorbida");
    d->rPdem = resultado_row(gR, "P demandada");
    d->rSdem = resultado_row(gR, "S demandada");
    d->rSemer = resultado_row(gR, "S emergencia");
    d->rAvisos = resultado_row(gR, "Avisos", true);
    adw_preferences_page_add(page, gR);

    if (edit) {
        // Rellenar con los datos de la carga
        guint it = guint(std::find(tipos.begin(), tipos.end(), edit->tipo) - tipos.begin());
        if (it < tipos.size()) adw_combo_row_set_selected(d->tipo, it);
        gtk_editable_set_text(GTK_EDITABLE(d->nombre), edit->nombre.c_str());
        gtk_editable_set_text(GTK_EDITABLE(d->tag), edit->tag.c_str());
        adw_spin_row_set_value(d->pNom, edit->pNomKw);
        if (edit->configFases) {
            const auto& cf = configuracionesFases();
            guint k = guint(std::find(cf.begin(), cf.end(), *edit->configFases) - cf.begin());
            if (k < cf.size()) adw_combo_row_set_selected(d->fases, k + 1);
        }
        adw_switch_row_set_active(d->cosAuto, !edit->cosPhi);
        if (edit->cosPhi) adw_spin_row_set_value(d->cos, *edit->cosPhi);
        adw_switch_row_set_active(d->etaAuto, !edit->rendimientoPct);
        if (edit->rendimientoPct) adw_spin_row_set_value(d->eta, *edit->rendimientoPct);
        adw_spin_row_set_value(d->ku, edit->ku);
        adw_spin_row_set_value(d->ks, edit->ks);
        adw_spin_row_set_value(d->ke, edit->ke);
        for (size_t k = 0; k < d->equipos.size(); k++)
            if (edit->tagEmer && *edit->tagEmer == d->equipos[k]) adw_combo_row_set_selected(d->emer, guint(k + 1));
        if (edit->longitudM) adw_spin_row_set_value(d->longitud, *edit->longitudM);
        const std::string& zonaCarga = edit->zona.empty() ? edit->zonaEfectiva : edit->zona;
        for (size_t k = 0; k < d->zonas.size(); k++)
            if (zonaCarga == d->zonas[k]) {
                d->ajustandoZona = true;
                adw_combo_row_set_selected(d->zona, guint(k));
                d->ajustandoZona = false;
            }
        if (!edit->zona.empty()) d->zonaElegida = true;

        // Eliminar la carga
        AdwPreferencesGroup* gDel = ADW_PREFERENCES_GROUP(adw_preferences_group_new());
        GtkWidget* bDel = gtk_button_new_with_label("Eliminar carga");
        gtk_widget_add_css_class(bDel, "destructive-action");
        gtk_widget_add_css_class(bDel, "pill");
        gtk_widget_set_halign(bDel, GTK_ALIGN_CENTER);
        g_signal_connect(bDel, "clicked", G_CALLBACK(dlg_on_delete), d);
        adw_preferences_group_add(gDel, bDel);
        adw_preferences_page_add(page, gDel);
    }

    d->toasts = ADW_TOAST_OVERLAY(adw_toast_overlay_new());
    adw_toast_overlay_set_child(d->toasts, GTK_WIDGET(page));
    adw_toolbar_view_set_content(tv, GTK_WIDGET(d->toasts));
    adw_dialog_set_child(d->dialog, GTK_WIDGET(tv));
    adw_dialog_set_default_widget(d->dialog, add);
    adw_dialog_set_focus(d->dialog, GTK_WIDGET(d->pNom));

    for (GObject* w: {G_OBJECT(d->cuadro), G_OBJECT(d->tipo), G_OBJECT(d->fases), G_OBJECT(d->emer)})
        g_signal_connect(w, "notify::selected", G_CALLBACK(dlg_on_notify), d);
    for (GObject* w: {G_OBJECT(d->cantidad), G_OBJECT(d->pNom), G_OBJECT(d->cos), G_OBJECT(d->eta),
                      G_OBJECT(d->ku), G_OBJECT(d->ks), G_OBJECT(d->ke)})
        g_signal_connect(w, "notify::value", G_CALLBACK(dlg_on_notify), d);
    d->cable->alCambiar = [d] { dlg_actualizar(d); };   // los avisos de la carga incluyen los del cable
    for (GObject* w: {G_OBJECT(d->cosAuto), G_OBJECT(d->etaAuto)})
        g_signal_connect(w, "notify::active", G_CALLBACK(dlg_on_notify), d);
    g_signal_connect(d->nombre, "changed", G_CALLBACK(dlg_on_changed), d);

    dlg_actualizar(d);
    adw_dialog_present(d->dialog, a->window);
}

// ─────────────────────────────────────────────────────────────────────────────
//  Exportación a Excel
// ─────────────────────────────────────────────────────────────────────────────

static void on_export_excel(GtkWidget*, gpointer data) {
    AppState* a = static_cast<AppState*>(data);
    if (a->proyecto.cuadros.empty()) { show_error(a, "El proyecto no tiene cuadros ni cargas que exportar."); return; }

    GtkFileDialog* d = gtk_file_dialog_new();
    gtk_file_dialog_set_title(d, "Exportar lista de cargas a Excel");
    GtkFileFilter* filter = gtk_file_filter_new();
    gtk_file_filter_set_name(filter, "Libro de Excel (*.xlsx)");
    gtk_file_filter_add_suffix(filter, "xlsx");
    GListStore* filters = g_list_store_new(GTK_TYPE_FILE_FILTER);
    g_list_store_append(filters, filter);
    g_object_unref(filter);
    gtk_file_dialog_set_filters(d, G_LIST_MODEL(filters));
    g_object_unref(filters);

    std::string nombre = "lista_cargas.xlsx";
    if (!a->ruta.empty()) {
        std::filesystem::path pr = std::filesystem::u8path(a->ruta);
        nombre = pr.stem().u8string() + ".xlsx";
        GFile* carpeta = g_file_new_for_path(pr.parent_path().u8string().c_str());
        gtk_file_dialog_set_initial_folder(d, carpeta);
        g_object_unref(carpeta);
    }
    gtk_file_dialog_set_initial_name(d, nombre.c_str());

    gtk_file_dialog_save(d, GTK_WINDOW(a->window), nullptr, [](GObject* src, GAsyncResult* r, gpointer user) {
        AppState* s = static_cast<AppState*>(user);
        GError* e = nullptr;
        GFile* f = gtk_file_dialog_save_finish(GTK_FILE_DIALOG(src), r, &e);
        if (!f) { if (e) g_error_free(e); return; }
        char* p = g_file_get_path(f);
        g_object_unref(f);
        if (!p) return;
        std::string ruta = p;
        g_free(p);
        std::string ext = std::filesystem::u8path(ruta).extension().u8string();
        std::transform(ext.begin(), ext.end(), ext.begin(), ::tolower);
        if (ext != ".xlsx") ruta += ".xlsx";
        try {
            exportarExcel(s->proyecto, ruta);
            show_toast(s->toasts, "Lista de cargas exportada a " + std::filesystem::u8path(ruta).filename().u8string());
        } catch (const std::exception& x) {
            show_error(s, std::string("No se pudo exportar a Excel:\n") + x.what());
        }
    }, a);
    g_object_unref(d);
}

// ─────────────────────────────────────────────────────────────────────────────

static void update_title(AppState* a) {
    std::string name = a->ruta.empty() ? "(sin guardar)" : std::filesystem::u8path(a->ruta).filename().u8string();
    gtk_window_set_title(GTK_WINDOW(a->window), (std::string(a->modificado ? "*" : "") + name + " — Electrical Tools").c_str());
    if (a->nombreArchivo) {
        gtk_label_set_text(GTK_LABEL(a->nombreArchivo), name.c_str());
        gtk_widget_set_tooltip_text(a->nombreArchivo, a->ruta.empty() ? "Fichero nuevo, sin guardar" : a->ruta.c_str());
        gtk_widget_set_visible(a->puntoSinGuardar, a->modificado);
    }
    if (a->status) {
        std::string status = a->ruta.empty() ? "Fichero nuevo, sin guardar" : a->ruta;
        if (a->modificado) status += " · modificado";
        gtk_label_set_text(GTK_LABEL(a->status), status.c_str());
    }
}

// Registra el estado actual del proyecto como paso deshacible (si ha cambiado)
static void registrar_cambio(AppState* a) {
    if (a->restaurando) return;
    std::string j = a->proyecto.toJson().dump();
    if (j == a->estadoActual) return;
    if (!a->estadoActual.empty()) {
        a->deshacer.push_back(a->estadoActual);
        if (a->deshacer.size() > 200) a->deshacer.erase(a->deshacer.begin());
    }
    a->rehacer.clear();
    a->estadoActual = j;
}

static void reiniciar_historial(AppState* a) {
    a->deshacer.clear();
    a->rehacer.clear();
    a->estadoActual.clear();
}

static void refresh_canalizaciones(AppState* a);
static void refresh_protecciones(AppState* a);
static void refresh_unifilar(AppState* a);

static void refresh_all(AppState* a) {
    recompute(a);
    refresh_general(a);
    refresh_cuadros(a);
    refresh_canalizaciones(a);
    refresh_protecciones(a);
    refresh_unifilar(a);
    if (a->diagrama) a->diagrama->refrescar();
    if (a->dlgCuadro) dlgc_refrescar(a->dlgCuadro);
    update_title(a);
    registrar_cambio(a);
}

static void open_path(AppState* a, const std::string& ruta) {
    try { a->proyecto = abrirProyecto(ruta); a->ruta = ruta; a->modificado=false; a->rutaSeleccionada.clear(); reiniciar_historial(a); if(a->diagrama){a->diagrama->seleccionar({});a->diagrama->encuadrarAlMostrar();} refresh_all(a); }
    catch (const std::exception& e) { show_error(a, std::string("No se pudo abrir el fichero:\n")+e.what()); }
}

static void on_open(GtkWidget*, gpointer data) {
    AppState* a=(AppState*)data;
    GtkFileDialog* d=gtk_file_dialog_new();
    gtk_file_dialog_set_title(d,"Abrir lista de cargas");
    gtk_file_dialog_open(d,GTK_WINDOW(a->window),nullptr,[](GObject*,GAsyncResult*r,gpointer user){
        AppState* s=(AppState*)user;
        GError* e=nullptr; GFile* f=gtk_file_dialog_open_finish(GTK_FILE_DIALOG(g_async_result_get_source_object(r)),r,&e);
        if(f){char*p=g_file_get_path(f);if(p)open_path(s,p);g_free(p);g_object_unref(f);}else if(e){show_error(s,e->message);g_error_free(e);}
    },a);
}

static void on_save_as(GtkWidget*, gpointer data);

static void on_save(GtkWidget*, gpointer data) {
    AppState* a=(AppState*)data;
    if(a->ruta.empty()) { on_save_as(nullptr,data); return; }
    try{guardarProyecto(a->proyecto,a->ruta);a->modificado=false;update_title(a);}catch(const std::exception&e){show_error(a,std::string("No se pudo guardar:\n")+e.what());}
}

static void on_save_as(GtkWidget*, gpointer data) {
    AppState* a=(AppState*)data;
    GtkFileDialog* d=gtk_file_dialog_new(); gtk_file_dialog_set_title(d,"Guardar lista de cargas");
    GtkFileFilter* filter=gtk_file_filter_new();gtk_file_filter_set_name(filter,"Listas de cargas (*.list)");gtk_file_filter_add_suffix(filter,"list");
    GListStore* filters=g_list_store_new(GTK_TYPE_FILE_FILTER);g_list_store_append(filters,filter);
    gtk_file_dialog_set_filters(d,G_LIST_MODEL(filters));
    gtk_file_dialog_save(d,GTK_WINDOW(a->window),nullptr,[](GObject*,GAsyncResult*r,gpointer user){
        AppState* s=(AppState*)user;GError*e=nullptr;GFile*f=gtk_file_dialog_save_finish(GTK_FILE_DIALOG(g_async_result_get_source_object(r)),r,&e);
        if(f){char*p=g_file_get_path(f);if(p){try{guardarProyecto(s->proyecto,p);s->ruta=p;s->modificado=false;update_title(s);}catch(const std::exception&x){show_error(s,std::string("No se pudo guardar:\n")+x.what());}}g_free(p);g_object_unref(f);}else if(e){g_error_free(e);}
    },a);
}

static void on_new(GtkWidget*, gpointer data) {
    AppState* a=(AppState*)data;a->proyecto=Proyecto();a->ruta.clear();a->modificado=true;a->rutaSeleccionada.clear();reiniciar_historial(a);if(a->diagrama){a->diagrama->seleccionar({});a->diagrama->encuadrarAlMostrar();}refresh_all(a);
}

static void on_add_board(GtkWidget*, gpointer data) {
    AppState* a=(AppState*)data;
    Cuadro c; c.tipo="GENERAL BT"; c.tag=a->proyecto.tagLibreCuadro(c.tipo); c.nombre=tipoCuadro(c.tipo).descripcion;
    a->proyecto.cuadros.push_back(c);a->modificado=true;refresh_all(a);
}

// ─────────────────────────────────────────────────────────────────────────────
//  Cuadros: edición y borrado (desde el diagrama de arquitectura)
// ─────────────────────────────────────────────────────────────────────────────

struct DlgCuadro {
    AppState* a = nullptr;
    AdwDialog* dialog = nullptr;
    AdwToastOverlay* toasts = nullptr;
    RutaCuadro ruta;
    AdwComboRow *tipo = nullptr, *fases = nullptr, *zona = nullptr, *trafo = nullptr, *emer = nullptr;
    AdwEntryRow *tag = nullptr, *nombre = nullptr;
    AdwSpinRow* ke = nullptr;
    AdwSwitchRow* conTrafo = nullptr;
    SeccionCable* cable = nullptr;      // línea de alimentación del cuadro
    std::vector<std::string> zonas, trafos, equipos;
    std::string tipoAnterior;
    GtkWidget* listaCargas = nullptr;
    GtkWidget *rCargas = nullptr, *rSub = nullptr, *rPinst = nullptr, *rPQS = nullptr, *rCos = nullptr;
    // Batería de condensadores (sólo CGBT)
    AdwSwitchRow* batOn = nullptr;
    AdwSpinRow *batCos = nullptr, *batEscalon = nullptr;
    GtkWidget *rBatNec = nullptr, *rBatQ = nullptr, *rBatCos = nullptr;
    // Embarrado
    AdwSwitchRow *embOn = nullptr, *embPintadas = nullptr;
    AdwSpinRow *embN = nullptr, *embD = nullptr, *embL = nullptr, *embT = nullptr;
};

static void dlgc_bateria_preview(DlgCuadro* d) {
    const Cuadro* c = d->a->proyecto.cuadroPorRuta(d->ruta);
    if (!c || !d->batOn) return;
    bool on = adw_switch_row_get_active(d->batOn);
    gtk_widget_set_sensitive(GTK_WIDGET(d->batCos), on);
    gtk_widget_set_sensitive(GTK_WIDGET(d->batEscalon), on);
    // Q del cuadro sin compensar
    double q = c->qKvar;
    for (const Bateria& b: c->baterias) q -= b.qKvar();
    Bateria b;
    b.cosObjetivo = adw_spin_row_get_value(d->batCos);
    b.escalonKvar = adw_spin_row_get_value(d->batEscalon);
    b.calcular(c->pKw, q);
    if (!on) {
        set_resultado(d->rBatNec, fmt(b.qNecesariaKvar) + " kVAr");
        set_resultado(d->rBatQ, "Sin batería");
        set_resultado(d->rBatCos, fmt(b.cosAntes, 3));
        return;
    }
    set_resultado(d->rBatNec, fmt(b.qNecesariaKvar) + " kVAr");
    set_resultado(d->rBatQ, b.qKvarNominal > 0 ? fmt(b.qKvarNominal, 1) + " kVAr" : "No necesaria");
    set_resultado(d->rBatCos, fmt(b.cosAntes, 3) + " → " + fmt(b.cosDespues, 3));
}

static void dlgc_refrescar(DlgCuadro* d) {
    const Cuadro* c = d->a->proyecto.cuadroPorRuta(d->ruta);
    if (!c || !d->listaCargas) return;
    vaciar_lista(d->listaCargas);
    for (size_t k = 0; k < c->cargas.size(); k++) {
        const Carga& x = c->cargas[k];
        std::string titulo = x.tag + (x.nombre.empty() ? "" : " — " + x.nombre);
        std::string sub = d->a->proyecto.datos.descripcionTipo(x.tipo) + " · " + x.fases + " / " + fmt(x.tensionV, 0) + " V · Pn " + fmt(x.pNomKw) + " kW";
        if (x.longitudM) sub += " · L " + fmt(*x.longitudM, 1) + " m";
        if (!x.zona.empty()) sub += " · zona " + x.zona;
        if (x.tagEmer) sub += " · emergencia " + *x.tagEmer;
        GtkWidget* fila = fila_info(titulo, sub, "P " + fmt(x.pKw) + " kW · S " + fmt(x.sKva) + " kVA", unir(x.avisos));
        GtkWidget* ir = gtk_image_new_from_icon_name("go-next-symbolic");
        adw_action_row_add_suffix(ADW_ACTION_ROW(fila), ir);
        gtk_list_box_row_set_activatable(GTK_LIST_BOX_ROW(fila), TRUE);
        gtk_widget_set_tooltip_text(fila, "Editar la carga");
        conectar_clic(fila, [d, k] { d->a->rutaSeleccionada = d->ruta; abrir_dialogo_carga(d->a, int(k)); }, "activated");
        gtk_list_box_append(GTK_LIST_BOX(d->listaCargas), fila);
    }
    for (const Bateria& b: c->baterias) {
        gtk_list_box_append(GTK_LIST_BOX(d->listaCargas),
            fila_info(b.tag + (b.nombre.empty() ? "" : " — " + b.nombre), d->a->proyecto.datos.descripcionTipo(TIPO_BATERIA) + " · " + b.configFases,
                      "Q " + fmt(b.qKvar()) + " kVAr", ""));
    }
    if (c->cargas.empty() && c->baterias.empty())
        gtk_list_box_append(GTK_LIST_BOX(d->listaCargas), fila_vacia("El cuadro no tiene cargas conectadas"));

    set_resultado(d->rCargas, std::to_string(c->cargas.size()));
    set_resultado(d->rSub, std::to_string(c->subcuadros.size()));
    set_resultado(d->rPinst, fmt(c->pInstKw) + " kW");
    set_resultado(d->rPQS, fmt(c->pKw) + " kW · " + fmt(c->qKvar) + " kVAr · " + fmt(c->sKva) + " kVA");
    set_resultado(d->rCos, fmt(c->cosPhi, 3));
    dlgc_bateria_preview(d);
}

static void dlgc_on_tipo(GObject*, GParamSpec*, gpointer data) {
    DlgCuadro* d = static_cast<DlgCuadro*>(data);
    guint i = adw_combo_row_get_selected(d->tipo);
    if (i >= tiposCuadro().size()) return;
    const TipoCuadro& nuevo = tiposCuadro()[i];
    // Si el nombre era la descripción por defecto del tipo anterior, se actualiza
    std::string nombre = trim(gtk_editable_get_text(GTK_EDITABLE(d->nombre)));
    if (nombre.empty() || nombre == tipoCuadro(d->tipoAnterior).descripcion)
        gtk_editable_set_text(GTK_EDITABLE(d->nombre), nuevo.descripcion.c_str());
    d->tipoAnterior = nuevo.tipo;
}

static void dlgc_on_save(GtkButton*, gpointer data) {
    DlgCuadro* d = static_cast<DlgCuadro*>(data);
    AppState* a = d->a;
    Cuadro* c = a->proyecto.cuadroPorRuta(d->ruta);
    if (!c) { adw_dialog_close(d->dialog); return; }

    std::string tag = trim(gtk_editable_get_text(GTK_EDITABLE(d->tag)));
    if (tag.empty()) { show_toast(d->toasts, "El TAG del cuadro es obligatorio."); gtk_widget_grab_focus(GTK_WIDGET(d->tag)); return; }
    bool repetido = false;
    std::function<void(const std::vector<Cuadro>&)> buscar = [&](const std::vector<Cuadro>& cs) {
        for (const Cuadro& x: cs) { if (&x != c && x.tag == tag) repetido = true; buscar(x.subcuadros); }
    };
    buscar(a->proyecto.cuadros);
    if (repetido) { show_toast(d->toasts, "Ya existe otro cuadro con el TAG «" + tag + "»."); return; }

    if (c->tag != tag) {   // mantener las referencias por TAG (SAI alimentados desde el cuadro, fotovoltaica)
        for (EquipoEmergencia& e: a->proyecto.equipos) if (e.cuadroAlimentacion == c->tag) e.cuadroAlimentacion = tag;
        for (InstalacionFV& f: a->proyecto.datos.fotovoltaica) if (f.cuadro == c->tag) f.cuadro = tag;
    }
    c->tag = tag;
    c->nombre = trim(gtk_editable_get_text(GTK_EDITABLE(d->nombre)));
    guint t = adw_combo_row_get_selected(d->tipo);
    if (t < tiposCuadro().size()) c->tipo = tiposCuadro()[t].tipo;
    guint f = adw_combo_row_get_selected(d->fases);
    if (f < configuracionesFases().size()) c->configFases = configuracionesFases()[f];
    guint z = adw_combo_row_get_selected(d->zona);
    c->zona = (z > 0 && z <= d->zonas.size()) ? d->zonas[z - 1] : "";
    if (d->trafo) {
        guint tr = adw_combo_row_get_selected(d->trafo);
        c->trafo = (tr > 0 && tr <= d->trafos.size()) ? d->trafos[tr - 1] : "";
        c->calcConTrafo = adw_switch_row_get_active(d->conTrafo);
    }
    if (d->ke) c->ke = adw_spin_row_get_value(d->ke);
    d->cable->leer(c->cable, c->tipoLinea);
    c->longitudM = d->cable->longitud();
    guint e = adw_combo_row_get_selected(d->emer);
    if (e > 0 && e <= d->equipos.size()) c->tagEmer = d->equipos[e - 1]; else c->tagEmer.reset();
    if (!c->saiAlimentacion.empty() && (!c->tagEmer || *c->tagEmer != c->saiAlimentacion))
        c->saiAlimentacion.clear();   // otro equipo de emergencia: deja de colgar del SAI
    if (d->batOn) {
        c->compensacion = adw_switch_row_get_active(d->batOn);
        if (c->compensacion) {
            if (c->baterias.empty()) { Bateria b; b.nombre = "BATERÍA DE CONDENSADORES"; c->baterias.push_back(b); }
            c->baterias.resize(1);
            c->baterias[0].cosObjetivo = adw_spin_row_get_value(d->batCos);
            c->baterias[0].escalonKvar = adw_spin_row_get_value(d->batEscalon);
        } else {
            c->baterias.clear();
        }
    }

    Embarrado& eb = c->embarrado;
    eb.calcular = adw_switch_row_get_active(d->embOn);
    eb.pintadas = adw_switch_row_get_active(d->embPintadas);
    eb.pletinasPorFase = int(adw_spin_row_get_value(d->embN));
    eb.separacionPletinasCm = adw_spin_row_get_value(d->embD);
    eb.separacionApoyosCm = adw_spin_row_get_value(d->embL);
    eb.tccS = adw_spin_row_get_value(d->embT);

    a->modificado = true;
    refresh_all(a);
    adw_dialog_close(d->dialog);
}

static void abrir_dialogo_cuadro(AppState* a, const RutaCuadro& ruta) {
    Cuadro* c = a->proyecto.cuadroPorRuta(ruta);
    if (!c) return;
    const Proyecto& p = a->proyecto;
    bool origen = ruta.size() == 1;

    DlgCuadro* d = new DlgCuadro;
    d->a = a; d->ruta = ruta; d->tipoAnterior = c->tipo;
    d->dialog = adw_dialog_new();
    g_object_set_data_full(G_OBJECT(d->dialog), "dlg", d, [](gpointer x) {
        DlgCuadro* dc = static_cast<DlgCuadro*>(x);
        if (dc->a->dlgCuadro == dc) dc->a->dlgCuadro = nullptr;
        delete dc;
    });
    adw_dialog_set_title(d->dialog, ("Cuadro " + c->tag).c_str());
    adw_dialog_set_content_width(d->dialog, 1240);
    adw_dialog_set_content_height(d->dialog, 760);

    AdwToolbarView* tv = ADW_TOOLBAR_VIEW(adw_toolbar_view_new());
    AdwHeaderBar* hb = ADW_HEADER_BAR(adw_header_bar_new());
    adw_header_bar_set_show_start_title_buttons(hb, FALSE);
    adw_header_bar_set_show_end_title_buttons(hb, FALSE);
    GtkWidget* cancel = gtk_button_new_with_label("Cancelar");
    GtkWidget* save = gtk_button_new_with_label("Aplicar");
    gtk_widget_add_css_class(save, "suggested-action");
    g_signal_connect_swapped(cancel, "clicked", G_CALLBACK(adw_dialog_close), d->dialog);
    g_signal_connect(save, "clicked", G_CALLBACK(dlgc_on_save), d);
    adw_header_bar_pack_start(hb, cancel);
    adw_header_bar_pack_end(hb, save);
    adw_toolbar_view_add_top_bar(tv, GTK_WIDGET(hb));

    AdwPreferencesPage* page = pagina_ancha();

    AdwPreferencesGroup* gId = ADW_PREFERENCES_GROUP(adw_preferences_group_new());
    adw_preferences_group_set_title(gId, "Identificación");
    if (!c->saiAlimentacion.empty())
        adw_preferences_group_set_description(gId, ("Cuelga del SAI " + c->saiAlimentacion +
            " (su potencia se suma al cuadro que alimenta al SAI)").c_str());
    else if (origen) adw_preferences_group_set_description(gId, "Cuadro de origen: no está alimentado desde otro cuadro");
    else {
        const Cuadro* padre = a->proyecto.cuadroPorRuta(RutaCuadro(ruta.begin(), ruta.end() - 1));
        if (padre && c->saiAlimentacion.empty()) adw_preferences_group_set_description(gId, ("Alimentado desde " + padre->tag).c_str());
    }
    std::vector<std::string> tipos;
    guint selTipo = 0;
    for (size_t i = 0; i < tiposCuadro().size(); i++) {
        tipos.push_back(tiposCuadro()[i].tipo + " — " + tiposCuadro()[i].descripcion);
        if (tiposCuadro()[i].tipo == c->tipo) selTipo = guint(i);
    }
    d->tipo = combo_row(gId, "Tipo de cuadro", nullptr, tipos, selTipo);
    d->tag = entry_row(gId, "TAG");
    gtk_editable_set_text(GTK_EDITABLE(d->tag), c->tag.c_str());
    d->nombre = entry_row(gId, "Nombre");
    gtk_editable_set_text(GTK_EDITABLE(d->nombre), c->nombre.c_str());
    adw_preferences_page_add(page, gId);

    AdwPreferencesGroup* gEl = ADW_PREFERENCES_GROUP(adw_preferences_group_new());
    adw_preferences_group_set_title(gEl, "Datos eléctricos");
    const auto& fases = configuracionesFases();
    guint selF = guint(std::find(fases.begin(), fases.end(), c->configFases) - fases.begin());
    d->fases = combo_row(gEl, "Configuración de fases", nullptr, fases, selF < fases.size() ? selF : 2);

    std::vector<std::string> zonas = {origen ? "Sin zona" : "Heredada del cuadro de alimentación"};
    guint selZ = 0;
    for (const Zona& z: p.datos.zonas) {
        d->zonas.push_back(z.tag);
        zonas.push_back(z.tag + (z.descripcion.empty() ? "" : " — " + z.descripcion));
        if (z.tag == c->zona) selZ = guint(d->zonas.size());
    }
    d->zona = combo_row(gEl, "Zona", "Se usa para los TAG automáticos de las cargas", zonas, selZ);

    if (origen) {
        std::vector<std::string> trafos = {"Ninguno"};
        guint selT = 0;
        for (const Transformador& t: p.datos.transformadores) {
            d->trafos.push_back(t.tag);
            trafos.push_back(t.tag + " — " + fmt(t.sNomKva, 0) + " kVA / " + fmt(t.uSecV, 0) + " V");
            if (t.tag == c->trafo) selT = guint(d->trafos.size());
        }
        d->trafo = combo_row(gEl, "Transformador de alimentación", "Fija la tensión del CGBT y de sus subcuadros", trafos, selT);
        d->conTrafo = switch_row(gEl, "Dimensionar con la S admisible del transformador", nullptr, c->calcConTrafo);
        gtk_widget_set_sensitive(GTK_WIDGET(d->trafo), !d->trafos.empty());
    }
    if (!origen) d->ke = spin_row(gEl, "Factor de emergencia Ke", nullptr, 0, 1, 0.05, 2, c->ke);   // el CGBT no tiene Ke
    std::vector<std::string> equipos = {"No aplica"};
    guint selE = 0;
    for (const EquipoEmergencia& e: p.equipos) {
        d->equipos.push_back(e.tag);
        equipos.push_back(etiqueta_equipo(e));
        if (c->tagEmer && *c->tagEmer == e.tag) selE = guint(d->equipos.size());
    }
    d->emer = combo_row(gEl, "Equipo de emergencia", nullptr, equipos, selE);
    gtk_widget_set_sensitive(GTK_WIDGET(d->emer), !p.equipos.empty());
    adw_preferences_page_add(page, gEl);
    d->cable = seccion_cable(page, c->cable, c->tipoLinea, "Cable",
                             origen ? "Línea de alimentación desde el transformador" : "Línea de alimentación desde el cuadro aguas arriba",
                             &c->longitudM);

    {   // Embarrado (cálculo como CIEBT: esfuerzos electrodinámicos, calentamiento y cortocircuito térmico)
        AdwPreferencesGroup* gE = ADW_PREFERENCES_GROUP(adw_preferences_group_new());
        adw_preferences_group_set_title(gE, "Embarrado");
        std::string desc = "Pletinas de cobre: σmax ≤ 1200 kg/cm², Ical ≤ Iadm (DIN 43671) e Icccs ≥ Ipcc. Se elige la menor pletina que cumple.";
        const Embarrado& eb = c->embarrado;
        if (eb.calculado)
            desc += "\nResultado: " + std::to_string(eb.pletinasPorFase) + " × " + eb.pletina + " mm por fase · Ical " + fmt(eb.icalA, 0) +
                    " A ≤ Iadm " + fmt(eb.iadmA, 0) + " A · σmax " + fmt(eb.sigmaMax, 0) + " kg/cm² · Ipcc " + fmt(eb.ipccKa, 2) +
                    " kA ≤ Icccs " + fmt(eb.icccsKa, 2) + " kA" + (eb.ok ? "" : " · NO CUMPLE");
        adw_preferences_group_set_description(gE, desc.c_str());
        d->embOn = switch_row(gE, "Calcular el embarrado", nullptr, eb.calcular);
        d->embPintadas = switch_row(gE, "Pletinas pintadas", "Si no, desnudas", eb.pintadas);
        d->embN = spin_row(gE, "Pletinas por fase", nullptr, 1, 2, 1, 0, eb.pletinasPorFase);
        d->embD = spin_row(gE, "Separación entre fases d [cm]", nullptr, 2, 50, 0.5, 1, eb.separacionPletinasCm);
        d->embL = spin_row(gE, "Separación entre apoyos L [cm]", nullptr, 5, 200, 5, 0, eb.separacionApoyosCm);
        d->embT = spin_row(gE, "Duración del cortocircuito tcc [s]", nullptr, 0.05, 3, 0.05, 2, eb.tccS);
        auto sensibles = [d] {
            bool on = adw_switch_row_get_active(d->embOn);
            for (GtkWidget* w: {GTK_WIDGET(d->embPintadas), GTK_WIDGET(d->embN), GTK_WIDGET(d->embD), GTK_WIDGET(d->embL), GTK_WIDGET(d->embT)})
                gtk_widget_set_sensitive(w, on);
        };
        sensibles();
        conectar_notify(d->embOn, "notify::active", sensibles);
        adw_preferences_page_add(page, gE);
    }

    AdwPreferencesGroup* gR = ADW_PREFERENCES_GROUP(adw_preferences_group_new());
    adw_preferences_group_set_title(gR, "Resultado");
    d->rCargas = resultado_row(gR, "Cargas conectadas");
    d->rSub = resultado_row(gR, "Subcuadros");
    d->rPinst = resultado_row(gR, "P instalada");
    d->rPQS = resultado_row(gR, "P / Q / S demandadas");
    d->rCos = resultado_row(gR, "cos φ");
    adw_preferences_page_add(page, gR);

    AdwPreferencesGroup* gC = ADW_PREFERENCES_GROUP(adw_preferences_group_new());
    adw_preferences_group_set_title(gC, "Cargas");
    GtkWidget* bCarga = gtk_button_new();
    GtkWidget* bc = adw_button_content_new();
    adw_button_content_set_icon_name(ADW_BUTTON_CONTENT(bc), "list-add-symbolic");
    adw_button_content_set_label(ADW_BUTTON_CONTENT(bc), "Añadir carga…");
    gtk_button_set_child(GTK_BUTTON(bCarga), bc);
    gtk_widget_add_css_class(bCarga, "flat");
    conectar_clic(bCarga, [d] { d->a->rutaSeleccionada = d->ruta; abrir_dialogo_carga(d->a); });
    adw_preferences_group_set_header_suffix(gC, bCarga);
    d->listaCargas = nueva_lista();
    adw_preferences_group_add(gC, d->listaCargas);
    adw_preferences_page_add(page, gC);

    if (origen) {
        AdwPreferencesGroup* gB = ADW_PREFERENCES_GROUP(adw_preferences_group_new());
        adw_preferences_group_set_title(gB, "Batería de condensadores");
        adw_preferences_group_set_description(gB,
            "Automática en cada CGBT: se dimensiona con la P y la Q demandadas totales del cuadro (incluidos sus "
            "subcuadros) para alcanzar el cos φ objetivo, redondeando al escalón de regulación");
        const Bateria* b = c->baterias.empty() ? nullptr : &c->baterias.front();
        d->batOn = switch_row(gB, "Con batería de condensadores", "También se añade y quita desde «Equipo» en la arquitectura", c->compensacion);
        d->batCos = spin_row(gB, "cos φ objetivo", nullptr, 0.80, 1.0, 0.01, 2, b ? b->cosObjetivo : 0.95);
        d->batEscalon = spin_row(gB, "Escalón de regulación [kVAr]", nullptr, 0.5, 500, 2.5, 1, b ? b->escalonKvar : 25);
        d->rBatNec = resultado_row(gB, "Q necesaria");
        d->rBatQ = resultado_row(gB, "Potencia de la batería");
        d->rBatCos = resultado_row(gB, "cos φ sin → con batería");
        adw_preferences_page_add(page, gB);
        for (GObject* w: {G_OBJECT(d->batCos), G_OBJECT(d->batEscalon)})
            g_signal_connect_swapped(w, "notify::value", G_CALLBACK(+[](DlgCuadro* d) { dlgc_bateria_preview(d); }), d);
        g_signal_connect_swapped(d->batOn, "notify::active", G_CALLBACK(+[](DlgCuadro* d) { dlgc_bateria_preview(d); }), d);
    }
    a->dlgCuadro = d;
    dlgc_refrescar(d);

    g_signal_connect(d->tipo, "notify::selected", G_CALLBACK(dlgc_on_tipo), d);

    d->toasts = ADW_TOAST_OVERLAY(adw_toast_overlay_new());
    adw_toast_overlay_set_child(d->toasts, GTK_WIDGET(page));
    adw_toolbar_view_set_content(tv, GTK_WIDGET(d->toasts));
    adw_dialog_set_child(d->dialog, GTK_WIDGET(tv));
    adw_dialog_set_default_widget(d->dialog, save);
    adw_dialog_present(d->dialog, a->window);
}

static void on_eliminar_cuadro_resp(AdwAlertDialog* dlg, const char* resp, gpointer data) {
    AppState* a = static_cast<AppState*>(data);
    if (g_strcmp0(resp, "eliminar") != 0) return;
    RutaCuadro r = *static_cast<RutaCuadro*>(g_object_get_data(G_OBJECT(dlg), "ruta"));
    if (r.empty() || !a->proyecto.cuadroPorRuta(r)) return;
    std::vector<Cuadro>& v = r.size() == 1 ? a->proyecto.cuadros
                                           : a->proyecto.cuadroPorRuta(RutaCuadro(r.begin(), r.end() - 1))->subcuadros;
    std::string tag = v[r.back()].tag;
    v.erase(v.begin() + long(r.back()));
    a->rutaSeleccionada.clear();
    if (a->diagrama) a->diagrama->seleccionar({});
    a->modificado = true;
    refresh_all(a);
    show_toast(a->toasts, "Cuadro " + tag + " eliminado");
}

static void confirmar_eliminar_cuadro(AppState* a, const RutaCuadro& r) {
    const Cuadro* c = a->proyecto.cuadroPorRuta(r);
    if (!c) return;
    size_t nSub = 0, nCargas = c->cargas.size();
    std::function<void(const std::vector<Cuadro>&)> contar = [&](const std::vector<Cuadro>& cs) {
        for (const Cuadro& x: cs) { nSub++; nCargas += x.cargas.size(); contar(x.subcuadros); }
    };
    contar(c->subcuadros);
    std::string cuerpo = (nSub == 0 && nCargas == 0)
        ? "El cuadro no tiene cargas ni subcuadros."
        : "Se eliminarán también " + std::to_string(nSub) + " subcuadro(s) y " + std::to_string(nCargas) + " carga(s) que cuelgan de él.";
    AdwAlertDialog* d = ADW_ALERT_DIALOG(adw_alert_dialog_new(("¿Eliminar el cuadro " + c->tag + "?").c_str(), cuerpo.c_str()));
    adw_alert_dialog_add_response(d, "cancelar", "Cancelar");
    adw_alert_dialog_add_response(d, "eliminar", "Eliminar");
    adw_alert_dialog_set_response_appearance(d, "eliminar", ADW_RESPONSE_DESTRUCTIVE);
    adw_alert_dialog_set_default_response(d, "cancelar");
    adw_alert_dialog_set_close_response(d, "cancelar");
    g_object_set_data_full(G_OBJECT(d), "ruta", new RutaCuadro(r), [](gpointer x) { delete static_cast<RutaCuadro*>(x); });
    g_signal_connect(d, "response", G_CALLBACK(on_eliminar_cuadro_resp), a);
    adw_dialog_present(ADW_DIALOG(d), a->window);
}

static void dialogo_trafo(AppState* a, int idx);
static void dialogo_ge(AppState* a, int idx);
static void dialogo_fv(AppState* a, int idx);
static void borrar_trafo(AppState* a, size_t idx);
static void borrar_ge(AppState* a, size_t idx);
static void borrar_fv(AppState* a, size_t idx);
static void dialogo_sai(AppState* a, int idx);
static void dialogo_bateria(AppState* a, int idxCgbt);
static void borrar_bateria(AppState* a, size_t idxCgbt);

static CallbacksDiagrama callbacks_diagrama(AppState* a) {
    CallbacksDiagrama cb;
    cb.cambioEstructura = [a] { a->modificado = true; refresh_all(a); };
    cb.cambioPosicion = [a] { a->modificado = true; update_title(a); registrar_cambio(a); };
    cb.editar = [a](const RutaCuadro& r) { abrir_dialogo_cuadro(a, r); };
    cb.eliminar = [a](const RutaCuadro& r) { confirmar_eliminar_cuadro(a, r); };
    cb.seleccion = [a](const RutaCuadro& r) { if (!r.empty()) a->rutaSeleccionada = r; };
    cb.aviso = [a](const std::string& m) { show_toast(a->toasts, m); };
    cb.editarFuente = [a](TipoNodo t, size_t i) {
        if (t == TipoNodo::Trafo) dialogo_trafo(a, int(i));
        else if (t == TipoNodo::Grupo) dialogo_ge(a, int(i));
        else if (t == TipoNodo::SAI) dialogo_sai(a, int(i));
        else if (t == TipoNodo::Bateria) dialogo_bateria(a, int(i));
        else if (t == TipoNodo::FV) dialogo_fv(a, int(i));
    };
    cb.eliminarFuente = [a](TipoNodo t, size_t i) {
        if (t == TipoNodo::Trafo) borrar_trafo(a, i);
        else if (t == TipoNodo::Grupo || t == TipoNodo::SAI) borrar_ge(a, i);
        else if (t == TipoNodo::Bateria) borrar_bateria(a, i);
        else if (t == TipoNodo::FV) borrar_fv(a, i);
    };
    cb.nuevaFuente = [a](TipoNodo t) {
        if (t == TipoNodo::Trafo) dialogo_trafo(a, -1);
        else if (t == TipoNodo::Grupo) dialogo_ge(a, -1);
        else if (t == TipoNodo::SAI) dialogo_sai(a, -1);
        else if (t == TipoNodo::Bateria) dialogo_bateria(a, -1);
        else if (t == TipoNodo::FV) dialogo_fv(a, -1);
    };
    return cb;
}

// ─────────────────────────────────────────────────────────────────────────────
//  Pestaña «General»: transformadores, grupos electrógenos y fotovoltaica
// ─────────────────────────────────────────────────────────────────────────────

static const char* TIPO_GE = "G. ELEC.";

// Diálogo genérico de edición: una página con un grupo de filas y un botón «Aplicar»
struct DlgSimple {
    AppState* a = nullptr;
    AdwDialog* dialog = nullptr;
    AdwToastOverlay* toasts = nullptr;
    AdwPreferencesPage* page = nullptr;
    AdwPreferencesGroup* grupo = nullptr;
    std::function<bool(DlgSimple*)> aplicar;   // devuelve false si hay errores (ya notificados)
};

static DlgSimple* dlg_simple(AppState* a, const std::string& titulo, const char* boton, int alto) {
    DlgSimple* d = new DlgSimple;
    d->a = a;
    d->dialog = adw_dialog_new();
    g_object_set_data_full(G_OBJECT(d->dialog), "dlg", d, [](gpointer x) { delete static_cast<DlgSimple*>(x); });
    adw_dialog_set_title(d->dialog, titulo.c_str());
    adw_dialog_set_content_width(d->dialog, 1080);
    adw_dialog_set_content_height(d->dialog, alto);

    AdwToolbarView* tv = ADW_TOOLBAR_VIEW(adw_toolbar_view_new());
    AdwHeaderBar* hb = ADW_HEADER_BAR(adw_header_bar_new());
    adw_header_bar_set_show_start_title_buttons(hb, FALSE);
    adw_header_bar_set_show_end_title_buttons(hb, FALSE);
    GtkWidget* cancel = gtk_button_new_with_label("Cancelar");
    GtkWidget* ok = gtk_button_new_with_label(boton);
    gtk_widget_add_css_class(ok, "suggested-action");
    g_signal_connect_swapped(cancel, "clicked", G_CALLBACK(adw_dialog_close), d->dialog);
    conectar_clic(ok, [d] {
        if (d->aplicar && !d->aplicar(d)) return;
        d->a->modificado = true;
        refresh_all(d->a);
        adw_dialog_close(d->dialog);
    });
    adw_header_bar_pack_start(hb, cancel);
    adw_header_bar_pack_end(hb, ok);
    adw_toolbar_view_add_top_bar(tv, GTK_WIDGET(hb));

    d->page = pagina_ancha();
    d->grupo = ADW_PREFERENCES_GROUP(adw_preferences_group_new());
    adw_preferences_page_add(d->page, d->grupo);
    d->toasts = ADW_TOAST_OVERLAY(adw_toast_overlay_new());
    adw_toast_overlay_set_child(d->toasts, GTK_WIDGET(d->page));
    adw_toolbar_view_set_content(tv, GTK_WIDGET(d->toasts));
    adw_dialog_set_child(d->dialog, GTK_WIDGET(tv));
    adw_dialog_set_default_widget(d->dialog, ok);
    return d;
}

static void set_entry(AdwEntryRow* r, const std::string& v) { gtk_editable_set_text(GTK_EDITABLE(r), v.c_str()); }
static std::string get_entry(AdwEntryRow* r) { return trim(gtk_editable_get_text(GTK_EDITABLE(r))); }

static void confirmar(AppState* a, const std::string& titulo, const std::string& cuerpo, std::function<void()> fn) {
    AdwAlertDialog* d = ADW_ALERT_DIALOG(adw_alert_dialog_new(titulo.c_str(), cuerpo.c_str()));
    adw_alert_dialog_add_response(d, "cancelar", "Cancelar");
    adw_alert_dialog_add_response(d, "eliminar", "Eliminar");
    adw_alert_dialog_set_response_appearance(d, "eliminar", ADW_RESPONSE_DESTRUCTIVE);
    adw_alert_dialog_set_default_response(d, "cancelar");
    adw_alert_dialog_set_close_response(d, "cancelar");
    g_signal_connect_data(d, "response",
        G_CALLBACK(+[](AdwAlertDialog*, const char* resp, gpointer f) {
            if (g_strcmp0(resp, "eliminar") == 0) (*static_cast<std::function<void()>*>(f))();
        }),
        new std::function<void()>(std::move(fn)),
        [](gpointer f, GClosure*) { delete static_cast<std::function<void()>*>(f); }, GConnectFlags(0));
    adw_dialog_present(ADW_DIALOG(d), a->window);
}

// Fila con botones de editar y eliminar
static GtkWidget* fila_editable(const std::string& titulo, const std::string& subtitulo, const std::string& avisos,
                                std::function<void()> editar, std::function<void()> borrar) {
    GtkWidget* r = fila_info(titulo, subtitulo, "", avisos);
    GtkWidget* be = gtk_button_new_from_icon_name("document-edit-symbolic");
    GtkWidget* bb = gtk_button_new_from_icon_name("user-trash-symbolic");
    gtk_widget_set_tooltip_text(be, "Editar");
    gtk_widget_set_tooltip_text(bb, "Eliminar");
    for (GtkWidget* b: {be, bb}) { gtk_widget_add_css_class(b, "flat"); gtk_widget_set_valign(b, GTK_ALIGN_CENTER); }
    conectar_clic(be, editar);
    conectar_clic(bb, std::move(borrar));
    adw_action_row_add_suffix(ADW_ACTION_ROW(r), be);
    adw_action_row_add_suffix(ADW_ACTION_ROW(r), bb);
    adw_action_row_set_activatable_widget(ADW_ACTION_ROW(r), be);
    return r;
}

static void recorrer_cuadros(std::vector<Cuadro>& cs, const std::function<void(Cuadro&)>& fn) {
    for (Cuadro& c: cs) { fn(c); recorrer_cuadros(c.subcuadros, fn); }
}

// ── Transformadores ─────────────────────────────────────────────────────────

static void dialogo_trafo(AppState* a, int idx) {
    bool nuevo = idx < 0;
    Transformador t;
    if (!nuevo) t = a->proyecto.datos.transformadores[size_t(idx)];
    else {
        std::set<std::string> usados;
        for (const Transformador& x: a->proyecto.datos.transformadores) usados.insert(x.tag);
        int n = 1;
        while (usados.count("TR" + std::to_string(n))) n++;
        t.tag = "TR" + std::to_string(n); t.sNomKva = 1000; t.sAdmKva = 1000; t.uSecV = 400;
    }
    DlgSimple* d = dlg_simple(a, nuevo ? "Nuevo transformador" : "Transformador " + t.tag, nuevo ? "Añadir" : "Aplicar", 560);

    // 1) Datos de UN transformador
    adw_preferences_group_set_title(d->grupo, "Transformador");
    adw_preferences_group_set_description(d->grupo, "Datos de una unidad");
    AdwEntryRow* tag = entry_row(d->grupo, "TAG");
    set_entry(tag, t.tag);
    AdwSpinRow* sNom = spin_row(d->grupo, "Potencia nominal [kVA]", nullptr, 1, 100000, 50, 0, t.sNomKva);
    AdwSpinRow* uSec = spin_row(d->grupo, "Tensión secundaria [V]", nullptr, 100, 1000, 10, 0, t.uSecV);
    AdwSpinRow* sAdm = spin_row(d->grupo, "Potencia admisible [kVA]",
                                "Límite para el índice de carga y el dimensionado (normalmente igual a la nominal)",
                                1, 100000, 50, 0, t.sAdmKva);

    // 2) Número de transformadores iguales en paralelo
    AdwPreferencesGroup* gPar = ADW_PREFERENCES_GROUP(adw_preferences_group_new());
    adw_preferences_group_set_title(gPar, "Transformadores en paralelo");
    adw_preferences_group_set_description(gPar, "Todos de la misma potencia y tensión");
    AdwSpinRow* nPar = spin_row(gPar, "Número de transformadores", nullptr, 1, 20, 1, 0, t.nParalelo);
    GtkWidget* rTot = resultado_row(gPar, "Potencia total nominal");
    GtkWidget* rAdm = resultado_row(gPar, "Potencia total admisible");
    adw_preferences_page_add(d->page, gPar);

    // 3) Cortocircuito: tensión de cortocircuito y su componente resistiva (por defecto, las típicas)
    AdwPreferencesGroup* gCc = ADW_PREFERENCES_GROUP(adw_preferences_group_new());
    adw_preferences_group_set_title(gCc, "Cortocircuito");
    adw_preferences_group_set_description(gCc, "De la placa del transformador; por defecto, valores típicos (ucc: 4 % hasta 630 kVA, 6 % por encima)");
    AdwSpinRow* ucc = spin_row(gCc, "Tensión de cortocircuito ucc [%]", nullptr, 1, 20, 0.1, 2, t.ucc());
    AdwSpinRow* urcc = spin_row(gCc, "Componente resistiva urcc [%]", nullptr, 0.1, 10, 0.05, 2, t.urcc());
    adw_preferences_page_add(d->page, gCc);

    auto total = [nPar, sNom, sAdm, uSec, rTot, rAdm] {
        double n = adw_spin_row_get_value(nPar);
        std::string pre = n > 1 ? fmt(n, 0) + " × " + fmt(adw_spin_row_get_value(sNom), 0) + " kVA = " : "";
        set_resultado(rTot, pre + fmt(n * adw_spin_row_get_value(sNom), 0) + " kVA · " + fmt(adw_spin_row_get_value(uSec), 0) + " V");
        set_resultado(rAdm, fmt(n * adw_spin_row_get_value(sAdm), 0) + " kVA");
    };
    total();
    for (AdwSpinRow* r: {nPar, sNom, sAdm, uSec}) conectar_notify(r, "notify::value", total);
    // La admisible acompaña a la nominal mientras el usuario no la haya cambiado
    auto nomAnterior = std::make_shared<double>(t.sNomKva);
    conectar_notify(sNom, "notify::value", [sNom, sAdm, nomAnterior] {
        double v = adw_spin_row_get_value(sNom);
        if (std::abs(adw_spin_row_get_value(sAdm) - *nomAnterior) < 1e-6) adw_spin_row_set_value(sAdm, v);
        *nomAnterior = v;
    });
    d->aplicar = [a, idx, tag, nPar, sNom, sAdm, uSec, ucc, urcc, viejo = t.tag](DlgSimple* d) {
        std::string nt = get_entry(tag);
        auto& lista = a->proyecto.datos.transformadores;
        if (nt.empty()) { show_toast(d->toasts, "El TAG es obligatorio."); return false; }
        for (size_t i = 0; i < lista.size(); i++)
            if (int(i) != idx && lista[i].tag == nt) { show_toast(d->toasts, "Ya existe un transformador «" + nt + "»."); return false; }
        Transformador x = idx < 0 ? Transformador() : lista[size_t(idx)];   // conserva la posición en el diagrama
        x.tag = nt; x.sNomKva = adw_spin_row_get_value(sNom); x.sAdmKva = adw_spin_row_get_value(sAdm);
        x.uSecV = adw_spin_row_get_value(uSec); x.nParalelo = int(adw_spin_row_get_value(nPar));
        // Sólo se guardan si no son las típicas para su potencia
        Transformador tipico = x;
        tipico.uccPct.reset(); tipico.urccPct.reset();
        double vu = adw_spin_row_get_value(ucc), vr = adw_spin_row_get_value(urcc);
        if (vr >= vu) { show_toast(d->toasts, "La componente resistiva urcc debe ser menor que ucc."); return false; }
        x.uccPct = std::abs(vu - tipico.ucc()) < 0.005 ? std::optional<double>() : vu;
        x.urccPct = std::abs(vr - tipico.urcc()) < 0.005 ? std::optional<double>() : vr;
        if (idx < 0) lista.push_back(x);
        else {
            lista[size_t(idx)] = x;
            if (viejo != nt) recorrer_cuadros(a->proyecto.cuadros, [&](Cuadro& c) { if (c.trafo == viejo) c.trafo = nt; });
        }
        return true;
    };
    adw_dialog_present(d->dialog, a->window);
}

static void borrar_trafo(AppState* a, size_t idx) {
    std::string tag = a->proyecto.datos.transformadores[idx].tag;
    int usos = 0;
    recorrer_cuadros(a->proyecto.cuadros, [&](Cuadro& c) { if (c.trafo == tag) usos++; });
    std::string cuerpo = usos ? std::to_string(usos) + " cuadro(s) se alimentan de él y quedarán sin transformador asignado."
                              : "Ningún cuadro se alimenta de este transformador.";
    confirmar(a, "¿Eliminar el transformador " + tag + "?", cuerpo, [a, tag] {
        auto& l = a->proyecto.datos.transformadores;
        l.erase(std::remove_if(l.begin(), l.end(), [&](const Transformador& t) { return t.tag == tag; }), l.end());
        recorrer_cuadros(a->proyecto.cuadros, [&](Cuadro& c) { if (c.trafo == tag) c.trafo.clear(); });
        a->modificado = true;
        refresh_all(a);
    });
}

// ── Grupos electrógenos ─────────────────────────────────────────────────────

static void dialogo_ge(AppState* a, int idx) {
    bool nuevo = idx < 0;
    EquipoEmergencia e;
    e.tipo = TIPO_GE; e.horas = 8;
    if (!nuevo) e = a->proyecto.equipos[size_t(idx)];
    else {
        std::set<std::string> usados;
        for (const EquipoEmergencia& x: a->proyecto.equipos) usados.insert(x.tag);
        int n = 1;
        while (usados.count("GE" + std::to_string(n))) n++;
        e.tag = "GE" + std::to_string(n); e.nombre = "GRUPO ELECTRÓGENO " + std::to_string(n);
    }
    DlgSimple* d = dlg_simple(a, nuevo ? "Nuevo grupo electrógeno" : "Grupo electrógeno " + e.tag, nuevo ? "Añadir" : "Aplicar", 560);
    adw_preferences_group_set_description(d->grupo,
        "La potencia se calcula a partir de las cargas y cuadros asociados a este equipo (factor Ke).");
    AdwEntryRow* tag = entry_row(d->grupo, "TAG");
    set_entry(tag, e.tag);
    AdwEntryRow* nombre = entry_row(d->grupo, "Nombre");
    set_entry(nombre, e.nombre);
    AdwSpinRow* horas = spin_row(d->grupo, "Autonomía [h]", nullptr, 0, 1000, 0.5, 1, e.horas);
    AdwSpinRow* consumo = spin_row(d->grupo, "Consumo de combustible [L/h]", nullptr, 0, 100000, 1, 1, e.consumoLH);
    AdwSpinRow* deposito = spin_row(d->grupo, "Depósito incluido en el grupo [L]", nullptr, 0, 1000000, 10, 0, e.vDepositoInclL);
    AdwSwitchRow* tri = switch_row(d->grupo, "Forzar trifásico", "Aunque la potencia sea inferior al umbral 1F/3F", e.forzarTrifasico);
    SeccionCable* cable = seccion_cable(d->page, e.cable, e.tipoLinea, "Cable", "Línea del grupo electrógeno a la instalación", &e.longitudM);
    d->aplicar = [a, idx, tag, nombre, horas, consumo, deposito, tri, cable, viejo = e.tag](DlgSimple* d) {
        std::string nt = get_entry(tag);
        auto& lista = a->proyecto.equipos;
        if (nt.empty()) { show_toast(d->toasts, "El TAG es obligatorio."); return false; }
        for (size_t i = 0; i < lista.size(); i++)
            if (int(i) != idx && lista[i].tag == nt) { show_toast(d->toasts, "Ya existe un equipo de emergencia «" + nt + "»."); return false; }
        EquipoEmergencia x = idx < 0 ? EquipoEmergencia() : lista[size_t(idx)];
        x.tipo = TIPO_GE; x.tag = nt; x.nombre = get_entry(nombre);
        x.horas = adw_spin_row_get_value(horas); x.consumoLH = adw_spin_row_get_value(consumo);
        x.vDepositoInclL = adw_spin_row_get_value(deposito); x.forzarTrifasico = adw_switch_row_get_active(tri);
        cable->leer(x.cable, x.tipoLinea);
        x.longitudM = cable->longitud();
        if (idx < 0) lista.push_back(x);
        else {
            lista[size_t(idx)] = x;
            if (viejo != nt) recorrer_cuadros(a->proyecto.cuadros, [&](Cuadro& c) {
                if (c.tagEmer && *c.tagEmer == viejo) c.tagEmer = nt;
                if (c.saiAlimentacion == viejo) c.saiAlimentacion = nt;
                for (Carga& k: c.cargas) if (k.tagEmer && *k.tagEmer == viejo) k.tagEmer = nt;
            });
        }
        return true;
    };
    adw_dialog_present(d->dialog, a->window);
}

static void borrar_ge(AppState* a, size_t idx) {
    const EquipoEmergencia& e = a->proyecto.equipos[idx];
    std::string tag = e.tag;
    std::string cuerpo = e.nConsumidores ? std::to_string(e.nConsumidores) + " carga(s) o cuadro(s) asociados quedarán sin equipo de emergencia."
                                         : "No tiene cargas ni cuadros asociados.";
    std::string que = e.tipo == "UPS" ? "el SAI " : "el grupo electrógeno ";
    confirmar(a, "¿Eliminar " + que + tag + "?", cuerpo, [a, tag] {
        auto& l = a->proyecto.equipos;
        l.erase(std::remove_if(l.begin(), l.end(), [&](const EquipoEmergencia& x) { return x.tag == tag; }), l.end());
        a->proyecto.desasociarEmergencia(tag);
        a->modificado = true;
        refresh_all(a);
    });
}

// ── SAI ─────────────────────────────────────────────────────────────────────

static const char* TIPO_SAI = "UPS";

static void dialogo_sai(AppState* a, int idx) {
    bool nuevo = idx < 0;
    EquipoEmergencia e;
    e.tipo = TIPO_SAI; e.horas = 0.25; e.eficienciaPct = 95;
    if (!nuevo) e = a->proyecto.equipos[size_t(idx)];
    else {
        std::set<std::string> usados;
        for (const EquipoEmergencia& x: a->proyecto.equipos) usados.insert(x.tag);
        int n = 1;
        while (usados.count("SAI" + std::to_string(n))) n++;
        e.tag = "SAI" + std::to_string(n); e.nombre = "SISTEMA DE ALIMENTACIÓN ININTERRUMPIDA " + std::to_string(n);
    }
    DlgSimple* d = dlg_simple(a, nuevo ? "Nuevo SAI" : "SAI " + e.tag, nuevo ? "Añadir" : "Aplicar", 560);
    adw_preferences_group_set_description(d->grupo,
        "La potencia se calcula a partir de las cargas y cuadros asociados a este SAI (factor Ke).");
    AdwEntryRow* tag = entry_row(d->grupo, "TAG");
    set_entry(tag, e.tag);
    AdwEntryRow* nombre = entry_row(d->grupo, "Nombre");
    set_entry(nombre, e.nombre);
    AdwSpinRow* horas = spin_row(d->grupo, "Autonomía [h]", "Tiempo de funcionamiento con baterías", 0, 100, 0.25, 2, e.horas);
    AdwSpinRow* efic = spin_row(d->grupo, "Rendimiento [%]", "Para calcular la capacidad de las baterías", 50, 100, 0.5, 1, e.eficienciaPct);
    AdwSwitchRow* tri = switch_row(d->grupo, "Forzar trifásico", "Aunque la potencia sea inferior al umbral 1F/3F", e.forzarTrifasico);
    std::vector<std::string> tagsCuadro = {""}, etiquetas = {"Sin definir"};
    {
        std::vector<std::vector<size_t>> rutas;
        std::vector<std::string> lbls;
        recoger_cuadros(a->proyecto.cuadros, {}, 0, rutas, lbls);
        for (size_t i = 0; i < rutas.size(); i++) { tagsCuadro.push_back(a->proyecto.cuadroPorRuta(rutas[i])->tag); etiquetas.push_back(lbls[i]); }
    }
    guint selC = guint(std::find(tagsCuadro.begin(), tagsCuadro.end(), e.cuadroAlimentacion) - tagsCuadro.begin());
    AdwComboRow* alim = combo_row(d->grupo, "Cuadro de alimentación", "Cuadro del que se alimenta el SAI",
                                  etiquetas, selC < tagsCuadro.size() ? selC : 0);
    adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(alim), FALSE);
    SeccionCable* cable = seccion_cable(d->page, e.cable, e.tipoLinea, "Cable", "Línea de alimentación del SAI desde su cuadro", &e.longitudM);
    if (!nuevo) {
        AdwPreferencesGroup* gR = ADW_PREFERENCES_GROUP(adw_preferences_group_new());
        adw_preferences_group_set_title(gR, "Resultado");
        set_resultado(resultado_row(gR, "S de emergencia"), fmt(e.sEmerKva) + " kVA (" + std::to_string(e.nConsumidores) + " consumidor(es))");
        set_resultado(resultado_row(gR, "SAI normalizado"), e.sDisenoKva ? fmt(*e.sDisenoKva, 1) + " kVA · " + e.fases : "—");
        set_resultado(resultado_row(gR, "Capacidad de baterías"), e.capBateriaKwh ? fmt(*e.capBateriaKwh) + " kWh" : "—");
        adw_preferences_page_add(d->page, gR);
    }
    d->aplicar = [a, idx, tag, nombre, horas, efic, tri, alim, tagsCuadro, cable, viejo = e.tag](DlgSimple* d) {
        std::string nt = get_entry(tag);
        auto& lista = a->proyecto.equipos;
        if (nt.empty()) { show_toast(d->toasts, "El TAG es obligatorio."); return false; }
        for (size_t i = 0; i < lista.size(); i++)
            if (int(i) != idx && lista[i].tag == nt) { show_toast(d->toasts, "Ya existe un equipo de emergencia «" + nt + "»."); return false; }
        EquipoEmergencia x = idx < 0 ? EquipoEmergencia() : lista[size_t(idx)];
        x.tipo = TIPO_SAI; x.tag = nt; x.nombre = get_entry(nombre);
        x.horas = adw_spin_row_get_value(horas); x.eficienciaPct = adw_spin_row_get_value(efic);
        x.forzarTrifasico = adw_switch_row_get_active(tri);
        guint sc = adw_combo_row_get_selected(alim);
        x.cuadroAlimentacion = sc < tagsCuadro.size() ? tagsCuadro[sc] : "";
        cable->leer(x.cable, x.tipoLinea);
        x.longitudM = cable->longitud();
        if (idx < 0) lista.push_back(x);
        else {
            lista[size_t(idx)] = x;
            if (viejo != nt) recorrer_cuadros(a->proyecto.cuadros, [&](Cuadro& c) {
                if (c.tagEmer && *c.tagEmer == viejo) c.tagEmer = nt;
                if (c.saiAlimentacion == viejo) c.saiAlimentacion = nt;
                for (Carga& k: c.cargas) if (k.tagEmer && *k.tagEmer == viejo) k.tagEmer = nt;
            });
        }
        return true;
    };
    adw_dialog_present(d->dialog, a->window);
}

// ── Batería de condensadores (equipo del CGBT) ───────────────────────────────

// idxCgbt: índice del CGBT (cuadro de origen) cuya batería se edita; -1 = añadir una nueva
static void dialogo_bateria(AppState* a, int idxCgbt) {
    auto& cs = a->proyecto.cuadros;
    bool nueva = idxCgbt < 0;
    std::vector<int> candidatos;   // CGBT sin batería
    for (size_t i = 0; i < cs.size(); i++) if (cs[i].baterias.empty()) candidatos.push_back(int(i));
    if (nueva && candidatos.empty()) {
        show_toast(a->toasts, cs.empty() ? "Crea primero un cuadro general (CGBT)." : "Todos los CGBT tienen ya batería de condensadores.");
        return;
    }
    if (!nueva && (size_t(idxCgbt) >= cs.size() || cs[size_t(idxCgbt)].baterias.empty())) return;
    a->proyecto.recalcular();
    Bateria b = nueva ? Bateria() : cs[size_t(idxCgbt)].baterias.front();

    DlgSimple* d = dlg_simple(a, nueva ? "Nueva batería de condensadores" : "Batería de condensadores " + b.tag,
                              nueva ? "Añadir" : "Aplicar", 560);
    adw_preferences_group_set_description(d->grupo,
        "Sólo en un CGBT. Su potencia se calcula automáticamente con la P y la Q demandadas totales del CGBT "
        "(incluidos sus subcuadros) para alcanzar el cos φ objetivo, redondeando al escalón de regulación.");
    AdwComboRow* cgbt = nullptr;
    if (nueva) {
        std::vector<std::string> etiquetas;
        guint sel = 0;
        for (size_t k = 0; k < candidatos.size(); k++) {
            const Cuadro& c = cs[size_t(candidatos[k])];
            etiquetas.push_back(c.tag + " — " + c.nombre);
            if (!a->rutaSeleccionada.empty() && a->rutaSeleccionada.front() == size_t(candidatos[k])) sel = guint(k);
        }
        cgbt = combo_row(d->grupo, "CGBT", nullptr, etiquetas, sel);
        adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(cgbt), FALSE);
    } else {
        set_resultado(resultado_row(d->grupo, "CGBT"), cs[size_t(idxCgbt)].tag);
    }
    AdwSpinRow* cosObj = spin_row(d->grupo, "cos φ objetivo", nullptr, 0.80, 1.0, 0.01, 2, b.cosObjetivo);
    AdwSpinRow* escalon = spin_row(d->grupo, "Escalón de regulación [kVAr]", nullptr, 0.5, 500, 2.5, 1, b.escalonKvar);
    SeccionCable* cable = seccion_cable(d->page, b.cable, b.tipoLinea, "Cable", "Línea desde el CGBT hasta la batería", &b.longitudM);

    AdwPreferencesGroup* gR = ADW_PREFERENCES_GROUP(adw_preferences_group_new());
    adw_preferences_group_set_title(gR, "Resultado");
    GtkWidget* rNec = resultado_row(gR, "Q necesaria");
    GtkWidget* rQ = resultado_row(gR, "Potencia de la batería");
    GtkWidget* rCos = resultado_row(gR, "cos φ sin → con batería");
    adw_preferences_page_add(d->page, gR);
    auto cgbtElegido = [a, cgbt, candidatos, idxCgbt]() -> const Cuadro* {
        int i = idxCgbt;
        if (cgbt) { guint s = adw_combo_row_get_selected(cgbt); if (s < candidatos.size()) i = candidatos[s]; }
        return i >= 0 && size_t(i) < a->proyecto.cuadros.size() ? &a->proyecto.cuadros[size_t(i)] : nullptr;
    };
    auto previa = [cgbtElegido, cosObj, escalon, rNec, rQ, rCos] {
        const Cuadro* c = cgbtElegido();
        if (!c) return;
        double q = c->qKvar;
        for (const Bateria& x: c->baterias) q -= x.qKvar();   // Q del CGBT sin compensar
        Bateria t;
        t.cosObjetivo = adw_spin_row_get_value(cosObj);
        t.escalonKvar = adw_spin_row_get_value(escalon);
        t.calcular(c->pKw, q);
        set_resultado(rNec, fmt(t.qNecesariaKvar) + " kVAr");
        set_resultado(rQ, t.qKvarNominal > 0 ? fmt(t.qKvarNominal, 1) + " kVAr" : "No necesaria");
        set_resultado(rCos, fmt(t.cosAntes, 3) + " → " + fmt(t.cosDespues, 3));
    };
    previa();
    for (AdwSpinRow* r: {cosObj, escalon}) conectar_notify(r, "notify::value", previa);
    if (cgbt) conectar_notify(cgbt, "notify::selected", previa);

    d->aplicar = [a, cgbt, candidatos, idxCgbt, cosObj, escalon, cable](DlgSimple*) {
        int i = idxCgbt;
        if (cgbt) { guint s = adw_combo_row_get_selected(cgbt); if (s >= candidatos.size()) return false; i = candidatos[s]; }
        Cuadro& c = a->proyecto.cuadros[size_t(i)];
        if (c.baterias.empty()) { Bateria nb; nb.nombre = "BATERÍA DE CONDENSADORES"; c.baterias.push_back(nb); }
        c.compensacion = true;
        c.baterias.front().cosObjetivo = adw_spin_row_get_value(cosObj);
        c.baterias.front().escalonKvar = adw_spin_row_get_value(escalon);
        cable->leer(c.baterias.front().cable, c.baterias.front().tipoLinea);
        c.baterias.front().longitudM = cable->longitud();
        return true;
    };
    adw_dialog_present(d->dialog, a->window);
}

static void borrar_bateria(AppState* a, size_t idxCgbt) {
    if (idxCgbt >= a->proyecto.cuadros.size() || a->proyecto.cuadros[idxCgbt].baterias.empty()) return;
    std::string tag = a->proyecto.cuadros[idxCgbt].baterias.front().tag, cgbt = a->proyecto.cuadros[idxCgbt].tag;
    confirmar(a, "¿Eliminar la batería " + tag + "?", "El CGBT " + cgbt + " quedará sin batería de condensadores.", [a, cgbt] {
        for (Cuadro& c: a->proyecto.cuadros)
            if (c.tag == cgbt) { c.baterias.clear(); c.compensacion = false; }
        a->modificado = true;
        refresh_all(a);
    });
}

// ── Fotovoltaica ────────────────────────────────────────────────────────────

static void dialogo_fv(AppState* a, int idx) {
    bool nuevo = idx < 0;
    InstalacionFV f;
    if (!nuevo) f = a->proyecto.datos.fotovoltaica[size_t(idx)];
    else {
        std::set<std::string> usados;
        for (const InstalacionFV& x: a->proyecto.datos.fotovoltaica) usados.insert(x.tag);
        int n = 1;
        while (usados.count("FV" + std::to_string(n))) n++;
        f.tag = "FV" + std::to_string(n); f.nombre = "INSTALACIÓN FOTOVOLTAICA " + std::to_string(n);
        f.pPicoKwp = 100; f.pInversorKw = 100;
        if (!a->proyecto.cuadros.empty()) f.cuadro = a->proyecto.cuadros.front().tag;
    }
    DlgSimple* d = dlg_simple(a, nuevo ? "Nueva instalación fotovoltaica" : "Fotovoltaica " + f.tag, nuevo ? "Añadir" : "Aplicar", 620);
    AdwEntryRow* tag = entry_row(d->grupo, "TAG");
    set_entry(tag, f.tag);
    AdwEntryRow* nombre = entry_row(d->grupo, "Nombre");
    set_entry(nombre, f.nombre);
    AdwSpinRow* pico = spin_row(d->grupo, "Potencia pico del campo [kWp]", nullptr, 0, 100000, 1, 2, f.pPicoKwp);
    AdwSpinRow* pInv = spin_row(d->grupo, "Potencia nominal por inversor [kW]", nullptr, 0, 10000, 1, 2, f.pInversorKw);
    AdwSpinRow* nInv = spin_row(d->grupo, "Número de inversores", nullptr, 1, 500, 1, 0, f.nInversores);
    const auto& fases = configuracionesFases();
    guint selF = guint(std::find(fases.begin(), fases.end(), f.configFases) - fases.begin());
    AdwComboRow* cf = combo_row(d->grupo, "Configuración de fases", nullptr, fases, selF < fases.size() ? selF : 2);

    std::vector<std::string> tags = {""}, etiquetas = {"Sin conexión"};
    guint selC = 0;
    std::vector<std::vector<size_t>> rutas;
    std::vector<std::string> lbls;
    recoger_cuadros(a->proyecto.cuadros, {}, 0, rutas, lbls);
    for (size_t i = 0; i < rutas.size(); i++) {
        const Cuadro* c = a->proyecto.cuadroPorRuta(rutas[i]);
        tags.push_back(c->tag); etiquetas.push_back(lbls[i]);
        if (c->tag == f.cuadro) selC = guint(tags.size() - 1);
    }
    AdwComboRow* cuadro = combo_row(d->grupo, "Cuadro de conexión", "Cuadro donde vierten los inversores", etiquetas, selC);

    AdwPreferencesGroup* gR = ADW_PREFERENCES_GROUP(adw_preferences_group_new());
    adw_preferences_group_set_title(gR, "Resultado");
    GtkWidget* rAc = resultado_row(gR, "Potencia AC total");
    GtkWidget* rRatio = resultado_row(gR, "Ratio DC/AC");
    adw_preferences_page_add(d->page, gR);
    auto actualizar = [pico, pInv, nInv, rAc, rRatio] {
        double ac = adw_spin_row_get_value(pInv) * adw_spin_row_get_value(nInv);
        set_resultado(rAc, fmt(ac) + " kW");
        set_resultado(rRatio, ac > 0 ? fmt(adw_spin_row_get_value(pico) / ac) : "—");
    };
    actualizar();
    for (AdwSpinRow* r: {pico, pInv, nInv})
        g_signal_connect_data(r, "notify::value",
            G_CALLBACK(+[](GObject*, GParamSpec*, gpointer fn) { (*static_cast<std::function<void()>*>(fn))(); }),
            new std::function<void()>(actualizar),
            [](gpointer fn, GClosure*) { delete static_cast<std::function<void()>*>(fn); }, GConnectFlags(0));

    SeccionCable* cable = seccion_cable(d->page, f.cable, f.tipoLinea, "Cable",
                                        "Línea desde el cuadro de centralización de inversores hasta el cuadro de conexión "
                                        "(ITC-BT-40: 125 % de la intensidad del generador y caída de tensión ≤ 1,5 %)", &f.longitudM);
    d->aplicar = [a, idx, tag, nombre, pico, pInv, nInv, cf, cuadro, tags, cable](DlgSimple* d) {
        std::string nt = get_entry(tag);
        auto& lista = a->proyecto.datos.fotovoltaica;
        if (nt.empty()) { show_toast(d->toasts, "El TAG es obligatorio."); return false; }
        for (size_t i = 0; i < lista.size(); i++)
            if (int(i) != idx && lista[i].tag == nt) { show_toast(d->toasts, "Ya existe una instalación «" + nt + "»."); return false; }
        InstalacionFV x = idx < 0 ? InstalacionFV() : lista[size_t(idx)];   // conserva la posición en el diagrama
        x.tag = nt; x.nombre = get_entry(nombre);
        x.pPicoKwp = adw_spin_row_get_value(pico); x.pInversorKw = adw_spin_row_get_value(pInv);
        x.nInversores = int(adw_spin_row_get_value(nInv));
        guint sf = adw_combo_row_get_selected(cf);
        if (sf < configuracionesFases().size()) x.configFases = configuracionesFases()[sf];
        guint sc = adw_combo_row_get_selected(cuadro);
        x.cuadro = sc < tags.size() ? tags[sc] : "";
        cable->leer(x.cable, x.tipoLinea);
        x.longitudM = cable->longitud();
        if (idx < 0) lista.push_back(x); else lista[size_t(idx)] = x;
        return true;
    };
    adw_dialog_present(d->dialog, a->window);
}

static void borrar_fv(AppState* a, size_t idx) {
    std::string tag = a->proyecto.datos.fotovoltaica[idx].tag;
    confirmar(a, "¿Eliminar la instalación fotovoltaica " + tag + "?", "", [a, tag] {
        auto& l = a->proyecto.datos.fotovoltaica;
        l.erase(std::remove_if(l.begin(), l.end(), [&](const InstalacionFV& x) { return x.tag == tag; }), l.end());
        a->modificado = true;
        refresh_all(a);
    });
}

// ── Zonas ───────────────────────────────────────────────────────────────────

static bool tag_simple_valido(const std::string& t) {
    if (t.empty()) return false;
    for (unsigned char ch: t) if (!std::isalnum(ch) && ch != '_') return false;   // sin guiones: separan los campos del TAG
    return true;
}

static void dialogo_zona(AppState* a, int idx) {
    Zona z;
    if (idx >= 0) z = a->proyecto.datos.zonas[size_t(idx)];
    DlgSimple* d = dlg_simple(a, idx < 0 ? "Nueva zona" : "Zona " + z.tag, idx < 0 ? "Añadir" : "Aplicar", 340);
    adw_preferences_group_set_description(d->grupo, "El TAG de la zona encabeza el TAG de las cargas: &lt;zona&gt;-&lt;tipo&gt;-&lt;nº&gt;");
    AdwEntryRow* tag = entry_row(d->grupo, "TAG (p. ej. PS)");
    set_entry(tag, z.tag);
    AdwEntryRow* desc = entry_row(d->grupo, "Descripción");
    set_entry(desc, z.descripcion);
    d->aplicar = [a, idx, tag, desc, viejo = z.tag](DlgSimple* d) {
        std::string nt = get_entry(tag);
        std::transform(nt.begin(), nt.end(), nt.begin(), ::toupper);
        auto& lista = a->proyecto.datos.zonas;
        if (!tag_simple_valido(nt)) { show_toast(d->toasts, "El TAG de zona sólo puede tener letras y números (sin guiones)."); return false; }
        for (size_t i = 0; i < lista.size(); i++)
            if (int(i) != idx && lista[i].tag == nt) { show_toast(d->toasts, "Ya existe la zona «" + nt + "»."); return false; }
        Zona x{nt, get_entry(desc)};
        if (idx < 0) lista.push_back(x);
        else {
            lista[size_t(idx)] = x;
            if (viejo != nt) recorrer_cuadros(a->proyecto.cuadros, [&](Cuadro& c) {
                if (c.zona == viejo) c.zona = nt;
                for (Carga& k: c.cargas) if (k.zona == viejo) k.zona = nt;
            });
        }
        return true;
    };
    adw_dialog_present(d->dialog, a->window);
}

static void borrar_zona(AppState* a, size_t idx) {
    std::string tag = a->proyecto.datos.zonas[idx].tag;
    int usos = 0;
    int usosCargas = 0;
    recorrer_cuadros(a->proyecto.cuadros, [&](Cuadro& c) {
        if (c.zona == tag) usos++;
        for (const Carga& k: c.cargas) if (k.zona == tag) usosCargas++;
    });
    confirmar(a, "¿Eliminar la zona " + tag + "?",
              (usos || usosCargas)
                  ? std::to_string(usos) + " cuadro(s) y " + std::to_string(usosCargas) + " carga(s) usan esta zona; las cargas pasarán a la zona de su cuadro."
                  : "Ni cuadros ni cargas usan esta zona.",
              [a, tag] {
        auto& l = a->proyecto.datos.zonas;
        l.erase(std::remove_if(l.begin(), l.end(), [&](const Zona& z) { return z.tag == tag; }), l.end());
        recorrer_cuadros(a->proyecto.cuadros, [&](Cuadro& c) {
            if (c.zona == tag) c.zona.clear();
            for (Carga& k: c.cargas) if (k.zona == tag) k.zona.clear();
        });
        a->modificado = true;
        refresh_all(a);
    });
}

// ── Tipos de carga (tabla editable) ─────────────────────────────────────────

enum ColTipo { T_NOMBRE, T_PREFIJO, T_DESC, T_COS, T_ETA, T_SMIN_CU, T_SMIN_AL, T_USO, N_COLT };
static const int FILA_BATERIA = -1;   // última fila: batería de condensadores (sólo prefijo)
static const char* MODOS_ETA[3] = {"No aplica", "P absorbida = P/η", "Informativo"};

struct CeldaTipo { AppState* a; int col; };
struct CambioTipo { AppState* a; int fila; int col; std::string valor; };

static int cargas_de_tipo(const Proyecto& p, const std::string& tipo) {
    int n = 0;
    std::function<void(const std::vector<Cuadro>&)> v = [&](const std::vector<Cuadro>& cs) {
        for (const Cuadro& c: cs) {
            if (tipo == TIPO_BATERIA) n += int(c.baterias.size());
            else for (const Carga& k: c.cargas) if (k.tipo == tipo) n++;
            v(c.subcuadros);
        }
    };
    v(p.cuadros);
    return n;
}

static std::string texto_tipo(const Proyecto& p, int fila, int col) {
    if (fila == FILA_BATERIA) {
        switch (col) {
            case T_PREFIJO: return p.datos.prefijo(TIPO_BATERIA);
            case T_DESC: return p.datos.descripcionTipo(TIPO_BATERIA) + " (sólo en el CGBT)";
            case T_USO: return std::to_string(cargas_de_tipo(p, TIPO_BATERIA));
            default: return "—";
        }
    }
    const TipoCargaDef& t = p.datos.tiposCarga[size_t(fila)];
    switch (col) {
        case T_NOMBRE: return t.nombre;
        case T_PREFIJO: return t.prefijo;
        case T_DESC: return t.descripcion;
        case T_COS: return t.cosFijo ? fmt(*t.cosFijo, 2) : "tabla";
        case T_SMIN_CU: return t.seccionMinCu ? num_texto(*t.seccionMinCu) : "1,5";
        case T_SMIN_AL: return t.seccionMinAl ? num_texto(*t.seccionMinAl) : "16";
        case T_USO: return std::to_string(cargas_de_tipo(p, t.nombre));
        default: return "";
    }
}

static void aplicar_tipo(AppState* a, int fila, int col, std::string v) {
    auto& tipos = a->proyecto.datos.tiposCarga;
    auto error = [&](const std::string& m) { show_toast(a->toastsTipos ? a->toastsTipos : a->toasts, m); refresh_general(a); };
    v = trim(v);
    if (fila != FILA_BATERIA && (fila < 0 || size_t(fila) >= tipos.size())) return;
    if (col == T_NOMBRE || col == T_PREFIJO) {
        // a mayúsculas (también acentos)
        gchar* up = g_utf8_strup(v.c_str(), -1);
        v = up;
        g_free(up);
    }
    switch (col) {
        case T_NOMBRE: {
            std::string viejo = tipos[size_t(fila)].nombre;
            if (v == viejo) return;
            if (v.empty()) return error("El nombre del tipo es obligatorio.");
            if (v == TIPO_BATERIA || a->proyecto.datos.tipoCarga(v)) return error("Ya existe un tipo «" + v + "».");
            tipos[size_t(fila)].nombre = v;
            recorrer_cuadros(a->proyecto.cuadros, [&](Cuadro& c) { for (Carga& k: c.cargas) if (k.tipo == viejo) k.tipo = v; });
            if (a->ultimoTipoCarga == viejo) a->ultimoTipoCarga = v;
            break;
        }
        case T_PREFIJO:
            if (!tag_simple_valido(v)) return error("El TAG del tipo sólo puede tener letras y números (sin guiones).");
            if (fila == FILA_BATERIA) { if (v == a->proyecto.datos.prefijoBateria) return; a->proyecto.datos.prefijoBateria = v; }
            else { if (v == tipos[size_t(fila)].prefijo) return; tipos[size_t(fila)].prefijo = v; }
            break;
        case T_DESC: {
            // La descripción identifica al tipo al elegirlo en las cargas: obligatoria y única
            if (v == tipos[size_t(fila)].descripcion) return;
            if (v.empty()) return error("La descripción es obligatoria: es lo que se elige en las cargas.");
            auto clave = [](const std::string& t) {   // comparación sin distinguir mayúsculas
                gchar* f = g_utf8_casefold(t.c_str(), -1);
                std::string r = f;
                g_free(f);
                return r;
            };
            for (size_t i = 0; i < tipos.size(); i++)
                if (int(i) != fila && clave(tipos[i].descripcion) == clave(v))
                    return error("Ya hay un tipo de carga «" + tipos[i].descripcion + "».");
            tipos[size_t(fila)].descripcion = v;
            break;
        }
        case T_COS: {
            std::string l = v;
            std::transform(l.begin(), l.end(), l.begin(), ::tolower);
            std::optional<double> nuevo;
            if (!(l.empty() || l == "tabla" || l == "auto" || l == "tabla motores")) {
                std::replace(l.begin(), l.end(), ',', '.');
                char* fin = nullptr;
                double x = g_ascii_strtod(l.c_str(), &fin);
                if (!fin || *fin || !(x > 0 && x <= 1)) return error("cos φ: un número entre 0 y 1, o «tabla» para usar la tabla de motores.");
                nuevo = x;
            }
            if (nuevo == tipos[size_t(fila)].cosFijo) return;
            tipos[size_t(fila)].cosFijo = nuevo;
            break;
        }
        case T_SMIN_CU: case T_SMIN_AL: {
            // Vacío o la mínima habitual (1,5 Cu / 16 Al): sin mínimo propio; si no, una sección normalizada
            std::optional<double>& destino = col == T_SMIN_CU ? tipos[size_t(fila)].seccionMinCu : tipos[size_t(fila)].seccionMinAl;
            double habitual = col == T_SMIN_CU ? 1.5 : 16, x = 0;
            std::optional<double> nuevo;
            if (!v.empty() && !(leer_num(v, x) && std::abs(x - habitual) < 1e-9)) {
                const auto& sn = seccionesNormalizadas();
                if (!leer_num(v, x) || std::none_of(sn.begin(), sn.end(), [&](double s) { return std::abs(s - x) < 1e-9; }))
                    return error("Sección mínima: una sección normalizada (1,5, 2,5, 4, 6, 10, 16, 25… 300 mm²).");
                if (x < habitual) return error(std::string("La sección mínima en ") + (col == T_SMIN_CU ? "cobre" : "aluminio") +
                                               " no puede ser menor de " + num_texto(habitual) + " mm².");
                nuevo = x;
            }
            if (nuevo == destino) return;
            destino = nuevo;
            break;
        }
        case T_ETA: {
            int m = std::atoi(v.c_str());
            if (m == tipos[size_t(fila)].rendimiento) return;
            tipos[size_t(fila)].rendimiento = m;
            break;
        }
        default: return;
    }
    a->modificado = true;
    refresh_all(a);
}

// Los cambios se aplican fuera de la señal de la celda (la tabla se reconstruye al aplicar)
static void aplicar_tipo_diferido(AppState* a, int fila, int col, const std::string& valor) {
    g_idle_add_full(G_PRIORITY_DEFAULT, [](gpointer p) -> gboolean {
        auto* c = static_cast<CambioTipo*>(p);
        aplicar_tipo(c->a, c->fila, c->col, c->valor);
        return G_SOURCE_REMOVE;
    }, new CambioTipo{a, fila, col, valor}, [](gpointer p) { delete static_cast<CambioTipo*>(p); });
}

static void tipo_setup(GtkSignalListItemFactory*, GObject* obj, gpointer data) {
    auto* ct = static_cast<CeldaTipo*>(data);
    GtkListItem* li = GTK_LIST_ITEM(obj);
    GtkWidget* w;
    if (ct->col == T_ETA) {
        // Botón que abre la elección en un diálogo (un desplegable dentro de la tabla no llega a abrirse)
        w = gtk_button_new();
        GtkWidget* c = adw_button_content_new();
        adw_button_content_set_icon_name(ADW_BUTTON_CONTENT(c), "pan-down-symbolic");
        gtk_button_set_child(GTK_BUTTON(w), c);
        gtk_widget_add_css_class(w, "flat");
        g_signal_connect(w, "clicked", G_CALLBACK(+[](GtkButton* b, gpointer data) {
            auto* ct = static_cast<CeldaTipo*>(data);
            int fila = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(b), "fila")) - 2;
            if (fila < 0) return;
            const TipoCargaDef& t = ct->a->proyecto.datos.tiposCarga[size_t(fila)];
            AdwAlertDialog* d = ADW_ALERT_DIALOG(adw_alert_dialog_new(("Rendimiento: " + t.descripcion).c_str(),
                "«P absorbida = P/η»: la potencia absorbida es la nominal dividida por el rendimiento (motores).\n"
                "«Informativo»: se calcula y muestra el rendimiento, pero no afecta a la potencia (p. ej. con variador)."));
            adw_alert_dialog_add_response(d, "cancelar", "Cancelar");
            for (int k = 0; k < 3; k++) adw_alert_dialog_add_response(d, std::to_string(k).c_str(), MODOS_ETA[k]);
            adw_alert_dialog_set_response_appearance(d, std::to_string(t.rendimiento).c_str(), ADW_RESPONSE_SUGGESTED);
            adw_alert_dialog_set_prefer_wide_layout(d, TRUE);
            adw_alert_dialog_set_close_response(d, "cancelar");
            g_object_set_data(G_OBJECT(d), "fila", GINT_TO_POINTER(fila + 2));
            g_signal_connect(d, "response", G_CALLBACK(+[](AdwAlertDialog* d, const char* resp, gpointer data) {
                if (g_strcmp0(resp, "cancelar") == 0) return;
                auto* ct = static_cast<CeldaTipo*>(data);
                aplicar_tipo_diferido(ct->a, GPOINTER_TO_INT(g_object_get_data(G_OBJECT(d), "fila")) - 2, T_ETA, resp);
            }), ct);
            adw_dialog_present(ADW_DIALOG(d), ct->a->window);
        }), ct);
    } else if (ct->col == T_USO) {
        w = gtk_label_new("");
        gtk_label_set_xalign(GTK_LABEL(w), 1.0);
        gtk_widget_add_css_class(w, "numeric");
        gtk_widget_add_css_class(w, "dim-label");
    } else {
        w = gtk_editable_label_new("");
        g_signal_connect(w, "notify::editing", G_CALLBACK(+[](GtkEditableLabel* el, GParamSpec*, gpointer data) {
            if (gtk_editable_label_get_editing(el)) return;
            auto* ct = static_cast<CeldaTipo*>(data);
            const char* orig = static_cast<const char*>(g_object_get_data(G_OBJECT(el), "original"));
            std::string texto = gtk_editable_get_text(GTK_EDITABLE(el));
            if (orig && texto == orig) return;
            int fila = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(el), "fila")) - 2;
            aplicar_tipo_diferido(ct->a, fila, ct->col, texto);
        }), ct);
    }
    gtk_list_item_set_child(li, w);
}

static void tipo_bind(GtkSignalListItemFactory*, GObject* obj, gpointer data) {
    auto* ct = static_cast<CeldaTipo*>(data);
    GtkListItem* li = GTK_LIST_ITEM(obj);
    int fila = std::atoi(gtk_string_object_get_string(GTK_STRING_OBJECT(gtk_list_item_get_item(li))));
    GtkWidget* w = gtk_list_item_get_child(li);
    const Proyecto& p = ct->a->proyecto;
    g_object_set_data(G_OBJECT(w), "fila", GINT_TO_POINTER(fila + 2));   // +2: el 0 se reserva para «sin dato»
    bool bateria = fila == FILA_BATERIA;
    if (ct->col == T_ETA) {
        int m = bateria ? 0 : std::clamp(p.datos.tiposCarga[size_t(fila)].rendimiento, 0, 2);
        adw_button_content_set_label(ADW_BUTTON_CONTENT(gtk_button_get_child(GTK_BUTTON(w))), bateria ? "—" : MODOS_ETA[m]);
        gtk_widget_set_sensitive(w, !bateria);
    } else if (ct->col == T_USO) {
        gtk_label_set_text(GTK_LABEL(w), texto_tipo(p, fila, ct->col).c_str());
    } else {
        std::string t = texto_tipo(p, fila, ct->col);
        g_object_set_data_full(G_OBJECT(w), "original", g_strdup(t.c_str()), g_free);
        gtk_editable_set_text(GTK_EDITABLE(w), t.c_str());
        gtk_widget_set_sensitive(w, !bateria || ct->col == T_PREFIJO);
        gtk_widget_set_tooltip_text(w, ct->col == T_COS ? "Número entre 0 y 1, o «tabla» (cos φ según la tabla de motores)"
                                     : (ct->col == T_SMIN_CU || ct->col == T_SMIN_AL) ? "Sección mínima de las líneas de este tipo [mm²]"
                                                        : "Haz clic para editar; Intro para aplicar");
    }
}

static GtkWidget* construir_tabla_tipos(AppState* a) {
    GtkWidget* cv = gtk_column_view_new(nullptr);
    gtk_column_view_set_show_row_separators(GTK_COLUMN_VIEW(cv), TRUE);
    gtk_column_view_set_show_column_separators(GTK_COLUMN_VIEW(cv), TRUE);
    gtk_widget_add_css_class(cv, "data-table");
    struct Def { const char* titulo; int col; int ancho; bool expandir; };
    for (const Def& d: {Def{"TAG", T_PREFIJO, 70, false}, Def{"Descripción", T_DESC, 330, false},
                        Def{"cos φ", T_COS, 65, false}, Def{"Rendimiento", T_ETA, 175, false},
                        Def{"S mín. Cu [mm²]", T_SMIN_CU, 120, false}, Def{"S mín. Al [mm²]", T_SMIN_AL, 120, false},
                        Def{"Cargas", T_USO, 55, false}}) {
        GtkListItemFactory* f = gtk_signal_list_item_factory_new();
        auto* ct = new CeldaTipo{a, d.col};   // vive mientras la aplicación
        g_signal_connect(f, "setup", G_CALLBACK(tipo_setup), ct);
        g_signal_connect(f, "bind", G_CALLBACK(tipo_bind), ct);
        GtkColumnViewColumn* c = gtk_column_view_column_new(d.titulo, f);
        gtk_column_view_column_set_resizable(c, TRUE);
        if (d.ancho) gtk_column_view_column_set_fixed_width(c, d.ancho);
        gtk_column_view_column_set_expand(c, d.expandir);
        gtk_column_view_append_column(GTK_COLUMN_VIEW(cv), c);
        g_object_unref(c);
    }
    return cv;
}

static void refrescar_tabla_tipos(AppState* a) {
    if (!a->tablaTipos) return;
    GtkStringList* filas = gtk_string_list_new(nullptr);
    for (size_t i = 0; i < a->proyecto.datos.tiposCarga.size(); i++) gtk_string_list_append(filas, std::to_string(i).c_str());
    gtk_string_list_append(filas, std::to_string(FILA_BATERIA).c_str());
    GtkSingleSelection* sel = gtk_single_selection_new(G_LIST_MODEL(filas));
    gtk_single_selection_set_autoselect(sel, FALSE);
    gtk_single_selection_set_can_unselect(sel, TRUE);
    gtk_single_selection_set_selected(sel, GTK_INVALID_LIST_POSITION);
    gtk_column_view_set_model(GTK_COLUMN_VIEW(a->tablaTipos), GTK_SELECTION_MODEL(sel));
    g_object_unref(sel);
}

static int fila_tipo_seleccionada(AppState* a) {
    auto* sel = GTK_SINGLE_SELECTION(gtk_column_view_get_model(GTK_COLUMN_VIEW(a->tablaTipos)));
    gpointer item = gtk_single_selection_get_selected_item(sel);
    return item ? std::atoi(gtk_string_object_get_string(GTK_STRING_OBJECT(item))) : -2;
}

static void anadir_tipo(AppState* a) {
    auto& tipos = a->proyecto.datos.tiposCarga;
    std::string nombre = "TIPO1";   // identificador interno (no se muestra)
    for (int n = 2; a->proyecto.datos.tipoCarga(nombre); n++) nombre = "TIPO" + std::to_string(n);
    std::string desc = "NUEVO TIPO";
    auto existe = [&](const std::string& d) { return std::any_of(tipos.begin(), tipos.end(), [&](const TipoCargaDef& t) { return t.descripcion == d; }); };
    for (int n = 2; existe(desc); n++) desc = "NUEVO TIPO " + std::to_string(n);
    tipos.push_back({nombre, "NUE", desc, 0.85, 0, std::nullopt, std::nullopt});
    a->modificado = true;
    refresh_all(a);
    show_toast(a->toastsTipos ? a->toastsTipos : a->toasts, "Tipo «" + desc + "» añadido: haz clic en sus celdas para editarlo");
}

static void eliminar_tipo(AppState* a) {
    int fila = fila_tipo_seleccionada(a);
    auto& tipos = a->proyecto.datos.tiposCarga;
    if (fila == -2) { show_toast(a->toastsTipos ? a->toastsTipos : a->toasts, "Selecciona en la tabla el tipo que quieres eliminar."); return; }
    if (fila == FILA_BATERIA) { show_toast(a->toastsTipos ? a->toastsTipos : a->toasts, "La batería de condensadores no es un tipo de carga; sólo se puede cambiar su TAG."); return; }
    std::string nombre = tipos[size_t(fila)].nombre, desc = tipos[size_t(fila)].descripcion;
    int n = cargas_de_tipo(a->proyecto, nombre);
    if (n > 0) { show_toast(a->toastsTipos ? a->toastsTipos : a->toasts, "Hay " + std::to_string(n) + " carga(s) de tipo «" + desc + "»: cámbialas de tipo antes de eliminarlo."); return; }
    tipos.erase(tipos.begin() + fila);
    a->modificado = true;
    refresh_all(a);
    show_toast(a->toastsTipos ? a->toastsTipos : a->toasts, "Tipo «" + desc + "» eliminado");
}

static void restablecer_tipos(AppState* a) {
    confirmar(a, "¿Restablecer los tipos de carga de serie?",
              "Se perderán los cambios en TAG, descripciones, cos φ y rendimiento. Los tipos que no son de serie "
              "y tienen cargas se conservan.", [a] {
        auto& dg = a->proyecto.datos;
        std::vector<TipoCargaDef> nuevos = tiposCargaDeSerie();
        for (const TipoCargaDef& t: dg.tiposCarga) {
            bool deSerie = std::any_of(nuevos.begin(), nuevos.end(), [&](const TipoCargaDef& x) { return x.nombre == t.nombre; });
            if (!deSerie && cargas_de_tipo(a->proyecto, t.nombre) > 0) nuevos.push_back(t);
        }
        dg.tiposCarga = nuevos;
        dg.prefijoBateria = "CAP";
        a->modificado = true;
        refresh_all(a);
    });
}

// ── Página ──────────────────────────────────────────────────────────────────

static const char* const ESQUEMAS[][2] = {
    {"TT", "neutro y masas a tierras independientes"}, {"TN-S", "neutro y conductor de protección separados"},
    {"TN-C", "neutro y protección en un mismo conductor (PEN)"}, {"TN-C-S", "PEN que se separa en N y PE"},
    {"IT", "neutro aislado o a tierra a través de una impedancia"}};

static void refresh_general(AppState* a) {
    if (!a->listaTrafos) return;
    const Proyecto& p = a->proyecto;
    if (a->cdtAlumbrado) {
        a->ajustandoGeneral = true;
        adw_spin_row_set_value(a->cdtAlumbrado, p.datos.cdtMaxAlumbradoPct);
        adw_spin_row_set_value(a->cdtOtros, p.datos.cdtMaxOtrosPct);
        adw_spin_row_set_value(a->sccRed, p.datos.sccRedMva);
        for (size_t i = 0; i < std::size(ESQUEMAS); i++)
            if (p.datos.esquemaNeutro == ESQUEMAS[i][0]) adw_combo_row_set_selected(a->esquema, guint(i));
        adw_spin_row_set_value(a->raTierra, p.datos.resistenciaTierraOhm);
        adw_combo_row_set_selected(a->ulContacto, p.datos.tensionContactoV < 40 ? 1 : 0);
        gtk_widget_set_sensitive(GTK_WIDGET(a->raTierra), p.datos.esquemaNeutro == "TT");
        a->ajustandoGeneral = false;
    }

    vaciar_lista(a->listaZonas);
    for (size_t i = 0; i < p.datos.zonas.size(); i++) {
        const Zona& z = p.datos.zonas[i];
        int usos = 0;
        int usosCargas = 0;
        std::function<void(const std::vector<Cuadro>&)> contar = [&](const std::vector<Cuadro>& cs) {
            for (const Cuadro& c: cs) {
                if (c.zona == z.tag) usos++;
                for (const Carga& k: c.cargas) if (k.zona == z.tag) usosCargas++;
                contar(c.subcuadros);
            }
        };
        contar(p.cuadros);
        std::string sub = z.descripcion + (z.descripcion.empty() ? "" : " · ") + std::to_string(usos) + " cuadro(s) · " + std::to_string(usosCargas) + " carga(s) con zona propia · p. ej. " +
                          z.tag + "-" + p.datos.prefijo("MOTOR") + "-01";
        gtk_list_box_append(GTK_LIST_BOX(a->listaZonas), fila_editable(z.tag, sub, "",
            [a, i] { dialogo_zona(a, int(i)); }, [a, i] { borrar_zona(a, i); }));
    }
    if (p.datos.zonas.empty()) gtk_list_box_append(GTK_LIST_BOX(a->listaZonas), fila_vacia("Sin zonas"));

    refrescar_tabla_tipos(a);
    if (a->resumenTipos) {
        std::string sub = std::to_string(p.datos.tiposCarga.size()) + " tipos · batería de condensadores: " + p.datos.prefijo(TIPO_BATERIA);
        adw_action_row_set_subtitle(ADW_ACTION_ROW(a->resumenTipos), sub.c_str());
    }

    vaciar_lista(a->listaTrafos);
    for (size_t i = 0; i < p.datos.transformadores.size(); i++) {
        const Transformador& t = p.datos.transformadores[i];
        double pk = 0, qk = 0;
        std::string alimenta;
        for (const Cuadro& c: p.cuadros) {
            if (c.trafoEfectivo != t.tag) continue;
            pk += c.pKw; qk += c.qKvar;
            alimenta += (alimenta.empty() ? "" : ", ") + c.tag;
        }
        double s = std::hypot(pk, qk), ref = t.sAdmKva > 0 ? t.sAdmTotal() : t.sNomTotal();
        std::string sub = (t.nParalelo > 1 ? std::to_string(t.nParalelo) + " × " : "") + fmt(t.sNomKva, 0) + " kVA";
        if (t.nParalelo > 1) sub += " = " + fmt(t.sNomTotal(), 0) + " kVA";
        sub += " (admisible " + fmt(t.sAdmTotal(), 0) + " kVA) · " + fmt(t.uSecV, 0) + " V";
        sub += alimenta.empty() ? " · sin cuadros" : " · alimenta " + alimenta + " · S " + fmt(s, 1) + " kVA";
        if (ref > 0 && !alimenta.empty()) sub += " (" + fmt(100 * s / ref, 1) + " %)";
        std::string aviso = (ref > 0 && s > ref) ? "La S demandada supera la potencia admisible" : "";
        gtk_list_box_append(GTK_LIST_BOX(a->listaTrafos), fila_editable(t.tag, sub, aviso,
            [a, i] { dialogo_trafo(a, int(i)); }, [a, i] { borrar_trafo(a, i); }));
    }
    if (p.datos.transformadores.empty())
        gtk_list_box_append(GTK_LIST_BOX(a->listaTrafos), fila_vacia("Sin transformadores"));

    vaciar_lista(a->listaGE);
    bool hayGE = false;
    for (size_t i = 0; i < p.equipos.size(); i++) {
        const EquipoEmergencia& e = p.equipos[i];
        if (e.tipo != TIPO_GE) continue;
        hayGE = true;
        std::string sub = "S emergencia " + fmt(e.sEmerKva, 1) + " kVA";
        if (e.sDisenoKva) sub += " · grupo de " + fmt(*e.sDisenoKva, 0) + " kVA";
        sub += " · " + e.fases + " · " + std::to_string(e.nConsumidores) + " consumidor(es) · " + fmt(e.horas, 1) + " h";
        if (e.vDepositoAdL && *e.vDepositoAdL > 0) sub += " · depósito adicional " + fmt(*e.vDepositoAdL, 0) + " L";
        gtk_list_box_append(GTK_LIST_BOX(a->listaGE), fila_editable(e.tag + (e.nombre.empty() ? "" : " — " + e.nombre), sub,
            unir(e.avisos), [a, i] { dialogo_ge(a, int(i)); }, [a, i] { borrar_ge(a, i); }));
    }
    if (!hayGE) gtk_list_box_append(GTK_LIST_BOX(a->listaGE), fila_vacia("Sin grupos electrógenos"));

    vaciar_lista(a->listaSAI);
    bool haySAI = false;
    for (size_t i = 0; i < p.equipos.size(); i++) {
        const EquipoEmergencia& e = p.equipos[i];
        if (e.tipo != TIPO_SAI) continue;
        haySAI = true;
        std::string sub = "S emergencia " + fmt(e.sEmerKva, 1) + " kVA";
        if (e.sDisenoKva) sub += " · SAI de " + fmt(*e.sDisenoKva, 1) + " kVA";
        sub += " · " + e.fases + " · " + std::to_string(e.nConsumidores) + " consumidor(es) · " + fmt(e.horas, 2) + " h";
        if (e.capBateriaKwh) sub += " · baterías " + fmt(*e.capBateriaKwh) + " kWh";
        if (!e.cuadroAlimentacion.empty()) sub += " · alimentado desde " + e.cuadroAlimentacion;
        gtk_list_box_append(GTK_LIST_BOX(a->listaSAI), fila_editable(e.tag + (e.nombre.empty() ? "" : " — " + e.nombre), sub,
            unir(e.avisos), [a, i] { dialogo_sai(a, int(i)); }, [a, i] { borrar_ge(a, i); }));
    }
    if (!haySAI) gtk_list_box_append(GTK_LIST_BOX(a->listaSAI), fila_vacia("Sin SAI"));

    vaciar_lista(a->listaFV);
    for (size_t i = 0; i < p.datos.fotovoltaica.size(); i++) {
        const InstalacionFV& f = p.datos.fotovoltaica[i];
        std::string sub = fmt(f.pPicoKwp, 1) + " kWp · " + std::to_string(f.nInversores) + " × " + fmt(f.pInversorKw, 1) +
                          " kW = " + fmt(f.pAcKw, 1) + " kW AC · ratio " + fmt(f.ratioDcAc) + " · " + f.configFases;
        if (!f.cuadro.empty()) sub += " · conectada a " + f.cuadro;
        gtk_list_box_append(GTK_LIST_BOX(a->listaFV), fila_editable(f.tag + (f.nombre.empty() ? "" : " — " + f.nombre), sub,
            unir(f.avisos), [a, i] { dialogo_fv(a, int(i)); }, [a, i] { borrar_fv(a, i); }));
    }
    if (p.datos.fotovoltaica.empty())
        gtk_list_box_append(GTK_LIST_BOX(a->listaFV), fila_vacia("Sin instalaciones fotovoltaicas"));
}

// Ventana aparte para editar los tipos de carga (tabla)
static void abrir_ventana_tipos(AppState* a) {
    AdwDialog* d = adw_dialog_new();
    adw_dialog_set_title(d, "Tipos de carga");
    adw_dialog_set_content_width(d, 1080);
    adw_dialog_set_content_height(d, 640);
    AdwToolbarView* tv = ADW_TOOLBAR_VIEW(adw_toolbar_view_new());
    AdwHeaderBar* hb = ADW_HEADER_BAR(adw_header_bar_new());
    GtkWidget* bAnadir = gtk_button_new_from_icon_name("list-add-symbolic");
    GtkWidget* bQuitar = gtk_button_new_from_icon_name("list-remove-symbolic");
    GtkWidget* bReset = gtk_button_new_from_icon_name("edit-undo-symbolic");
    gtk_widget_set_tooltip_text(bAnadir, "Añadir un tipo de carga");
    gtk_widget_set_tooltip_text(bQuitar, "Eliminar el tipo seleccionado (si no tiene cargas)");
    gtk_widget_set_tooltip_text(bReset, "Restablecer los tipos de serie");
    conectar_clic(bAnadir, [a] { anadir_tipo(a); });
    conectar_clic(bQuitar, [a] { eliminar_tipo(a); });
    conectar_clic(bReset, [a] { restablecer_tipos(a); });
    adw_header_bar_pack_start(hb, bAnadir);
    adw_header_bar_pack_start(hb, bQuitar);
    adw_header_bar_pack_start(hb, bReset);
    adw_toolbar_view_add_top_bar(tv, GTK_WIDGET(hb));

    GtkWidget* caja = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    GtkWidget* ayuda = gtk_label_new("TAG de las cargas = <zona>-<TAG del tipo>-<nº de 2 dígitos>, p. ej. PS-M-01. Haz clic en una celda para "
                                     "editarla e Intro para aplicar. La descripción es lo que se elige en cada carga. cos φ: número o "
                                     "«tabla» (tabla de motores). S mín.: sección mínima de las líneas de ese tipo en cobre y en aluminio "
                                     "(1,5 y 16 mm² si no se indica otra).");
    gtk_label_set_wrap(GTK_LABEL(ayuda), TRUE);
    gtk_label_set_xalign(GTK_LABEL(ayuda), 0);
    gtk_widget_add_css_class(ayuda, "dim-label");
    gtk_widget_set_margin_start(ayuda, 12); gtk_widget_set_margin_end(ayuda, 12); gtk_widget_set_margin_top(ayuda, 6);
    gtk_box_append(GTK_BOX(caja), ayuda);
    a->tablaTipos = construir_tabla_tipos(a);
    GtkWidget* desplazar = gtk_scrolled_window_new();
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(desplazar), a->tablaTipos);
    gtk_widget_set_vexpand(desplazar, TRUE);
    gtk_widget_add_css_class(desplazar, "view");
    gtk_box_append(GTK_BOX(caja), desplazar);
    gtk_widget_add_css_class(GTK_WIDGET(tv), "background");   // fondo opaco de la ventana
    a->toastsTipos = ADW_TOAST_OVERLAY(adw_toast_overlay_new());
    adw_toast_overlay_set_child(a->toastsTipos, caja);
    adw_toolbar_view_set_content(tv, GTK_WIDGET(a->toastsTipos));
    adw_dialog_set_child(d, GTK_WIDGET(tv));
    g_signal_connect(d, "closed", G_CALLBACK(+[](AdwDialog*, gpointer data) {
        auto* a = static_cast<AppState*>(data);
        a->tablaTipos = nullptr;
        a->toastsTipos = nullptr;
    }), a);
    refrescar_tabla_tipos(a);
    adw_dialog_present(d, a->window);
}

static GtkWidget* grupo_general(AdwPreferencesPage* page, const char* titulo, const char* desc, const char* icono,
                                const char* boton, std::function<void()> anadir) {
    AdwPreferencesGroup* g = ADW_PREFERENCES_GROUP(adw_preferences_group_new());
    adw_preferences_group_set_title(g, titulo);
    if (desc) adw_preferences_group_set_description(g, desc);
    GtkWidget* b = gtk_button_new();
    GtkWidget* c = adw_button_content_new();
    adw_button_content_set_icon_name(ADW_BUTTON_CONTENT(c), icono);
    adw_button_content_set_label(ADW_BUTTON_CONTENT(c), boton);
    gtk_button_set_child(GTK_BUTTON(b), c);
    gtk_widget_add_css_class(b, "flat");
    conectar_clic(b, std::move(anadir));
    adw_preferences_group_set_header_suffix(g, b);
    GtkWidget* lista = nueva_lista();
    adw_preferences_group_add(g, lista);
    adw_preferences_page_add(page, g);
    return lista;
}

static GtkWidget* construir_general(AppState* a) {
    AdwPreferencesPage* page = pagina_ancha();
    a->listaZonas = grupo_general(page, "Zonas",
        "Se asignan a los cuadros y forman el TAG de las cargas: &lt;zona&gt;-&lt;tipo&gt;-&lt;nº&gt;",
        "list-add-symbolic", "Añadir", [a] { dialogo_zona(a, -1); });
    a->listaTrafos = grupo_general(page, "Transformadores",
        "Se asignan a los cuadros generales (CGBT) desde la arquitectura eléctrica",
        "list-add-symbolic", "Añadir", [a] { dialogo_trafo(a, -1); });
    a->listaGE = grupo_general(page, "Grupos electrógenos",
        "Las cargas y cuadros se asocian a un grupo desde su equipo de emergencia",
        "list-add-symbolic", "Añadir", [a] { dialogo_ge(a, -1); });
    a->listaSAI = grupo_general(page, "SAI (sistemas de alimentación ininterrumpida)",
        "Las cargas y cuadros se asocian a un SAI desde su equipo de emergencia",
        "list-add-symbolic", "Añadir", [a] { dialogo_sai(a, -1); });
    a->listaFV = grupo_general(page, "Fotovoltaica", nullptr,
        "list-add-symbolic", "Añadir", [a] { dialogo_fv(a, -1); });

    AdwPreferencesGroup* gP = ADW_PREFERENCES_GROUP(adw_preferences_group_new());
    adw_preferences_group_set_title(gP, "Tipos de carga");
    a->resumenTipos = adw_action_row_new();
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(a->resumenTipos), "Tipos de carga y sus TAG");
    GtkWidget* bTipos = gtk_button_new_with_label("Editar…");
    gtk_widget_set_valign(bTipos, GTK_ALIGN_CENTER);
    conectar_clic(bTipos, [a] { abrir_ventana_tipos(a); });
    adw_action_row_add_suffix(ADW_ACTION_ROW(a->resumenTipos), bTipos);
    adw_action_row_set_activatable_widget(ADW_ACTION_ROW(a->resumenTipos), bTipos);
    adw_preferences_group_add(gP, a->resumenTipos);
    adw_preferences_page_add(page, gP);

    // Cálculo de secciones: caída de tensión máxima, acumulada desde el origen de la instalación
    AdwPreferencesGroup* gC = ADW_PREFERENCES_GROUP(adw_preferences_group_new());
    adw_preferences_group_set_title(gC, "Caída de tensión máxima");
    adw_preferences_group_set_description(gC, "Desde el origen de la instalación hasta el final de cada línea; se usa para calcular las secciones");
    a->cdtAlumbrado = spin_row(gC, "Alumbrado [%]", "Cargas cuyo tipo contiene «ALUMBRADO»", 0.1, 20, 0.1, 1, a->proyecto.datos.cdtMaxAlumbradoPct);
    a->cdtOtros = spin_row(gC, "Demás usos [%]", "Resto de cargas, cuadros y equipos", 0.1, 20, 0.1, 1, a->proyecto.datos.cdtMaxOtrosPct);
    for (AdwSpinRow* r: {a->cdtAlumbrado, a->cdtOtros})
        conectar_notify(r, "notify::value", [a] {
            if (a->ajustandoGeneral) return;
            a->proyecto.datos.cdtMaxAlumbradoPct = adw_spin_row_get_value(a->cdtAlumbrado);
            a->proyecto.datos.cdtMaxOtrosPct = adw_spin_row_get_value(a->cdtOtros);
            a->modificado = true;
            refresh_all(a);
        });
    adw_preferences_page_add(page, gC);

    AdwPreferencesGroup* gCc = ADW_PREFERENCES_GROUP(adw_preferences_group_new());
    adw_preferences_group_set_title(gCc, "Cortocircuito");
    adw_preferences_group_set_description(gCc, "Para calcular las protecciones (UNE-EN 60909); la impedancia de cada transformador se define en él");
    a->sccRed = spin_row(gCc, "Potencia de cortocircuito de la red de AT [MVA]", "Dato de la compañía distribuidora", 10, 5000, 10, 0,
                         a->proyecto.datos.sccRedMva);
    conectar_notify(a->sccRed, "notify::value", [a] {
        if (a->ajustandoGeneral) return;
        a->proyecto.datos.sccRedMva = adw_spin_row_get_value(a->sccRed);
        a->modificado = true;
        refresh_all(a);
    });
    adw_preferences_page_add(page, gCc);

    AdwPreferencesGroup* gT = ADW_PREFERENCES_GROUP(adw_preferences_group_new());
    adw_preferences_group_set_title(gT, "Esquema de conexión a tierra");
    adw_preferences_group_set_description(gT, "ITC-BT-08. Fija la protección contra contactos indirectos (ITC-BT-24): en TT, diferencial en "
                                              "todas las cargas; en TN e IT, diferencial o que la protección despeje el defecto a tierra");
    std::vector<std::string> esquemas;
    guint selE = 0;
    for (size_t i = 0; i < std::size(ESQUEMAS); i++) {
        esquemas.push_back(std::string(ESQUEMAS[i][0]) + " — " + ESQUEMAS[i][1]);
        if (a->proyecto.datos.esquemaNeutro == ESQUEMAS[i][0]) selE = guint(i);
    }
    a->esquema = combo_row(gT, "Esquema", nullptr, esquemas, selE);
    a->raTierra = spin_row(gT, "Resistencia de la toma de tierra Ra [Ω]", "TT: se comprueba Ra · IΔn ≤ UL en cada diferencial", 0.1, 5000, 1, 1,
                           a->proyecto.datos.resistenciaTierraOhm);
    a->ulContacto = combo_row(gT, "Tensión de contacto límite UL", nullptr, {"50 V — locales secos", "24 V — locales húmedos o mojados"},
                              a->proyecto.datos.tensionContactoV < 40 ? 1 : 0);
    auto aplicarEsquema = [a] {
        if (a->ajustandoGeneral) return;
        guint e = adw_combo_row_get_selected(a->esquema);
        if (e < std::size(ESQUEMAS)) a->proyecto.datos.esquemaNeutro = ESQUEMAS[e][0];
        a->proyecto.datos.resistenciaTierraOhm = adw_spin_row_get_value(a->raTierra);
        a->proyecto.datos.tensionContactoV = adw_combo_row_get_selected(a->ulContacto) == 1 ? 24 : 50;
        a->modificado = true;
        refresh_all(a);
    };
    conectar_notify(a->esquema, "notify::selected", aplicarEsquema);
    conectar_notify(a->raTierra, "notify::value", aplicarEsquema);
    conectar_notify(a->ulContacto, "notify::selected", aplicarEsquema);
    adw_preferences_page_add(page, gT);
    return GTK_WIDGET(page);
}

// Mover las cargas seleccionadas en la lista (Ctrl/Mayús + clic para varias) a otro cuadro
static void mover_cargas(AppState* a) {
    std::vector<std::pair<std::vector<size_t>, int>> sel;
    std::string tags;
    for (ArchNode* n: nodos_seleccionados(a)) {
        if (n->tipo != Nodo::Carga) continue;
        sel.push_back({n->ruta, n->idx});
        if (sel.size() <= 6) tags += (tags.empty() ? "" : ", ") + n->col[C_ELEMENTO];
    }
    if (sel.empty()) { show_toast(a->toasts, "Selecciona en la lista las cargas que quieres mover (Ctrl o Mayús + clic para varias)."); return; }
    if (sel.size() > 6) tags += "…";

    DlgSimple* d = dlg_simple(a, "Mover cargas", "Mover", 330);
    adw_preferences_group_set_description(d->grupo, (std::to_string(sel.size()) + " carga(s): " + tags).c_str());
    std::vector<std::vector<size_t>> rutas;
    std::vector<std::string> etiquetas;
    recoger_cuadros(a->proyecto.cuadros, {}, 0, rutas, etiquetas);
    AdwComboRow* destino = combo_row(d->grupo, "Cuadro de destino", nullptr, etiquetas, 0);
    adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(destino), FALSE);
    habilitar_busqueda(destino);
    d->aplicar = [a, sel, rutas, destino](DlgSimple*) {
        guint k = adw_combo_row_get_selected(destino);
        if (k >= rutas.size()) return false;
        // Copias en el orden de la lista; después se borran de sus cuadros (índices de mayor a menor)
        std::vector<Carga> movidas;
        std::map<std::vector<size_t>, std::vector<int>> porCuadro;
        for (auto& [r, i]: sel) {
            Cuadro* c = a->proyecto.cuadroPorRuta(r);
            if (!c || i < 0 || size_t(i) >= c->cargas.size()) continue;
            movidas.push_back(c->cargas[size_t(i)]);
            porCuadro[r].push_back(i);
        }
        for (auto& [r, idxs]: porCuadro) {
            std::sort(idxs.rbegin(), idxs.rend());
            Cuadro* c = a->proyecto.cuadroPorRuta(r);
            for (int i: idxs) c->cargas.erase(c->cargas.begin() + i);
        }
        Cuadro* dest = a->proyecto.cuadroPorRuta(rutas[k]);
        for (Carga& c: movidas) dest->cargas.push_back(c);
        a->rutaSeleccionada = rutas[k];
        show_toast(a->toasts, std::to_string(movidas.size()) + " carga(s) movidas a " + dest->tag);
        return true;
    };
    adw_dialog_present(d->dialog, a->window);
}

// ── Copiar y pegar cargas ──
// Las cargas copiadas van al portapapeles del sistema como JSON (así se pueden pegar en otra ventana u
// otro proyecto) y además se guardan en AppState::cargasCopiadas por si el portapapeles no se puede leer.
static const char* FORMATO_PORTAPAPELES = "electrical-tools/cargas";

static void copiar_cargas(AppState* a) {
    std::vector<Carga> copia;
    for (ArchNode* n: nodos_seleccionados(a)) {
        if (n->tipo != Nodo::Carga) continue;
        Cuadro* c = a->proyecto.cuadroPorRuta(n->ruta);
        if (c && n->idx >= 0 && size_t(n->idx) < c->cargas.size()) copia.push_back(c->cargas[size_t(n->idx)]);
    }
    if (copia.empty()) { show_toast(a->toasts, "Selecciona en la lista las cargas que quieres copiar (Ctrl o Mayús + clic para varias)."); return; }
    json j = {{"formato", FORMATO_PORTAPAPELES}, {"cargas", json::array()}};
    for (const Carga& c: copia) j["cargas"].push_back(c.toJson());
    gdk_clipboard_set_text(gtk_widget_get_clipboard(a->window), j.dump(1).c_str());
    a->cargasCopiadas = copia;
    show_toast(a->toasts, copia.size() == 1 ? "Carga " + copia.front().tag + " copiada"
                                            : std::to_string(copia.size()) + " cargas copiadas");
}

// Cuadro donde se pegan las cargas y posición dentro de él: detrás de la última carga seleccionada,
// al final del cuadro seleccionado o, si no hay selección, al final del cuadro de trabajo.
static bool destino_pegado(AppState* a, std::vector<size_t>& ruta, size_t& pos) {
    std::vector<ArchNode*> sel = nodos_seleccionados(a);
    for (auto it = sel.rbegin(); it != sel.rend(); ++it) {
        ArchNode* n = *it;
        if (n->ruta.empty() || !a->proyecto.cuadroPorRuta(n->ruta)) continue;
        ruta = n->ruta;
        pos = n->tipo == Nodo::Carga ? size_t(n->idx) + 1 : a->proyecto.cuadroPorRuta(ruta)->cargas.size();
        return true;
    }
    if (Cuadro* c = a->proyecto.cuadroPorRuta(a->rutaSeleccionada)) {
        ruta = a->rutaSeleccionada;
        pos = c->cargas.size();
        return true;
    }
    return false;
}

static void pegar_lista(AppState* a, std::vector<Carga> cargas) {
    if (cargas.empty()) { show_toast(a->toasts, "No hay cargas copiadas para pegar."); return; }
    std::vector<size_t> ruta;
    size_t pos = 0;
    if (!destino_pegado(a, ruta, pos)) { show_toast(a->toasts, "Selecciona en la lista el cuadro o la carga tras la que quieres pegar."); return; }
    Cuadro* cu = a->proyecto.cuadroPorRuta(ruta);
    pos = std::min(pos, cu->cargas.size());

    // Con TAG manuales, las copias reciben un TAG libre («M-01» → «M-01-2», «M-01-3»…); con TAG
    // automáticos se renumeran solas al recalcular
    if (!a->proyecto.datos.tagsAutomaticos) {
        std::set<std::string> usados;
        recoger_tags(a->proyecto.cuadros, usados);
        for (Carga& c: cargas) {
            std::string base = c.tag.empty() ? a->proyecto.datos.prefijo(c.tipo) : c.tag;
            std::string t = base;
            for (int k = 2; t.empty() || usados.count(t); k++) t = base + "-" + std::to_string(k);
            c.tag = t;
            usados.insert(t);
        }
    }
    // Un equipo de emergencia que no existe en este proyecto (cargas de otro fichero) no se conserva
    for (Carga& c: cargas) {
        if (!c.tagEmer) continue;
        bool existe = std::any_of(a->proyecto.equipos.begin(), a->proyecto.equipos.end(),
                                  [&](const EquipoEmergencia& e) { return e.tag == *c.tagEmer; });
        if (!existe) c.tagEmer.reset();
    }

    cu->cargas.insert(cu->cargas.begin() + long(pos), cargas.begin(), cargas.end());
    a->cargasPorSeleccionar.clear();
    for (size_t i = 0; i < cargas.size(); i++) a->cargasPorSeleccionar.push_back({ruta, int(pos + i)});
    a->desplazarASeleccion = true;
    a->rutaSeleccionada = ruta;
    a->modificado = true;
    std::string msg = (cargas.size() == 1 ? "Carga pegada en " : std::to_string(cargas.size()) + " cargas pegadas en ") + cu->tag;
    refresh_all(a);
    show_toast(a->toasts, msg);
}

static void pegar_cargas(AppState* a) {
    gdk_clipboard_read_text_async(gtk_widget_get_clipboard(a->window), nullptr,
        +[](GObject* src, GAsyncResult* res, gpointer data) {
            AppState* a = static_cast<AppState*>(data);
            gchar* texto = gdk_clipboard_read_text_finish(GDK_CLIPBOARD(src), res, nullptr);
            std::vector<Carga> cargas = a->cargasCopiadas;
            if (texto) {
                json j = json::parse(texto, nullptr, false);
                g_free(texto);
                if (j.is_object() && j.value("formato", "") == FORMATO_PORTAPAPELES && j["cargas"].is_array()) {
                    cargas.clear();
                    try {
                        for (const json& c: j["cargas"]) cargas.push_back(Carga::fromJson(c));
                    } catch (const std::exception&) {
                        show_toast(a->toasts, "El portapapeles no contiene cargas válidas.");
                        return;
                    }
                }
            }
            pegar_lista(a, std::move(cargas));
        }, a);
}

// «Editar»: abre el diálogo de la carga o del cuadro seleccionado
static void editar_seleccion(AppState* a) {
    ArchNode* n = nodo_editable(nodos_seleccionados(a));
    if (!n) { show_toast(a->toasts, "Selecciona en la lista una carga o un cuadro para editarlo."); return; }
    std::vector<size_t> ruta = n->ruta;
    int idx = n->idx;
    a->rutaSeleccionada = ruta;
    if (n->tipo == Nodo::Carga) abrir_dialogo_carga(a, idx);
    else abrir_dialogo_cuadro(a, ruta);
}

static void on_add_load(GtkWidget*, gpointer data) {
    abrir_dialogo_carga(static_cast<AppState*>(data));
}

static void on_arch_activate(GtkColumnView* cv, guint pos, gpointer data) {
    AppState* a = static_cast<AppState*>(data);
    GObject* row = G_OBJECT(g_list_model_get_item(G_LIST_MODEL(gtk_column_view_get_model(cv)), pos));
    ArchNode* n = nodo_de_fila(row);
    Nodo tipo = n ? n->tipo : Nodo::Grupo;
    std::vector<size_t> ruta = n ? n->ruta : std::vector<size_t>{};
    int idx = n ? n->idx : -1;
    if (row) g_object_unref(row);
    switch (tipo) {
        case Nodo::Cuadro: a->rutaSeleccionada = ruta; abrir_dialogo_cuadro(a, ruta); break;   // editar el cuadro
        case Nodo::Carga: a->rutaSeleccionada = ruta; abrir_dialogo_carga(a, idx); break;      // editar la carga
        case Nodo::Bateria: if (!ruta.empty()) dialogo_bateria(a, int(ruta.front())); break;     // batería del CGBT
        case Nodo::FV: if (idx >= 0) dialogo_fv(a, idx); break;                                   // instalación fotovoltaica
        case Nodo::Equipo:
            if (idx >= 0 && size_t(idx) < a->proyecto.equipos.size()) {
                if (es_sai(a->proyecto.equipos[size_t(idx)])) dialogo_sai(a, idx); else dialogo_ge(a, idx);
            }
            break;
        default: break;
    }
}

static GtkWidget* boton_con_icono(const char* icono, const char* texto) {
    GtkWidget* b = gtk_button_new();
    GtkWidget* c = adw_button_content_new();
    adw_button_content_set_icon_name(ADW_BUTTON_CONTENT(c), icono);
    adw_button_content_set_label(ADW_BUTTON_CONTENT(c), texto);
    gtk_button_set_child(GTK_BUTTON(b), c);
    return b;
}

static GtkWidget* construir_cuadros(AppState* a) {
    GtkWidget* box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);

    GtkWidget* barra = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    gtk_widget_set_margin_start(barra, 12); gtk_widget_set_margin_end(barra, 12);
    gtk_widget_set_margin_top(barra, 8); gtk_widget_set_margin_bottom(barra, 8);
    a->archResumen = gtk_label_new("");
    gtk_label_set_xalign(GTK_LABEL(a->archResumen), 1.0);
    gtk_label_set_ellipsize(GTK_LABEL(a->archResumen), PANGO_ELLIPSIZE_END);
    gtk_widget_set_hexpand(a->archResumen, TRUE);
    gtk_widget_add_css_class(a->archResumen, "dim-label");
    GtkWidget* bAdd = boton_con_icono("list-add-symbolic", "Añadir carga…");
    gtk_widget_set_tooltip_text(bAdd, "Añadir una carga al cuadro seleccionado");
    gtk_widget_add_css_class(bAdd, "suggested-action");
    g_signal_connect(bAdd, "clicked", G_CALLBACK(on_add_load), a);
    GtkWidget* bMover = boton_con_icono("go-next-symbolic", "Mover cargas…");
    gtk_widget_set_tooltip_text(bMover, "Mover las cargas seleccionadas a otro cuadro (Ctrl o Mayús + clic para seleccionar varias)");
    conectar_clic(bMover, [a] { mover_cargas(a); });
    GtkWidget* bCopiar = boton_con_icono("edit-copy-symbolic", "Copiar");
    gtk_widget_set_tooltip_text(bCopiar, "Copiar las cargas seleccionadas (Ctrl+C)");
    conectar_clic(bCopiar, [a] { copiar_cargas(a); });
    GtkWidget* bPegar = boton_con_icono("edit-paste-symbolic", "Pegar");
    gtk_widget_set_tooltip_text(bPegar, "Pegar las cargas copiadas tras la carga seleccionada o al final del cuadro seleccionado (Ctrl+V)");
    conectar_clic(bPegar, [a] { pegar_cargas(a); });
    a->bEditar = boton_con_icono("document-edit-symbolic", "Editar…");
    gtk_widget_set_tooltip_text(a->bEditar, "Editar la carga o el cuadro seleccionado (los campos de una carga también se editan con doble clic en la lista)");
    gtk_widget_set_sensitive(a->bEditar, FALSE);
    conectar_clic(a->bEditar, [a] { editar_seleccion(a); });
    // Botones a la izquierda; el resumen ocupa el resto, alineado a la derecha
    gtk_box_append(GTK_BOX(barra), bAdd);
    gtk_box_append(GTK_BOX(barra), a->bEditar);
    gtk_box_append(GTK_BOX(barra), bCopiar);
    gtk_box_append(GTK_BOX(barra), bPegar);
    gtk_box_append(GTK_BOX(barra), bMover);
    gtk_box_append(GTK_BOX(barra), a->archResumen);
    gtk_box_append(GTK_BOX(box), barra);
    gtk_box_append(GTK_BOX(box), gtk_separator_new(GTK_ORIENTATION_HORIZONTAL));

    a->archView = gtk_column_view_new(nullptr);
    g_object_set_data_full(G_OBJECT(a->archView), "fotogramas-scroll", new int(0), [](gpointer p) { delete static_cast<int*>(p); });
    GtkColumnView* cv = GTK_COLUMN_VIEW(a->archView);
    gtk_column_view_set_show_row_separators(cv, TRUE);
    gtk_column_view_set_show_column_separators(cv, TRUE);
    gtk_widget_add_css_class(a->archView, "data-table");
    gtk_widget_add_css_class(a->archView, "lista-cargas");
    nueva_columna(cv, "Elemento", C_ELEMENTO, 230);
    nueva_columna(cv, "Descripción", C_DESCRIPCION, 190);
    nueva_columna(cv, "Tipo", C_TIPO, 170);
    nueva_columna(cv, "Fases / U", C_FASES, 110);
    nueva_columna(cv, "Polaridad", C_LINEA, 90);
    nueva_columna(cv, "Cable", C_CABLE, 115);
    nueva_columna(cv, "Instal.", C_METODO, 60);
    nueva_columna(cv, "L [m]", C_LONG, 70);
    nueva_columna(cv, "Sección [mm²]", C_SECCION, 170);
    nueva_columna(cv, "e [%]", C_CDT, 60);
    nueva_columna(cv, "Canaliz.", C_CANAL, 90);
    nueva_columna(cv, "P inst. [kW]", C_PINST, 95);
    nueva_columna(cv, "cos φ", C_COS, 70);
    nueva_columna(cv, "η [%]", C_ETA, 65);
    nueva_columna(cv, "Ku", C_KU, 50);
    nueva_columna(cv, "Ks", C_KS, 85);   // cabe «TR. SOBRE.»
    nueva_columna(cv, "Ke", C_KE, 50);
    nueva_columna(cv, "Emerg.", C_EMER, 75);
    nueva_columna(cv, "P dem. [kW]", C_PDEM, 95);
    nueva_columna(cv, "Q dem. [kVAr]", C_QDEM, 105);
    nueva_columna(cv, "S dem. [kVA]", C_SDEM, 100);
    g_signal_connect(cv, "activate", G_CALLBACK(on_arch_activate), a);

    GtkWidget* scroll = gtk_scrolled_window_new();
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scroll), a->archView);
    gtk_widget_set_vexpand(scroll, TRUE);

    AdwStatusPage* vacio = ADW_STATUS_PAGE(adw_status_page_new());
    adw_status_page_set_icon_name(vacio, "view-grid-symbolic");
    adw_status_page_set_title(vacio, "Sin cuadros eléctricos");
    adw_status_page_set_description(vacio, "Crea los cuadros en la pestaña «Arquitectura eléctrica» o añade aquí un cuadro general para empezar a conectar cargas.");
    GtkWidget* bCuadro = gtk_button_new_with_label("Añadir cuadro general");
    gtk_widget_add_css_class(bCuadro, "pill");
    gtk_widget_add_css_class(bCuadro, "suggested-action");
    gtk_widget_set_halign(bCuadro, GTK_ALIGN_CENTER);
    g_signal_connect(bCuadro, "clicked", G_CALLBACK(on_add_board), a);
    adw_status_page_set_child(vacio, bCuadro);

    a->archStack = gtk_stack_new();
    gtk_stack_add_named(GTK_STACK(a->archStack), scroll, "arbol");
    gtk_stack_add_named(GTK_STACK(a->archStack), GTK_WIDGET(vacio), "vacio");
    gtk_widget_set_vexpand(a->archStack, TRUE);
    gtk_box_append(GTK_BOX(box), a->archStack);

    // Ctrl+C / Ctrl+V: sólo con el foco en esta pestaña (al editar una celda de la lista, el campo de
    // texto recibe antes las teclas y copia/pega texto como siempre)
    GtkEventController* atajos = gtk_shortcut_controller_new();
    struct Atajo { const char* teclas; void (*fn)(AppState*); };
    for (const Atajo& t: {Atajo{"<Control>c", copiar_cargas}, Atajo{"<Control>v", pegar_cargas}}) {
        GtkShortcutAction* acc = gtk_callback_action_new(+[](GtkWidget*, GVariant*, gpointer d) -> gboolean {
            auto* p = static_cast<std::pair<AppState*, void (*)(AppState*)>*>(d);
            p->second(p->first);
            return TRUE;
        }, new std::pair<AppState*, void (*)(AppState*)>(a, t.fn),
           [](gpointer d) { delete static_cast<std::pair<AppState*, void (*)(AppState*)>*>(d); });
        gtk_shortcut_controller_add_shortcut(GTK_SHORTCUT_CONTROLLER(atajos),
                                             gtk_shortcut_new(gtk_shortcut_trigger_parse_string(t.teclas), acc));
    }
    gtk_widget_add_controller(box, atajos);
    return box;
}

// ─────────────────────────────────────────────────────────────────────────────
//  Pestaña «Canalizaciones»: bandejas y canalizaciones enterradas
// ─────────────────────────────────────────────────────────────────────────────

// Líneas que pueden ir por canalizaciones, agrupadas por cuadro (para asignarlas desde el diálogo)
struct LineaAsignable { std::string titulo, subtitulo; Cable* cable; };
struct GrupoLineas { std::string titulo; std::vector<LineaAsignable> lineas; };

static std::vector<GrupoLineas> lineas_asignables(Proyecto& p) {
    std::vector<GrupoLineas> grupos;
    std::function<void(Cuadro&)> v = [&](Cuadro& c) {
        GrupoLineas g;
        g.titulo = c.tag + (c.nombre.empty() ? "" : " — " + c.nombre);
        g.lineas.push_back({c.tag, "Línea de alimentación del cuadro", &c.cable});
        for (Carga& k: c.cargas) g.lineas.push_back({k.tag, k.nombre, &k.cable});
        for (Bateria& b: c.baterias) g.lineas.push_back({b.tag, b.nombre, &b.cable});
        grupos.push_back(std::move(g));
        for (Cuadro& s: c.subcuadros) v(s);
    };
    for (Cuadro& c: p.cuadros) v(c);
    if (!p.equipos.empty()) {
        GrupoLineas g{"Equipos de emergencia", {}};
        for (EquipoEmergencia& e: p.equipos) g.lineas.push_back({e.tag, e.nombre, &e.cable});
        grupos.push_back(std::move(g));
    }
    if (!p.datos.fotovoltaica.empty()) {
        GrupoLineas g{"Fotovoltaica", {}};
        for (InstalacionFV& f: p.datos.fotovoltaica) g.lineas.push_back({f.tag, f.nombre, &f.cable});
        grupos.push_back(std::move(g));
    }
    return grupos;
}

static bool lleva_canalizacion(const Cable& c, const std::string& tag) {
    return std::find(c.canalizaciones.begin(), c.canalizaciones.end(), tag) != c.canalizaciones.end();
}

static void poner_canalizacion(Cable& c, const std::string& tag, bool si) {
    auto it = std::find(c.canalizaciones.begin(), c.canalizaciones.end(), tag);
    if (si && it == c.canalizaciones.end()) c.canalizaciones.push_back(tag);
    if (!si && it != c.canalizaciones.end()) c.canalizaciones.erase(it);
}

// Sustituye (o quita, si «nuevo» está vacío) una canalización en todas las líneas
static void renombrar_canalizacion(Proyecto& p, const std::string& viejo, const std::string& nuevo) {
    for (GrupoLineas& g: lineas_asignables(p))
        for (LineaAsignable& l: g.lineas) {
            auto& v = l.cable->canalizaciones;
            for (auto it = v.begin(); it != v.end();) {
                if (*it != viejo) { ++it; continue; }
                if (nuevo.empty()) it = v.erase(it); else { *it = nuevo; ++it; }
            }
        }
}

static void refresh_canalizaciones(AppState* a);

static void dialogo_canalizacion(AppState* a, int idx, const std::string& tipoNueva = "BANDEJA") {
    auto& cs = a->proyecto.canalizaciones;
    bool nueva = idx < 0;
    Canalizacion c;
    if (!nueva) c = cs[size_t(idx)];
    else {
        c.tipo = tipoNueva;
        std::string pref = c.esBandeja() ? "BAND" : "ZANJA";
        std::set<std::string> usados;
        for (const Canalizacion& x: cs) usados.insert(x.tag);
        int n = 1;
        while (usados.count(pref + std::to_string(n))) n++;
        c.tag = pref + std::to_string(n);
        if (!c.esBandeja()) { c.temperaturaC = 25; c.profundidadM = 0.6; }
    }
    DlgSimple* d = dlg_simple(a, nueva ? (c.esBandeja() ? "Nueva bandeja" : "Nueva canalización enterrada") : "Canalización " + c.tag,
                              nueva ? "Añadir" : "Aplicar", 720);
    adw_preferences_group_set_title(d->grupo, c.esBandeja() ? "Bandeja eléctrica" : "Canalización enterrada bajo tubo");
    AdwEntryRow* tag = entry_row(d->grupo, "TAG");
    set_entry(tag, c.tag);
    AdwEntryRow* nombre = entry_row(d->grupo, "Nombre");
    set_entry(nombre, c.nombre);

    AdwPreferencesGroup* gp = ADW_PREFERENCES_GROUP(adw_preferences_group_new());
    adw_preferences_group_set_title(gp, "Características");
    AdwComboRow *tipoBandeja = nullptr, *disposicion = nullptr, *situacion = nullptr;
    AdwSpinRow *reserva = nullptr, *nBandejas = nullptr, *distancia = nullptr, *prof = nullptr, *sep = nullptr,
               *porFila = nullptr, *reservaTubos = nullptr;
    AdwSpinRow* temp = nullptr;
    AdwSwitchRow* riesgo = nullptr;
    if (c.esBandeja()) {
        tipoBandeja = combo_row(gp, "Tipo de bandeja", "Perforada: métodos E/F · ciega: método C", {"Perforada", "Ciega"}, c.perforada ? 0 : 1);
        reserva = spin_row(gp, "Reserva [%]", "Ancho que se deja libre para ampliaciones", 0, 80, 5, 0, c.reservaPct);
        temp = spin_row(gp, "Temperatura ambiente [°C]", nullptr, -20, 70, 1, 0, c.temperaturaC);
        nBandejas = spin_row(gp, "Número de bandejas", "Si las líneas no caben en una", 1, 8, 1, 0, c.nBandejas);
        disposicion = combo_row(gp, "Disposición de las bandejas", nullptr, {"Superpuestas (una encima de otra)", "En paralelo (una junto a otra)"},
                                c.disposicion == "PARALELO" ? 1 : 0);
        distancia = spin_row(gp, "Distancia entre bandejas [mm]", "Los factores de agrupamiento son para 300 mm entre bandejas superpuestas",
                             0, 2000, 10, 0, c.distanciaMm);
    } else {
        situacion = combo_row(gp, "Situación", nullptr, {"Bajo terreno natural (tubos en arena)", "Bajo vial (tubos hormigonados)"}, c.bajoVial ? 1 : 0);
        prof = spin_row(gp, "Profundidad [m]", "Hasta la parte superior de los tubos (≥ 0,6 m; bajo vial ≥ 0,8 m)", 0.4, 3, 0.05, 2, c.profundidadM);
        temp = spin_row(gp, "Temperatura del terreno [°C]", nullptr, 0, 50, 1, 0, c.temperaturaC);
        sep = spin_row(gp, "Separación entre tubos [m]", "0 = tubos en contacto", 0, 2, 0.05, 2, c.separacionTubosM);
        porFila = spin_row(gp, "Tubos por fila", "0 = todos en una fila", 0, 30, 1, 0, c.tubosPorFila);
        reservaTubos = spin_row(gp, "Tubos de reserva", nullptr, 0, 20, 1, 0, c.tubosReserva);
        // Al cambiar de situación se propone la profundidad mínima habitual (si no se había cambiado)
        conectar_notify(situacion, "notify::selected", [situacion, prof] {
            bool vial = adw_combo_row_get_selected(situacion) == 1;
            double v = adw_spin_row_get_value(prof);
            if (vial && v < 0.8) adw_spin_row_set_value(prof, 0.8);
            if (!vial && std::abs(v - 0.8) < 1e-9) adw_spin_row_set_value(prof, 0.6);
        });
    }
    riesgo = switch_row(gp, "En local con riesgo de incendio o explosión",
                        "ITC-BT-29: intensidad admisible de sus líneas reducida un 15 % (× 0,85)", c.riesgoIncendio);
    adw_preferences_page_add(d->page, gp);

    // Líneas que pasan por la canalización
    AdwPreferencesGroup* gl = ADW_PREFERENCES_GROUP(adw_preferences_group_new());
    adw_preferences_group_set_title(gl, "Líneas");
    adw_preferences_group_set_description(gl, "Líneas que pasan por esta canalización; su sección se calcula con el método y el "
                                              "factor de agrupamiento que resultan de ella");
    std::vector<std::pair<AdwSwitchRow*, Cable*>> marcas;
    for (GrupoLineas& g: lineas_asignables(a->proyecto)) {
        GtkWidget* exp = adw_expander_row_new();
        adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(exp), FALSE);
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(exp), g.titulo.c_str());
        int n = 0;
        for (LineaAsignable& l: g.lineas) {
            AdwSwitchRow* r = ADW_SWITCH_ROW(adw_switch_row_new());
            adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(r), FALSE);
            adw_preferences_row_set_title(ADW_PREFERENCES_ROW(r), l.titulo.c_str());
            if (!l.subtitulo.empty()) adw_action_row_set_subtitle(ADW_ACTION_ROW(r), l.subtitulo.c_str());
            bool si = !nueva && lleva_canalizacion(*l.cable, c.tag);
            adw_switch_row_set_active(r, si);
            n += si;
            adw_expander_row_add_row(ADW_EXPANDER_ROW(exp), GTK_WIDGET(r));
            marcas.push_back({r, l.cable});
        }
        if (n) adw_expander_row_set_subtitle(ADW_EXPANDER_ROW(exp), (std::to_string(n) + " línea(s) en esta canalización").c_str());
        adw_preferences_group_add(gl, exp);
    }
    adw_preferences_page_add(d->page, gl);

    d->aplicar = [a, idx, c, tag, nombre, tipoBandeja, reserva, temp, nBandejas, disposicion, distancia, situacion, prof, sep,
                  porFila, reservaTubos, marcas, riesgo](DlgSimple* d) {
        std::string nt = get_entry(tag);
        auto& cs = a->proyecto.canalizaciones;
        if (nt.empty()) { show_toast(d->toasts, "El TAG es obligatorio."); return false; }
        for (size_t i = 0; i < cs.size(); i++)
            if (int(i) != idx && cs[i].tag == nt) { show_toast(d->toasts, "Ya existe una canalización «" + nt + "»."); return false; }
        Canalizacion x = c;
        x.tag = nt; x.nombre = get_entry(nombre);
        x.temperaturaC = adw_spin_row_get_value(temp);
        x.riesgoIncendio = adw_switch_row_get_active(riesgo);
        if (x.esBandeja()) {
            x.perforada = adw_combo_row_get_selected(tipoBandeja) == 0;
            x.reservaPct = adw_spin_row_get_value(reserva);
            x.nBandejas = int(adw_spin_row_get_value(nBandejas));
            x.disposicion = adw_combo_row_get_selected(disposicion) == 1 ? "PARALELO" : "SUPERPUESTAS";
            x.distanciaMm = adw_spin_row_get_value(distancia);
        } else {
            x.bajoVial = adw_combo_row_get_selected(situacion) == 1;
            x.profundidadM = adw_spin_row_get_value(prof);
            x.separacionTubosM = adw_spin_row_get_value(sep);
            x.tubosPorFila = int(adw_spin_row_get_value(porFila));
            x.tubosReserva = int(adw_spin_row_get_value(reservaTubos));
        }
        if (idx < 0) { cs.push_back(x); a->canalSel = int(cs.size()) - 1; }
        else {
            if (c.tag != nt) renombrar_canalizacion(a->proyecto, c.tag, nt);
            cs[size_t(idx)] = x;
        }
        for (auto& [r, cable]: marcas) poner_canalizacion(*cable, nt, adw_switch_row_get_active(r));
        a->canalPreguntadas.erase(nt);   // si sigue sin caber, se vuelve a preguntar
        return true;
    };
    adw_dialog_present(d->dialog, a->window);
}

static void borrar_canalizacion(AppState* a, size_t idx) {
    if (idx >= a->proyecto.canalizaciones.size()) return;
    std::string tag = a->proyecto.canalizaciones[idx].tag;
    size_t n = a->proyecto.canalizaciones[idx].r.circuitos.size();
    confirmar(a, "¿Eliminar la canalización " + tag + "?",
              n ? std::to_string(n) + " línea(s) dejarán de pasar por ella." : "No tiene líneas asignadas.", [a, tag] {
        auto& cs = a->proyecto.canalizaciones;
        cs.erase(std::remove_if(cs.begin(), cs.end(), [&](const Canalizacion& c) { return c.tag == tag; }), cs.end());
        renombrar_canalizacion(a->proyecto, tag, "");
        a->canalSel = -1;
        a->modificado = true;
        refresh_all(a);
    });
}

// Las líneas no caben en la bandeja: se pregunta al usuario cómo disponerlas
static void preguntar_disposicion(AppState* a, size_t idx) {
    const Canalizacion& c = a->proyecto.canalizaciones[idx];
    DlgSimple* d = dlg_simple(a, "No caben las líneas en " + c.tag, "Aplicar", 460);
    std::string desc = "Las líneas de la bandeja " + c.tag + " no caben en " +
                       (c.nBandejas > 1 ? std::to_string(c.nBandejas) + " bandejas" : std::string("una bandeja")) +
                       " de 600 mm con dos capas de cables y un " + fmt(c.reservaPct, 0) + " % de reserva. ";
    desc += c.r.bandejasNecesarias ? "Hacen falta al menos " + std::to_string(c.r.bandejasNecesarias) + " bandejas. ¿Cómo quieres disponerlas?"
                                   : "Ni con 8 bandejas caben: revisa las líneas asignadas o la reserva.";
    adw_preferences_group_set_description(d->grupo, desc.c_str());
    AdwSpinRow* n = spin_row(d->grupo, "Número de bandejas", nullptr, 1, 8, 1, 0,
                             c.r.bandejasNecesarias ? c.r.bandejasNecesarias : std::min(8, c.nBandejas + 1));
    AdwComboRow* disp = combo_row(d->grupo, "Disposición", nullptr, {"Superpuestas (una encima de otra)", "En paralelo (una junto a otra)"},
                                  c.disposicion == "PARALELO" ? 1 : 0);
    AdwSpinRow* dist = spin_row(d->grupo, "Distancia entre bandejas [mm]", "Superpuestas: los factores de agrupamiento son para 300 mm",
                                0, 2000, 10, 0, c.distanciaMm);
    std::string tag = c.tag;
    d->aplicar = [a, tag, n, disp, dist](DlgSimple*) {
        for (Canalizacion& x: a->proyecto.canalizaciones) {
            if (x.tag != tag) continue;
            x.nBandejas = int(adw_spin_row_get_value(n));
            x.disposicion = adw_combo_row_get_selected(disp) == 1 ? "PARALELO" : "SUPERPUESTAS";
            x.distanciaMm = adw_spin_row_get_value(dist);
        }
        a->canalPreguntadas.erase(tag);
        return true;
    };
    adw_dialog_present(d->dialog, a->window);
}

static void exportar_canalizaciones(AppState* a, bool dwg) {
    if (a->proyecto.canalizaciones.empty()) { show_toast(a->toasts, "No hay canalizaciones que exportar."); return; }
    GtkFileDialog* d = gtk_file_dialog_new();
    gtk_file_dialog_set_title(d, dwg ? "Exportar canalizaciones a DWG" : "Exportar canalizaciones a DXF");
    GtkFileFilter* filtro = gtk_file_filter_new();
    gtk_file_filter_set_name(filtro, dwg ? "Dibujo DWG (*.dwg)" : "Dibujo DXF (*.dxf)");
    gtk_file_filter_add_suffix(filtro, dwg ? "dwg" : "dxf");
    GListStore* filtros = g_list_store_new(GTK_TYPE_FILE_FILTER);
    g_list_store_append(filtros, filtro);
    g_object_unref(filtro);
    gtk_file_dialog_set_filters(d, G_LIST_MODEL(filtros));
    g_object_unref(filtros);
    std::string base = a->ruta.empty() ? "canalizaciones" : std::filesystem::u8path(a->ruta).stem().u8string() + "_canalizaciones";
    gtk_file_dialog_set_initial_name(d, (base + (dwg ? ".dwg" : ".dxf")).c_str());
    g_object_set_data(G_OBJECT(d), "dwg", GINT_TO_POINTER(dwg));
    gtk_file_dialog_save(d, GTK_WINDOW(a->window), nullptr, [](GObject* src, GAsyncResult* r, gpointer user) {
        AppState* s = static_cast<AppState*>(user);
        bool dwg = GPOINTER_TO_INT(g_object_get_data(src, "dwg"));
        GFile* f = gtk_file_dialog_save_finish(GTK_FILE_DIALOG(src), r, nullptr);
        if (!f) return;
        char* p = g_file_get_path(f);
        g_object_unref(f);
        if (!p) return;
        std::string ruta = p;
        g_free(p);
        std::string ext = dwg ? ".dwg" : ".dxf";
        if (std::filesystem::u8path(ruta).extension().u8string() != ext) ruta += ext;
        Dibujo dib = dibujarCanalizaciones(s->proyecto.canalizaciones);
        std::string error;
        bool ok = dwg ? exportarDWG([&](const std::string& rd, std::string& e) { return dib.exportarDXF(rd, e); }, ruta, error)
                      : dib.exportarDXF(ruta, error);
        if (ok) show_toast(s->toasts, "Canalizaciones exportadas a " + std::filesystem::u8path(ruta).filename().u8string());
        else show_error(s, error);
    }, a);
    g_object_unref(d);
}

// Detalle de la canalización seleccionada (debajo del dibujo)
static std::string detalle_canalizacion(const Canalizacion& c) {
    const ResultadoCanalizacion& r = c.r;
    std::string t = c.descripcionTipo();
    if (r.circuitos.empty()) return t + " · sin líneas asignadas (asígnalas en el diálogo de la canalización o de cada línea)";
    if (c.esBandeja() && r.noCabe)
        t += " · las " + std::to_string(r.circuitos.size()) + " líneas no caben con la disposición actual" +
             (r.bandejasNecesarias ? " (hacen falta " + std::to_string(r.bandejasNecesarias) + " bandejas)" : "");
    else if (c.esBandeja())
        t += " · " + fmt(r.anchoMm, 0) + " x " + fmt(r.altoMm, 0) + " mm" + (c.nBandejas > 1 ? " (x " + std::to_string(c.nBandejas) + ")" : "") +
             " · " + std::to_string(r.capas) + " capa(s) · " + std::to_string(r.circuitos.size()) + " línea(s)";
    else
        t += " · zanja " + fmt(r.zanjaAnchoMm, 0) + " mm de ancho y " + fmt(r.zanjaProfMm, 0) + " mm de profundidad · " +
             std::to_string(r.circuitos.size()) + " circuito(s) en " + std::to_string(r.filas) + " fila(s) · factor de profundidad " +
             fmt(r.fProfundidad, 2);
    for (const std::string& av: r.avisos) t += "\n⚠ " + av;
    return t;
}

static void refresh_canalizaciones(AppState* a) {
    if (!a->listaCanal) return;
    auto& cs = a->proyecto.canalizaciones;
    if (a->canalSel >= int(cs.size())) a->canalSel = int(cs.size()) - 1;
    if (a->canalSel < 0 && !cs.empty()) a->canalSel = 0;
    a->actualizandoCanal = true;
    vaciar_lista(a->listaCanal);
    if (cs.empty()) gtk_list_box_append(GTK_LIST_BOX(a->listaCanal), fila_vacia("Sin canalizaciones"));
    for (size_t i = 0; i < cs.size(); i++) {
        const Canalizacion& c = cs[i];
        std::string sub = c.descripcionTipo();
        if (c.esBandeja() && !c.r.circuitos.empty())
            sub += " · " + fmt(c.r.anchoMm, 0) + " x " + fmt(c.r.altoMm, 0) + " mm" + (c.nBandejas > 1 ? " (x " + std::to_string(c.nBandejas) + ")" : "");
        sub += " · " + std::to_string(c.r.circuitos.size()) + " línea(s)";
        GtkWidget* fila = fila_editable(c.tag + (c.nombre.empty() ? "" : " — " + c.nombre), sub, unir(c.r.avisos),
                                        [a, i] { dialogo_canalizacion(a, int(i)); }, [a, i] { borrar_canalizacion(a, i); });
        gtk_list_box_append(GTK_LIST_BOX(a->listaCanal), fila);
        if (int(i) == a->canalSel) gtk_list_box_select_row(GTK_LIST_BOX(a->listaCanal), GTK_LIST_BOX_ROW(fila));
    }
    a->actualizandoCanal = false;
    gtk_label_set_text(GTK_LABEL(a->detalleCanal), a->canalSel >= 0 ? detalle_canalizacion(cs[size_t(a->canalSel)]).c_str() : "");
    gtk_widget_queue_draw(a->dibujoCanal);

    // Bandejas en las que no caben las líneas: se pregunta (una vez) cómo disponerlas
    for (auto it = a->canalPreguntadas.begin(); it != a->canalPreguntadas.end();) {
        bool sigue = std::any_of(cs.begin(), cs.end(), [&](const Canalizacion& c) { return c.tag == *it && c.r.noCabe; });
        it = sigue ? std::next(it) : a->canalPreguntadas.erase(it);
    }
    bool pendiente = std::any_of(cs.begin(), cs.end(), [&](const Canalizacion& c) { return c.r.noCabe && !a->canalPreguntadas.count(c.tag); });
    if (pendiente && !a->preguntaProgramada) {
        // Se pregunta en cuanto no haya ningún diálogo abierto (p. ej. el de la canalización, que se está cerrando)
        a->preguntaProgramada = true;
        g_timeout_add(250, [](gpointer p) -> gboolean {
            AppState* a = static_cast<AppState*>(p);
            if (adw_application_window_get_visible_dialog(ADW_APPLICATION_WINDOW(a->window))) return G_SOURCE_CONTINUE;
            a->preguntaProgramada = false;
            auto& cs = a->proyecto.canalizaciones;
            for (size_t i = 0; i < cs.size(); i++)
                if (cs[i].r.noCabe && !a->canalPreguntadas.count(cs[i].tag)) {
                    a->canalPreguntadas.insert(cs[i].tag);
                    preguntar_disposicion(a, i);
                    break;
                }
            return G_SOURCE_REMOVE;
        }, a);
    }
}

static GtkWidget* construir_canalizaciones(AppState* a) {
    GtkWidget* paned = gtk_paned_new(GTK_ORIENTATION_HORIZONTAL);
    gtk_paned_set_position(GTK_PANED(paned), 420);

    // Izquierda: lista y botones
    GtkWidget* izq = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    gtk_widget_set_margin_start(izq, 12); gtk_widget_set_margin_end(izq, 12);
    gtk_widget_set_margin_top(izq, 8); gtk_widget_set_margin_bottom(izq, 12);
    GtkWidget* barra = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    GtkWidget* bBandeja = boton_con_icono("list-add-symbolic", "Bandeja…");
    gtk_widget_set_tooltip_text(bBandeja, "Nueva bandeja eléctrica (ciega o perforada)");
    conectar_clic(bBandeja, [a] { dialogo_canalizacion(a, -1, "BANDEJA"); });
    GtkWidget* bZanja = boton_con_icono("list-add-symbolic", "Enterrada…");
    gtk_widget_set_tooltip_text(bZanja, "Nueva canalización enterrada bajo tubo (bajo vial o terreno natural)");
    conectar_clic(bZanja, [a] { dialogo_canalizacion(a, -1, "ENTERRADA"); });
    GtkWidget* bDxf = boton_con_icono("x-office-drawing-symbolic", "DXF…");
    gtk_widget_set_tooltip_text(bDxf, "Exportar las secciones de todas las canalizaciones a DXF");
    conectar_clic(bDxf, [a] { exportar_canalizaciones(a, false); });
    GtkWidget* bDwg = boton_con_icono("x-office-drawing-symbolic", "DWG…");
    gtk_widget_set_tooltip_text(bDwg, "Exportar las secciones de todas las canalizaciones a DWG");
    conectar_clic(bDwg, [a] { exportar_canalizaciones(a, true); });
    for (GtkWidget* b: {bBandeja, bZanja, bDxf, bDwg}) gtk_box_append(GTK_BOX(barra), b);
    gtk_box_append(GTK_BOX(izq), barra);

    a->listaCanal = gtk_list_box_new();
    gtk_list_box_set_selection_mode(GTK_LIST_BOX(a->listaCanal), GTK_SELECTION_SINGLE);
    gtk_widget_add_css_class(a->listaCanal, "boxed-list");
    g_signal_connect(a->listaCanal, "row-selected", G_CALLBACK(+[](GtkListBox*, GtkListBoxRow* row, gpointer d) {
        AppState* a = static_cast<AppState*>(d);
        if (a->actualizandoCanal || !row) return;
        int i = gtk_list_box_row_get_index(row);
        if (i < 0 || size_t(i) >= a->proyecto.canalizaciones.size()) return;
        a->canalSel = i;
        gtk_label_set_text(GTK_LABEL(a->detalleCanal), detalle_canalizacion(a->proyecto.canalizaciones[size_t(i)]).c_str());
        gtk_widget_queue_draw(a->dibujoCanal);
    }), a);
    GtkWidget* scroll = gtk_scrolled_window_new();
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroll), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scroll), a->listaCanal);
    gtk_widget_set_vexpand(scroll, TRUE);
    gtk_box_append(GTK_BOX(izq), scroll);
    gtk_paned_set_start_child(GTK_PANED(paned), izq);
    gtk_paned_set_shrink_start_child(GTK_PANED(paned), FALSE);

    // Derecha: sección transversal de la canalización seleccionada y su detalle
    GtkWidget* der = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    gtk_widget_set_margin_start(der, 6); gtk_widget_set_margin_end(der, 12);
    gtk_widget_set_margin_top(der, 8); gtk_widget_set_margin_bottom(der, 12);
    a->dibujoCanal = gtk_drawing_area_new();
    gtk_widget_set_vexpand(a->dibujoCanal, TRUE);
    gtk_widget_set_hexpand(a->dibujoCanal, TRUE);
    gtk_widget_add_css_class(a->dibujoCanal, "card");
    gtk_drawing_area_set_draw_func(GTK_DRAWING_AREA(a->dibujoCanal), [](GtkDrawingArea*, cairo_t* cr, int w, int h, gpointer d) {
        AppState* a = static_cast<AppState*>(d);
        double fondo[3] = {1, 1, 1}, tinta[3] = {0.13, 0.13, 0.16};   // como un plano: fondo blanco
        if (a->canalSel < 0 || size_t(a->canalSel) >= a->proyecto.canalizaciones.size()) {
            cairo_set_source_rgb(cr, 1, 1, 1);
            cairo_paint(cr);
            return;
        }
        dibujarCanalizacion(a->proyecto.canalizaciones[size_t(a->canalSel)]).pintar(cr, w, h, 24, fondo, tinta);
    }, a, nullptr);
    gtk_box_append(GTK_BOX(der), a->dibujoCanal);
    a->detalleCanal = gtk_label_new("");
    gtk_label_set_xalign(GTK_LABEL(a->detalleCanal), 0.0f);
    gtk_label_set_wrap(GTK_LABEL(a->detalleCanal), TRUE);
    gtk_label_set_selectable(GTK_LABEL(a->detalleCanal), TRUE);
    gtk_box_append(GTK_BOX(der), a->detalleCanal);
    gtk_paned_set_end_child(GTK_PANED(paned), der);
    return paned;
}

// ─────────────────────────────────────────────────────────────────────────────
//  Pestaña «Esquema unifilar»: un dibujo por cuadro, exportable a DXF / DWG
// ─────────────────────────────────────────────────────────────────────────────

static void exportar_unifilar(AppState* a, bool dwg) {
    if (a->proyecto.cuadros.empty()) { show_toast(a->toasts, "No hay cuadros que exportar."); return; }
    GtkFileDialog* d = gtk_file_dialog_new();
    gtk_file_dialog_set_title(d, dwg ? "Exportar esquemas unifilares a DWG" : "Exportar esquemas unifilares a DXF");
    GtkFileFilter* filtro = gtk_file_filter_new();
    gtk_file_filter_set_name(filtro, dwg ? "Dibujo DWG (*.dwg)" : "Dibujo DXF (*.dxf)");
    gtk_file_filter_add_suffix(filtro, dwg ? "dwg" : "dxf");
    GListStore* filtros = g_list_store_new(GTK_TYPE_FILE_FILTER);
    g_list_store_append(filtros, filtro);
    g_object_unref(filtro);
    gtk_file_dialog_set_filters(d, G_LIST_MODEL(filtros));
    g_object_unref(filtros);
    std::string base = a->ruta.empty() ? "unifilar" : std::filesystem::u8path(a->ruta).stem().u8string() + "_unifilar";
    gtk_file_dialog_set_initial_name(d, (base + (dwg ? ".dwg" : ".dxf")).c_str());
    g_object_set_data(G_OBJECT(d), "dwg", GINT_TO_POINTER(dwg));
    gtk_file_dialog_save(d, GTK_WINDOW(a->window), nullptr, [](GObject* src, GAsyncResult* r, gpointer user) {
        AppState* s = static_cast<AppState*>(user);
        bool dwg = GPOINTER_TO_INT(g_object_get_data(src, "dwg"));
        GFile* f = gtk_file_dialog_save_finish(GTK_FILE_DIALOG(src), r, nullptr);
        if (!f) return;
        char* p = g_file_get_path(f);
        g_object_unref(f);
        if (!p) return;
        std::string ruta = p;
        g_free(p);
        std::string ext = dwg ? ".dwg" : ".dxf";
        if (std::filesystem::u8path(ruta).extension().u8string() != ext) ruta += ext;
        Dibujo dib = dibujarUnifilares(s->proyecto);
        std::string error;
        bool ok = dwg ? exportarDWG([&](const std::string& rd, std::string& e) { return dib.exportarDXF(rd, e); }, ruta, error)
                      : dib.exportarDXF(ruta, error);
        if (ok) show_toast(s->toasts, "Esquemas unifilares exportados a " + std::filesystem::u8path(ruta).filename().u8string());
        else show_error(s, error);
    }, a);
    g_object_unref(d);
}

// Tamaño del lienzo: ajustado a la ventana (zoom 0) o a escala (píxeles por mm)
static void ajustar_lienzo_unifilar(AppState* a) {
    if (!a->dibujoUni) return;
    int w = -1, h = -1;
    if (a->zoomUni > 0 && a->uniSel >= 0 && size_t(a->uniSel) < a->rutasUni.size()) {
        Dibujo d = dibujarUnifilar(a->proyecto, a->rutasUni[size_t(a->uniSel)]);
        double x0, y0, x1, y1;
        if (d.extension(x0, y0, x1, y1)) { w = int((x1 - x0) * a->zoomUni + 48); h = int((y1 - y0) * a->zoomUni + 48); }
    }
    gtk_widget_set_size_request(a->dibujoUni, w, h);
    gtk_widget_queue_draw(a->dibujoUni);
}

static void refresh_unifilar(AppState* a) {
    if (!a->listaUni) return;
    std::vector<size_t> anterior = a->uniSel >= 0 && size_t(a->uniSel) < a->rutasUni.size() ? a->rutasUni[size_t(a->uniSel)] : std::vector<size_t>{};
    a->rutasUni.clear();
    std::vector<std::pair<const Cuadro*, size_t>> filas;   // cuadro y profundidad
    std::vector<size_t> ruta;
    std::function<void(const std::vector<Cuadro>&)> rec = [&](const std::vector<Cuadro>& cs) {
        for (size_t i = 0; i < cs.size(); i++) {
            ruta.push_back(i);
            a->rutasUni.push_back(ruta);
            filas.push_back({&cs[i], ruta.size() - 1});
            rec(cs[i].subcuadros);
            ruta.pop_back();
        }
    };
    rec(a->proyecto.cuadros);
    auto it = std::find(a->rutasUni.begin(), a->rutasUni.end(), anterior);
    a->uniSel = it != a->rutasUni.end() ? int(it - a->rutasUni.begin()) : (a->rutasUni.empty() ? -1 : 0);
    a->actualizandoUni = true;
    vaciar_lista(a->listaUni);
    if (filas.empty()) gtk_list_box_append(GTK_LIST_BOX(a->listaUni), fila_vacia("Sin cuadros"));
    for (size_t i = 0; i < filas.size(); i++) {
        const Cuadro& c = *filas[i].first;
        GtkWidget* fila = adw_action_row_new();
        std::string sangria;
        for (size_t k = 0; k < filas[i].second; k++) sangria += "    ";
        std::string titulo = sangria + (filas[i].second ? "↳ " : "") + c.tag + (c.nombre.empty() ? "" : " — " + c.nombre);
        adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(fila), FALSE);
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(fila), titulo.c_str());
        size_t n = c.cargas.size() + c.baterias.size() + c.subcuadros.size();
        adw_action_row_set_subtitle(ADW_ACTION_ROW(fila), (sangria + std::to_string(n) + " salida(s) · " + fmt(c.sKva, 1) + " kVA").c_str());
        gtk_list_box_append(GTK_LIST_BOX(a->listaUni), fila);
        if (int(i) == a->uniSel) gtk_list_box_select_row(GTK_LIST_BOX(a->listaUni), GTK_LIST_BOX_ROW(fila));
    }
    a->actualizandoUni = false;
    ajustar_lienzo_unifilar(a);
}

static GtkWidget* construir_unifilar(AppState* a) {
    GtkWidget* paned = gtk_paned_new(GTK_ORIENTATION_HORIZONTAL);
    gtk_paned_set_position(GTK_PANED(paned), 340);

    GtkWidget* izq = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    gtk_widget_set_margin_start(izq, 12); gtk_widget_set_margin_end(izq, 12);
    gtk_widget_set_margin_top(izq, 8); gtk_widget_set_margin_bottom(izq, 12);
    GtkWidget* barra = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    GtkWidget* bDxf = boton_con_icono("x-office-drawing-symbolic", "DXF…");
    gtk_widget_set_tooltip_text(bDxf, "Exportar los esquemas unifilares de todos los cuadros a DXF");
    conectar_clic(bDxf, [a] { exportar_unifilar(a, false); });
    GtkWidget* bDwg = boton_con_icono("x-office-drawing-symbolic", "DWG…");
    gtk_widget_set_tooltip_text(bDwg, "Exportar los esquemas unifilares de todos los cuadros a DWG");
    conectar_clic(bDwg, [a] { exportar_unifilar(a, true); });
    gtk_box_append(GTK_BOX(barra), bDxf);
    gtk_box_append(GTK_BOX(barra), bDwg);
    gtk_box_append(GTK_BOX(izq), barra);

    a->listaUni = gtk_list_box_new();
    gtk_list_box_set_selection_mode(GTK_LIST_BOX(a->listaUni), GTK_SELECTION_SINGLE);
    gtk_widget_add_css_class(a->listaUni, "boxed-list");
    g_signal_connect(a->listaUni, "row-selected", G_CALLBACK(+[](GtkListBox*, GtkListBoxRow* row, gpointer d) {
        AppState* a = static_cast<AppState*>(d);
        if (a->actualizandoUni || !row) return;
        int i = gtk_list_box_row_get_index(row);
        if (i < 0 || size_t(i) >= a->rutasUni.size()) return;
        a->uniSel = i;
        ajustar_lienzo_unifilar(a);
    }), a);
    GtkWidget* scroll = gtk_scrolled_window_new();
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroll), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scroll), a->listaUni);
    gtk_widget_set_vexpand(scroll, TRUE);
    gtk_box_append(GTK_BOX(izq), scroll);
    gtk_paned_set_start_child(GTK_PANED(paned), izq);
    gtk_paned_set_shrink_start_child(GTK_PANED(paned), FALSE);

    // Derecha: zoom y dibujo (con desplazamiento cuando no se ajusta a la ventana)
    GtkWidget* der = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    gtk_widget_set_margin_start(der, 6); gtk_widget_set_margin_end(der, 12);
    gtk_widget_set_margin_top(der, 8); gtk_widget_set_margin_bottom(der, 12);
    GtkWidget* zoom = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    gtk_widget_set_halign(zoom, GTK_ALIGN_END);
    GtkWidget* bMenos = gtk_button_new_from_icon_name("zoom-out-symbolic");
    GtkWidget* bAjustar = gtk_button_new_from_icon_name("zoom-fit-best-symbolic");
    GtkWidget* bMas = gtk_button_new_from_icon_name("zoom-in-symbolic");
    gtk_widget_set_tooltip_text(bMenos, "Alejar");
    gtk_widget_set_tooltip_text(bAjustar, "Ajustar a la ventana");
    gtk_widget_set_tooltip_text(bMas, "Acercar");
    auto zoomActual = [a]() {   // escala en uso (si está ajustado, la que resulta del tamaño de la ventana)
        if (a->zoomUni > 0) return a->zoomUni;
        if (a->uniSel < 0 || size_t(a->uniSel) >= a->rutasUni.size()) return 2.0;
        Dibujo d = dibujarUnifilar(a->proyecto, a->rutasUni[size_t(a->uniSel)]);
        double x0, y0, x1, y1;
        if (!d.extension(x0, y0, x1, y1)) return 2.0;
        double w = gtk_widget_get_width(a->dibujoUni) - 48, h = gtk_widget_get_height(a->dibujoUni) - 48;
        return std::max(0.2, std::min(w / std::max(1.0, x1 - x0), h / std::max(1.0, y1 - y0)));
    };
    conectar_clic(bMenos, [a, zoomActual] { a->zoomUni = std::max(0.5, zoomActual() / 1.25); ajustar_lienzo_unifilar(a); });
    conectar_clic(bMas, [a, zoomActual] { a->zoomUni = std::min(40.0, zoomActual() * 1.25); ajustar_lienzo_unifilar(a); });
    conectar_clic(bAjustar, [a] { a->zoomUni = 0; ajustar_lienzo_unifilar(a); });
    for (GtkWidget* b: {bMenos, bAjustar, bMas}) gtk_box_append(GTK_BOX(zoom), b);
    gtk_box_append(GTK_BOX(der), zoom);

    a->dibujoUni = gtk_drawing_area_new();
    gtk_widget_set_vexpand(a->dibujoUni, TRUE);
    gtk_widget_set_hexpand(a->dibujoUni, TRUE);
    gtk_drawing_area_set_draw_func(GTK_DRAWING_AREA(a->dibujoUni), [](GtkDrawingArea*, cairo_t* cr, int w, int h, gpointer d) {
        AppState* a = static_cast<AppState*>(d);
        double fondo[3] = {1, 1, 1}, tinta[3] = {0.13, 0.13, 0.16};
        if (a->uniSel < 0 || size_t(a->uniSel) >= a->rutasUni.size()) { cairo_set_source_rgb(cr, 1, 1, 1); cairo_paint(cr); return; }
        dibujarUnifilar(a->proyecto, a->rutasUni[size_t(a->uniSel)]).pintar(cr, w, h, 24, fondo, tinta);
    }, a, nullptr);
    GtkWidget* sw = gtk_scrolled_window_new();
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(sw), a->dibujoUni);
    gtk_widget_set_vexpand(sw, TRUE);
    gtk_widget_add_css_class(sw, "card");
    gtk_widget_set_overflow(sw, GTK_OVERFLOW_HIDDEN);
    gtk_box_append(GTK_BOX(der), sw);
    gtk_paned_set_end_child(GTK_PANED(paned), der);
    return paned;
}

// ─────────────────────────────────────────────────────────────────────────────
//  Pestaña «Protecciones»: calibre, cortocircuito, poder de corte y curva válida de cada línea (como CIEBT)
// ─────────────────────────────────────────────────────────────────────────────

enum ColProt { P_ORIGEN, P_LINEA, P_DESC, P_PROT, P_POLOS, P_IB, P_IN, P_IZ, P_SECCION, P_L, P_IKMAXO, P_PDC, P_IKMAXF,
               P_IKMINF, P_IA, P_CURVA, P_LMAX, P_DIF, P_CONTACTOS, P_ESTADO, N_COLP };

struct FilaProt {
    std::array<std::string, N_COLP> col;
    bool error = false, encabezado = false;
    bool errorPdc = false, errorDisparo = false, errorContactos = false;
    bool difEditable = false;   // cargas y subcuadros: se les puede asignar un diferencial del cuadro del que salen
    Nodo tipo = Nodo::Grupo;
    std::vector<size_t> ruta;
    int idx = -1;
};

static std::vector<FilaProt> filas_protecciones(const Proyecto& p) {
    std::vector<FilaProt> filas;
    auto fila = [&](const std::string& origen, const std::string& tag, const std::string& desc, const std::string& fases,
                    const ResultadoLinea& r, const std::optional<double>& l, Nodo tipo, const std::vector<size_t>& ruta, int idx,
                    const std::string* difPropio = nullptr) {
        FilaProt f;
        f.tipo = tipo; f.ruta = ruta; f.idx = idx;
        f.col[P_ORIGEN] = origen; f.col[P_LINEA] = tag; f.col[P_DESC] = desc;
        f.difEditable = difPropio != nullptr;
        if (difPropio && !difPropio->empty()) f.col[P_DIF] = *difPropio;
        else if (!r.diferencial.empty()) f.col[P_DIF] = "Aguas arriba (" + r.diferencial + ")";
        else f.col[P_DIF] = difPropio ? "Ninguno" : "";
        f.col[P_CONTACTOS] = r.contactos;
        if (!r.calculada) { f.col[P_ESTADO] = "Sin sección calculada"; f.error = true; filas.push_back(f); return; }
        f.col[P_PROT] = r.protTexto.empty() ? "—" : r.protTexto;
        f.col[P_CURVA] = r.proteccion == "gG" ? "Fusible gG" : r.in > 125 ? "Regulable" : r.proteccion;
        f.col[P_POLOS] = r.polos.empty() ? (fases == "1F+N" ? "Bipolar" : fases == "3F" ? "Tripolar" : "Tetrapolar") : r.polos;
        f.col[P_IB] = fmt(r.ib, 1); f.col[P_IN] = r.in > 0 ? fmt(r.in, 0) : "—"; f.col[P_IZ] = fmt(r.iz, 1);
        f.col[P_SECCION] = r.texto; f.col[P_L] = l ? fmt(*l, 1) : "";
        if (r.ccCalculado) {
            f.col[P_IKMAXO] = fmt(r.ikMaxOrigenKa, 2); f.col[P_PDC] = r.pdcKa > 0 ? fmt(r.pdcKa, r.pdcKa < 10 ? 1 : 0) : "¡>!";
            f.col[P_IKMAXF] = fmt(r.ikMaxFinKa, 2); f.col[P_IKMINF] = fmt(r.ikMinFinA, 0); f.col[P_IA] = fmt(r.iaA, 0);
            bool dispara = r.ikMinFinA + 1e-9 >= r.iaA;
            if (!dispara) f.col[P_LMAX] = fmt(r.lmaxM, 1);
            std::vector<std::string> estado;
            if (r.pdcKa <= 0) estado.push_back("poder de corte insuficiente");
            if (!dispara) estado.push_back("no dispara ni con la mayor sección");
            if (!r.contactosOk) estado.push_back("sin protección contra contactos indirectos" +
                                                 std::string(r.lmaxContactosM > 0 ? " (Lmáx " + fmt(r.lmaxContactosM, 1) + " m)" : ""));
            f.errorContactos = !r.contactosOk;
            f.col[P_ESTADO] = !estado.empty() ? unir(estado, "; ")
                            : r.seccionPorCc ? "Correcta (sección aumentada para que dispare)" : "Correcta";
            f.errorPdc = r.pdcKa <= 0;
            f.errorDisparo = !dispara;
            f.error = f.errorPdc || f.errorDisparo || f.errorContactos;
        } else {
            f.col[P_ESTADO] = "Sin datos de cortocircuito (falta el transformador o el origen)";
        }
        filas.push_back(f);
    };
    std::function<void(const Cuadro&, const std::vector<size_t>&, const std::string&)> v =
        [&](const Cuadro& c, const std::vector<size_t>& ruta, const std::string& origen) {
            fila(origen, c.tag, c.nombre, c.configFases, c.linea, c.longitudM, Nodo::Cuadro, ruta, -1,
                 ruta.size() > 1 ? &c.diferencial : nullptr);
            for (size_t k = 0; k < c.cargas.size(); k++)
                fila(c.tag, c.cargas[k].tag, c.cargas[k].nombre, c.cargas[k].fases, c.cargas[k].linea, c.cargas[k].longitudM, Nodo::Carga, ruta,
                     int(k), &c.cargas[k].diferencial);
            for (const Bateria& b: c.baterias) fila(c.tag, b.tag, b.nombre, b.configFases, b.linea, b.longitudM, Nodo::Bateria, ruta, -1);
            for (size_t i = 0; i < c.subcuadros.size(); i++) {
                std::vector<size_t> r = ruta;
                r.push_back(i);
                v(c.subcuadros[i], r, c.tag);
            }
        };
    for (size_t i = 0; i < p.cuadros.size(); i++) v(p.cuadros[i], {i}, p.cuadros[i].trafoEfectivo.empty() ? "—" : p.cuadros[i].trafoEfectivo);
    for (size_t k = 0; k < p.equipos.size(); k++) {
        const EquipoEmergencia& e = p.equipos[k];
        fila(e.tipo == "UPS" ? (e.cuadroAlimentacion.empty() ? "—" : e.cuadroAlimentacion) : "Grupo", e.tag, e.nombre, e.fases, e.linea,
             e.longitudM, Nodo::Equipo, {}, int(k));
    }
    for (size_t k = 0; k < p.datos.fotovoltaica.size(); k++) {
        const InstalacionFV& f = p.datos.fotovoltaica[k];
        fila(f.cuadro.empty() ? "—" : f.cuadro, f.tag, f.nombre, f.configFases, f.linea, f.longitudM, Nodo::FV, {}, int(k));
    }
    return filas;
}

static void refresh_diferenciales(AppState* a);
static void elegir_diferencial(AppState* a, size_t fila);

// Tabla de embarrados (uno por cuadro)
static void refresh_embarrados(AppState* a) {
    if (!a->gridEmb) return;
    GtkGrid* g = GTK_GRID(a->gridEmb);
    while (GtkWidget* w = gtk_widget_get_first_child(a->gridEmb)) gtk_grid_remove(g, w);
    static const char* tit[] = {"Cuadro", "Pletina [mm]", "Por fase", "Acabado", "d / L [cm]", "tcc [s]", "Ical [A]", "Iadm [A]",
                                "Ipcc [kA]", "σmax [kg/cm²]", "Icccs [kA]", "Estado"};
    for (int i = 0; i < int(std::size(tit)); i++) {
        GtkWidget* l = gtk_label_new(tit[i]);
        gtk_widget_add_css_class(l, "heading");
        gtk_label_set_xalign(GTK_LABEL(l), i == 0 || i >= 11 ? 0.0f : 1.0f);
        gtk_grid_attach(g, l, i, 0, 1, 1);
    }
    int fila = 1;
    std::function<void(const Cuadro&, RutaCuadro)> visitar = [&](const Cuadro& c, RutaCuadro ruta) {
        const Embarrado& e = c.embarrado;
        std::vector<std::string> v(std::size(tit));
        v[0] = c.tag;
        if (!e.calcular) v[11] = "Sin calcular (actívalo en el cuadro)";
        else {
            v[2] = std::to_string(e.pletinasPorFase);
            v[3] = e.pintadas ? "Pintadas" : "Desnudas";
            v[4] = fmt(e.separacionPletinasCm, 1) + " / " + fmt(e.separacionApoyosCm, 0);
            v[5] = fmt(e.tccS, 2);
            if (e.calculado) {
                v[1] = e.pletina;
                v[6] = fmt(e.icalA, 0); v[7] = fmt(e.iadmA, 0); v[8] = fmt(e.ipccKa, 2);
                v[9] = fmt(e.sigmaMax, 0) + " ≤ " + fmt(e.sigmaAdm, 0); v[10] = fmt(e.icccsKa, 2);
                v[11] = e.ok ? "Correcto" : "No cumple ninguna pletina normalizada";
            } else v[11] = "Sin datos de cortocircuito";
        }
        bool error = e.calcular && !(e.calculado && e.ok);
        GtkWidget* bTag = gtk_button_new_with_label(c.tag.c_str());
        gtk_widget_add_css_class(bTag, "flat");
        gtk_widget_set_halign(bTag, GTK_ALIGN_START);
        gtk_widget_set_tooltip_text(bTag, "Editar el cuadro y los datos de su embarrado");
        conectar_clic(bTag, [a, ruta] { a->rutaSeleccionada = ruta; abrir_dialogo_cuadro(a, ruta); });
        gtk_grid_attach(g, bTag, 0, fila, 1, 1);
        for (int i = 1; i < int(v.size()); i++) {
            GtkWidget* l = gtk_label_new(v[size_t(i)].empty() ? "—" : v[size_t(i)].c_str());
            gtk_label_set_xalign(GTK_LABEL(l), i >= 11 ? 0.0f : 1.0f);
            if (i < 11) gtk_widget_add_css_class(l, "numeric");
            if (!e.calcular) gtk_widget_add_css_class(l, "dim-label");
            if (error && i == 11) gtk_widget_add_css_class(l, "error");
            gtk_grid_attach(g, l, i, fila, 1, 1);
        }
        fila++;
        for (size_t k = 0; k < c.subcuadros.size(); k++) { RutaCuadro r = ruta; r.push_back(k); visitar(c.subcuadros[k], r); }
    };
    for (size_t k = 0; k < a->proyecto.cuadros.size(); k++) visitar(a->proyecto.cuadros[k], {k});
}

// Ventana emergente con lo que no se ha podido resolver (sólo cuando cambia y sin otro diálogo abierto)
// Clave de un problema (lo que va delante de «: »: la línea, el cuadro / diferencial, «Esquema TT»…)
static std::set<std::string> claves_problemas(const std::vector<std::string>& ps) {
    std::set<std::string> k;
    for (const std::string& p: ps) k.insert(p.substr(0, p.find(": ")));
    return k;
}

// Ventana emergente con lo que no se ha podido resolver: sólo cuando aparece un problema nuevo (no al irse
// resolviendo los que ya se avisaron) y sin otro diálogo abierto
static void avisar_problemas(AppState* a) {
    std::set<std::string> ahora = claves_problemas(a->proyecto.problemas);
    bool nuevo = std::any_of(ahora.begin(), ahora.end(), [&](const std::string& k) { return !a->problemasMostrados.count(k); });
    if (!nuevo) { a->problemasMostrados = ahora; return; }   // los resueltos se olvidan: si vuelven, se avisa otra vez
    if (a->avisoProgramado) return;
    a->avisoProgramado = true;
    g_timeout_add(300, [](gpointer p) -> gboolean {
        AppState* a = static_cast<AppState*>(p);
        if (adw_application_window_get_visible_dialog(ADW_APPLICATION_WINDOW(a->window))) return G_SOURCE_CONTINUE;
        a->avisoProgramado = false;
        const auto& ps = a->proyecto.problemas;
        std::set<std::string> ahora = claves_problemas(ps);
        bool nuevo = std::any_of(ahora.begin(), ahora.end(), [&](const std::string& k) { return !a->problemasMostrados.count(k); });
        a->problemasMostrados = ahora;
        if (!nuevo) return G_SOURCE_REMOVE;
        std::string txt;
        for (size_t i = 0; i < ps.size() && i < 15; i++) txt += (i ? "\n" : "") + std::string("• ") + ps[i];
        if (ps.size() > 15) txt += "\n… y " + std::to_string(ps.size() - 15) + " más";
        AdwAlertDialog* d = ADW_ALERT_DIALOG(adw_alert_dialog_new("No se ha podido resolver todo",
            "Estos casos no se pueden corregir automáticamente (aumentando la sección o el poder de corte); están en rojo en la pestaña Protecciones:"));
        GtkWidget* l = gtk_label_new(txt.c_str());
        gtk_label_set_wrap(GTK_LABEL(l), TRUE);
        gtk_label_set_xalign(GTK_LABEL(l), 0.0f);
        gtk_label_set_width_chars(GTK_LABEL(l), 70);
        gtk_label_set_max_width_chars(GTK_LABEL(l), 90);
        GtkWidget* sc = gtk_scrolled_window_new();
        gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(sc), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
        gtk_scrolled_window_set_propagate_natural_height(GTK_SCROLLED_WINDOW(sc), TRUE);
        gtk_scrolled_window_set_max_content_height(GTK_SCROLLED_WINDOW(sc), 420);
        gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(sc), l);
        adw_alert_dialog_set_extra_child(d, sc);
        adw_alert_dialog_add_response(d, "ok", "Entendido");
        adw_dialog_present(ADW_DIALOG(d), a->window);
        return G_SOURCE_REMOVE;
    }, a);
}

static void refresh_protecciones(AppState* a) {
    if (!a->tablaProt) return;
    a->filasProt = filas_protecciones(a->proyecto);
    GtkStringList* lista = gtk_string_list_new(nullptr);
    for (size_t i = 0; i < a->filasProt.size(); i++) gtk_string_list_append(lista, std::to_string(i).c_str());
    GtkNoSelection* sel = gtk_no_selection_new(G_LIST_MODEL(lista));
    gtk_column_view_set_model(GTK_COLUMN_VIEW(a->tablaProt), GTK_SELECTION_MODEL(sel));
    g_object_unref(sel);
    size_t errores = 0, sinCc = 0;
    for (const FilaProt& f: a->filasProt) { errores += f.error; sinCc += f.col[P_IKMAXO].empty() && !f.col[P_PROT].empty(); }
    std::string t = std::to_string(a->filasProt.size()) + " línea(s) · " +
                    (errores ? std::to_string(errores) + " con problemas (en rojo)" : std::string("todas correctas")) +
                    (sinCc ? " · " + std::to_string(sinCc) + " sin cortocircuito calculado" : "") +
                    " · Scc de la red de AT: " + fmt(a->proyecto.datos.sccRedMva, 0) + " MVA · esquema " + a->proyecto.datos.esquemaNeutro;
    gtk_label_set_text(GTK_LABEL(a->resumenProt), t.c_str());
    refresh_embarrados(a);
    refresh_diferenciales(a);
    avisar_problemas(a);
}

// Cable (con su protección) de la línea de una fila de la tabla de protecciones
static Cable* cable_de_fila(AppState* a, const FilaProt& f) {
    switch (f.tipo) {
        case Nodo::Cuadro: { Cuadro* c = a->proyecto.cuadroPorRuta(f.ruta); return c ? &c->cable : nullptr; }
        case Nodo::Carga: {
            Cuadro* c = a->proyecto.cuadroPorRuta(f.ruta);
            return c && f.idx >= 0 && size_t(f.idx) < c->cargas.size() ? &c->cargas[size_t(f.idx)].cable : nullptr;
        }
        case Nodo::Bateria: { Cuadro* c = a->proyecto.cuadroPorRuta(f.ruta); return c && !c->baterias.empty() ? &c->baterias.front().cable : nullptr; }
        case Nodo::Equipo: return f.idx >= 0 && size_t(f.idx) < a->proyecto.equipos.size() ? &a->proyecto.equipos[size_t(f.idx)].cable : nullptr;
        case Nodo::FV:
            return f.idx >= 0 && size_t(f.idx) < a->proyecto.datos.fotovoltaica.size() ? &a->proyecto.datos.fotovoltaica[size_t(f.idx)].cable : nullptr;
        default: return nullptr;
    }
}

static void elegir_curva(AppState* a, size_t fila) {
    if (fila >= a->filasProt.size()) return;
    const FilaProt& f = a->filasProt[fila];
    Cable* cable = cable_de_fila(a, f);
    if (!cable) return;
    AdwAlertDialog* d = ADW_ALERT_DIALOG(adw_alert_dialog_new(("Protección de " + f.col[P_LINEA]).c_str(),
        "Curva del magnetotérmico (disparo magnético a 5, 10 o 20 veces In) o fusibles gG. Por encima de 125 A se usa un "
        "interruptor automático regulable (10·In). Si la protección no dispara con la Ikmin al final de la línea, se aumenta la sección."));
    adw_alert_dialog_add_response(d, "cancelar", "Cancelar");
    for (const char* r: {"gG", "D", "C", "B"}) adw_alert_dialog_add_response(d, r, std::string(r) == "gG" ? "Fusible gG" : (std::string("Curva ") + r).c_str());
    adw_alert_dialog_set_response_appearance(d, cable->proteccion.c_str(), ADW_RESPONSE_SUGGESTED);
    adw_alert_dialog_set_close_response(d, "cancelar");
    adw_alert_dialog_set_prefer_wide_layout(d, TRUE);
    g_object_set_data(G_OBJECT(d), "fila", GINT_TO_POINTER(int(fila) + 1));
    g_signal_connect(d, "response", G_CALLBACK(+[](AdwAlertDialog* d, const char* resp, gpointer data) {
        if (g_strcmp0(resp, "cancelar") == 0) return;
        AppState* a = static_cast<AppState*>(data);
        size_t fila = size_t(GPOINTER_TO_INT(g_object_get_data(G_OBJECT(d), "fila")) - 1);
        if (fila >= a->filasProt.size()) return;
        Cable* cable = cable_de_fila(a, a->filasProt[fila]);
        if (!cable || cable->proteccion == resp) return;
        cable->proteccion = resp;
        a->modificado = true;
        refresh_all(a);
    }), a);
    adw_dialog_present(ADW_DIALOG(d), a->window);
}

// Cuadro del que sale la línea de una fila (para sus diferenciales) y TAG de diferencial de la línea
static Cuadro* cuadro_salida(AppState* a, const FilaProt& f, std::string** dif) {
    if (f.tipo == Nodo::Carga) {
        Cuadro* c = a->proyecto.cuadroPorRuta(f.ruta);
        if (!c || f.idx < 0 || size_t(f.idx) >= c->cargas.size()) return nullptr;
        *dif = &c->cargas[size_t(f.idx)].diferencial;
        return c;
    }
    if (f.tipo == Nodo::Cuadro && f.ruta.size() > 1) {
        Cuadro* s = a->proyecto.cuadroPorRuta(f.ruta);
        Cuadro* c = a->proyecto.cuadroPorRuta(RutaCuadro(f.ruta.begin(), f.ruta.end() - 1));
        if (!s || !c) return nullptr;
        *dif = &s->diferencial;
        return c;
    }
    return nullptr;
}

static std::string resumen_diferencial(const Diferencial& d) {
    std::string mA = fmt(d.sensibilidadMa, 0) + " mA";
    return d.tag + " — " + mA + " clase " + d.clase + (d.superinmunizado ? " SI" : "") + (d.selectivo ? " tipo S" : "");
}

static const double SENSIBILIDADES[] = {10, 30, 100, 300, 500, 1000};
static const char* const CLASES_ID[] = {"AC", "A", "F", "B"};

// Diferencial «idx» del cuadro «ruta» (-1: nuevo). «marcar»: línea (TAG) que se marca de entrada como protegida
static void dialogo_diferencial(AppState* a, const RutaCuadro& ruta, int idx, const std::string& marcar = "") {
    Cuadro* c = a->proyecto.cuadroPorRuta(ruta);
    if (!c) return;
    Diferencial dif;
    if (idx >= 0 && size_t(idx) < c->diferenciales.size()) dif = c->diferenciales[size_t(idx)];
    else {
        idx = -1;
        for (int n = 1;; n++) {
            std::string t = "ID" + std::to_string(n);
            if (std::none_of(c->diferenciales.begin(), c->diferenciales.end(), [&](const Diferencial& d) { return d.tag == t; })) { dif.tag = t; break; }
        }
    }
    DlgSimple* d = dlg_simple(a, idx < 0 ? "Nuevo diferencial en " + c->tag : "Diferencial " + dif.tag + " de " + c->tag,
                              idx < 0 ? "Añadir" : "Aplicar", 720);
    adw_preferences_group_set_title(d->grupo, "Interruptor diferencial");
    adw_preferences_group_set_description(d->grupo, "Va en el cuadro y protege el grupo de líneas que salen de él marcadas abajo. El calibre "
        "se elige solo (≥ la suma de las Ib y ≥ el mayor calibre de las líneas); por encima de 125 A, relé diferencial con toroidal.");
    AdwEntryRow* tag = entry_row(d->grupo, "TAG");
    set_entry(tag, dif.tag);
    std::vector<std::string> sens;
    guint selS = guint(std::size(SENSIBILIDADES));   // «Otra…» si no es una de las prefijadas
    for (size_t i = 0; i < std::size(SENSIBILIDADES); i++) {
        sens.push_back(fmt(SENSIBILIDADES[i], 0) + " mA");
        if (std::abs(SENSIBILIDADES[i] - dif.sensibilidadMa) < 1e-6) selS = guint(i);
    }
    sens.push_back("Otra…");
    AdwComboRow* rSens = combo_row(d->grupo, "Sensibilidad IΔn", "30 mA: protección adicional contra contactos directos (tomas de corriente, alumbrado…)", sens, selS);
    AdwSpinRow* rOtra = spin_row(d->grupo, "Otra sensibilidad IΔn [mA]", "Relés diferenciales regulables, p. ej. 3000 mA", 1, 30000, 10, 0, dif.sensibilidadMa);
    gtk_widget_set_visible(GTK_WIDGET(rOtra), selS == std::size(SENSIBILIDADES));
    conectar_notify(rSens, "notify::selected", [rSens, rOtra] {
        gtk_widget_set_visible(GTK_WIDGET(rOtra), adw_combo_row_get_selected(rSens) == std::size(SENSIBILIDADES));
    });
    guint selC = 1;
    for (size_t i = 0; i < std::size(CLASES_ID); i++) if (dif.clase == CLASES_ID[i]) selC = guint(i);
    AdwComboRow* rClase = combo_row(d->grupo, "Clase", "AC: alterna senoidal · A: también continua pulsante · F: variadores monofásicos · "
                                    "B: variadores trifásicos y cargadores", {"AC", "A", "F", "B"}, selC);
    AdwSwitchRow* rSI = switch_row(d->grupo, "Superinmunizado (SI)", "Evita disparos intempestivos por armónicos, transitorios y corrientes de "
                                   "fuga de equipos electrónicos (informática, variadores, iluminación LED…)", dif.superinmunizado);
    AdwSwitchRow* rSel = switch_row(d->grupo, "Selectivo (tipo S)", "Retardado: necesario si hay diferenciales aguas abajo", dif.selectivo);

    AdwPreferencesGroup* gL = ADW_PREFERENCES_GROUP(adw_preferences_group_new());
    adw_preferences_group_set_title(gL, "Líneas protegidas");
    adw_preferences_group_set_description(gL, "Cargas y subcuadros que salen de este cuadro. Una línea sólo puede estar en un diferencial: "
                                              "al marcarla aquí deja el que tuviera.");
    struct Miembro { bool cuadro; size_t i; AdwSwitchRow* sw; };
    auto miembros = std::make_shared<std::vector<Miembro>>();
    auto anadir = [&](bool esCuadro, size_t i, const std::string& t, const std::string& nombre, const std::string& actual, const ResultadoLinea& r) {
        std::string sub = nombre.empty() ? "" : nombre;
        if (r.calculada) sub += std::string(sub.empty() ? "" : " · ") + "Ib " + fmt(r.ib, 1) + " A · In " + fmt(r.in, 0) + " A";
        if (!actual.empty() && actual != dif.tag) sub += " · ahora en " + actual;
        AdwSwitchRow* sw = switch_row(gL, (esCuadro ? "Cuadro " + t : t).c_str(), sub.empty() ? nullptr : sub.c_str(),
                                      (idx >= 0 && actual == dif.tag) || (!marcar.empty() && t == marcar));
        miembros->push_back({esCuadro, i, sw});
    };
    for (size_t i = 0; i < c->cargas.size(); i++) anadir(false, i, c->cargas[i].tag, c->cargas[i].nombre, c->cargas[i].diferencial, c->cargas[i].linea);
    for (size_t i = 0; i < c->subcuadros.size(); i++)
        anadir(true, i, c->subcuadros[i].tag, c->subcuadros[i].nombre, c->subcuadros[i].diferencial, c->subcuadros[i].linea);
    if (miembros->empty()) adw_preferences_group_set_description(gL, "El cuadro no tiene cargas ni subcuadros.");
    adw_preferences_page_add(d->page, gL);

    d->aplicar = [a, ruta, idx, tag, rSens, rOtra, rClase, rSI, rSel, miembros, viejo = dif.tag](DlgSimple* d) {
        Cuadro* c = a->proyecto.cuadroPorRuta(ruta);
        if (!c) return true;
        std::string nt = get_entry(tag);
        std::transform(nt.begin(), nt.end(), nt.begin(), ::toupper);
        if (nt.empty()) { show_toast(d->toasts, "El TAG del diferencial es obligatorio."); return false; }
        for (size_t i = 0; i < c->diferenciales.size(); i++)
            if (int(i) != idx && c->diferenciales[i].tag == nt) { show_toast(d->toasts, "Ya hay un diferencial «" + nt + "» en " + c->tag + "."); return false; }
        Diferencial x = idx >= 0 ? c->diferenciales[size_t(idx)] : Diferencial{};
        x.tag = nt;
        guint sS = adw_combo_row_get_selected(rSens), sC = adw_combo_row_get_selected(rClase);
        x.sensibilidadMa = sS < std::size(SENSIBILIDADES) ? SENSIBILIDADES[sS] : adw_spin_row_get_value(rOtra);
        x.superinmunizado = adw_switch_row_get_active(rSI);
        if (sC < std::size(CLASES_ID)) x.clase = CLASES_ID[sC];
        x.selectivo = adw_switch_row_get_active(rSel);
        if (idx >= 0) c->diferenciales[size_t(idx)] = x; else c->diferenciales.push_back(x);
        for (const Miembro& m: *miembros) {
            std::string* t = m.cuadro ? (m.i < c->subcuadros.size() ? &c->subcuadros[m.i].diferencial : nullptr)
                                      : (m.i < c->cargas.size() ? &c->cargas[m.i].diferencial : nullptr);
            if (!t) continue;
            if (adw_switch_row_get_active(m.sw)) *t = nt;
            else if (idx >= 0 && *t == viejo) t->clear();
        }
        return true;
    };
    adw_dialog_present(d->dialog, a->window);
}

static void borrar_diferencial(AppState* a, const RutaCuadro& ruta, size_t idx) {
    Cuadro* c = a->proyecto.cuadroPorRuta(ruta);
    if (!c || idx >= c->diferenciales.size()) return;
    std::string t = c->diferenciales[idx].tag;
    confirmar(a, "¿Eliminar el diferencial " + t + " de " + c->tag + "?", "Las líneas que protege se quedan sin diferencial.", [a, ruta, idx, t] {
        Cuadro* c = a->proyecto.cuadroPorRuta(ruta);
        if (!c || idx >= c->diferenciales.size()) return;
        for (Carga& k: c->cargas) if (k.diferencial == t) k.diferencial.clear();
        for (Cuadro& s: c->subcuadros) if (s.diferencial == t) s.diferencial.clear();
        c->diferenciales.erase(c->diferenciales.begin() + long(idx));
        a->modificado = true;
        refresh_all(a);
    });
}

// Elección del diferencial de una línea desde la tabla
static void elegir_diferencial(AppState* a, size_t fila) {
    if (fila >= a->filasProt.size()) return;
    std::string* actual = nullptr;
    Cuadro* c = cuadro_salida(a, a->filasProt[fila], &actual);
    if (!c) return;
    std::string linea = a->filasProt[fila].col[P_LINEA];
    AdwAlertDialog* d = ADW_ALERT_DIALOG(adw_alert_dialog_new(("Diferencial de " + linea).c_str(),
        ("Diferenciales del cuadro " + c->tag + ". Varias líneas pueden compartir el mismo diferencial.").c_str()));
    adw_alert_dialog_add_response(d, "cancelar", "Cancelar");
    adw_alert_dialog_add_response(d, "nuevo", "Nuevo diferencial…");
    for (auto it = c->diferenciales.rbegin(); it != c->diferenciales.rend(); ++it)
        adw_alert_dialog_add_response(d, ("d:" + it->tag).c_str(), resumen_diferencial(*it).c_str());
    adw_alert_dialog_add_response(d, "ninguno", "Ninguno");
    adw_alert_dialog_set_response_appearance(d, actual->empty() ? "ninguno" : ("d:" + *actual).c_str(), ADW_RESPONSE_SUGGESTED);
    adw_alert_dialog_set_close_response(d, "cancelar");
    g_object_set_data(G_OBJECT(d), "fila", GINT_TO_POINTER(int(fila) + 1));
    g_signal_connect(d, "response", G_CALLBACK(+[](AdwAlertDialog* d, const char* resp, gpointer data) {
        AppState* a = static_cast<AppState*>(data);
        size_t fila = size_t(GPOINTER_TO_INT(g_object_get_data(G_OBJECT(d), "fila")) - 1);
        if (g_strcmp0(resp, "cancelar") == 0 || fila >= a->filasProt.size()) return;
        FilaProt f = a->filasProt[fila];
        std::string* actual = nullptr;
        Cuadro* c = cuadro_salida(a, f, &actual);
        if (!c) return;
        std::string r = resp;
        if (r == "nuevo") {
            RutaCuadro ruta = f.tipo == Nodo::Carga ? f.ruta : RutaCuadro(f.ruta.begin(), f.ruta.end() - 1);
            std::string linea = f.col[P_LINEA];
            // Tras cerrar esta alerta
            g_idle_add_full(G_PRIORITY_DEFAULT_IDLE, [](gpointer p) -> gboolean {
                auto* x = static_cast<std::tuple<AppState*, RutaCuadro, std::string>*>(p);
                dialogo_diferencial(std::get<0>(*x), std::get<1>(*x), -1, std::get<2>(*x));
                return G_SOURCE_REMOVE;
            }, new std::tuple<AppState*, RutaCuadro, std::string>(a, ruta, linea),
               [](gpointer p) { delete static_cast<std::tuple<AppState*, RutaCuadro, std::string>*>(p); });
            return;
        }
        std::string nuevo = r == "ninguno" ? "" : r.substr(2);
        if (*actual == nuevo) return;
        *actual = nuevo;
        a->modificado = true;
        refresh_all(a);
    }), a);
    adw_dialog_present(ADW_DIALOG(d), a->window);
}

// Vista de los diferenciales, agrupados por cuadro
static void refresh_diferenciales(AppState* a) {
    if (!a->gridDif) return;
    GtkGrid* g = GTK_GRID(a->gridDif);
    while (GtkWidget* w = gtk_widget_get_first_child(a->gridDif)) gtk_grid_remove(g, w);
    static const char* tit[] = {"Cuadro", "TAG", "Aparato", "Σ Ib [A]", "In [A]", "Líneas protegidas", "Estado", ""};
    for (int i = 0; i < int(std::size(tit)); i++) {
        GtkWidget* l = gtk_label_new(tit[i]);
        gtk_widget_add_css_class(l, "heading");
        gtk_label_set_xalign(GTK_LABEL(l), i == 3 || i == 4 ? 1.0f : 0.0f);
        gtk_grid_attach(g, l, i, 0, 1, 1);
    }
    int fila = 1;
    auto etiqueta = [&](const std::string& t, int col, bool num, bool envolver = false) {
        GtkWidget* l = gtk_label_new(t.c_str());
        gtk_label_set_xalign(GTK_LABEL(l), num ? 1.0f : 0.0f);
        if (num) gtk_widget_add_css_class(l, "numeric");
        if (envolver) { gtk_label_set_wrap(GTK_LABEL(l), TRUE); gtk_label_set_max_width_chars(GTK_LABEL(l), 50); gtk_label_set_width_chars(GTK_LABEL(l), 30); }
        gtk_grid_attach(g, l, col, fila, 1, 1);
        return l;
    };
    std::function<void(const Cuadro&, RutaCuadro)> visitar = [&](const Cuadro& c, RutaCuadro ruta) {
        GtkWidget* lc = etiqueta(c.tag, 0, false);
        gtk_widget_add_css_class(lc, "heading");
        GtkWidget* bAdd = gtk_button_new();
        GtkWidget* bc = adw_button_content_new();
        adw_button_content_set_icon_name(ADW_BUTTON_CONTENT(bc), "list-add-symbolic");
        adw_button_content_set_label(ADW_BUTTON_CONTENT(bc), "Añadir diferencial…");
        gtk_button_set_child(GTK_BUTTON(bAdd), bc);
        gtk_widget_add_css_class(bAdd, "flat");
        gtk_widget_set_halign(bAdd, GTK_ALIGN_START);
        conectar_clic(bAdd, [a, ruta] { dialogo_diferencial(a, ruta, -1); });
        if (c.diferenciales.empty()) { gtk_grid_attach(g, bAdd, 1, fila, 2, 1); fila++; }
        for (size_t i = 0; i < c.diferenciales.size(); i++) {
            const Diferencial& d = c.diferenciales[i];
            GtkWidget* bTag = gtk_button_new_with_label(d.tag.c_str());
            gtk_widget_add_css_class(bTag, "flat");
            gtk_widget_set_halign(bTag, GTK_ALIGN_START);
            gtk_widget_set_tooltip_text(bTag, "Editar el diferencial y las líneas que protege");
            conectar_clic(bTag, [a, ruta, i] { dialogo_diferencial(a, ruta, int(i)); });
            gtk_grid_attach(g, bTag, 1, fila, 1, 1);
            etiqueta(d.texto, 2, false, true);
            etiqueta(d.lineas.empty() ? "—" : fmt(d.ibA, 1), 3, true);
            etiqueta(d.inA > 0 ? fmt(d.inA, 0) : "toroidal", 4, true);
            etiqueta(d.lineas.empty() ? "—" : unir(d.lineas, ", "), 5, false, true);
            std::string est = !d.problemas.empty() ? unir(d.problemas, "; ") : d.lineas.empty() ? "Sin líneas asignadas" : "Correcto";
            GtkWidget* le = etiqueta(est, 6, false, true);
            if (!d.problemas.empty()) gtk_widget_add_css_class(le, "error");
            else if (d.lineas.empty()) gtk_widget_add_css_class(le, "dim-label");
            GtkWidget* bDel = gtk_button_new_from_icon_name("user-trash-symbolic");
            gtk_widget_add_css_class(bDel, "flat");
            gtk_widget_set_tooltip_text(bDel, "Eliminar el diferencial");
            conectar_clic(bDel, [a, ruta, i] { borrar_diferencial(a, ruta, i); });
            gtk_grid_attach(g, bDel, 7, fila, 1, 1);
            fila++;
        }
        if (!c.diferenciales.empty()) { gtk_grid_attach(g, bAdd, 1, fila, 2, 1); fila++; }
        for (size_t k = 0; k < c.subcuadros.size(); k++) { RutaCuadro r = ruta; r.push_back(k); visitar(c.subcuadros[k], r); }
    };
    for (size_t k = 0; k < a->proyecto.cuadros.size(); k++) visitar(a->proyecto.cuadros[k], {k});
}

static void abrir_fila_protecciones(AppState* a, guint pos) {
    if (pos >= a->filasProt.size()) return;
    FilaProt f = a->filasProt[pos];
    switch (f.tipo) {
        case Nodo::Cuadro: a->rutaSeleccionada = f.ruta; abrir_dialogo_cuadro(a, f.ruta); break;
        case Nodo::Carga: a->rutaSeleccionada = f.ruta; abrir_dialogo_carga(a, f.idx); break;
        case Nodo::Bateria: if (!f.ruta.empty()) dialogo_bateria(a, int(f.ruta.front())); break;
        case Nodo::Equipo:
            if (f.idx >= 0 && size_t(f.idx) < a->proyecto.equipos.size()) {
                if (es_sai(a->proyecto.equipos[size_t(f.idx)])) dialogo_sai(a, f.idx); else dialogo_ge(a, f.idx);
            }
            break;
        case Nodo::FV: dialogo_fv(a, f.idx); break;
        default: break;
    }
}

static GtkWidget* construir_protecciones(AppState* a) {
    GtkWidget* box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    a->resumenProt = gtk_label_new("");
    gtk_label_set_xalign(GTK_LABEL(a->resumenProt), 0.0f);
    gtk_widget_add_css_class(a->resumenProt, "dim-label");
    gtk_widget_set_margin_start(a->resumenProt, 12); gtk_widget_set_margin_end(a->resumenProt, 12);
    gtk_widget_set_margin_top(a->resumenProt, 10); gtk_widget_set_margin_bottom(a->resumenProt, 10);
    gtk_box_append(GTK_BOX(box), a->resumenProt);

    a->tablaProt = gtk_column_view_new(nullptr);
    GtkColumnView* cv = GTK_COLUMN_VIEW(a->tablaProt);
    gtk_column_view_set_show_row_separators(cv, TRUE);
    gtk_column_view_set_show_column_separators(cv, TRUE);
    gtk_widget_add_css_class(a->tablaProt, "data-table");
    gtk_widget_add_css_class(a->tablaProt, "lista-cargas");
    struct Def { const char* titulo; int col; int ancho; };
    static const Def defs[] = {
        {"Origen", P_ORIGEN, 80}, {"Línea", P_LINEA, 100}, {"Descripción", P_DESC, 170}, {"Protección", P_PROT, 230},
        {"Polos", P_POLOS, 85}, {"Ib [A]", P_IB, 70}, {"In [A]", P_IN, 60}, {"Iz [A]", P_IZ, 70}, {"Sección [mm²]", P_SECCION, 170},
        {"L [m]", P_L, 60}, {"Ikmax origen [kA]", P_IKMAXO, 120}, {"PdC [kA]", P_PDC, 75}, {"Ikmax fin [kA]", P_IKMAXF, 105},
        {"Ikmin fin [A]", P_IKMINF, 100}, {"Disparo [A]", P_IA, 85}, {"Curva", P_CURVA, 150}, {"Lmáx [m]", P_LMAX, 75},
        {"Diferencial", P_DIF, 220}, {"Contactos indirectos", P_CONTACTOS, 260}, {"Estado", P_ESTADO, 320}};
    for (const Def& d: defs) {
        GtkListItemFactory* f = gtk_signal_list_item_factory_new();
        g_signal_connect(f, "setup", G_CALLBACK(+[](GtkSignalListItemFactory*, GObject* o, gpointer data) {
            int col = GPOINTER_TO_INT(data);
            if (col == P_CURVA || col == P_DIF) {   // datos del usuario: botón que abre la elección
                GtkWidget* b = gtk_button_new();
                GtkWidget* c = adw_button_content_new();
                adw_button_content_set_icon_name(ADW_BUTTON_CONTENT(c), "pan-down-symbolic");
                gtk_widget_set_halign(c, GTK_ALIGN_START);
                gtk_button_set_child(GTK_BUTTON(b), c);
                gtk_widget_add_css_class(b, "flat");
                g_signal_connect(b, "clicked", G_CALLBACK(+[](GtkButton* b, gpointer col) {
                    if (!g_app) return;
                    size_t fila = size_t(GPOINTER_TO_INT(g_object_get_data(G_OBJECT(b), "fila")) - 1);
                    if (GPOINTER_TO_INT(col) == P_DIF) elegir_diferencial(g_app, fila); else elegir_curva(g_app, fila);
                }), data);
                if (col == P_DIF) {   // botón (líneas que salen de un cuadro) o sólo texto (las demás)
                    GtkWidget* caja = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
                    GtkWidget* l = gtk_label_new("");
                    gtk_label_set_xalign(GTK_LABEL(l), 0.0f);
                    gtk_label_set_ellipsize(GTK_LABEL(l), PANGO_ELLIPSIZE_END);
                    gtk_widget_set_hexpand(l, TRUE);
                    gtk_box_append(GTK_BOX(caja), b);
                    gtk_box_append(GTK_BOX(caja), l);
                    gtk_list_item_set_child(GTK_LIST_ITEM(o), caja);
                    return;
                }
                gtk_list_item_set_child(GTK_LIST_ITEM(o), b);
                return;
            }
            GtkWidget* l = gtk_label_new("");
            bool numerica = col >= P_IB && col <= P_LMAX && col != P_SECCION && col != P_CURVA;
            gtk_label_set_xalign(GTK_LABEL(l), numerica ? 1.0f : 0.0f);
            if (numerica) gtk_widget_add_css_class(l, "numeric");
            gtk_label_set_ellipsize(GTK_LABEL(l), PANGO_ELLIPSIZE_END);
            gtk_list_item_set_child(GTK_LIST_ITEM(o), l);
        }), GINT_TO_POINTER(d.col));
        g_signal_connect(f, "bind", G_CALLBACK(+[](GtkSignalListItemFactory*, GObject* o, gpointer data) {
            int col = GPOINTER_TO_INT(data);
            GtkListItem* li = GTK_LIST_ITEM(o);
            size_t i = size_t(std::atoi(gtk_string_object_get_string(GTK_STRING_OBJECT(gtk_list_item_get_item(li)))));
            if (!g_app || i >= g_app->filasProt.size()) return;
            const FilaProt& fp = g_app->filasProt[i];
            GtkWidget* l = gtk_list_item_get_child(li);
            if (col == P_DIF) {
                GtkWidget* b = gtk_widget_get_first_child(l);
                GtkWidget* t = gtk_widget_get_next_sibling(b);
                g_object_set_data(G_OBJECT(b), "fila", GINT_TO_POINTER(int(i) + 1));
                adw_button_content_set_label(ADW_BUTTON_CONTENT(gtk_button_get_child(GTK_BUTTON(b))), fp.col[P_DIF].c_str());
                gtk_widget_set_tooltip_text(b, "Diferencial del cuadro que protege esta línea");
                gtk_label_set_text(GTK_LABEL(t), fp.col[P_DIF].c_str());
                gtk_widget_set_tooltip_text(t, fp.col[P_DIF].empty() ? nullptr : fp.col[P_DIF].c_str());
                gtk_widget_set_visible(b, fp.difEditable);
                gtk_widget_set_visible(t, !fp.difEditable);
                return;
            }
            if (col == P_CURVA) {
                g_object_set_data(G_OBJECT(l), "fila", GINT_TO_POINTER(int(i) + 1));
                adw_button_content_set_label(ADW_BUTTON_CONTENT(gtk_button_get_child(GTK_BUTTON(l))), fp.col[P_CURVA].empty() ? "—" : fp.col[P_CURVA].c_str());
                gtk_widget_set_sensitive(l, !fp.col[P_CURVA].empty());
                gtk_widget_set_tooltip_text(l, fp.col[P_CURVA] == "Regulable"
                    ? "Más de 125 A: interruptor automático con disparo magnético regulable (10·In). Pulsa para elegir fusibles gG."
                    : "Curva del magnetotérmico (o fusible) de la línea");
                return;
            }
            gtk_label_set_text(GTK_LABEL(l), fp.col[size_t(col)].c_str());
            gtk_widget_set_tooltip_text(l, fp.col[size_t(col)].empty() ? nullptr : fp.col[size_t(col)].c_str());
            bool rojo = (fp.error && (col == P_ESTADO || col == P_LINEA)) || (fp.errorPdc && (col == P_PDC || col == P_IKMAXO)) ||
                        (fp.errorDisparo && (col == P_IKMINF || col == P_IA || col == P_LMAX)) || (fp.errorContactos && col == P_CONTACTOS);
            if (rojo) gtk_widget_add_css_class(l, "error"); else gtk_widget_remove_css_class(l, "error");
            if (fp.tipo == Nodo::Cuadro && col <= P_DESC) gtk_widget_add_css_class(l, "heading"); else gtk_widget_remove_css_class(l, "heading");
        }), GINT_TO_POINTER(d.col));
        GtkColumnViewColumn* c = gtk_column_view_column_new(d.titulo, f);
        gtk_column_view_column_set_resizable(c, TRUE);
        gtk_column_view_column_set_fixed_width(c, d.ancho);
        gtk_column_view_append_column(cv, c);
        g_object_unref(c);
    }
    g_signal_connect(cv, "activate", G_CALLBACK(+[](GtkColumnView*, guint pos, gpointer d) {
        abrir_fila_protecciones(static_cast<AppState*>(d), pos);
    }), a);
    GtkWidget* scroll = gtk_scrolled_window_new();
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scroll), a->tablaProt);
    gtk_widget_set_vexpand(scroll, TRUE);

    a->gridEmb = gtk_grid_new();
    gtk_grid_set_column_spacing(GTK_GRID(a->gridEmb), 24);
    gtk_grid_set_row_spacing(GTK_GRID(a->gridEmb), 4);
    gtk_widget_set_margin_start(a->gridEmb, 12); gtk_widget_set_margin_end(a->gridEmb, 12);
    gtk_widget_set_margin_top(a->gridEmb, 12); gtk_widget_set_margin_bottom(a->gridEmb, 12);
    GtkWidget* scrollEmb = gtk_scrolled_window_new();
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scrollEmb), a->gridEmb);
    GtkWidget* notaEmb = gtk_label_new("Como en CIEBT: σmax = Ipcc²·L² / (60·d·Wy·n) ≤ 1200 kg/cm² (cobre), Ical ≤ Iadm (DIN 43671, "
                                       "pletinas pintadas o desnudas) e Icccs = 164·S·n / (1000·√tcc) ≥ Ipcc, con la Ipcc en el embarrado.");
    gtk_label_set_wrap(GTK_LABEL(notaEmb), TRUE);
    gtk_label_set_xalign(GTK_LABEL(notaEmb), 0.0f);
    gtk_widget_add_css_class(notaEmb, "dim-label");
    gtk_widget_add_css_class(notaEmb, "caption");
    gtk_widget_set_margin_start(notaEmb, 12); gtk_widget_set_margin_end(notaEmb, 12); gtk_widget_set_margin_bottom(notaEmb, 8);
    GtkWidget* pEmb = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_widget_set_vexpand(scrollEmb, TRUE);
    gtk_box_append(GTK_BOX(pEmb), scrollEmb);
    gtk_box_append(GTK_BOX(pEmb), notaEmb);

    GtkWidget* pila = gtk_stack_new();
    GtkWidget* pLineas = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_box_append(GTK_BOX(pLineas), scroll);
    gtk_stack_add_titled(GTK_STACK(pila), pLineas, "lineas", "Líneas");
    {
        a->gridDif = gtk_grid_new();
        gtk_grid_set_column_spacing(GTK_GRID(a->gridDif), 24);
        gtk_grid_set_row_spacing(GTK_GRID(a->gridDif), 4);
        gtk_widget_set_margin_start(a->gridDif, 12); gtk_widget_set_margin_end(a->gridDif, 12);
        gtk_widget_set_margin_top(a->gridDif, 12); gtk_widget_set_margin_bottom(a->gridDif, 12);
        GtkWidget* sc = gtk_scrolled_window_new();
        gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(sc), a->gridDif);
        gtk_widget_set_vexpand(sc, TRUE);
        GtkWidget* n = gtk_label_new("Cada diferencial está en un cuadro y protege un grupo de las líneas que salen de él (también desde la "
                                     "columna «Diferencial» de las líneas). Protege también todo lo que cuelga de los subcuadros que protege. "
                                     "TT: Ra·IΔn ≤ UL. Selectividad: el de aguas arriba, tipo S y con IΔn ≥ 3 veces la del de aguas abajo.");
        gtk_label_set_wrap(GTK_LABEL(n), TRUE);
        gtk_label_set_xalign(GTK_LABEL(n), 0.0f);
        gtk_widget_add_css_class(n, "dim-label");
        gtk_widget_add_css_class(n, "caption");
        gtk_widget_set_margin_start(n, 12); gtk_widget_set_margin_end(n, 12); gtk_widget_set_margin_bottom(n, 8);
        GtkWidget* pDif = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
        gtk_box_append(GTK_BOX(pDif), sc);
        gtk_box_append(GTK_BOX(pDif), n);
        gtk_stack_add_titled(GTK_STACK(pila), pDif, "diferenciales", "Diferenciales");
    }
    gtk_stack_add_titled(GTK_STACK(pila), pEmb, "embarrados", "Embarrados");
    gtk_widget_set_vexpand(pila, TRUE);
    GtkWidget* sw = gtk_stack_switcher_new();
    gtk_stack_switcher_set_stack(GTK_STACK_SWITCHER(sw), GTK_STACK(pila));
    gtk_widget_set_halign(sw, GTK_ALIGN_START);
    gtk_widget_set_margin_start(sw, 12); gtk_widget_set_margin_bottom(sw, 8);
    gtk_box_append(GTK_BOX(box), sw);
    gtk_box_append(GTK_BOX(box), gtk_separator_new(GTK_ORIENTATION_HORIZONTAL));
    gtk_box_append(GTK_BOX(box), pila);

    GtkWidget* nota = gtk_label_new("Ikmax en el origen (20 °C, c = 1,05) → poder de corte · Ikmin al final (fase-neutro o fase-fase, "
                                    "temperatura final de cortocircuito, c = 0,95) ≥ disparo magnético (B 5·In, C 10·In, D 20·In, "
                                    "regulables 10·In) o fusión en 5 s del fusible. La curva se elige en su columna; si no dispara, se aumenta la sección.");
    gtk_label_set_wrap(GTK_LABEL(nota), TRUE);
    gtk_label_set_xalign(GTK_LABEL(nota), 0.0f);
    gtk_widget_add_css_class(nota, "dim-label");
    gtk_widget_add_css_class(nota, "caption");
    gtk_widget_set_margin_start(nota, 12); gtk_widget_set_margin_end(nota, 12);
    gtk_widget_set_margin_top(nota, 6); gtk_widget_set_margin_bottom(nota, 8);
    gtk_box_append(GTK_BOX(pLineas), nota);
    return box;
}

static void activate(GtkApplication* app, gpointer data);

static void on_application_open(GApplication* app, GFile** files, gint n_files,
                                const gchar* hint, gpointer data) {
    (void)hint;
    AppState* a=(AppState*)data;
    if (a->window == nullptr) activate(GTK_APPLICATION(app),data);
    for (gint i=0;i<n_files;i++) {
        char* path=g_file_get_path(files[i]);
        if (path) {
            open_path(a,path);
            g_free(path);
        }
    }
}

// Logo (res/logo.svg, incrustado al compilar): se registra en el tema de iconos con el identificador de la
// aplicación, para el icono de las ventanas y el diálogo «Acerca de».
static const char* ICONO_APP = "com.apespower.electricaltools";   // identificador de la aplicación

// Tema de iconos propio («ElectricalTools»): los iconos de res/iconos (incrustados al compilar) y el logo se
// escriben en la caché del usuario y se activa este tema para la aplicación. Hereda del tema del
// escritorio, así que cualquier icono que no esté en res/iconos se sigue tomando de él.
static void instalar_logo() {
    namespace fs = std::filesystem;
    fs::path base = fs::u8path(g_get_user_cache_dir()) / "electrical-tools" / "temas";
    fs::path tema = base / "ElectricalTools";
    std::error_code ec;
    fs::create_directories(tema / "scalable" / "actions", ec);
    fs::create_directories(tema / "scalable" / "apps", ec);
    auto escribir = [](const fs::path& f, const char* datos) {
        gchar* actual = nullptr;
        if (!g_file_get_contents(f.u8string().c_str(), &actual, nullptr, nullptr) || std::string(actual) != datos)
            g_file_set_contents(f.u8string().c_str(), datos, -1, nullptr);
        g_free(actual);
    };
    for (const IconoIncrustado& i: ICONOS)
        escribir(tema / "scalable" / "actions" / (std::string(i.nombre) + ".svg"), reinterpret_cast<const char*>(i.datos));
    escribir(tema / "scalable" / "apps" / (std::string(ICONO_APP) + ".svg"), reinterpret_cast<const char*>(LOGO_SVG));

    GtkSettings* ajustes = gtk_settings_get_default();
    gchar* previo = nullptr;
    g_object_get(ajustes, "gtk-icon-theme-name", &previo, nullptr);
    std::string hereda = (previo && g_strcmp0(previo, "ElectricalTools") != 0) ? std::string(previo) + "," : "";
    g_free(previo);
    std::string indice =
        "[Icon Theme]\nName=ElectricalTools\nComment=Iconos de Electrical Tools\nInherits=" + hereda + "Adwaita,hicolor\n"
        "Directories=scalable/actions,scalable/apps\n\n"
        "[scalable/actions]\nSize=16\nMinSize=8\nMaxSize=512\nType=Scalable\nContext=Actions\n\n"
        "[scalable/apps]\nSize=128\nMinSize=16\nMaxSize=512\nType=Scalable\nContext=Applications\n";
    escribir(tema / "index.theme", indice.c_str());

    gtk_icon_theme_add_search_path(gtk_icon_theme_get_for_display(gdk_display_get_default()), base.u8string().c_str());
    g_object_set(ajustes, "gtk-icon-theme-name", "ElectricalTools", nullptr);
    gtk_window_set_default_icon_name(ICONO_APP);
}

static void restaurar_estado(AppState* a, const std::string& estado) {
    try {
        a->proyecto = Proyecto::fromJson(json::parse(estado));
    } catch (const std::exception& e) {
        show_error(a, std::string("No se pudo deshacer:\n") + e.what());
        return;
    }
    a->estadoActual = estado;
    a->restaurando = true;
    a->rutaSeleccionada.clear();
    if (a->diagrama) a->diagrama->seleccionar({});
    a->modificado = true;
    refresh_all(a);
    a->restaurando = false;
}

static void deshacer(AppState* a, bool rehacer) {
    // Con un diálogo abierto no se deshace (podría estar editando algo que desaparece)
    if (adw_application_window_get_visible_dialog(ADW_APPLICATION_WINDOW(a->window))) return;
    auto& origen = rehacer ? a->rehacer : a->deshacer;
    auto& destino = rehacer ? a->deshacer : a->rehacer;
    if (origen.empty()) { show_toast(a->toasts, rehacer ? "No hay nada que rehacer" : "No hay nada que deshacer"); return; }
    destino.push_back(a->estadoActual);
    std::string estado = origen.back();
    origen.pop_back();
    restaurar_estado(a, estado);
    show_toast(a->toasts, rehacer ? "Rehecho" : "Deshecho (Ctrl+Mayús+Z para rehacer)");
}

static void on_exportar(AppState* a, int formato) {
    if (formato == 0) on_export_excel(nullptr, a);
    else if (a->diagrama) a->diagrama->dialogoExportar(formato - 1);
}

static void on_acerca_de(GtkWidget*, gpointer data) {
    AppState* a = static_cast<AppState*>(data);
    AdwDialog* d = adw_about_dialog_new();
    AdwAboutDialog* ad = ADW_ABOUT_DIALOG(d);
    adw_about_dialog_set_application_icon(ad, ICONO_APP);
    adw_about_dialog_set_application_name(ad, "Electrical Tools");
    adw_about_dialog_set_developer_name(ad, "Advanced Power and Electrical Systems");
    adw_about_dialog_set_website(ad, "https://github.com/APES-Power/electrical-tools");
    adw_about_dialog_set_issue_url(ad, "https://github.com/APES-Power/electrical-tools/issues");
    adw_about_dialog_add_link(ad, "Código fuente (GitHub)", "https://github.com/APES-Power/electrical-tools");
    adw_about_dialog_set_comments(ad, "Lista de cargas eléctricas de baja tensión, arquitectura de cuadros y fuentes, "
                                      "y exportación a Excel, SVG, DXF y DWG.");
    adw_about_dialog_set_version(ad, "1.0");
    adw_dialog_present(d, a->window);
}

static void activate(GtkApplication* app, gpointer data) {
    AppState* a=(AppState*)data;
    a->app=app;
    g_app=a;
    instalar_logo();
    // Editores de las celdas de la lista: sin marco extra ni altura mínima, para que la fila no cambie de tamaño
    GtkCssProvider* css = gtk_css_provider_new();
    gtk_css_provider_load_from_string(css,
        "entry.celda-editor { min-height: 0; margin: 0; padding: 0 3px; }"
        "dropdown.celda-editor > button { min-height: 0; margin: 0; padding: 0 3px; }"
        "dropdown.celda-editor > button > box { border-spacing: 2px; }"
        // Lista de cuadros y cargas: texto de las filas de cuadro en el color de resalte, valores calculados en gris
        "columnview.lista-cargas cell.celda-cuadro label, columnview.lista-cargas cell.celda-cuadro image { color: var(--accent-color); }"
        "columnview.lista-cargas row:selected cell.celda-cuadro label, columnview.lista-cargas row:selected cell.celda-cuadro image { color: inherit; }"
        "columnview.lista-cargas cell.celda-calculada { background-color: color-mix(in srgb, currentColor 7%, transparent); }"
        "columnview.lista-cargas cell.celda-calculada label { opacity: 0.6; }"
        "columnview.lista-cargas row:selected cell.celda-calculada { background-color: transparent; }"
        // Espacio bajo la última fila: la barra de desplazamiento horizontal no la tapa
        "columnview.lista-cargas > listview { padding-bottom: 36px; }"
        "columnview.lista-cargas cell.celda-error { background-color: color-mix(in srgb, var(--error-bg-color) 25%, transparent); }"
        "columnview.lista-cargas cell.celda-cuadro.celda-error label { color: var(--error-color); font-weight: bold; }"
        // Nombre del fichero en la barra de título y punto de «sin guardar»
        ".punto-sin-guardar { color: var(--accent-color); font-size: 1.3em; }");
    gtk_style_context_add_provider_for_display(gdk_display_get_default(), GTK_STYLE_PROVIDER(css),
                                               GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
    g_object_unref(css);

    a->window=adw_application_window_new(app);
    gtk_window_set_title(GTK_WINDOW(a->window),"Electrical Tools");
    gtk_window_set_default_size(GTK_WINDOW(a->window),1280,760);

    AdwToolbarView* toolbar=ADW_TOOLBAR_VIEW(adw_toolbar_view_new());
    AdwHeaderBar* header=ADW_HEADER_BAR(adw_header_bar_new());
    adw_application_window_set_content(ADW_APPLICATION_WINDOW(a->window),GTK_WIDGET(toolbar));
    adw_toolbar_view_add_top_bar(toolbar,GTK_WIDGET(header));

    GtkWidget* newButton=gtk_button_new_from_icon_name("document-new-symbolic");
    gtk_widget_set_tooltip_text(newButton,"Nuevo proyecto");
    g_signal_connect(newButton,"clicked",G_CALLBACK(on_new),a);
    adw_header_bar_pack_start(header,newButton);

    GtkWidget* openButton=gtk_button_new_from_icon_name("document-open-symbolic");
    gtk_widget_set_tooltip_text(openButton,"Abrir");
    g_signal_connect(openButton,"clicked",G_CALLBACK(on_open),a);
    adw_header_bar_pack_start(header,openButton);

    GtkWidget* saveButton=gtk_button_new_from_icon_name("disquete-symbolic");
    gtk_widget_set_tooltip_text(saveButton,"Guardar (Ctrl+S)");
    g_signal_connect(saveButton,"clicked",G_CALLBACK(on_save),a);
    adw_header_bar_pack_start(header,saveButton);

    // Nombre del fichero abierto y un punto si tiene cambios sin guardar
    GtkWidget* cajaArchivo=gtk_box_new(GTK_ORIENTATION_HORIZONTAL,6);
    gtk_widget_set_margin_start(cajaArchivo,6);
    a->nombreArchivo=gtk_label_new("");
    gtk_label_set_ellipsize(GTK_LABEL(a->nombreArchivo),PANGO_ELLIPSIZE_MIDDLE);
    gtk_label_set_max_width_chars(GTK_LABEL(a->nombreArchivo),28);
    gtk_widget_add_css_class(a->nombreArchivo,"heading");
    a->puntoSinGuardar=gtk_label_new("●");
    gtk_widget_add_css_class(a->puntoSinGuardar,"punto-sin-guardar");
    gtk_widget_set_tooltip_text(a->puntoSinGuardar,"Cambios sin guardar");
    gtk_widget_set_visible(a->puntoSinGuardar,FALSE);
    gtk_box_append(GTK_BOX(cajaArchivo),a->nombreArchivo);
    gtk_box_append(GTK_BOX(cajaArchivo),a->puntoSinGuardar);
    adw_header_bar_pack_start(header,cajaArchivo);

    GtkWidget* aboutButton=gtk_button_new_from_icon_name("help-about-symbolic");
    gtk_widget_set_tooltip_text(aboutButton,"Acerca de Electrical Tools");
    g_signal_connect(aboutButton,"clicked",G_CALLBACK(on_acerca_de),a);
    adw_header_bar_pack_end(header,aboutButton);


    // Un único botón «Exportar»: lista de cargas (Excel) y arquitectura (SVG, DXF, DWG)
    GtkWidget* exportButton=gtk_menu_button_new();
    gtk_menu_button_set_icon_name(GTK_MENU_BUTTON(exportButton),"document-save-as-symbolic");
    gtk_widget_set_tooltip_text(exportButton,"Exportar");
    GtkWidget* pop=gtk_popover_new();
    GtkWidget* cajaExp=gtk_box_new(GTK_ORIENTATION_VERTICAL,2);
    const char* opciones[4]={"Lista de cargas (Excel)…","Arquitectura eléctrica (SVG)…","Arquitectura eléctrica (DXF)…","Arquitectura eléctrica (DWG)…"};
    const char* iconos[4]={"x-office-spreadsheet-symbolic","image-x-generic-symbolic","x-office-drawing-symbolic","x-office-drawing-symbolic"};
    for(int f=0;f<4;f++){
        GtkWidget* b=boton_con_icono(iconos[f],opciones[f]);
        gtk_widget_add_css_class(b,"flat");
        gtk_widget_set_halign(gtk_button_get_child(GTK_BUTTON(b)),GTK_ALIGN_START);
        conectar_clic(b,[a,f,pop]{ gtk_popover_popdown(GTK_POPOVER(pop)); on_exportar(a,f); });
        gtk_box_append(GTK_BOX(cajaExp),b);
    }
    gtk_popover_set_child(GTK_POPOVER(pop),cajaExp);
    gtk_menu_button_set_popover(GTK_MENU_BUTTON(exportButton),pop);
    adw_header_bar_pack_end(header,exportButton);

    // Deshacer / rehacer
    GtkEventController* atajos=gtk_shortcut_controller_new();
    struct Atajo{const char* teclas; bool rehacer;};
    for(const Atajo& t:{Atajo{"<Control>z",false},Atajo{"<Control><Shift>z",true},Atajo{"<Control>y",true}}){
        GtkShortcutAction* acc=gtk_callback_action_new(+[](GtkWidget*,GVariant*,gpointer d)->gboolean{
            auto* p=static_cast<std::pair<AppState*,bool>*>(d); deshacer(p->first,p->second); return TRUE; },
            new std::pair<AppState*,bool>(a,t.rehacer),[](gpointer d){ delete static_cast<std::pair<AppState*,bool>*>(d); });
        gtk_shortcut_controller_add_shortcut(GTK_SHORTCUT_CONTROLLER(atajos),gtk_shortcut_new(gtk_shortcut_trigger_parse_string(t.teclas),acc));
    }
    // Guardar
    gtk_shortcut_controller_add_shortcut(GTK_SHORTCUT_CONTROLLER(atajos),gtk_shortcut_new(gtk_shortcut_trigger_parse_string("<Control>s"),
        gtk_callback_action_new(+[](GtkWidget*,GVariant*,gpointer d)->gboolean{
            AppState* a=static_cast<AppState*>(d);
            if(adw_application_window_get_visible_dialog(ADW_APPLICATION_WINDOW(a->window))) return FALSE;   // con un diálogo abierto, no
            on_save(nullptr,a); return TRUE; },a,nullptr)));
    gtk_widget_add_controller(a->window,atajos);

    AdwViewStack* stack=ADW_VIEW_STACK(adw_view_stack_new());

    AdwViewStackPage* generalStackPage=adw_view_stack_add_titled(stack,construir_general(a),"general","Datos generales");
    adw_view_stack_page_set_icon_name(generalStackPage,"preferences-system-symbolic");

    a->diagrama=new DiagramaCuadros(&a->proyecto, callbacks_diagrama(a));
    AdwViewStackPage* diagStackPage=adw_view_stack_add_titled(stack,a->diagrama->widget(),"arquitectura","Arquitectura eléctrica");
    adw_view_stack_page_set_icon_name(diagStackPage,"network-wired-symbolic");

    AdwViewStackPage* cuadrosStackPage=adw_view_stack_add_titled(stack,construir_cuadros(a),"cuadros","Cuadros y cargas");
    adw_view_stack_page_set_icon_name(cuadrosStackPage,"view-list-symbolic");

    AdwViewStackPage* canalStackPage=adw_view_stack_add_titled(stack,construir_canalizaciones(a),"canalizaciones","Canalizaciones");
    adw_view_stack_page_set_icon_name(canalStackPage,"halign-start-symbolic");

    AdwViewStackPage* protStackPage=adw_view_stack_add_titled(stack,construir_protecciones(a),"protecciones","Protecciones");
    adw_view_stack_page_set_icon_name(protStackPage,"thunderbolt-symbolic");

    AdwViewStackPage* uniStackPage=adw_view_stack_add_titled(stack,construir_unifilar(a),"unifilar","Esquema unifilar");
    adw_view_stack_page_set_icon_name(uniStackPage,"x-office-drawing-symbolic");

    AdwViewSwitcher* switcher=ADW_VIEW_SWITCHER(adw_view_switcher_new());
    adw_view_switcher_set_stack(switcher,stack);
    adw_view_switcher_set_policy(switcher,ADW_VIEW_SWITCHER_POLICY_WIDE);
    adw_header_bar_set_title_widget(header,GTK_WIDGET(switcher));

    a->toasts=ADW_TOAST_OVERLAY(adw_toast_overlay_new());
    adw_toast_overlay_set_child(a->toasts,GTK_WIDGET(stack));
    adw_toolbar_view_set_content(toolbar,GTK_WIDGET(a->toasts));

    refresh_all(a);
    if (!a->rutaInicial.empty()) open_path(a,a->rutaInicial);
    gtk_window_present(GTK_WINDOW(a->window));
}

int main(int argc,char**argv){
    AppState state;
    GtkApplication* app=GTK_APPLICATION(adw_application_new(
        ICONO_APP,G_APPLICATION_HANDLES_OPEN));
    g_set_application_name("Electrical Tools");
    g_signal_connect(app,"activate",G_CALLBACK(activate),&state);
    g_signal_connect(app,"open",G_CALLBACK(on_application_open),&state);
    int status=g_application_run(G_APPLICATION(app),argc,argv);
    g_object_unref(app);return status;
}

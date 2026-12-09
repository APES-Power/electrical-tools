# Electrical Tools

**Lista de cargas, cálculo de líneas y protecciones y esquemas de instalaciones eléctricas de baja tensión.**

Electrical Tools es una aplicación de escritorio para Windows y Linux que permite definir la arquitectura eléctrica
de una instalación (transformadores, cuadros, cargas, grupos electrógenos, SAI, fotovoltaica y baterías de
condensadores) y obtener a partir de ella la lista de cargas, las secciones de las líneas, las canalizaciones, las
protecciones y el esquema unifilar de cada cuadro, todo exportable a Excel, SVG, DXF y DWG.

Desarrollado por **Advanced Power and Electrical Systems** · Licencia [GPL-2.0](LICENSE) ·
[Código fuente](https://github.com/APES-Power/electrical-tools) · [Incidencias](https://github.com/APES-Power/electrical-tools/issues)

---

## Instalación

### Windows (10 y 11, 64 bits)

1. Descarga `ElectricalTools-<versión>.msi` de la página de
   [versiones publicadas](https://github.com/APES-Power/electrical-tools/releases).
2. Ábrelo. **No necesita permisos de administrador**: se instala para el usuario actual en
   `%LOCALAPPDATA%\Programs\Electrical Tools`, con accesos directos en el menú Inicio y en el escritorio.

El instalador no está firmado digitalmente: si Windows SmartScreen lo bloquea, pulsa «Más información → Ejecutar de
todas formas». Las versiones nuevas se instalan encima de la anterior y la sustituyen. Se desinstala desde
«Configuración → Aplicaciones → Aplicaciones instaladas».

### Linux (Flatpak)

Descarga `ElectricalTools.flatpak` de las [versiones publicadas](https://github.com/APES-Power/electrical-tools/releases) e
instálalo (necesita [Flatpak](https://flatpak.org/setup/) con el repositorio Flathub configurado):

```sh
flatpak install --user ElectricalTools.flatpak
flatpak run com.apespower.electricaltools
```

Después aparece en el menú de aplicaciones.

---

## Funciones

### Datos generales
- Esquema de conexión a tierra (TT, TN-S, TN-C, TN-C-S, IT), resistencia de tierra y tensión de contacto límite.
- Zonas, transformadores (también en paralelo), grupos electrógenos, SAI e instalaciones fotovoltaicas.
- Tipos de carga editables (cos φ, rendimiento, sección mínima) y TAG automáticos `<zona>-<tipo>-<nº>`.
- Límites de caída de tensión y potencia de cortocircuito de la red.

### Arquitectura eléctrica
- Editor gráfico al estilo draw.io: cuadros, transformadores, grupos, SAI, fotovoltaica y baterías de condensadores,
  unidos con flechas que definen la alimentación normal y la de emergencia.
- Creación de subcuadros y conexiones arrastrando, ajuste a guías, redimensionado, trazado manual de las flechas,
  organización automática y zoom.
- Exportación del diagrama a SVG, DXF y DWG.

### Cuadros y cargas
- Árbol de cuadros, subcuadros y cargas con P instalada, factores Ku, Ks y Ke, P/Q/S demandadas, cos φ, equipo de
  emergencia, longitud y avisos.
- Dimensionado automático de la batería de condensadores, de los grupos electrógenos y de los SAI.
- Exportación de la lista de cargas a Excel (hojas de cargas, cuadros, emergencia y avisos).

### Líneas y canalizaciones
- Sección de cada línea por calentamiento (UNE-HD 60364-5-52) y por caída de tensión acumulada desde el origen.
- Cable definido por sus propiedades (tensión, conductor, aislamiento, AS / AS+, apantallado, armado), con la
  designación UNE y la clase CPR deducidas.
- Bandejas y canalizaciones enterradas: dimensionado, factores de agrupamiento y sección transversal dibujada,
  exportable a DXF y DWG.

### Protecciones
- Calibre, poder de corte y comprobación de disparo de cada línea, con la curva (B, C, D o fusible gG) elegida por el
  usuario; si una protección no dispara, se aumenta la sección automáticamente.
- Cortocircuito máximo y mínimo según UNE-EN 60909 y cálculo de embarrados como en CIEBT.
- Interruptores diferenciales por cuadro, comunes a varias líneas, con sensibilidad normalizada o personalizada,
  clase, superinmunizados y selectivos (tipo S), y comprobación de la selectividad.
- Protección contra contactos indirectos (ITC-BT-24) según el esquema de tierra: diferencial en TT y longitud máxima
  por magnetotérmico en TN e IT.
- La columna «Estado» indica qué falla en cada línea, y lo que no se puede corregir automáticamente se avisa en una
  ventana.

### Esquema unifilar
- Un esquema por cuadro: alimentación (transformador, grupo electrógeno con conmutación, SAI o cuadro aguas arriba),
  interruptor general, embarrado, diferenciales comunes con su sub-barra, protecciones, líneas y receptores.
- Exportación de todos los esquemas a DXF y DWG.

### General
- Proyectos en formato `.list` (JSON), compatibles con los de versiones anteriores.
- Deshacer y rehacer (**Ctrl+Z** / **Ctrl+Mayús+Z**) en todo el proyecto.
- **DWG**: se genera convirtiendo el DXF con [ODA File Converter](https://www.opendesign.com/guestfiles/oda_file_converter)
  o con `dxf2dwg` de LibreDWG, si están instalados y en el PATH. Si no, se guarda el DXF, que AutoCAD y el resto de
  programas de CAD abren directamente. (En la versión Flatpak no hay acceso a los conversores del sistema.)

---

## Compilar desde el código fuente

### Linux

Dependencias (Debian / Ubuntu):

```sh
sudo apt install build-essential cmake pkg-config libgtk-4-dev libadwaita-1-dev nlohmann-json3-dev
```

```sh
cmake -S . -B build
cmake --build build -j
./build/electrical-tools ejemplo.list
cmake --install build --prefix ~/.local    # opcional: instala el ejecutable, el icono y el lanzador
```

### Paquetes de distribución

Los scripts de `scripts/` generan los paquetes de una versión; los dos se ejecutan en Linux:

| Script | Resultado |
|---|---|
| `scripts/crear-msi.sh [versión]` | `build-msi/ElectricalTools-<versión>.msi`: instalador de Windows, compilado en cruzado con MinGW-w64 y las bibliotecas de MSYS2 (se descargan solas en `~/.cache/electrical-tools-windows`). Sin versión, se usa una a partir de la fecha. |
| `scripts/crear-flatpak.sh [--paquete]` | Compila e instala el Flatpak para el usuario actual; con `--paquete`, además `build-flatpak/ElectricalTools.flatpak`. |

Los dos instalan con `apt` / Flathub las herramientas que falten la primera vez.

### Estructura

| Ruta | Contenido |
|---|---|
| `src/main.cpp` | Interfaz (GTK 4 + libadwaita) |
| `src/model.*` | Modelo del proyecto, cálculo de potencias y formato `.list` |
| `src/secciones.*`, `src/canalizaciones.*`, `src/protecciones.*` | Cálculo de líneas, canalizaciones, cortocircuito y protecciones |
| `src/diagrama.*` | Editor de la arquitectura eléctrica |
| `src/dibujo.*`, `src/unifilar.*` | Dibujo vectorial (pantalla, DXF, DWG) y esquemas unifilares |
| `src/excel.*` | Exportación a `.xlsx` (sin dependencias externas) |
| `res/` | Logo, iconos (se incrustan en el ejecutable al compilar) y lanzador de Linux |
| `scripts/` | Generación de los paquetes de Windows y Linux |
| `obs/` | Versiones anteriores (Python y prototipo en C), archivadas |

---

## Licencia

Electrical Tools es software libre, distribuido bajo la [Licencia Pública General de GNU, versión 2](LICENSE).
Algunos iconos proceden de Adwaita y del kit de Icon Library (CC0).

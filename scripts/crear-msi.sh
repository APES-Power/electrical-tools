#!/usr/bin/env bash
# Genera desde Linux el instalador de Windows (.msi) de Electrical Tools, compilando en cruzado.
#
#     ./scripts/crear-msi.sh            # versión automática a partir de la fecha (AA.MM.nnnnn)
#     ./scripts/crear-msi.sh 1.2.0      # versión indicada (mayor.menor.compilación; ≤ 255.255.65535)
#
# - Compilador: MinGW-w64 UCRT de Debian/Ubuntu (g++-mingw-w64-ucrt64).
# - Bibliotecas de Windows (GTK4, libadwaita…): paquetes ya compilados de MSYS2, descargados en
#   ~/.cache/electrical-tools-windows (las siguientes veces sólo se descarga lo que haya cambiado).
# - Instalador: wixl (msitools).
# Resultado: build-msi/ElectricalTools-<versión>.msi. Instala en «Archivos de programa\Electrical Tools», con
# accesos directos en el menú Inicio y el escritorio; una versión más nueva sustituye a la anterior.
set -euo pipefail

RAIZ_FUENTE="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
SALIDA="$RAIZ_FUENTE/build-msi"
CACHE="${XDG_CACHE_HOME:-$HOME/.cache}/electrical-tools-windows"
SYS="$CACHE/sysroot/ucrt64"
HOST=x86_64-w64-mingw32ucrt

if [[ $# -ge 1 ]]; then
    VERSION="$1"
else   # AA.MM.minutos desde el inicio del mes: siempre creciente, así cada instalador sustituye al anterior
    VERSION="$(( 10#$(date +%y) )).$(( 10#$(date +%m) )).$(( (10#$(date +%d) - 1) * 1440 + 10#$(date +%H) * 60 + 10#$(date +%M) ))"
fi
[[ "$VERSION" =~ ^[0-9]+\.[0-9]+\.[0-9]+$ ]] || { echo "Versión no válida: $VERSION (formato mayor.menor.compilación)" >&2; exit 1; }

echo "==> Herramientas"
declare -A PAQUETE=(
    [$HOST-g++]=g++-mingw-w64-ucrt64 [$HOST-objdump]=binutils-mingw-w64-ucrt64 [$HOST-windres]=binutils-mingw-w64-ucrt64
    [cmake]=cmake [make]=make [pkg-config]=pkgconf [python3]=python3 [zstd]=zstd [glib-compile-schemas]=libglib2.0-bin
    [rsvg-convert]=librsvg2-bin [wixl]=wixl [wixl-heat]=wixl
)
faltan=()
for c in "${!PAQUETE[@]}"; do command -v "$c" >/dev/null || faltan+=("${PAQUETE[$c]}"); done
if [[ ${#faltan[@]} -gt 0 ]]; then
    mapfile -t faltan < <(printf '%s\n' "${faltan[@]}" | sort -u)
    echo "    se instalan: ${faltan[*]}"
    sudo apt-get install -y "${faltan[@]}"
fi

echo "==> Bibliotecas de Windows (MSYS2 UCRT64)"
python3 "$RAIZ_FUENTE/scripts/msys2_sysroot.py" "$CACHE" gtk4 libadwaita adwaita-icon-theme librsvg nlohmann-json

echo "==> Icono"
COMP="$CACHE/compilacion"   # sin espacios en la ruta (el icono se pasa en las opciones del enlazador)
mkdir -p "$COMP" "$SALIDA"
ICONO="$COMP/electrical-tools.ico"
tmp="$(mktemp -d)"
for s in 16 24 32 48 64 128 256; do rsvg-convert -w $s -h $s "$RAIZ_FUENTE/res/logo.svg" -o "$tmp/$s.png"; done
python3 - "$ICONO" "$tmp"/{16,24,32,48,64,128,256}.png <<'PY'
import struct, sys   # ICO con las imágenes en PNG (Windows Vista y posteriores)
salida, pngs = sys.argv[1], [open(p, "rb").read() for p in sys.argv[2:]]
cab = struct.pack("<HHH", 0, 1, len(pngs))
dirs, datos, off = b"", b"", 6 + 16 * len(pngs)
for d in pngs:
    w, h = struct.unpack(">II", d[16:24])
    dirs += struct.pack("<BBBBHHII", w % 256, h % 256, 0, 0, 1, 32, len(d), off + len(datos))
    datos += d
open(salida, "wb").write(cab + dirs + datos)
PY
rm -rf "$tmp"
# Recurso con el icono del ejecutable (el que muestra el Explorador)
printf '1 ICON "%s"\n' "$ICONO" > "$COMP/icono.rc"
$HOST-windres "$COMP/icono.rc" -O coff -o "$COMP/icono.o"

echo "==> Compilación"
cat > "$COMP/toolchain.cmake" <<EOF
set(CMAKE_SYSTEM_NAME Windows)
set(CMAKE_SYSTEM_PROCESSOR x86_64)
set(CMAKE_C_COMPILER $HOST-gcc)
set(CMAKE_CXX_COMPILER $HOST-g++)
set(CMAKE_RC_COMPILER $HOST-windres)
set(CMAKE_FIND_ROOT_PATH "$SYS")
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE ONLY)
EOF
export PKG_CONFIG_LIBDIR="$SYS/lib/pkgconfig:$SYS/share/pkgconfig" PKG_CONFIG_SYSROOT_DIR="$(dirname "$SYS")"
unset PKG_CONFIG_PATH
# -mwindows: aplicación gráfica (sin consola); libstdc++ y libgcc estáticas (no se mezclan con las de MSYS2)
cmake -S "$RAIZ_FUENTE" -B "$COMP/obj" -DCMAKE_TOOLCHAIN_FILE="$COMP/toolchain.cmake" -DCMAKE_BUILD_TYPE=Release \
      -DCMAKE_EXE_LINKER_FLAGS="-mwindows -static-libgcc -static-libstdc++ $COMP/icono.o" >/dev/null
cmake --build "$COMP/obj" -j"$(nproc)"

echo "==> Archivos del programa"
R="$SALIDA/raiz"          # se instala tal cual en la carpeta del programa (estructura bin/ lib/ share/ de GTK)
rm -rf "$R"
mkdir -p "$R/bin" "$R/lib/gdk-pixbuf-2.0/2.10.0/loaders" "$R/share/glib-2.0/schemas" "$R/share/icons"
cp "$COMP/obj/electrical-tools.exe" "$R/bin/"
$HOST-strip "$R/bin/electrical-tools.exe"
# Ayudantes de g_spawn (para lanzar el conversor a DWG) y cargador de imágenes SVG (GTK abre PNG y JPEG por sí
# mismo; el SVG lo necesitan los iconos y el logo)
cp "$SYS/bin/gspawn-win64-helper.exe" "$SYS/bin/gspawn-win64-helper-console.exe" "$R/bin/"
cp "$SYS/lib/gdk-pixbuf-2.0/2.10.0/loaders/pixbufloader_svg.dll" "$R/lib/gdk-pixbuf-2.0/2.10.0/loaders/"
# Su caché, con la ruta relativa a la carpeta del programa (así la busca gdk-pixbuf en Windows)
cat > "$R/lib/gdk-pixbuf-2.0/2.10.0/loaders.cache" <<'EOF'
"lib\\gdk-pixbuf-2.0\\2.10.0\\loaders\\pixbufloader_svg.dll"
"svg" 6 "gdk-pixbuf" "Scalable Vector Graphics" "LGPL"
"image/svg+xml" "image/svg" "image/svg-xml" "image/vnd.adobe.svg+xml" "text/xml-svg" "image/svg+xml-compressed" ""
"svg" "svgz" "svg.gz" ""
" <svg" "*    " 100
" <!DOCTYPE svg" "*             " 100

EOF
# Esquemas de GSettings (sin ellos fallan los diálogos de archivo), compilados aquí
cp "$SYS/share/glib-2.0/schemas/"*.xml "$R/share/glib-2.0/schemas/"
glib-compile-schemas "$R/share/glib-2.0/schemas"
# Iconos
cp -r "$SYS/share/icons/Adwaita" "$SYS/share/icons/hicolor" "$R/share/icons/"
# Traducciones al español de GTK, libadwaita y GLib
mkdir -p "$R/share/locale/es/LC_MESSAGES"
for mo in gtk40 libadwaita glib20 gdk-pixbuf; do
    f="$SYS/share/locale/es/LC_MESSAGES/$mo.mo"
    [[ -f "$f" ]] && cp "$f" "$R/share/locale/es/LC_MESSAGES/"
done
# DLL: las que importan el ejecutable, los ayudantes y los cargadores, recursivamente (las de Windows no están
# en MSYS2 y se quedan fuera)
declare -A VISTA=()
pendientes=("$R/bin/"*.exe "$R/lib/gdk-pixbuf-2.0/2.10.0/loaders/"*.dll)
while [[ ${#pendientes[@]} -gt 0 ]]; do
    b="${pendientes[0]}"; pendientes=("${pendientes[@]:1}")
    while read -r dll; do
        clave="${dll,,}"
        [[ -n "${VISTA[$clave]:-}" ]] && continue
        VISTA[$clave]=1
        origen="$(find "$SYS/bin" -maxdepth 1 -iname "$dll" -print -quit)"
        [[ -z "$origen" ]] && continue
        cp "$origen" "$R/bin/"
        pendientes+=("$R/bin/$(basename "$origen")")
    done < <($HOST-objdump -p "$b" | sed -n 's/^\s*DLL Name: //p')
done
echo "    $(find "$R" -type f | wc -l) archivos, $(du -sh "$R" | cut -f1)"

echo "==> Instalador $VERSION"
cd "$SALIDA"
# Todos los archivos salvo el ejecutable (que se declara aparte para los accesos directos)
(cd "$R" && find . -type f ! -path './bin/electrical-tools.exe' | sed 's|^\./|raiz/|' | sort) |
    wixl-heat -p raiz/ --directory-ref INSTALLDIR --component-group CG.Archivos --var var.Raiz > archivos.wxs
cp "$RAIZ_FUENTE/scripts/electrical-tools.wxs" principal.wxs
MSI="ElectricalTools-$VERSION.msi"
rm -f ElectricalTools-*.msi
wixl -a x64 -D Version="$VERSION" -D Raiz=raiz -D Icono="$ICONO" -o "$MSI" principal.wxs archivos.wxs
echo "==> Listo: $SALIDA/$MSI"
echo "    Cópialo al PC con Windows y ábrelo para instalar."

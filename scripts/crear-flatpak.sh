#!/usr/bin/env bash
# Compila Electrical Tools como Flatpak y lo instala para el usuario actual.
#
#     ./scripts/crear-flatpak.sh            # compila e instala (luego: menú de aplicaciones o
#                                           #   flatpak run com.apespower.electricaltools)
#     ./scripts/crear-flatpak.sh --paquete  # además crea build-flatpak/ElectricalTools.flatpak para instalarlo
#                                           #   en otro equipo:  flatpak install --user ElectricalTools.flatpak
#
# Necesita flatpak y conexión a internet la primera vez (runtime de GNOME y nlohmann/json, desde Flathub).
set -euo pipefail

APP=com.apespower.electricaltools
RAIZ_FUENTE="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
MANIFIESTO="$RAIZ_FUENTE/scripts/$APP.yml"
SALIDA="$RAIZ_FUENTE/build-flatpak"   # el paquete .flatpak
# Directorios de trabajo fuera del proyecto: flatpak-builder necesita un sistema de archivos con enlaces
# simbólicos (no valen NTFS, exFAT…)
TRABAJO="${XDG_CACHE_HOME:-$HOME/.cache}/electrical-tools-flatpak"
RUNTIME_VERSION="$(sed -n "s/^runtime-version: *'\{0,1\}\([^']*\)'\{0,1\}/\1/p" "$MANIFIESTO")"

PAQUETE=0
for a in "$@"; do
    case "$a" in
        --paquete) PAQUETE=1 ;;
        *) echo "Opción desconocida: $a" >&2; exit 1 ;;
    esac
done

command -v flatpak >/dev/null || { echo "Instala flatpak primero (p. ej. sudo apt install flatpak)." >&2; exit 1; }

echo "==> Flathub, runtime y SDK de GNOME $RUNTIME_VERSION"
flatpak remote-add --user --if-not-exists flathub https://dl.flathub.org/repo/flathub.flatpakrepo
for r in org.gnome.Platform org.gnome.Sdk; do
    flatpak info "$r//$RUNTIME_VERSION" >/dev/null 2>&1 || flatpak install --user -y --noninteractive flathub "$r//$RUNTIME_VERSION"
done

# flatpak-builder: el del sistema o, si no está, el de Flathub
if command -v flatpak-builder >/dev/null; then
    BUILDER=(flatpak-builder)
else
    flatpak info org.flatpak.Builder >/dev/null 2>&1 || flatpak install --user -y --noninteractive flathub org.flatpak.Builder
    BUILDER=(flatpak run org.flatpak.Builder)
fi

echo "==> Compilación e instalación"
mkdir -p "$TRABAJO"
"${BUILDER[@]}" --user --install --force-clean --install-deps-from=flathub \
    --state-dir="$TRABAJO/estado" --repo="$TRABAJO/repo" "$TRABAJO/app" "$MANIFIESTO"

if [[ $PAQUETE == 1 ]]; then
    echo "==> Paquete"
    mkdir -p "$SALIDA"
    flatpak build-bundle --runtime-repo=https://dl.flathub.org/repo/flathub.flatpakrepo \
        "$TRABAJO/repo" "$SALIDA/ElectricalTools.flatpak" "$APP"
    echo "    $SALIDA/ElectricalTools.flatpak"
fi

echo "==> Listo. Ábrelo desde el menú de aplicaciones o con: flatpak run $APP"

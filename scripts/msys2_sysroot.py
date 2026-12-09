#!/usr/bin/env python3
"""Prepara un «sysroot» de Windows con paquetes ya compilados de MSYS2 (entorno UCRT64), para compilar en
cruzado desde Linux.

    msys2_sysroot.py <directorio> <paquete> [<paquete>...]

Descarga la base de datos del repositorio, resuelve las dependencias, descarga los paquetes que falten
(comprobando su SHA-256) y los extrae en <directorio>/sysroot (quedan en <directorio>/sysroot/ucrt64).
Los paquetes se guardan en <directorio>/paquetes, así que las siguientes veces sólo se descarga lo nuevo.
Los nombres de paquete pueden ir sin el prefijo «mingw-w64-ucrt-x86_64-».
"""
import hashlib
import os
import re
import shutil
import subprocess
import sys
import tempfile
import urllib.request

REPO = "https://repo.msys2.org/mingw/ucrt64/"
PREFIJO = "mingw-w64-ucrt-x86_64-"


def descargar(url, destino):
    tmp = destino + ".part"
    with urllib.request.urlopen(url, timeout=120) as r, open(tmp, "wb") as f:
        shutil.copyfileobj(r, f)
    os.replace(tmp, destino)


def leer_base(ruta):
    """{nombre: {"archivo", "sha256", "depende": [...]}} y {provisto: nombre}"""
    paquetes, provee = {}, {}
    with tempfile.TemporaryDirectory() as d:
        subprocess.run(["tar", "-xf", ruta, "-C", d], check=True)
        for sub in os.listdir(d):
            ruta_desc = os.path.join(d, sub, "desc")
            if not os.path.isfile(ruta_desc):
                continue
            campos, clave = {}, None
            with open(ruta_desc, encoding="utf-8") as f:
                for linea in f.read().splitlines():
                    if linea.startswith("%") and linea.endswith("%"):
                        clave = linea.strip("%")
                        campos[clave] = []
                    elif linea and clave:
                        campos[clave].append(linea)
            nombre = campos["NAME"][0]
            paquetes[nombre] = {"archivo": campos["FILENAME"][0], "sha256": campos.get("SHA256SUM", [""])[0],
                                "depende": [sin_version(x) for x in campos.get("DEPENDS", [])]}
            for p in campos.get("PROVIDES", []):
                provee.setdefault(sin_version(p), nombre)
    return paquetes, provee


def sin_version(dep):
    return re.split(r"[<>=]", dep, maxsplit=1)[0].strip()


def main():
    if len(sys.argv) < 3:
        print(__doc__, file=sys.stderr)
        return 1
    base_dir = os.path.abspath(sys.argv[1])
    pedidos = [p if p.startswith(PREFIJO) else PREFIJO + p for p in sys.argv[2:]]
    dir_paq = os.path.join(base_dir, "paquetes")
    sysroot = os.path.join(base_dir, "sysroot")
    os.makedirs(dir_paq, exist_ok=True)

    base = os.path.join(base_dir, "ucrt64.db")
    print("    base de datos de MSYS2 UCRT64…")
    descargar(REPO + "ucrt64.db", base)
    paquetes, provee = leer_base(base)

    # Dependencias (cierre transitivo)
    necesarios, pendientes = [], list(pedidos)
    while pendientes:
        n = pendientes.pop()
        if n not in paquetes:
            n = provee.get(n, n)
        if n in necesarios:
            continue
        if n not in paquetes:
            print(f"    aviso: no se encuentra el paquete {n}", file=sys.stderr)
            continue
        necesarios.append(n)
        pendientes.extend(paquetes[n]["depende"])
    necesarios.sort()

    # Descarga (sólo lo que falta) y comprobación
    archivos = []
    for n in necesarios:
        p = paquetes[n]
        ruta = os.path.join(dir_paq, p["archivo"])
        if not os.path.exists(ruta):
            print(f"    descargando {p['archivo']}")
            descargar(REPO + p["archivo"], ruta)
        if p["sha256"]:
            h = hashlib.sha256(open(ruta, "rb").read()).hexdigest()
            if h != p["sha256"]:
                os.remove(ruta)
                raise SystemExit(f"SHA-256 incorrecto en {p['archivo']} (se ha borrado; vuelve a ejecutar)")
        archivos.append(ruta)
    # Paquetes antiguos que ya no se usan
    usados = {os.path.basename(a) for a in archivos}
    for f in os.listdir(dir_paq):
        if f not in usados:
            os.remove(os.path.join(dir_paq, f))

    # Extracción desde cero (así no quedan restos de versiones anteriores)
    shutil.rmtree(sysroot, ignore_errors=True)
    os.makedirs(sysroot)
    for a in archivos:
        subprocess.run(["tar", "-xf", a, "-C", sysroot, "--exclude=.PKGINFO", "--exclude=.BUILDINFO",
                        "--exclude=.MTREE", "--exclude=.INSTALL"], check=True)
    print(f"    {len(archivos)} paquetes en {sysroot}")
    return 0


if __name__ == "__main__":
    sys.exit(main())

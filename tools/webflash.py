# TWIST-Keyer - prepare les fichiers de la page de flash web (webflash/)
#
# Lance automatiquement par PlatformIO apres chaque compilation de firmware.bin
# (platformio.ini : extra_scripts = post:tools/webflash.py).
#
# Copie dans webflash/firmware/ les binaires a flasher (bootloader, table de
# partitions, boot_app0, firmware) et ecrit manifest.json avec leurs adresses.
# Les adresses sont celles que PlatformIO utilise lui-meme pour "Upload"
# (FLASH_EXTRA_IMAGES + ESP32_APP_OFFSET) : la page flashe exactement la meme
# chose que PlatformIO. L'adresse et la taille de la partition NVS (ou la page
# depose les parametres) sont lues dans la table de partitions compilee.
#
# Copie aussi dans webflash/doc/ les PDF de la documentation de cette version
# (doc/TWIST-Keyer_<version>_FR.pdf et _EN.pdf) ; la page affiche les liens
# trouves dans manifest.json ("docs"). Un PDF absent n'a simplement pas de lien.

Import("env")

import json
import os
import re
import shutil
import struct


def _read_version(project_dir):
    try:
        with open(os.path.join(project_dir, "include", "keyer.h"), encoding="utf-8", errors="ignore") as f:
            m = re.search(r'#define\s+KEYER_VERSION\s+"([^"]+)"', f.read())
            return m.group(1) if m else "?"
    except OSError:
        return "?"


def _nvs_partition(partitions_bin):
    """Adresse et taille de la partition NVS, lues dans la table compilee.
    Table : entrees de 32 octets, magic 0x50AA, type, sous-type, adresse,
    taille, nom (16 octets), drapeaux."""
    with open(partitions_bin, "rb") as f:
        table = f.read()
    for i in range(0, len(table) - 31, 32):
        magic, ptype, subtype, offset, size, label = struct.unpack_from("<HBBII16s", table, i)
        if magic != 0x50AA:
            break
        if ptype == 0x01 and subtype == 0x02:       # data / nvs
            return {"offset": "0x%X" % offset, "size": "0x%X" % size,
                    "label": label.rstrip(b"\0").decode()}
    return None


def _copy_docs(project_dir, version):
    """PDF de la version compilee -> webflash/doc/ (les anciens sont retires)."""
    out_dir = os.path.join(project_dir, "webflash", "doc")
    os.makedirs(out_dir, exist_ok=True)
    docs = {}
    names = []
    for lang in ("fr", "en"):
        name = "TWIST-Keyer_%s_%s.pdf" % (version.replace(".", "_"), lang.upper())
        src = os.path.join(project_dir, "doc", name)
        if os.path.isfile(src):
            shutil.copyfile(src, os.path.join(out_dir, name))
            docs[lang] = "doc/" + name
            names.append(name)
        else:
            print("webflash : doc/%s absent, pas de lien sur la page" % name)
    for old in os.listdir(out_dir):
        if re.match(r"TWIST-Keyer_.*\.pdf$", old) and old not in names:
            os.remove(os.path.join(out_dir, old))
    return docs


def webflash(source, target, env):
    project_dir = env.subst("$PROJECT_DIR")
    build_dir = env.subst("$BUILD_DIR")
    out_dir = os.path.join(project_dir, "webflash", "firmware")
    os.makedirs(out_dir, exist_ok=True)

    parts = []
    for offset, path in env.get("FLASH_EXTRA_IMAGES", []):
        path = env.subst(path)
        name = os.path.basename(path)
        shutil.copyfile(path, os.path.join(out_dir, name))
        parts.append({"path": name, "offset": env.subst(offset)})

    app_offset = env.subst(env.get("ESP32_APP_OFFSET", "0x10000"))
    shutil.copyfile(os.path.join(build_dir, "firmware.bin"), os.path.join(out_dir, "firmware.bin"))
    parts.append({"path": "firmware.bin", "offset": app_offset})

    version = _read_version(project_dir)
    manifest = {
        "name": "TWIST-Keyer",
        "version": version,
        "chip": "ESP32-C3",
        "env": env.subst("$PIOENV"),
        "parts": parts,
        "nvs": _nvs_partition(os.path.join(build_dir, "partitions.bin")),
        "docs": _copy_docs(project_dir, version),
    }
    with open(os.path.join(out_dir, "manifest.json"), "w", encoding="utf-8") as f:
        json.dump(manifest, f, indent=2)

    print("webflash : %s" % out_dir)
    for p in parts:
        print("  %-8s %s" % (p["offset"], p["path"]))
    for path in manifest["docs"].values():
        print("  %-8s %s" % ("doc", path))
    if manifest["nvs"]:
        print("  %-8s NVS, %s octets (parametres)" % (manifest["nvs"]["offset"], manifest["nvs"]["size"]))


env.AddPostAction("$BUILD_DIR/${PROGNAME}.bin", webflash)

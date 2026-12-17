# TWIST-Keyer - copie le firmware compile dans release/, sous un nom unique
#
# Lance automatiquement par PlatformIO apres chaque compilation de firmware.bin
# (platformio.ini : extra_scripts = post:tools/release.py).
#
# .pio/build/<env>/firmware.bin devient release/TWIST-Keyer_<version>_<cible>.bin,
# par exemple TWIST-Keyer_0_2_3_ESP32C3.bin : les fichiers sont prets a etre
# glisses dans une Release GitHub, sans risque de confondre les deux cartes.
# La version est lue dans include/keyer.h (KEYER_VERSION).
#
# Seuls les environnements de TARGETS sont copies : esp32c3_diag (firmware de
# diagnostic) n'a rien a faire dans une release.

Import("env")

import os
import re
import shutil

TARGETS = {
    "esp32c3": "ESP32C3",
    "esp01": "ESP01",
}


def _read_version(project_dir):
    try:
        with open(os.path.join(project_dir, "include", "keyer.h"), encoding="utf-8", errors="ignore") as f:
            m = re.search(r'#define\s+KEYER_VERSION\s+"([^"]+)"', f.read())
            return m.group(1) if m else None
    except OSError:
        return None


def release(source, target, env):
    pioenv = env.subst("$PIOENV")
    if pioenv not in TARGETS:
        return
    project_dir = env.subst("$PROJECT_DIR")
    version = _read_version(project_dir)
    if not version:
        print("release : KEYER_VERSION introuvable dans include/keyer.h, pas de copie")
        return
    out_dir = os.path.join(project_dir, "release")
    os.makedirs(out_dir, exist_ok=True)
    name = "TWIST-Keyer_%s_%s.bin" % (version.replace(".", "_"), TARGETS[pioenv])
    shutil.copyfile(env.subst("$BUILD_DIR/${PROGNAME}.bin"), os.path.join(out_dir, name))
    print("release : %s" % os.path.join(out_dir, name))


env.AddPostAction("$BUILD_DIR/${PROGNAME}.bin", release)

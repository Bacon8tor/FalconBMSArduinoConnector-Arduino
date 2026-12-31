# After each build, puts the flashable file and its details in ../bin.
Import("env")
import json, os, subprocess

NAME = env["PIOENV"]
OUT = os.path.abspath(os.path.join(env.subst("$PROJECT_DIR"), "..", "bin"))
MAGIC = b"FBACcfg1"
ESP_CONFIG = 0x3F0000


def hex_to_bin(path):
    data, base = bytearray(), 0
    for line in open(path):
        raw = bytes.fromhex(line.strip()[1:])
        n, addr, kind, body = raw[0], raw[1] << 8 | raw[2], raw[3], raw[4:-1]
        if kind == 2:
            base = int.from_bytes(body, "big") << 4
        elif kind == 4:
            base = int.from_bytes(body, "big") << 16
        elif kind == 0:
            end = base + addr + n
            data.extend(b"\xff" * (end - len(data)))
            data[base + addr:end] = body
    return bytes(data)


def export(source, target, env):
    os.makedirs(OUT, exist_ok=True)
    out = os.path.join(OUT, NAME + ".bin")
    if env.subst("$PIOPLATFORM") == "atmelavr":
        data = hex_to_bin(env.subst("$BUILD_DIR/${PROGNAME}.hex"))
        assert data.count(MAGIC) == 1, "settings block not found exactly once"
        assert b"!!!" not in data, "the Mega bootloader can't receive '!!!'"
        open(out, "wb").write(data)
        info = {"config": data.index(MAGIC), "configSize": 1536 if NAME == "mega2560" else 512}
    else:
        images = [x for a, f in env["FLASH_EXTRA_IMAGES"] for x in (env.subst(a), env.subst(f))]
        esptool = os.path.join(env.PioPlatform().get_package_dir("tool-esptoolpy"), "esptool.py")
        subprocess.check_call([env.subst("$PYTHONEXE"), esptool, "--chip", env.BoardConfig().get("build.mcu"), "merge_bin",
                               "-o", out, "--flash_mode", "dio", "--flash_size", "4MB", *images,
                               env.subst("$ESP32_APP_OFFSET"), env.subst("$BUILD_DIR/${PROGNAME}.bin")])
        assert os.path.getsize(out) <= ESP_CONFIG
        info = {"config": ESP_CONFIG, "configSize": 2048}
    data = open(out, "rb").read().lower()
    assert os.path.basename(os.path.expanduser("~")).lower().encode() not in data, "the user name is in the firmware"
    info["size"] = os.path.getsize(out)
    json.dump(info, open(os.path.join(OUT, NAME + ".json"), "w"))


env.AddPostAction("$BUILD_DIR/${PROGNAME}." + ("hex" if env.subst("$PIOPLATFORM") == "atmelavr" else "bin"), export)

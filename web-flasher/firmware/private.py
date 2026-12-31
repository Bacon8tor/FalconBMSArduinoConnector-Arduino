# The compiler puts source paths into the ESP32 firmware. This leaves the home
# folder, and so the user name, out of them.
Import("env")
from pathlib import Path

env.Append(CCFLAGS=["-fmacro-prefix-map=%s=~" % Path.home().as_posix()])

import json
from pathlib import Path
import subprocess

Import("env")


def source_version():
    try:
        return subprocess.check_output(
            ["git", "describe", "--always", "--dirty", "--abbrev=12"],
            cwd=env.subst("$PROJECT_DIR"),
            stderr=subprocess.DEVNULL,
            text=True,
            timeout=5,
        ).strip()
    except (OSError, subprocess.SubprocessError):
        print("No Git revision available for the Status screen.")
        return "Unversioned"


def write_version(target, source, env):
    version = str(source[0])
    Path(str(target[0])).write_text(
        f"#define E1001_FIRMWARE_VERSION {json.dumps(version)}\n", encoding="utf-8"
    )


env.AppendUnique(CPPPATH=[env.subst("$BUILD_DIR")])
header = env.Command("$BUILD_DIR/firmware_version.inc", env.Value(source_version()), write_version)
env.Depends("$BUILD_DIR/src/core/screen.cpp.o", header)
env.Depends("$BUILD_DIR/src/core/screen.o", header)

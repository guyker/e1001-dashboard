import json
from pathlib import Path

Import("env")


def write_header(target, source, env):
    descriptions = json.loads(Path(str(source[0])).read_text(encoding="utf-8"))
    lines = ["// Generated from config/weather_code_descriptions.json.", "switch (code) {"]
    for code, description in descriptions.items():
        if str(int(code)) != code or not isinstance(description, str) or not description:
            raise ValueError("Invalid weather-code description")
        lines.append(f"    case {code}: return {json.dumps(description)};")
    lines.extend(['    default: return "Unknown conditions";', "}"])
    Path(str(target[0])).write_text("\n".join(lines) + "\n", encoding="utf-8")


build_dir = env.subst("$BUILD_DIR")
env.Append(CPPPATH=[build_dir])
header = env.Command(
    "$BUILD_DIR/weather_descriptions.inc",
    ["$PROJECT_DIR/config/weather_code_descriptions.json", "$PROJECT_DIR/tools/embed-weather.py"],
    write_header,
)
env.Depends("$BUILD_DIR/src/dashboards/weather/open_meteo.cpp.o", header)

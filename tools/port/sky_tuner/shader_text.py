import re
from pathlib import Path

GLES = Path(__file__).resolve().parents[3] / "port/src/gles"


def strings(name):
    text = (GLES / "sky_shader.c").read_text()
    found = re.search(r"const char %s\[\] =\n(.*?);\n\n" % name, text + "\n", re.S)
    if found is None:
        raise SystemExit(f"sky_shader.c has no {name}")
    return "".join(line.encode().decode("unicode_escape") for line in re.findall(r'^\s*"(.*)"$', found[1], re.M))


def drift(name):
    found = re.search(r"#define %s ([0-9.]+)f" % name, (GLES / "sky.c").read_text())
    if found is None:
        raise SystemExit(f"sky.c has no {name}")
    return found[1]


def page_shader():
    whole = f"""
vec3 sky_colour(vec3 d, vec3 sun, vec2 eye, float t) {{
    vec4 cloud = vec4(0.0);
    float wisps = 0.0;
    if (d.y > P_HORIZON) {{
        vec2 q = sky_plane(d);
        vec2 wind = vec2(cos(P_WIND_ANGLE * 0.0174533), sin(P_WIND_ANGLE * 0.0174533)) * P_WIND_SPEED * t * (1.0 - P_STREAKS);
        float jitter = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715))));
        cloud = sky_clouds(q, eye * {drift("EYE_DRIFT")} * (1.0 - P_STREAKS) + wind * {drift("WIND_DRIFT")}, t, sun, jitter);
        wisps = sky_wisps(q, wind * {drift("WISP_DRIFT")} * 0.8, t);
    }}
    return sky_paint(d, sun, cloud, wisps);
}}
"""
    return strings("rs64_gles_sky_clouds") + strings("rs64_gles_sky_paint") + whole


if __name__ == "__main__":
    print(page_shader())

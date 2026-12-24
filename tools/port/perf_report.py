import sys

sys.dont_write_bytecode = True

STAGES = ["game", "interpret", "texture", "gl_submit", "audio", "bottom", "present_wait", "swap"]
COUNTERS = ["draws", "vertices", "tex_decodes", "tex_uploads", "tmem_hashes", "gl_calls", "program_changes",
            "thread_switches",  "tile_discards", "shader_links", "bottom_rebuilds"]
RANKED = 3


def parse_line(text):
    fields = {}
    for part in text.split()[1:]:
        key, _, value = part.partition("=")
        fields[key] = value
    return fields


def read_log(path):
    window = None
    summary = None
    with open(path, errors="replace") as f:
        for text in f:
            if text.startswith("perf: "):
                window = parse_line(text)
            elif text.startswith("perf-summary: "):
                summary = parse_line(text)
    return window, summary


def number(fields, key, digits):
    value = fields.get(key, "-")
    if value == "-":
        return "-"
    return f"{float(value):.{digits}f}"


def row(name, cells):
    return "| " + " | ".join([name, *cells]) + " |"


def header(title, labels):
    return [row(title, labels), "|" + "---|" * (len(labels) + 1)]


def ranking(label, window):
    port = [(s, float(window.get(s, 0))) for s in STAGES if s != "game"]
    port.sort(key=lambda item: -item[1])
    return f"{label}: " + ", ".join(f"{name} {value:.3f}" for name, value in port[:RANKED])


def report(points):
    labels = [label for label, _, _ in points]
    out = header("Stage (ms per frame)", labels)
    for stage in STAGES + ["gpu"]:
        out.append(row(stage, [number(w, stage, 3) for _, w, _ in points]))
    out.append("")
    out += header("Counter (per frame)", labels)
    for counter in COUNTERS:
        out.append(row(counter, [number(w, counter, 1) for _, w, _ in points]))
    out.append("")
    out += header("Whole run (ms per frame)", labels)
    out.append(row("frames", [s.get("frames", "-") if s else "-" for _, _, s in points]))
    for stage in STAGES + ["gpu"]:
        out.append(row(stage, [number(s, stage, 3) if s else "-" for _, _, s in points]))
    out.append("")
    out.append(f"Top {RANKED} port stages by time in the last window (GAME left out):")
    out.append("")
    for label, window, _ in points:
        out.append("- " + ranking(label, window))
    return "\n".join(out) + "\n"


def main(argv):
    points = []
    for arg in argv:
        label, sep, path = arg.partition("=")
        if not sep or not label or not path:
            sys.stderr.write(f"perf_report.py: expected label=log, got {arg}\n")
            return 2
        window, summary = read_log(path)
        if window is None and summary is None:
            sys.stderr.write(f"perf_report.py: no perf lines in {path}\n")
            return 1
        points.append((label, window if window is not None else summary, summary))
    if not points:
        sys.stderr.write("usage: perf_report.py label=log [label=log ...]\n")
        return 2
    sys.stdout.write(report(points))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))

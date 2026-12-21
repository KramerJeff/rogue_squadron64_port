import argparse
import re
import sys
import xml.etree.ElementTree as ET

LINE = re.compile(r"^\S+: (?:ok|FAILED) \((\d+) checks", re.M)
TRUNCATED = "The rest of the test output was removed"


def collect(path):
    counts = {}
    truncated = []
    for case in ET.parse(path).getroot().iter("testcase"):
        out = "".join(node.text or "" for node in case.iter("system-out"))
        if TRUNCATED in out:
            truncated.append(case.get("name"))
        found = LINE.findall(out)
        if found:
            counts[case.get("name")] = sum(int(n) for n in found)
    return counts, truncated


def read_counts(path):
    counts = {}
    with open(path) as f:
        for line in f:
            parts = line.split()
            if len(parts) == 2:
                counts[parts[0]] = int(parts[1])
    return counts


def compare(before, after):
    rose = fell = missing = 0
    total_before = total_after = 0
    lines = []
    for name in sorted(before):
        was = before[name]
        if was == 0:
            continue
        total_before += was
        if name not in after:
            missing += 1
            lines.append("MISSING %s (%d checks before)" % (name, was))
            continue
        now = after[name]
        total_after += now
        if now < was:
            fell += 1
            lines.append("FELL %s %d -> %d" % (name, was, now))
        elif now > was:
            rose += 1
            lines.append("%s %d -> %d" % (name, was, now))
    compared = sum(1 for n in before if before[n] != 0)
    lines.append("%d tests compared, %d checks before, %d after, %d rose, %d fell, %d missing" % (
        compared, total_before, total_after, rose, fell, missing))
    return lines, fell == 0 and missing == 0


def main():
    parser = argparse.ArgumentParser(description="Per-test check counts from the native test harness.")
    sub = parser.add_subparsers(dest="command", required=True)
    c = sub.add_parser("collect", help="sum the check counts per CTest test in a ctest --output-junit file")
    c.add_argument("junit")
    p = sub.add_parser("compare", help="fail if any test's count fell or a counted test disappeared")
    p.add_argument("before")
    p.add_argument("after")
    args = parser.parse_args()
    if args.command == "collect":
        counts, truncated = collect(args.junit)
        if truncated:
            sys.stderr.write("output truncated (rerun ctest with --test-output-size-passed 1000000): %s\n" %
                             " ".join(truncated))
            return 1
        for name in sorted(counts):
            print("%s %d" % (name, counts[name]))
        return 0
    lines, ok = compare(read_counts(args.before), read_counts(args.after))
    print("\n".join(lines))
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())

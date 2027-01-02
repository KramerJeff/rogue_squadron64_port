import json
import subprocess
import sys

TIERS = ("unit", "slow", "boot", "menus")


def problems(listing):
    tests = listing["tests"]
    if not tests:
        return ["no tests listed"]
    bad = []
    for test in tests:
        labels = [label for prop in test.get("properties", []) if prop["name"] == "LABELS" for label in prop["value"]]
        tier = [label for label in labels if label in TIERS]
        if len(tier) != 1:
            bad.append(f"{test['name']} ({' '.join(tier)})")
    return bad


def main(ctest, build):
    out = subprocess.run([ctest, "--test-dir", build, "--show-only=json-v1"], stdout=subprocess.PIPE, check=True)
    listing = json.loads(out.stdout)
    bad = problems(listing)
    if bad:
        print("tests without exactly one of unit, slow, boot, menus:\n  " + "\n  ".join(bad))
        return 1
    print(f"test_labels: {len(listing['tests'])} tests, each with one tier label")
    return 0


if __name__ == "__main__":
    sys.exit(main(*sys.argv[1:]))

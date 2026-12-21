import pathlib
import sys

TREES = ("src", "include")


def files_under(root):
    found = set()
    for tree in TREES:
        base = root / tree
        if base.is_dir():
            found.update(p.relative_to(root).as_posix() for p in base.rglob("*") if p.is_file())
    return found


def compare(patched, repo):
    patched_files = files_under(patched)
    repo_files = files_under(repo)
    problems = []
    equal = 0
    for rel in sorted(patched_files & repo_files):
        if (patched / rel).read_bytes() == (repo / rel).read_bytes():
            equal += 1
        else:
            problems.append(f"differs: {rel}")
    problems += [f"only in patched: {rel}" for rel in sorted(patched_files - repo_files)]
    problems += [f"only in repo: {rel}" for rel in sorted(repo_files - patched_files)]
    return equal, problems


def main(argv):
    if len(argv) != 2:
        print("usage: compare_trees.py <patched_root> <repo_root>", file=sys.stderr)
        return 2
    patched, repo = pathlib.Path(argv[0]), pathlib.Path(argv[1])
    for root in (patched, repo):
        if not all((root / tree).is_dir() for tree in TREES):
            print(f"compare_trees: {root} has no {' and '.join(TREES)} trees", file=sys.stderr)
            return 2
    equal, problems = compare(patched, repo)
    for line in problems:
        print(line)
    print(f"{equal} files equal, {len(problems)} problems")
    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))

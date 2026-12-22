#!/bin/sh
set -eu
export LC_ALL=C
rev=$(git rev-parse --verify "${1:?usage: record_decomp_merge.sh <merged decomp commit>}^{commit}")
cd "$(git rev-parse --show-toplevel)"
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT

git diff --cached --diff-filter=D --name-only HEAD -- port docs/port tools/port > "$tmp/deleted"
if [ -s "$tmp/deleted" ]; then
    echo "the staged merge deletes port files; stop and ask the owner:" >&2
    cat "$tmp/deleted" >&2
    exit 1
fi
git ls-tree -r --name-only "$rev" -- symbol_files | sort > "$tmp/symbol_names"
while read -r name; do
    echo "$name"
    git show "$rev:$name" > "$tmp/blob"
    tr -d '\r' < "$tmp/blob"
done < "$tmp/symbol_names" > "$tmp/hashed"
hash=$(sha256sum < "$tmp/hashed" | cut -d' ' -f1)

git ls-tree -r --name-only "$rev" -- src include > "$tmp/files"
git log --reverse --topo-order --no-merges -M --diff-filter=R --name-status --format= "$rev" -- src include > "$tmp/moves"
git log --reverse --topo-order --no-merges --no-renames -p -U0 --format='commit %H' "$rev" -- symbol_files > "$tmp/symbols"
git grep -h -o -E '[A-Za-z_][A-Za-z0-9_]*' "$rev" -- src include > "$tmp/live"
git grep -h -E '^[A-Za-z_][A-Za-z0-9_]*[[:space:]]*=' "$rev" -- symbol_files | sed 's/[[:space:]]*=.*//' >> "$tmp/live"

{
    echo "merged $rev symbols $hash"
    awk -F'\t' '
        FILENAME == ARGV[1] { live[$0] = 1; next }
        NF == 3 { to[$2] = $3 }
        END {
            for (old in to) {
                if (old in live) continue
                new = old
                split("", seen)
                while ((new in to) && !(new in seen) && !(new != old && (new in live))) { seen[new] = 1; new = to[new] }
                print "file", old, ((new in live) ? new : "-")
            }
        }
    ' "$tmp/files" "$tmp/moves" > "$tmp/file_renames"
    sort "$tmp/file_renames"
    awk '
        function flush(address) {
            for (address in gone)
                if ((address in came) && gone[address] != came[address]) to[gone[address]] = came[address]
            split("", gone)
            split("", came)
        }
        FILENAME == ARGV[1] { live[$0] = 1; next }
        /^commit / || /^diff / { flush(); next }
        /^[-+][A-Za-z_][A-Za-z0-9_]*[ \t]*=[ \t]*0x[0-9A-Fa-f]+/ {
            line = substr($0, 2)
            name = line
            sub(/[ \t]*=.*/, "", name)
            sub(/^[^=]*=[ \t]*/, "", line)
            sub(/[^0-9A-Fa-fx].*/, "", line)
            if (substr($0, 1, 1) == "-") gone[toupper(line)] = name
            else came[toupper(line)] = name
        }
        END {
            flush()
            for (old in to) {
                if ((old in live) || length(old) < 4) continue
                new = old
                split("", seen)
                while ((new in to) && !(new in seen) && !(new != old && (new in live))) { seen[new] = 1; new = to[new] }
                print "symbol", old, ((new in live) ? new : "-")
            }
        }
    ' "$tmp/live" "$tmp/symbols" > "$tmp/symbol_renames"
    sort "$tmp/symbol_renames"
} > "$tmp/list"
mkdir -p docs/port
cp "$tmp/list" docs/port/decomp_merge.txt
echo "recorded $(($(wc -l < docs/port/decomp_merge.txt) - 1)) renames up to $rev in docs/port/decomp_merge.txt"

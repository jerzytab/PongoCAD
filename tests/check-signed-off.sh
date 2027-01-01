#!/bin/sh
# Every commit since the one that brought this file says that its author may share it: CONTRIBUTING.md, "Signing off".
set -eu
cd "$(dirname "$0")/.."
first="$(git log --diff-filter=A --format=%H -- tests/check-signed-off.sh | tail -n 1)"
bad=0
for commit in $(git rev-list --no-merges "$first..HEAD"); do
    # By the author, and not by somebody else.
    if ! git log -1 --format='%(trailers:key=Signed-off-by,valueonly)' "$commit" | grep -qxF "$(git log -1 --format='%an <%ae>' "$commit")"; then
        echo "::error::Not signed off by its author (git commit -s): $(git log -1 --format='%h %s' "$commit")"
        bad=1
    fi
done
exit "$bad"

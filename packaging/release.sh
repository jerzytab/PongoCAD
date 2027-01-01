#!/bin/sh
# What has to be right before a release; see docs/RELEASING.md.
set -eu
cd "$(dirname "$0")/.."

# Gitea, where main is, does not see the results on GitHub.
tests() {
    commit="$(git rev-parse "${1:-HEAD}")"
    address="https://api.github.com/repos/jerzytab/PongoCAD/commits/$commit/check-runs?per_page=100"
    answer="$(curl --fail --silent --show-error --max-time 60 "$address")" || {
        echo "GitHub did not answer, or does not have the commit $commit yet." >&2
        return 1
    }
    # The checks themselves, without what is nested in them.
    runs="$(printf '%s\n' "$answer" | grep -E '^      "(name|status|conclusion)": ' | tr -d '",' | sed 's/^ *//')"
    bad=0
    for name in "Linux (ci-linux)" "Linux (asan-ubsan)" "Windows" "Signed off" "Fuzzing" "CodeQL (c-cpp)" "CodeQL (python)" "CodeQL (actions)"; do
        # The newest is the first.
        result="$(printf '%s\n' "$runs" | awk -v name="$name" '
            /^name: / { here = substr($0, 7) }
            /^status: / { status = $2 }
            /^conclusion: / && here == name { print $2 == "null" ? status : $2; exit }')"
        echo "${result:-missing}  $name"
        [ "$result" = success ] || bad=1
    done
    if [ "$bad" = 1 ]; then
        echo "The commit $commit is not ready for main." >&2
        return 1
    fi
    echo "The commit $commit has passed everything."
}

sign() {
    version="$(sed -n 's/^ *VERSION \([0-9.]*\).*/\1/p' CMakeLists.txt | head -n 1)"
    cd "${1:-build/package/packages}"
    rm -f SHA256SUMS.txt SHA256SUMS.txt.asc
    set --
    for file in "PongoCAD-$version-"* "pongocad-$version-"* "pongocad_${version}_"*; do
        case "$file" in *.sha256) continue ;; esac
        if [ -f "$file" ]; then set -- "$@" "$file"; fi
    done
    if [ $# = 0 ]; then
        echo "There are no files of version $version in $PWD." >&2
        return 1
    fi
    # Without the mark of a binary file, which Git for Windows adds.
    sha256sum "$@" | sed 's/ \*/  /' | sort -u -k 2 > SHA256SUMS.txt
    cat SHA256SUMS.txt
    gpg --armor --detach-sign --output SHA256SUMS.txt.asc SHA256SUMS.txt
    gpg --verify SHA256SUMS.txt.asc SHA256SUMS.txt
    echo "Ready in $PWD: publish SHA256SUMS.txt and SHA256SUMS.txt.asc with the files."
}

case "${1:-}" in
    tests | sign) "$@" ;;
    *) echo "Use: release.cmd tests | sign" >&2; exit 2 ;;
esac

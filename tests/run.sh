#!/usr/bin/env bash
set -euo pipefail

ROOT=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
MMCW=${1:-"$ROOT/mmcw"}
if [[ "$MMCW" != /* ]]; then
    MMCW="$ROOT/$MMCW"
fi
if [[ ! -x "$MMCW" ]]; then
    echo "test: $MMCW is not executable; run 'make' first" >&2
    exit 1
fi

TMP=$(mktemp -d "$ROOT/tests/tmp.XXXXXX")
trap 'rm -rf "$TMP"' EXIT
PASS=0
OUTPUT=""
STATUS=0

pass() {
    PASS=$((PASS + 1))
}

fail() {
    echo "FAIL: $*" >&2
    if [[ -n "${OUTPUT:-}" ]]; then
        echo "--- captured output ---" >&2
        printf '%s\n' "$OUTPUT" >&2
        echo "--- end output ---" >&2
    fi
    exit 1
}

run_capture() {
    set +e
    OUTPUT=$("$@" 2>&1)
    STATUS=$?
    set -e
}

assert_status() {
    local expected=$1
    local description=$2
    [[ "$STATUS" -eq "$expected" ]] || \
        fail "$description: expected exit $expected, got $STATUS"
    pass
}

assert_contains() {
    local needle=$1
    [[ "$OUTPUT" == *"$needle"* ]] || fail "output does not contain: $needle"
    pass
}

assert_not_contains() {
    local needle=$1
    [[ "$OUTPUT" != *"$needle"* ]] || fail "output unexpectedly contains: $needle"
    pass
}

assert_file() {
    [[ -f "$1" ]] || fail "expected file: $1"
    pass
}

assert_executable() {
    [[ -x "$1" ]] || fail "expected executable: $1"
    pass
}

assert_absent() {
    [[ ! -e "$1" ]] || fail "expected path to be absent: $1"
    pass
}

echo "== CLI help and version =="
run_capture "$MMCW" version
assert_status 0 "version"
assert_contains "mmcw 0.1.0"
run_capture "$MMCW" --help
assert_status 0 "--help"
assert_contains "mmcw new <name>"
assert_contains "mmcw run"
run_capture "$MMCW" does-not-exist
assert_status 2 "unknown command"
assert_contains "unknown command"

echo "== new: C project =="
cd "$TMP"
run_capture "$MMCW" new hello --no-git
assert_status 0 "new hello"
assert_contains "Created \`hello\` project (c, c17)"
assert_file hello/mmcw.toml
assert_file hello/src/hello.c
assert_file hello/include/hello.h
assert_file hello/Makefile
assert_file hello/README.md
assert_file hello/.gitignore
assert_absent hello/.git
grep -q '^language = "c"$' hello/mmcw.toml || fail "manifest language"
grep -q '^standard = "c17"$' hello/mmcw.toml || fail "manifest standard"
pass

echo "== run: build, execute, and pass arguments =="
cd hello
run_capture "$MMCW" run -- Alice
assert_status 0 "run hello"
assert_contains "Compiling hello v0.1.0"
assert_contains "Running \`"
assert_contains "Hello, Alice! This is hello v0.1.0."
assert_absent obj
run_capture "$MMCW" run
assert_status 0 "second run hello"
assert_not_contains "Compiling"
assert_contains "Hello, world! This is hello v0.1.0."
run_capture "$MMCW" run -q
assert_status 0 "quiet run"
assert_not_contains "Finished"
assert_contains "Hello, world! This is hello v0.1.0."
run_capture "$MMCW" run -- --help
assert_status 0 "dash arguments"
assert_contains "Hello, --help! This is hello v0.1.0."
run_capture "$MMCW" run -x
assert_status 2 "unknown run option"

echo "== incremental build: header dependency =="
sleep 1
sed -i 's/HELLO_VERSION "0.1.0"/HELLO_VERSION "9.9.9"/' include/hello.h
run_capture "$MMCW" run
assert_status 0 "header rebuild"
assert_contains "Compiling hello v0.1.0"
assert_contains "Hello, world! This is hello v9.9.9."
run_capture "$MMCW" run
assert_status 0 "header rebuild settled"
assert_not_contains "Compiling"

echo "== project discovery from a nested directory =="
mkdir -p src/nested/deep
cd src/nested/deep
run_capture "$MMCW" run -- Nested
assert_status 0 "nested run"
assert_contains "Hello, Nested! This is hello v9.9.9."
cd "$TMP/hello"

echo "== exit code propagation =="
sed -i 's/    return 0;/    return 7;/' src/hello.c
run_capture "$MMCW" run -q
assert_status 7 "program exit code"
assert_contains "Hello, world! This is hello v9.9.9."
sed -i 's/    return 7;/    return 0;/' src/hello.c
run_capture "$MMCW" run -q
assert_status 0 "restored program"

echo "== compile failure =="
cd "$TMP"
run_capture "$MMCW" new broken --no-git
assert_status 0 "new broken"
cd broken
run_capture "$MMCW" run -q
assert_status 0 "build broken before breaking it"
printf '\nthis is not C\n' >> src/broken.c
run_capture "$MMCW" run -q
assert_status 1 "compile failure"
assert_contains "could not compile \`broken\`"
assert_executable .mmcw/debug/broken
cd "$TMP"

echo "== new: C++ project with custom standard =="
run_capture "$MMCW" new cpp-app --lang cpp --std c++20 --no-git
assert_status 0 "new cpp-app"
assert_contains "Created \`cpp-app\` project (cpp, c++20)"
assert_file cpp-app/src/cpp_app.cpp
assert_file cpp-app/include/cpp_app.hpp
grep -q '^language = "cpp"$' cpp-app/mmcw.toml || fail "manifest language cpp"
grep -q '^standard = "c++20"$' cpp-app/mmcw.toml || fail "manifest standard c++20"
grep -q -- '-std=c++20' cpp-app/Makefile || fail "Makefile standard"
pass
cd cpp-app
run_capture "$MMCW" run
assert_status 0 "run cpp-app"
assert_contains "Hello, world! This is cpp-app v0.1.0."
run_capture "$MMCW" build --release -q
assert_status 0 "release build"
assert_executable .mmcw/release/cpp-app
run_capture "$MMCW" clean
assert_status 0 "clean"
assert_absent .mmcw
assert_absent obj
run_capture "$MMCW" run -q
assert_status 0 "run after clean"
assert_contains "Hello, world! This is cpp-app v0.1.0."
cd "$TMP"

echo "== multi-file and nested source directories =="
run_capture "$MMCW" new multi --no-git
assert_status 0 "new multi"
cd multi
cat > include/extra.h <<'EOF'
#ifndef EXTRA_H
#define EXTRA_H

int extra_value(void);

#endif
EOF
mkdir -p src/util
cat > src/util/extra.c <<'EOF'
#include "extra.h"

int extra_value(void)
{
    return 42;
}
EOF
cat > src/multi.c <<'EOF'
#include <stdio.h>

#include "multi.h"
#include "extra.h"

int main(void)
{
    printf("%s extra=%d\n", MULTI_NAME, extra_value());
    return 0;
}
EOF
cat > 'src/with space.c' <<'EOF'
int function_from_a_path_with_spaces(void)
{
    return 1;
}
EOF
run_capture "$MMCW" run -q
assert_status 0 "multi-file run"
assert_contains "multi extra=42"
run_capture "$MMCW" run -q
assert_status 0 "multi-file second run"
cd "$TMP"

echo "== generated Makefile =="
cd hello
make clean >/dev/null
run_capture make -s
assert_status 0 "make"
assert_executable build/hello
run_capture make -s run
assert_status 0 "make run"
assert_contains "Hello, world! This is hello v9.9.9."
make clean >/dev/null
cd "$TMP"

echo "== default git initialization =="
if command -v git >/dev/null 2>&1; then
    run_capture "$MMCW" new gitproj
    assert_status 0 "new with git"
    [[ -d gitproj/.git ]] || fail "expected gitproj/.git"
    pass
else
    echo "   (git not found, skipped)"
fi

echo "== error paths =="
run_capture "$MMCW" new hello --no-git
assert_status 1 "existing project"
assert_contains "already exists"
run_capture "$MMCW" new "bad name" --no-git
assert_status 2 "invalid project name"
assert_contains "invalid project name"
run_capture "$MMCW" new mismatch --lang c --std c++20 --no-git
assert_status 2 "language/standard mismatch"
assert_contains "does not match language"
assert_absent mismatch
mkdir empty
cd empty
run_capture "$MMCW" run
assert_status 1 "run outside project"
assert_contains "could not find \`mmcw.toml\`"
cd "$TMP"

echo
echo "All tests passed ($PASS assertions)."

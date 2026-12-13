#!/usr/bin/env bash
set -euo pipefail

repo_root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "${repo_root}"
cxx="${CXX:-g++}"
build_dir="$(mktemp -d "${TMPDIR:-/tmp}/spinodb-tests.XXXXXXXX")"
trap 'rm -rf "${build_dir}"' EXIT
out="${build_dir}/cppsrc_unit_tests"
flags=(-std=c++17 -Icppsrc -Icppsrc/squirrel/include)
if [[ "${1:-}" == --coverage ]]; then
    flags+=(-O0 --coverage)
fi

"${cxx}" "${flags[@]}" tests/*.cpp cppsrc/*.cpp \
    "${repo_root}/cppsrc/squirrel/squirrel/sqapi.cpp" \
    "${repo_root}/cppsrc/squirrel/squirrel/sqbaselib.cpp" \
    "${repo_root}/cppsrc/squirrel/squirrel/sqclass.cpp" \
    "${repo_root}/cppsrc/squirrel/squirrel/sqcompiler.cpp" \
    "${repo_root}/cppsrc/squirrel/squirrel/sqdebug.cpp" \
    "${repo_root}/cppsrc/squirrel/squirrel/sqfuncstate.cpp" \
    "${repo_root}/cppsrc/squirrel/squirrel/sqlexer.cpp" \
    "${repo_root}/cppsrc/squirrel/squirrel/sqmem.cpp" \
    "${repo_root}/cppsrc/squirrel/squirrel/sqobject.cpp" \
    "${repo_root}/cppsrc/squirrel/squirrel/sqstate.cpp" \
    "${repo_root}/cppsrc/squirrel/squirrel/sqtable.cpp" \
    "${repo_root}/cppsrc/squirrel/squirrel/sqvm.cpp" \
    "${repo_root}/cppsrc/squirrel/sqstdlib/sqstdaux.cpp" \
    "${repo_root}/cppsrc/squirrel/sqstdlib/sqstdblob.cpp" \
    "${repo_root}/cppsrc/squirrel/sqstdlib/sqstdmath.cpp" \
    "${repo_root}/cppsrc/squirrel/sqstdlib/sqstdrex.cpp" \
    "${repo_root}/cppsrc/squirrel/sqstdlib/sqstdstring.cpp" \
    "${repo_root}/cppsrc/squirrel/sqstdlib/sqstdstream.cpp" \
    "${repo_root}/cppsrc/squirrel/sqstdlib/sqstdio.cpp" \
    "${repo_root}/cppsrc/squirrel/sqstdlib/sqstdsystem.cpp" \
    -o "${out}"

"${out}"

if [[ "${1:-}" == --coverage ]]; then
    gcovr --root . --filter 'cppsrc/[^/]+\.(cpp|h)$' --merge-lines --exclude-noncode-lines --fail-under-line 100 "${build_dir}"
fi

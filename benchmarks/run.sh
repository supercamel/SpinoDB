#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
work="$(mktemp -d "${TMPDIR:-/tmp}/spinodb-bench.XXXXXXXX")"
trap 'rm -rf "$work"' EXIT
"${CXX:-g++}" -std=c++17 -O3 -DNDEBUG -Icppsrc -Icppsrc/squirrel/include \
    benchmarks/database.cpp cppsrc/{collection,database,dom_arr,dom_node,dom_obj,query_executor,query_parse}.cpp \
    -o "$work/bench"
"$work/bench" "$work"

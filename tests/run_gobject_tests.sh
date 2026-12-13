#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
work="$(mktemp -d "${TMPDIR:-/tmp}/spino-gobject.XXXXXXXX")"
trap 'rm -rf "$work"' EXIT
prefix="$work/install"
meson setup "$work/build" --prefix="$prefix" --libdir=lib
meson compile -C "$work/build" -j "${JOBS:-2}"
meson test -C "$work/build" --print-errorlogs
meson install -C "$work/build" --no-rebuild

export PKG_CONFIG_PATH="$prefix/lib/pkgconfig${PKG_CONFIG_PATH:+:$PKG_CONFIG_PATH}"
export LD_LIBRARY_PATH="$prefix/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
export GI_TYPELIB_PATH="$prefix/lib/girepository-1.0${GI_TYPELIB_PATH:+:$GI_TYPELIB_PATH}"
for package in spino-1.2 libspino; do
    read -r -a flags <<<"$(pkg-config --cflags --libs "$package")"
    "${CC:-cc}" -std=c11 -Wall -Wextra -Werror tests/gobject/bindings.c "${flags[@]}" -o "$work/$package"
    "$work/$package"
done

python="${PYTHON:-python3}"
if [[ -z "${PYTHON:-}" ]] && ! "$python" -c 'import gi' 2>/dev/null && [[ -x /usr/bin/python3 ]]; then
    python=/usr/bin/python3
fi
"$python" tests/gobject/bindings.py "$prefix/share/gir-1.0/Spino-1.2.gir"
valac --vapidir="$prefix/share/vala/vapi" --pkg spino-1.2 \
    --directory="$work" -o "$work/vala-test" tests/gobject/bindings.vala
"$work/vala-test"

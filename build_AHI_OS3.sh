#!/bin/sh
set -e

export LC_ALL=C

if [ -n "${AMIGA_TOOLCHAIN_ENV:-}" ]; then
    . "$AMIGA_TOOLCHAIN_ENV"
fi

srcdir=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
build=${BUILD:-$(sh "$srcdir/config.guess")}
mkdir -p "${BUILD_DIR:-$srcdir/_build}"
cd "${BUILD_DIR:-$srcdir/_build}"

# bindist deletes its staging directory. Keep it private to this build.
DISTDIR=${DISTDIR:-$(pwd)/dist}
export DISTDIR

sh "$srcdir/configure" --host=m68k-amigaos --build="$build" \
    --with-cpu="${CPU:-68020-60}" "$@"
"${MAKE:-make}" -j"${JOBS:-1}" bindist

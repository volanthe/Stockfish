#!/usr/bin/env sh
set -eu

ROOT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)

detect_jobs() {
    if command -v nproc >/dev/null 2>&1; then
        nproc
    elif command -v getconf >/dev/null 2>&1; then
        getconf _NPROCESSORS_ONLN 2>/dev/null || echo 1
    else
        echo 1
    fi
}

detect_compilers() {
    OS_NAME=$(uname -o 2>/dev/null || uname -s)
    if [ "$OS_NAME" = "Android" ] || [ -n "${TERMUX_VERSION:-}" ]; then
        if command -v clang++ >/dev/null 2>&1; then
            SF_COMP=clang
            CLI_CXX=clang++
            return
        fi
    fi

    if command -v g++ >/dev/null 2>&1; then
        if g++ --version 2>/dev/null | grep -qi clang; then
            SF_COMP=clang
        else
            SF_COMP=gcc
        fi
        CLI_CXX=g++
        return
    fi

    if command -v clang++ >/dev/null 2>&1; then
        SF_COMP=clang
        CLI_CXX=clang++
        return
    fi

    echo "Error: no C++ compiler (g++ or clang++) found." >&2
    exit 1
}

JOBS=$(detect_jobs)
detect_compilers

if [ ! -x "$ROOT_DIR/src/stockfish" ]; then
    make -C "$ROOT_DIR/src" -j"$JOBS" build ARCH=native COMP="$SF_COMP"
fi

make -s -C "$ROOT_DIR/cli" -j"$JOBS" CXX="$CLI_CXX"

exec "$ROOT_DIR/cli/adjourn-cli" "$ROOT_DIR/src/stockfish" "$@"

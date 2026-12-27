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

detect_best_arch() {
    if [ -n "${ADJOURN_ARCH:-}" ]; then
        printf '%s\n' "$ADJOURN_ARCH"
        return
    fi

    BASE_ARCH=$(sh "$ROOT_DIR/scripts/get_native_properties.sh")
    UNAME_M=$(uname -m 2>/dev/null || echo "")

    if [ "$BASE_ARCH" = "armv8" ] && { [ "$UNAME_M" = "aarch64" ] || [ "$UNAME_M" = "arm64" ]; }; then
        if [ -r /proc/cpuinfo ] && grep -qiE 'asimddp|dotprod' /proc/cpuinfo 2>/dev/null; then
            printf 'armv8-dotprod\n'
            return
        fi
        PROBE_SRC=$(mktemp /tmp/adjourn_hwcap_XXXXXX.c)
        PROBE_BIN="${PROBE_SRC%.c}"
        cat << 'EOF' > "$PROBE_SRC"
#include <sys/auxv.h>
int main(void) {
    unsigned long hwcap = getauxval(AT_HWCAP);
    return (hwcap & (1UL << 20)) ? 0 : 1;
}
EOF
        if "$CLI_CXX" -x c "$PROBE_SRC" -o "$PROBE_BIN" 2>/dev/null && "$PROBE_BIN" 2>/dev/null; then
            rm -f "$PROBE_SRC" "$PROBE_BIN"
            printf 'armv8-dotprod\n'
            return
        fi
        rm -f "$PROBE_SRC" "$PROBE_BIN"
    fi

    printf '%s\n' "$BASE_ARCH"
}

find_llvm_profdata() {
    for cand in llvm-profdata llvm-profdata-20 llvm-profdata-19 llvm-profdata-18 llvm-profdata-17; do
        if command -v "$cand" >/dev/null 2>&1; then
            command -v "$cand"
            return 0
        fi
    done
    return 1
}

build_engine() {
    TARGET=profile-build
    EXTRA_MAKE_ARGS=""
    if [ "$SF_COMP" = "clang" ]; then
        if PROFDATA=$(find_llvm_profdata); then
            EXTRA_MAKE_ARGS="LLVM_PROFDATA=$PROFDATA"
        else
            echo "Warning: llvm-profdata not found; falling back to non-PGO build. Install llvm for profile-build." >&2
            TARGET=build
        fi
    fi

    make -C "$ROOT_DIR/src" net
    if [ -n "$EXTRA_MAKE_ARGS" ]; then
        CXXFLAGS="${CXXFLAGS:+$CXXFLAGS }-DNNUE_EMBEDDING_OFF" make -C "$ROOT_DIR/src" -j"$JOBS" "$TARGET" ARCH="$SF_ARCH" COMP="$SF_COMP" "$EXTRA_MAKE_ARGS"
    else
        CXXFLAGS="${CXXFLAGS:+$CXXFLAGS }-DNNUE_EMBEDDING_OFF" make -C "$ROOT_DIR/src" -j"$JOBS" "$TARGET" ARCH="$SF_ARCH" COMP="$SF_COMP"
    fi
}

download_syzygy() {
    DEST="${1:-${ADJOURN_SYZYGY_PATH:-$ROOT_DIR/syzygy}}"
    mkdir -p "$DEST"

    if command -v curl >/dev/null 2>&1; then
        FETCH_LIST="curl -fsSL"
        FETCH_FILE="curl -fsSL --retry 3 -o"
    elif command -v wget >/dev/null 2>&1; then
        FETCH_LIST="wget -qO-"
        FETCH_FILE="wget -q --tries=3 -O"
    else
        echo "Error: curl or wget is required to download Syzygy tablebases." >&2
        exit 1
    fi

    check_magic() {
        FILE="$1"
        EXPECTED="$2"
        [ -s "$FILE" ] || return 1
        MAGIC=$(od -An -tx1 -N4 "$FILE" 2>/dev/null | tr -d ' \n')
        [ "$MAGIC" = "$EXPECTED" ]
    }

    fetch_set() {
        BASE_URL="$1"
        EXT="$2"
        EXPECTED_MAGIC="$3"
        echo "Fetching $EXT index from $BASE_URL ..."
        FILES=$($FETCH_LIST "$BASE_URL" | grep -oE "[KQRBNP]+v[KQRBNP]+\.${EXT}" | sort -u)
        if [ -z "$FILES" ]; then
            echo "Error: failed to list .$EXT files from $BASE_URL" >&2
            return 1
        fi
        TOTAL=$(printf '%s\n' "$FILES" | wc -l | tr -d ' ')
        COUNT=0
        for F in $FILES; do
            COUNT=$((COUNT + 1))
            OUT="$DEST/$F"
            if check_magic "$OUT" "$EXPECTED_MAGIC"; then
                continue
            fi
            TMP="$OUT.part"
            rm -f "$TMP"
            echo "[$COUNT/$TOTAL] Downloading $F ..."
            $FETCH_FILE "$TMP" "${BASE_URL}${F}"
            if ! check_magic "$TMP" "$EXPECTED_MAGIC"; then
                rm -f "$TMP"
                echo "Error: checksum/magic validation failed for $F" >&2
                return 1
            fi
            mv -f "$TMP" "$OUT"
        done
    }

    fetch_set "https://tablebase.lichess.ovh/tables/standard/3-4-5-wdl/" "rtbw" "71e8235d"
    fetch_set "https://tablebase.lichess.ovh/tables/standard/3-4-5-dtz/" "rtbz" "d7660ca5"
    echo "Syzygy 5-piece tablebases ready in $DEST"
}

JOBS=$(detect_jobs)
detect_compilers
SF_ARCH=$(detect_best_arch)

CMD="${1:-}"

case "$CMD" in
    rebuild)
        make -C "$ROOT_DIR/src" clean
        build_engine
        make -C "$ROOT_DIR/cli" clean
        make -s -C "$ROOT_DIR/cli" -j"$JOBS" CXX="$CLI_CXX"
        ;;
    bench)
        if [ ! -x "$ROOT_DIR/src/stockfish" ]; then
            build_engine
        fi
        NNUE_FILE=$(sed -n 's/^#define EvalFileDefaultName "\([^"]*\)".*/\1/p' "$ROOT_DIR/src/evaluate.h")
        BENCH_OUT=$(mktemp)
        if ! "$ROOT_DIR/src/stockfish" bench >"$BENCH_OUT" 2>&1; then
            cat "$BENCH_OUT" >&2
            rm -f "$BENCH_OUT"
            exit 1
        fi
        SIG=$(grep "Nodes searched  :" "$BENCH_OUT" | awk '{print $4}')
        NPS=$(grep "Nodes/second    :" "$BENCH_OUT" | awk '{print $3}')
        rm -f "$BENCH_OUT"
        echo "ARCH      : $SF_ARCH"
        echo "NNUE file : $NNUE_FILE"
        echo "Signature : $SIG"
        echo "Nodes/s   : $NPS"
        ;;
    syzygy)
        shift
        download_syzygy "${1:-}"
        ;;
    *)
        if [ ! -x "$ROOT_DIR/src/stockfish" ]; then
            build_engine
        fi
        make -s -C "$ROOT_DIR/cli" -j"$JOBS" CXX="$CLI_CXX"
        exec "$ROOT_DIR/cli/adjourn-cli" "$ROOT_DIR/src/stockfish" "$@"
        ;;
esac

#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"
REPO_ROOT="$(cd "$SCRIPT_DIR/.." && pwd)"

if [ $# -lt 1 ]; then
    echo "Usage: $0 <path-to-GENESIS_G80_2018_DIS_GCS> [output_dir] [extra args...]"
    echo ""
    echo "Prerequisites (Ubuntu / Debian / WSL2):"
    echo "  sudo apt update && sudo apt install -y partclone e2fsprogs gcc-multilib libc6-i386 dash file binutils python3"
    echo "  (Optional for real D-Bus tests: sudo apt install -y libdbus-1-3:i386)"
    exit 1
fi

G80_DIR="$1"
shift
OUT_DIR="${1:-$REPO_ROOT/sd_output}"
if [ $# -ge 1 ]; then
    shift
fi

exec python3 "$SCRIPT_DIR/build_sd_package.py" --g80-dir "$G80_DIR" --output-dir "$OUT_DIR" "$@"

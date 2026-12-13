#!/bin/sh
# Builds core/ref_targets.h from the reference tracks listed in tools/ref_targets.tsv.
# Usage: tools/ref_targets.sh [REFS_DIR] (default /mnt/project-files). Needs ffmpeg.
set -e
REFS=${1:-/mnt/project-files}
WAVS=build/refs
mkdir -p "$WAVS"
set --
TAB=$(printf '\t')
while IFS="$TAB" read -r src name; do
    case "$src" in ''|'#'*) continue ;; esac
    wav="$WAVS/$(printf '%s' "$name" | tr ' ' '_').wav"
    if [ ! -s "$wav" ]; then
        ffmpeg -nostdin -loglevel error -y -i "$REFS/$src" -ar 48000 -ac 2 -c:a pcm_f32le "$wav"
    fi
    set -- "$@" "$wav@$name"
done < tools/ref_targets.tsv
build/host/match targets core/ref_targets.h "$@"

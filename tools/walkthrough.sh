#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Durchspiel-Skripte nacheinander in EINEM Spiel abspielen (docs/WALKTHROUGH.md).
# Aufruf: tools/walkthrough.sh [--save-load] <CD-Ordner|.cue> <Common-Ordner> [skript…]
# Ohne Skripte: alle tests/walkthrough/*.txt in Namensreihenfolge.
# --save-load: nach jedem Kapitel speichern, sofort laden und mit dem geladenen Stand weiterspielen.
# --skip: ungeduldiger Spieler – Sprache und Sequenzen werden weggeklickt, wo das Spiel es zulässt.
# --side: jeden Nebenweg tests/walkthrough/side/*.txt einzeln prüfen; die Kopfzeile `# nach: NN_name`
#         nennt das Hauptkapitel, bis zu dem vorher gespielt wird. Läuft parallel (RAH_JOBS).
#         `# nach: intro`: neues Spiel mit Intro (ohne --skip-intro), kein Kapitel davor; `# nach: start`: ohne Intro,
#         kein Kapitel davor.
# RAH_ARGS: weitere Schalter für das Programm; ein Nebenweg nennt seine mit `# schalter: --…`.
# RAH_BIN: anderes Programm als ./build/rentahero (z. B. Build mit --coverage).
set -euo pipefail
cd "$(dirname "$0")/.."
saveload=0
side=0
skip=0
while [ "${1:-}" = "--save-load" ] || [ "${1:-}" = "--side" ] || [ "${1:-}" = "--skip" ]; do
  [ "$1" = "--skip" ] && skip=1
  [ "$1" = "--save-load" ] && saveload=1
  [ "$1" = "--side" ] && side=1
  shift
done
cd_src=$1; common=$2; shift 2
if [ $side = 1 ]; then
  [ $# -gt 0 ] || set -- tests/walkthrough/side/*.txt
  # parallel (RAH_JOBS, Vorgabe: drei Viertel der Kerne, höchstens 12), Ausgabe danach in Skriptreihenfolge
  jobs=${RAH_JOBS:-$(( ($(nproc) * 3 + 3) / 4 ))}
  [ "$jobs" -gt 12 ] && [ -z "${RAH_JOBS:-}" ] && jobs=12
  # RAH_LOG_DIR: vollständige Ausgaben (<Nr>.full) dort behalten
  if [ -n "${RAH_LOG_DIR:-}" ]; then out=$RAH_LOG_DIR; mkdir -p "$out"
  else out=$(mktemp -d); trap 'rm -rf "$out"' EXIT; fi
  run_side() {  # <Nr> <Skript>
    local after f chapters=() found=0 st=0
    after=$(sed -n 's/^# nach: *\([^ ]*\).*/\1/p' "$2" | head -1)
    export RAH_ARGS="${RAH_ARGS:-} $(sed -n 's/^# schalter: *//p' "$2" | head -1)"
    [ "$after" = intro ] && { export RAH_INTRO=1; found=1; }
    [ "$after" = start ] && found=1
    [ $found = 0 ] && for f in tests/walkthrough/*.txt; do
      chapters+=("$f")
      [ "$(basename "$f" .txt)" = "$after" ] && { found=1; break; }
    done
    echo "=== Nebenweg $(basename "$2" .txt) (nach $after)" > "$out/$1.log"
    if [ $found = 0 ]; then
      echo "FEHLER: Kopfzeile '# nach: <Kapitel>' fehlt oder Kapitel unbekannt" >> "$out/$1.log"
      st=3
    else
      "$0" "$cd_src" "$common" "${chapters[@]}" "$2" > "$out/$1.full" 2>&1 || st=$?
      grep -aE 'FEHLER|fertig|^\[walk.*L[0-9]+: (expect|note)' "$out/$1.full" | tail -4 >> "$out/$1.log" || true
    fi
    echo "$st" > "$out/$1.rc"
  }
  n=0
  for s in "$@"; do
    while [ "$(jobs -rp | wc -l)" -ge "$jobs" ]; do wait -n || true; done
    run_side $n "$s" &
    n=$((n + 1))
  done
  wait
  rc=0
  for ((i = 0; i < n; i++)); do
    cat "$out/$i.log"
    [ "$(cat "$out/$i.rc" 2>/dev/null)" = 0 ] || { rc=3; echo "--- FEHLGESCHLAGEN"; }
  done
  exit $rc
fi
[ $# -gt 0 ] || set -- tests/walkthrough/*.txt
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
[ $skip = 1 ] && echo 'skipping on' >> "$tmp/all.txt"
for f in "$@"; do
  cat "$f"
  echo
  # nicht nach dem letzten Kapitel (endet mit `end`)
  if [ $saveload = 1 ] && ! grep -qx 'end[[:space:]#]*.*' "$f"; then
    k=$(basename "$f" .txt)
    printf 'save %s\nload %s\n' "$k" "$k"
  fi
done >> "$tmp/all.txt"
SDL_VIDEO_DRIVER=${SDL_VIDEO_DRIVER:-offscreen} "${RAH_BIN:-./build/rentahero}" --cd "$cd_src" --common "$common" \
  --play $([ -n "${RAH_INTRO:-}" ] || echo --skip-intro) --no-auto-load --save-dir "$tmp/save" --hidden --virtual-clock 20 ${RAH_ARGS:-} \
  --walkthrough "$tmp/all.txt" 2>&1 | grep -aE '^\[walk|^Schauplatz|Unknown_Event'

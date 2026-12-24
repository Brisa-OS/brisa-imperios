#!/bin/bash
# fase2-arte.sh — renderiza só os trabalhos novos (fase2.json) sobre uma cópia dos quadros já prontos e roda o pos.py
# com os atlas da Fase 2 (grupos2.json). Mesmas regras do imperios-arte.sh: nice 15, ionice ociosa, ≤ 6 threads.
set -uo pipefail
AQUI=$(cd "$(dirname "$0")" && pwd)
BASE=${BASE:-/srv/brisa-imperios}
ANT=${ANT:-$BASE/saida/20261220-0926/render}
TRAB=${1:-$AQUI/fase2.json}
export ZAD_RAIZ=$BASE/0ad/art THREADS=${THREADS:-6}
[ "$THREADS" -le 6 ] || exit 2
SAI=$BASE/saida/$(date +%Y%m%d-%H%M)-f2
LOG=$BASE/logs/arte-$(basename "$SAI").log
mkdir -p "$SAI/final"
cp -a "$ANT" "$SAI/render"
t0=$(date +%s)
echo "== render $TRAB -> $SAI" > "$LOG"
nice -n 15 ionice -c3 "$BASE/ferramentas/blender/blender" -b --factory-startup -t "$THREADS" -P "$AQUI/renderiza.py" -- "$TRAB" "$SAI/render" >> "$LOG" 2>&1 || echo "FALHA blender" >> "$LOG"
echo "== render $(( $(date +%s) - t0 )) s" >> "$LOG"
GRUPOS_JSON=$AQUI/grupos2.json nice -n 15 ionice -c3 python3 "$AQUI/pos.py" "$SAI/render" "$SAI/final" >> "$LOG" 2>&1
rc=$?
echo "== total $(( $(date +%s) - t0 )) s rc=$rc saida $SAI" >> "$LOG"
ln -sfn "$SAI" "$BASE/saida/ultima-f2"
exit $rc

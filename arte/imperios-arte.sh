#!/bin/bash
# imperios-arte.sh — linha de arte do Brisa Impérios (Fase 0), roda no servidor de build.
# Uso: imperios-arte.sh [trabalhos.json]   (padrão: fase0.json ao lado deste script)
# Variáveis: BASE (/srv/brisa-imperios), THREADS (6, máximo combinado), AMOSTRAS (24), PPM (34).
# Sempre com prioridade baixa (nice 15 + ionice ociosa): o servidor também roda serviços do Brisa.
set -euo pipefail
AQUI=$(cd "$(dirname "$0")" && pwd)
BASE=${BASE:-/srv/brisa-imperios}
TRAB=${1:-$AQUI/fase0.json}
BLENDER=${BLENDER:-$BASE/ferramentas/blender/blender}
export ZAD_RAIZ=${ZAD_RAIZ:-$BASE/0ad/art}
export THREADS=${THREADS:-6}
[ "$THREADS" -le 6 ] || { echo "THREADS > 6 não é permitido neste servidor" >&2; exit 2; }
CARIMBO=$(date +%Y%m%d-%H%M)
SAI=$BASE/saida/$CARIMBO
LOG=$BASE/logs/arte-$CARIMBO.log
mkdir -p "$SAI/render" "$SAI/final" "$BASE/logs"
echo "== render ($TRAB) -> $SAI" | tee "$LOG"
t0=$(date +%s)
nice -n 15 ionice -c3 "$BLENDER" -b --factory-startup -t "$THREADS" -P "$AQUI/renderiza.py" -- "$TRAB" "$SAI/render" >>"$LOG" 2>&1 \
  || { echo "FALHA no Blender (ver $LOG)"; tail -20 "$LOG"; exit 1; }
grep -E "^FEITO|^AVISO" "$LOG" || true
t1=$(date +%s)
echo "== render: $((t1 - t0)) s" | tee -a "$LOG"
echo "== pós-processamento" | tee -a "$LOG"
nice -n 15 ionice -c3 python3 "$AQUI/pos.py" "$SAI/render" "$SAI/final" 2>&1 | tee -a "$LOG"
rc=${PIPESTATUS[0]}
echo "== total: $(( $(date +%s) - t0 )) s; saída $SAI/final; rc=$rc" | tee -a "$LOG"
ln -sfn "$SAI" "$BASE/saida/ultima"
exit "$rc"

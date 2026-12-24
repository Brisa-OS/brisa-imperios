#!/bin/sh
# mede-saida.sh — quanto o jogo leva para fechar com SIGTERM numa tela (PC/Xvfb ou tablet). Uso: DIR=... sh mede-saida.sh [args do jogo]
DIR=${DIR:-/tmp/imperios}; PERF=/tmp/imperios-perfil-saida; EST=/tmp/imperios-estado-saida.txt
rm -rf "$PERF"; mkdir -p "$PERF"; rm -f "$EST"
IMPERIOS_PERFIL=$PERF IMPERIOS_DADOS="$DIR/dados" "$DIR/imperios" --estado "$EST" --sem-abertura "$@" > /tmp/imperios-saida-saida.txt 2>&1 3>&- 9>&- &
P=$!
i=0; while [ ! -s "$EST" ] && [ $i -lt 300 ]; do sleep 0.1; i=$((i + 1)); done; sleep 1
read u0 _ < /proc/uptime; kill -TERM $P
i=0; while kill -0 $P 2>/dev/null && [ $i -lt 100 ]; do sleep 0.05; i=$((i + 1)); done
read u1 _ < /proc/uptime
echo "tela $(awk '$1=="tela"{print $2; exit}' "$EST"): fechou em $(awk -v a=$u0 -v b=$u1 'BEGIN{printf "%.2f", b-a}') s"; grep "saída\|saindo" /tmp/imperios-saida-saida.txt

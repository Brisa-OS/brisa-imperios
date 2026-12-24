#!/bin/sh
# teste-duplo.sh — repete N vezes o toque duplo numa aldeã que está coletando (a mesma situação do passo 5 do
# teste-toque, que falhava de vez em quando: 1 de 4 aldeãs). Relatório em /tmp/imperios-duplo.txt.
#   PC/Xvfb: MODO=pc DIR=... sh teste-duplo.sh [N]      (xdotool: o SDL faz do mouse um toque)
#   tablet:  DIR=/tmp/imperios flock /tmp/tablet-teste.lock sh teste-duplo.sh [N]   (dedo virtual imperios-toque)
DIR=${DIR:-/tmp/imperios}; N=${1:-50}
EST=/tmp/imperios-estado-duplo.txt; REL=/tmp/imperios-duplo.txt
export DISPLAY=${DISPLAY:-:0}
PERF=/tmp/imperios-perfil-duplo; rm -rf "$PERF"; mkdir -p "$PERF"
printf 'nome=Teste\nabertura=0\naparelho=0000000000000001\n' > "$PERF/perfil"
: > "$REL"; anota() { echo "$*" | tee -a "$REL"; }
campo() { awk -v k="$1" '$1 == k { $1 = ""; sub(/^ /, ""); print; exit }' "$EST"; }
ent_id() {   # o jogo regrava o estado a cada 0,5 s: lido no meio, volta vazio → tenta de novo
    for _t in 1 2 3 4 5; do _r=$(awk -v id="$1" '$1 == "ent" && $2 == id { print $5, $6, $7; exit }' "$EST"); [ -n "$_r" ] && break; sleep 0.05; done
    echo "$_r"; }
conta_ent() { awk -v t="$1" -v d="$2" '$1 == "ent" && $3 == t && $4 == d { n++ } END { print n + 0 }' "$EST"; }
if [ "$MODO" = pc ]; then
    toque() { xdotool mousemove "$1" "$2" click 1; }
    duplo() { xdotool mousemove "$1" "$2" click --repeat 2 --delay 180 1; }
else
    rm -f /tmp/imperios-fifo-d /tmp/imperios-toque-d.out; mkfifo /tmp/imperios-fifo-d
    "$DIR/imperios-toque" < /tmp/imperios-fifo-d > /tmp/imperios-toque-d.out 2>&1 3>&- 9>&- &
    PT=$!; exec 3> /tmp/imperios-fifo-d; n_ok=0
    gesto() { echo "$*" >&3; n_ok=$((n_ok + 1)); i=0
        while [ "$(grep -c '^ok' /tmp/imperios-toque-d.out)" -lt "$n_ok" ] && [ $i -lt 100 ]; do sleep 0.1; i=$((i + 1)); done; }
    i=0; while ! grep -q pronto /tmp/imperios-toque-d.out && [ $i -lt 100 ]; do sleep 0.1; i=$((i + 1)); done
    toque() { gesto toque "$1" "$2"; }
    duplo() { gesto duplo "$1" "$2"; }
fi
trap 'kill $PJ 2>/dev/null; [ -n "$PT" ] && kill $PT 2>/dev/null; sleep 1; kill -9 $PJ 2>/dev/null' EXIT
trap 'exit 1' INT TERM HUP
rm -f "$EST"
IMPERIOS_PERFIL=$PERF IMPERIOS_DADOS="$DIR/dados" "$DIR/imperios" --estado "$EST" --semente 7 --sem-abertura --direto --recursos 2000 > /tmp/imperios-saida-duplo.txt 2>&1 3>&- 9>&- &
PJ=$!
i=0; while [ ! -s "$EST" ] && [ $i -lt 200 ]; do sleep 0.1; i=$((i + 1)); done
sleep 6
# a aldeã do teste-toque: a primeira, mandada coletar na árvore mais próxima (anda entre a árvore e o centro)
set -- $(awk '$1 == "ent" && $3 == "aldea" && $4 == 0 { print $2, $5, $6; exit }' "$EST"); AID=$1; AX=$2; AY=$3
toque "$AX" "$AY"; sleep 1
ARV=$(awk -v x="$AX" -v y="$AY" '$1 == "ent" && $3 == "arvore" { d = ($5-x)*($5-x) + ($6-y)*($6-y); if (!m || d < m) { m = d; l = $5 " " $6 } } END { print l }' "$EST")
toque $ARV; sleep 3
ok=0; falha=0
for r in $(seq 1 "$N"); do
    if [ "$CENARIO" = anda ]; then   # como no teste-toque: a aldeã andando, posição do estado com até 0,5 s de atraso
        set -- $(ent_id "$AID"); toque "$1" "$2"; sleep 0.5
        [ $((r % 2)) = 0 ] && dx=70 || dx=-70; toque $(($1 + dx)) $(($2 + 20)); sleep 0.7
    fi
    set -- $(ent_id "$AID"); x=$1; y=$2
    duplo "$x" "$y"; sleep 1
    NA=$(conta_ent aldea 0); set -- $(campo sel); s=$1
    if [ "$s" = "$NA" ]; then ok=$((ok + 1)); else falha=$((falha + 1)); anota "FALHA  volta $r: $s de $NA aldeãs (toque em $x,$y; aldeã agora em $(ent_id "$AID"))"; fi
    toque "$x" "$y"; sleep 0.6   # volta a 1 selecionada (o próximo duplo parte do mesmo ponto do teste-toque)
done
anota "== toque duplo: $ok de $N ($falha falhas)"
[ $falha = 0 ]

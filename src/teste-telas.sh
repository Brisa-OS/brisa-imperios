#!/bin/sh
# teste-telas.sh — teste automático das telas fora da partida do Brisa Impérios (Fase 2b), NO TABLET, pelo toque de
# verdade (uinput → X → SDL) e pelo estado que o jogo publica (--estado):
#   abertura completa (tempo, CPU, RAM) e pulada com um toque; nome do jogador na 1ª vez (com acentos, pelo xdotool);
#   vitória e derrota forçadas (--teste-vitoria/--teste-derrota) gravando no ranking; tela Ranking (top 10, filtro por
#   civilização) e persistência depois de reabrir.
# Relatório em /tmp/imperios-telas.txt; capturas (quadros para o GIF) em /tmp/imperios-capturas-telas/.
# Uso (por SSH, ninguém tocando a tela): DIR=/tmp/imperios flock /tmp/tablet-teste.lock sh teste-telas.sh
DIR=${DIR:-/tmp/imperios}
EST=/tmp/imperios-estado-telas.txt
REL=/tmp/imperios-telas.txt
CAP=/tmp/imperios-capturas-telas
PERF=/tmp/imperios-perfil-telas
export DISPLAY=:0
ok=0; falha=0
: > "$REL"; rm -rf "$CAP" "$PERF"; mkdir -p "$CAP" "$PERF"; rm -f "$EST"
anota() { echo "$*" | tee -a "$REL"; }
confere() { if [ "$1" = 1 ]; then ok=$((ok + 1)); anota "OK     $2"; else falha=$((falha + 1)); anota "FALHA  $2"; fi; }
campo() { awk -v k="$1" '$1 == k { $1 = ""; sub(/^ /, ""); print; exit }' "$EST"; }
fresco() { sleep 1; }
botao() { awk -v a="$1" '$1 == "botao" && $2 == a { print $3, $4; exit }' "$EST"; }
botao_arg() { awk -v a="$1" -v g="$2" '$1 == "botao" && $2 == a && $8 == g { print $3, $4; exit }' "$EST"; }
captura_tela() { timeout -k 3 15 captura >/dev/null 2>&1 || anota "       (captura não respondeu em 15 s: $1)"; f=$(ls -t /root/Imagens/Capturas/*.png 2>/dev/null | head -1); [ -n "$f" ] && mv "$f" "$CAP/$1.png"; }
agora_ms() { read u _ < /proc/uptime; echo "${u%.*}${u#*.}0"; }
cpu_de() {
    c0=$(awk '{print $14 + $15}' /proc/$1/stat); u0=$(cut -d' ' -f1 /proc/uptime); sleep "$2"
    c1=$(awk '{print $14 + $15}' /proc/$1/stat); u1=$(cut -d' ' -f1 /proc/uptime)
    awk -v a="$c0" -v b="$c1" -v u="$u0" -v v="$u1" 'BEGIN{printf "%.0f", (b - a) / (v - u)}'
}
espera_tela() {   # espera_tela NOME SEG → 1 se chegou
    i=0; while [ "$(campo tela | cut -d' ' -f1)" != "$1" ] && [ $i -lt $(($2 * 10)) ]; do sleep 0.1; i=$((i + 1)); done
    [ "$(campo tela | cut -d' ' -f1)" = "$1" ] && echo 1
}
B_MENU=5; B_NOVO=9; B_RANKING=16; B_ABERTURA=17; B_FILTRO=18; B_RK_VOLTA=19; B_NOME_OK=20; B_NOME_PULA=21; B_FIM_MENU=22
B_RK_CEN=43

rm -f /tmp/imperios-fifo /tmp/imperios-toque.out; mkfifo /tmp/imperios-fifo
"$DIR/imperios-toque" < /tmp/imperios-fifo > /tmp/imperios-toque.out 2>&1 3>&- 9>&- &
PT=$!
trap 'kill $PJ $PT 2>/dev/null; sleep 1; kill -9 $PJ $PT 2>/dev/null' EXIT
trap 'exit 1' INT TERM HUP
exec 3> /tmp/imperios-fifo
n_ok=0
gesto() {
    echo "$*" >&3; n_ok=$((n_ok + 1)); i=0
    while [ "$(grep -c '^ok' /tmp/imperios-toque.out)" -lt "$n_ok" ] && [ $i -lt 100 ]; do sleep 0.1; i=$((i + 1)); done
}
i=0; while ! grep -q pronto /tmp/imperios-toque.out && [ $i -lt 100 ]; do sleep 0.1; i=$((i + 1)); done
anota "dedo virtual: $(head -1 /tmp/imperios-toque.out)"

abre() {   # abre ARGS... (perfil em $PERF)
    rm -f "$EST"
    IMPERIOS_PERFIL=$PERF IMPERIOS_DADOS="$DIR/dados" "$DIR/imperios" --estado "$EST" --semente 7 --direto "$@" > /tmp/imperios-saida-telas.txt 2>&1 3>&- 9>&- &
    PJ=$!
    i=0; while [ ! -s "$EST" ] && [ $i -lt 200 ]; do sleep 0.1; i=$((i + 1)); done
    if [ ! -s "$EST" ]; then   # o jogo não respondeu: diagnóstico e fim (nada de seguir tocando às cegas)
        anota "FALHA  o jogo não publicou o estado em 20 s; abortado. Threads (wchan): $(for t in /proc/$PJ/task/*; do printf '%s:%s ' "$(cat $t/comm 2>/dev/null)" "$(cat $t/wchan 2>/dev/null)"; done) | estado $(cut -d' ' -f3 /proc/$PJ/stat 2>/dev/null) | $(tail -2 "/tmp/imperios-saida-telas.txt" | tr '\n' ' ')"
        falha=$((falha + 1)); anota "== $ok OK, $falha falhas (abortado)"; exit 3
    fi
}
fecha() { kill $PJ 2>/dev/null; sleep 1; kill -9 $PJ 2>/dev/null; }
perfil() { printf 'nome=%s\nabertura=%s\naparelho=00000000000000aa\n' "$1" "$2" > "$PERF/perfil"; }
gira=$(gira-tela atual 2>/dev/null); [ -n "$gira" ] && [ "$gira" != normal ] && gira-tela normal

# 1. abertura completa, sem tocar: duração, CPU, RAM; quadros para o GIF numa segunda volta
perfil Teste 1
abre
confere "$(espera_tela abertura 3)" "a abertura começa ao abrir o jogo ($(campo tela))"
CPUA=$(cpu_de $PJ 6)
i=0; while [ "$(campo tela | cut -d' ' -f1)" = abertura ] && [ $i -lt 60 ]; do sleep 0.2; i=$((i + 1)); done
set -- $(campo abertura); DUR=$1; PUL=$2; R0=$3; RP=$4
confere "$([ "$DUR" -ge 7000 ] && [ "$DUR" -le 8000 ] && [ "$PUL" = 0 ] && echo 1)" "abertura inteira em $DUR ms (meta ≤ 8 s), sem toque"
confere "$([ $((RP - R0)) -le 20480 ] && echo 1)" "RAM na abertura: RSS $R0 → pico $RP kB (+$((RP - R0)) kB; meta ≤ 20 MB)"
confere "$([ "$CPUA" -le 95 ] && echo 1)" "CPU do jogo na abertura: $CPUA% (30 q/s animando)"
set -- $(campo fps); anota "       q/s depois da abertura: $1"
confere "$([ "$(campo tela | cut -d' ' -f1)" = jogo ] && echo 1)" "depois da abertura, a partida ($(campo tela))"
fecha
QD=/tmp/imperios-quadros; rm -rf "$QD"; mkdir -p "$QD"
abre --quadros "$QD"
espera_tela abertura 3 >/dev/null; sleep 1; captura_tela abertura-captura
i=0; while [ "$(campo tela | cut -d' ' -f1)" = abertura ] && [ $i -lt 100 ]; do sleep 0.2; i=$((i + 1)); done
anota "       $(ls "$QD" | grep -c abertura) quadros da abertura gravados pelo jogo (--quadros) para o GIF"
fecha

# 2. abertura pulada com um toque
abre
espera_tela abertura 3 >/dev/null; sleep 1.5
gesto toque 400 240; fresco
set -- $(campo abertura)
confere "$([ "$(campo tela | cut -d' ' -f1)" = jogo ] && [ "$2" = 1 ] && [ "$1" -lt 4000 ] && echo 1)" "um toque pula a abertura (durou $1 ms, pulou $2, tela $(campo tela | cut -d' ' -f1))"
fecha

# 3. nome na 1ª vez (perfil vazio), pelo teclado PRÓPRIO do jogo (o do sistema redimensionava a janela GL e a GPU travou
#    em 20/12): toque em cada tecla, acentos na 2ª página, maiúscula automática no começo das palavras; campo no alto
rm -f "$PERF/perfil"
abre --sem-abertura
confere "$(espera_tela nome 3)" "1ª vez: pede o nome do jogador"
sleep 1
TEC=0; pidof svkbd-mobile-intl >/dev/null 2>&1 && TEC=1; pidof brisa-teclado >/dev/null 2>&1 && TEC=1
NT=$(awk '$1 == "tecla" { n++ } END { print n + 0 }' "$EST")
set -- $(botao $B_NOME_OK); OKY=$2
set -- $(awk '$1 == "tecla" && $2 == "q" { print $4; exit }' "$EST"); QY=$1
confere "$([ "$TEC" = 0 ] && [ "$NT" -ge 30 ] && [ -n "$OKY" ] && [ "$OKY" -lt "${QY:-0}" ] && echo 1)" "teclado próprio na tela ($NT teclas, o do sistema fechado: $TEC), campo/OK (y $OKY) acima das teclas (y $QY)"
tec() { set -- $(awk -v k="$1" '$1 == "tecla" && $2 == k { print $3, $4; exit }' "$EST"); [ -n "$1" ] && gesto toque "$1" "$2"; sleep 0.3; }
tem_tecla() { awk -v k="$1" '$1 == "tecla" && $2 == k { f = 1 } END { exit !f }' "$EST"; }
pag() {   # troca a página e espera o estado mostrar as teclas dela (rodada 6: lia o estado velho e perdia "é" e "ç")
    if tem_tecla q; then nova=á; else nova=q; fi
    tec pag; i=0; while ! tem_tecla "$nova" && [ $i -lt 30 ]; do sleep 0.1; i=$((i + 1)); done
}
for k in j o s; do tec $k; done; pag; tec é; pag; tec esp
for k in c o n c e i; do tec $k; done; pag; tec ç; tec ã; pag; tec o
espera_campo() { i=0; while [ "$(campo campo)" != "$1" ] && [ $i -lt 30 ]; do sleep 0.1; i=$((i + 1)); done; }   # estado a cada 0,5 s (rodada 8: conferia o velho)
espera_campo "José Conceição"
confere "$([ "$(campo campo)" = "José Conceição" ] && echo 1)" "digitado no toque, com acentos e maiúsculas: '$(campo campo)'"
captura_tela nome-1
tec apaga; espera_campo "José Conceiçã"
confere "$([ "$(campo campo)" = "José Conceiçã" ] && echo 1)" "⌫ apaga a letra inteira (UTF-8): '$(campo campo)'"
tec o; sleep 0.6; captura_tela nome-2
set -- $(botao $B_NOME_OK); gesto toque "$1" "$2"; fresco
confere "$([ "$(campo tela | cut -d' ' -f1)" = jogo ] && grep -q '^nome=José Conceição$' "$PERF/perfil" && echo 1)" "OK grava o perfil ($(grep nome= "$PERF/perfil"))"
fecha
abre --sem-abertura; sleep 2
confere "$([ "$(campo tela | cut -d' ' -f1)" = jogo ] && echo 1)" "reaberto: não pede o nome de novo ($(campo perfil))"
fecha

# 4. vitória forçada: bandeira, comemoração, painel, ranking
perfil "José Conceição" 0
abre --sem-abertura --teste-vitoria 3 --quadros "$QD"
confere "$(espera_tela fim 12)" "vitória: a tela de fim aparece"
for k in 1 2 3; do sleep 0.7; captura_tela "vitoria-$k"; done
set -- $(campo fim); FV=$1; FP=$2; FPOS=$3; FREC=$4; FGR=$5
confere "$([ "$FV" = 1 ] && [ "$FGR" = 1 ] && [ "$FPOS" = 0 ] && [ "$FREC" = 1 ] && echo 1)" "vitória gravada no ranking: $FP pontos, posição $((FPOS + 1)), recorde $FREC"
gesto toque 400 240; fresco; sleep 0.6
set -- $(botao $B_NOVO); N1="$1 $2"; set -- $(botao $B_FIM_MENU)
confere "$([ -n "${N1% *}" ] && [ -n "$1" ] && echo 1)" "toque pula para o painel: botões Jogar de novo ($N1) e Menu ($1 $2)"
captura_tela vitoria-painel
# Fase 3: o nível da IA (padrão normal) vai para o ranking
L=$(grep -vc '^#' "$PERF/ranking")
confere "$([ "$L" = 1 ] && grep -q "José Conceição.atenas.normal.vitoria" "$PERF/ranking" && echo 1)" "arquivo do ranking: $L partida ($(grep -v '^#' "$PERF/ranking" | cut -f3-8 | tr '\t' ' '))"
set -- $(botao $B_FIM_MENU); gesto toque "$1" "$2"; fresco
set -- $(botao $B_RANKING); [ -n "$1" ] && gesto toque "$1" "$2"; fresco
set -- $(campo rank)
confere "$([ "$(campo tela | cut -d' ' -f1)" = ranking ] && [ "$1" = 1 ] && echo 1)" "Menu → Ranking: $1 partida, mostrando $3"
captura_tela ranking-1
fecha

# 5. derrota forçada (Romanos): versão sóbria; Jogar de novo; persistência e filtro depois de reabrir
abre --sem-abertura --teste-derrota 3 --civ 1 --quadros "$QD"
confere "$(espera_tela fim 12)" "derrota: a tela de fim aparece"
sleep 1.5; captura_tela derrota-1
set -- $(campo fim)
confere "$([ "$1" = 0 ] && [ "$5" = 1 ] && [ "$3" = 1 ] && echo 1)" "derrota gravada: $2 pontos, posição $(($3 + 1)) (vitórias antes das derrotas)"
gesto toque 400 240; fresco; sleep 0.6; captura_tela derrota-painel
set -- $(botao $B_NOVO); gesto toque "$1" "$2"; fresco
confere "$([ "$(campo tela | cut -d' ' -f1)" = jogo ] && [ "$(campo vencedor)" = -1 ] && echo 1)" "Jogar de novo começa outra partida (vencedor $(campo vencedor))"
fecha
abre --sem-abertura
set -- $(botao $B_MENU); gesto toque "$1" "$2"; fresco
set -- $(botao $B_RANKING); gesto toque "$1" "$2"; fresco
set -- $(campo rank); NT=$1
P1=$(awk '$1 == "rankl" && $2 == 1 { print $4; exit }' "$EST"); P2=$(awk '$1 == "rankl" && $2 == 2 { print $4; exit }' "$EST")
confere "$([ "$NT" = 2 ] && [ "$P1" = 1 ] && [ "$P2" = 0 ] && echo 1)" "reaberto: o ranking tem $NT partidas, vitória antes da derrota ($P1 $P2)"
set -- $(botao_arg $B_FILTRO 1); gesto toque "$1" "$2"; fresco
set -- $(campo rank); NR=$3; C1=$(awk '$1 == "rankl" { print $3; exit }' "$EST")
captura_tela ranking-romanos
set -- $(botao_arg $B_FILTRO 0); gesto toque "$1" "$2"; fresco
set -- $(campo rank); NA=$3
confere "$([ "$NR" = 1 ] && [ "$C1" = 1 ] && [ "$NA" = 1 ] && echo 1)" "filtro por civilização: Romanos $NR, Atenienses $NA"
set -- $(botao $B_RK_VOLTA); gesto toque "$1" "$2"; fresco
set -- $(botao $B_ABERTURA); gesto toque "$1" "$2"; fresco
confere "$(grep -q '^abertura=1$' "$PERF/perfil" && echo 1)" "Menu → Abertura: liga/desliga e grava no perfil ($(grep abertura= "$PERF/perfil"))"
CPUP=$(cpu_de $PJ 5)
confere "$([ "$CPUP" -le 10 ] && echo 1)" "CPU no menu, parado: $CPUP%"
fecha

# 6. cenário (F3.4): vitória no cenário entra no ranking dele; "Jogar de novo" repete o cenário; Ranking abre na classificação dele
abre --sem-abertura --cenario acampamento --teste-vitoria 3
set -- $(campo cenario)
confere "$([ "$1" = acampamento ] && [ "$2" = destruir ] && [ "$4" = 1 ] && echo 1)" "--cenario acampamento: partida do cenário (tipo $2, faltam $3 s, acampamento de pé $4)"
confere "$(espera_tela fim 12)" "cenário: vitória forçada mostra a tela de fim"
set -- $(campo fim); FV=$1; FPOS=$3
L=$(grep -v '^#' "$PERF/ranking" | grep -c "	acampamento$")
confere "$([ "$FV" = 1 ] && [ "$FPOS" = 0 ] && [ "$L" = 1 ] && echo 1)" "vitória no cenário gravada com a coluna do cenário ($L linha; 1º lugar no cenário: posição $((FPOS + 1)))"
gesto toque 400 240; fresco; sleep 0.6
set -- $(botao $B_NOVO); gesto toque "$1" "$2"; fresco
set -- $(campo cenario)
confere "$([ "$(campo tela | cut -d' ' -f1)" = jogo ] && [ "$1" = acampamento ] && [ "$(campo vencedor)" = -1 ] && [ "$3" -ge 890 ] && echo 1)" "Jogar de novo repete o cenário ($1, faltam $3 s)"
set -- $(botao $B_MENU); gesto toque "$1" "$2"; fresco
set -- $(botao $B_RANKING); [ -n "$1" ] && gesto toque "$1" "$2"; fresco
set -- $(campo rank); RC=$4; RV=$3
captura_tela ranking-cenario
set -- $(botao_arg $B_FILTRO -1); gesto toque "$1" "$2"; fresco
set -- $(campo rank); LV=$3; LC=$4
set -- $(botao $B_RK_CEN); gesto toque "$1" "$2"; fresco
set -- $(campo rank); DC=$4; DV=$3
confere "$([ "$RC" = acampamento ] && [ "$RV" = 1 ] && [ "$LC" = - ] && [ "$LV" = 2 ] && [ "$DC" = defender ] && [ "$DV" = 0 ] && echo 1)" "Ranking por cenário: acampamento $RV; Todas (partidas livres) $LV; próximo cenário $DC $DV"
fecha

exec 3>&-; sleep 0.5; kill $PT 2>/dev/null
[ -n "$gira" ] && [ "$gira" != normal ] && gira-tela "$gira"
CORE=$(ls /mnt/sd/logs/cores/ 2>/dev/null | grep -c imperios)
confere "$([ "$CORE" = 0 ] && echo 1)" "sem core do imperios"
anota "== $ok OK, $falha falhas ($(awk -v a=$ok -v b=$falha 'BEGIN{printf "%.1f", 100*a/(a+b)}')%)"
[ "$falha" = 0 ]

#!/bin/sh
# teste-toque.sh — teste automático do Brisa Impérios (Fase 2) NO TABLET, pelo toque de verdade (uinput → X → SDL).
# Abre o jogo, faz os gestos do docs/29 §5 com o imperios-toque e confere o resultado no arquivo de estado que o
# jogo publica (--estado). Relatório em /tmp/imperios-toque.txt; capturas em /tmp/imperios-capturas/.
# Uso (por SSH, ninguém tocando a tela): DIR=/tmp/imperios flock /tmp/tablet-teste.lock sh teste-toque.sh
DIR=${DIR:-/tmp/imperios}
EST=/tmp/imperios-estado.txt
REL=/tmp/imperios-toque.txt
CAP=/tmp/imperios-capturas
export DISPLAY=:0
# perfil de teste pronto (nome e sem abertura): a abertura, o nome e o ranking têm o teste-telas.sh
PERF=/tmp/imperios-perfil-toque; rm -rf "$PERF"; mkdir -p "$PERF"
printf 'nome=Teste\nabertura=0\naparelho=0000000000000001\n' > "$PERF/perfil"
ok=0; falha=0
: > "$REL"; rm -rf "$CAP"; mkdir -p "$CAP"; rm -f "$EST"
anota() { echo "$*" | tee -a "$REL"; }
confere() { if [ "$1" = 1 ]; then ok=$((ok + 1)); anota "OK     $2"; else falha=$((falha + 1)); anota "FALHA  $2"; fi; }
campo() { awk -v k="$1" '$1 == k { $1 = ""; sub(/^ /, ""); print; exit }' "$EST"; }
fresco() { sleep 1; }   # o jogo grava o estado a cada 0,5 s
# ent: id nome dono x y ordem estado alvo carga pronto nfila → ent_de TIPO DONO = "id x y ordem estado alvo carga"
ent_de() { awk -v t="$1" -v d="$2" '$1 == "ent" && $3 == t && $4 == d { print $2, $5, $6, $7, $8, $9, $10; exit }' "$EST"; }
ent_id() { awk -v id="$1" '$1 == "ent" && $2 == id { print $5, $6, $7, $8, $9, $10, $11, $12; exit }' "$EST"; }
conta_ent() { awk -v t="$1" -v d="$2" '$1 == "ent" && $3 == t && $4 == d { n++ } END { print n + 0 }' "$EST"; }
# botao acao x y w h ativo arg rótulo
botao() { awk -v a="$1" '$1 == "botao" && $2 == a { print $3, $4; exit }' "$EST"; }
botao_arg() { awk -v a="$1" -v g="$2" '$1 == "botao" && $2 == a && $8 == g { print $3, $4; exit }' "$EST"; }
menub() { awk -v a="$1" '$1 == "menub" && $2 == a { print $3, $4; exit }' "$EST"; }
captura_tela() { timeout -k 3 15 captura >/dev/null 2>&1 || anota "       (captura não respondeu em 15 s: $1)"; f=$(ls -t /root/Imagens/Capturas/*.png 2>/dev/null | head -1); [ -n "$f" ] && mv "$f" "$CAP/$1.png"; }
cpu_de() {   # cpu_de PID SEG → % de CPU do processo no intervalo
    c0=$(awk '{print $14 + $15}' /proc/$1/stat); u0=$(cut -d' ' -f1 /proc/uptime); sleep "$2"
    c1=$(awk '{print $14 + $15}' /proc/$1/stat); u1=$(cut -d' ' -f1 /proc/uptime)
    awk -v a="$c0" -v b="$c1" -v u="$u0" -v v="$u1" 'BEGIN{printf "%.0f", (b - a) / (v - u)}'
}
# ações dos botões (tela.c)
B_FUNDA=0; B_TREINA=1; B_ERA=2; B_PARA=3; B_OCIOSA=4; B_MENU=5; B_CONSTRUIR=6; B_VOLTA=7; B_CONTINUA=8; B_FUND_OK=45
B_AMOVER=13; B_TRABALHO=14; B_RECUA=15
T_ALDEA=0; T_CASA=7; T_QUARTEL=11

# dedo virtual num pipe (fica aberto durante o teste)
rm -f /tmp/imperios-fifo /tmp/imperios-toque.out; mkfifo /tmp/imperios-fifo
"$DIR/imperios-toque" < /tmp/imperios-fifo > /tmp/imperios-toque.out 2>&1 3>&- 9>&- &
PT=$!
trap 'kill $PJ $PT 2>/dev/null; sleep 1; kill -9 $PJ $PT 2>/dev/null' EXIT
trap 'exit 1' INT TERM HUP
exec 3> /tmp/imperios-fifo
n_ok=0
gesto() {   # manda e espera o "ok"
    echo "$*" >&3; n_ok=$((n_ok + 1)); i=0
    while [ "$(grep -c '^ok' /tmp/imperios-toque.out)" -lt "$n_ok" ] && [ $i -lt 100 ]; do sleep 0.1; i=$((i + 1)); done
}
i=0; while ! grep -q pronto /tmp/imperios-toque.out && [ $i -lt 100 ]; do sleep 0.1; i=$((i + 1)); done
anota "dedo virtual: $(head -1 /tmp/imperios-toque.out)"

abre() {   # abre ARGS...
    rm -f "$EST"
    T0=$(cut -d' ' -f1 /proc/uptime)
    IMPERIOS_PERFIL=$PERF IMPERIOS_DADOS="$DIR/dados" "$DIR/imperios" --estado "$EST" --semente 7 --sem-abertura --direto "$@" > /tmp/imperios-saida.txt 2>&1 3>&- 9>&- &
    PJ=$!
    i=0; while [ ! -s "$EST" ] && [ $i -lt 200 ]; do sleep 0.1; i=$((i + 1)); done
    if [ ! -s "$EST" ]; then   # o jogo não respondeu: diagnóstico e fim (nada de seguir tocando às cegas)
        anota "FALHA  o jogo não publicou o estado em 20 s; abortado. Threads (wchan): $(for t in /proc/$PJ/task/*; do printf '%s:%s ' "$(cat $t/comm 2>/dev/null)" "$(cat $t/wchan 2>/dev/null)"; done) | estado $(cut -d' ' -f3 /proc/$PJ/stat 2>/dev/null) | $(tail -2 "/tmp/imperios-saida.txt" | tr '\n' ' ')"
        falha=$((falha + 1)); anota "== $ok OK, $falha falhas (abortado)"; exit 3
    fi
    T1=$(cut -d' ' -f1 /proc/uptime)
}
fecha() { kill $PJ 2>/dev/null; sleep 1; kill -9 $PJ 2>/dev/null; }

# 1. abre (recursos de teste: 2000 de cada, para construir quartel e avançar de era)
gira=$(gira-tela atual 2>/dev/null); [ -n "$gira" ] && [ "$gira" != normal ] && gira-tela normal
abre --recursos 2000
confere "$([ -s "$EST" ] && echo 1)" "jogo abriu e publicou o estado em $(awk -v a="$T0" -v b="$T1" 'BEGIN{printf "%.1f", b-a}') s ($(head -1 /tmp/imperios-saida.txt))"
sleep 6
captura_tela 01-inicio
set -- $(campo fps); fps=$1; confere "$(awk -v f="$fps" 'BEGIN{print (f >= 20) ? 1 : 0}')" "quadros por segundo no início: $fps (meta ≥ 20; desenho/present/itens: $(campo tempos))"
set -- $(campo som); confere "$([ "$1" = 1 ] && [ "$2" -ge 8 ] && echo 1)" "som: SDL2_mixer aberto, $2 de 9 sons carregados"
set -- $(campo civs); confere "$([ "$1" = 0 ] && [ "$2" = 1 ] && echo 1)" "civilizações: azul Atenienses, vermelho Romanos ($*)"
set -- $(campo janela); W=$1; H=$2

# 2. tocar numa aldeã seleciona
set -- $(ent_de aldea 0); AID=$1; AX=$2; AY=$3
gesto toque "$AX" "$AY"; fresco
set -- $(campo sel); confere "$([ "$1" = 1 ] && [ "$2" = "$AID" ] && echo 1)" "toque na aldeã $AID ($AX,$AY) seleciona só ela (sel: $*)"

# 3. tocar numa árvore manda coletar
ARV=$(awk -v x="$AX" -v y="$AY" '$1 == "ent" && $3 == "arvore" { d = ($5-x)*($5-x) + ($6-y)*($6-y); if (!m || d < m) { m = d; l = $5 " " $6 " " $2 } } END { print l }' "$EST")
set -- $ARV; anota "       árvore $3 em ($1,$2)"; gesto toque "$1" "$2"; fresco
set -- $(ent_id "$AID")
confere "$([ "$3" = 2 ] && echo 1)" "toque na árvore com a aldeã selecionada: ordem de coletar (ordem $3, estado $4, alvo $5)"

# 4. caixa de seleção em volta das unidades azuis
set -- $(awk '$1 == "ent" && $4 == 0 && ($3 == "aldea" || $3 == "hoplita") { if (!n++) { x0 = x1 = $5; y0 = y1 = $6 } if ($5 < x0) x0 = $5; if ($5 > x1) x1 = $5; if ($6 < y0) y0 = $6; if ($6 > y1) y1 = $6 } END { print x0 - 30, y0 - 30, x1 + 30, y1 + 30, n }' "$EST")
gesto caixa "$1" "$2" "$3" "$4" 500; fresco   # 21/12: caixa = segurar e arrastar (arrastar direto move a câmera)
NU=$5; set -- $(campo sel); confere "$([ "$1" -ge 2 ] && echo 1)" "segurar e arrastar: caixa selecionou $1 de $NU unidades"
captura_tela 02-caixa

# 5. toque duplo numa aldeã = todas as aldeãs da tela
set -- $(ent_de aldea 0); gesto duplo "$2" "$3"; fresco
NA=$(conta_ent aldea 0); set -- $(campo sel); confere "$([ "$1" = "$NA" ] && echo 1)" "toque duplo: $1 aldeãs selecionadas (na tela: $NA)"

# 6. Construir → página de prédios → Casa → tocar no chão
set -- $(botao $B_CONSTRUIR); gesto toque "$1" "$2"; fresco
confere "$([ "$(campo pagina)" = 1 ] && [ "$(awk '$1 == "botao" && $2 == 0 { n++ } END { print n + 0 }' "$EST")" = 8 ] && echo 1)" "botão Construir abre a página com os 8 prédios"
captura_tela 03-construir
set -- $(campo rec4); MAD0=$1
set -- $(botao_arg $B_FUNDA $T_CASA); gesto toque "$1" "$2"; fresco
confere "$([ "$(campo modo)" = $T_CASA ] && echo 1)" "botão Casa entra no modo de construir (modo $(campo modo))"
set -- $(awk '$1 == "ent" && $3 == "centro" && $4 == 0 { print $5, $6; exit }' "$EST"); CX=$1; CY=$2
for alvo in "$((CX + 150)) $((CY + 40))" "$((CX - 150)) $((CY + 40))" "$((CX + 140)) $((CY - 60))" "$((CX)) $((CY + 120))"; do
    [ "$(campo fund | cut -d' ' -f3)" = 1 ] && break   # fantasma verde: pronto para confirmar
    gesto toque $alvo; fresco
done
set -- $(botao $B_FUND_OK); gesto toque "$1" "$2"; fresco
set -- $(campo rec4)
# −50 da casa; as aldeãs seguem coletando enquanto isso (±15)
confere "$([ "$(campo modo)" = -1 ] && [ "$1" -le $((MAD0 - 35)) ] && [ "$1" -ge $((MAD0 - 65)) ] && echo 1)" "fantasma no chão + ✓ Confirmar funda a casa (madeira $MAD0 → $1)"
i=0; while [ "$(awk '$1 == "ent" && $3 == "aldea" && $4 == 0 && $8 == 4 { n++ } END { print n + 0 }' "$EST")" = 0 ] && [ $i -lt 20 ]; do sleep 0.5; i=$((i + 1)); done
captura_tela 04-obra
set -- $(awk '$1 == "ent" && $3 == "aldea" && $4 == 0 && $8 == 4 { n++ } END { print n + 0 }' "$EST")
confere "$([ "$1" -ge 1 ] && echo 1)" "$1 aldeãs construindo"

# 7. quartel (custa madeira e pedra)
set -- $(ent_de aldea 0); gesto toque "$2" "$3"; gesto toque "$2" "$3"; fresco
set -- $(botao $B_CONSTRUIR); [ -n "$1" ] && gesto toque "$1" "$2" && fresco
set -- $(campo rec4); MAD0=$1; PED0=$3
set -- $(botao_arg $B_FUNDA $T_QUARTEL); gesto toque "$1" "$2"; fresco
for alvo in "$((CX + 230)) $((CY + 20))" "$((CX - 240)) $((CY + 10))" "$((CX + 60)) $((CY + 170))" "$((CX + 250)) $((CY - 110))"; do
    gesto toque $alvo; fresco
    [ "$(campo fund | cut -d' ' -f3)" = 1 ] && break
done
set -- $(botao $B_FUND_OK); gesto toque "$1" "$2"; fresco
set -- $(campo rec4)
confere "$([ "$1" -eq $((MAD0 - 200)) ] && [ "$3" -eq $((PED0 - 100)) ] && echo 1)" "quartel fundado (madeira $MAD0 → $1, pedra $PED0 → $3)"

# 8. dois dedos rolam o mapa
set -- $(campo cam); X0=$1; Y0=$2
gesto dois $((W / 2 - 60)) $((H / 2)) $((W / 2 + 60)) $((H / 2)) -160 -80 500; fresco
set -- $(campo cam)
confere "$(awk -v a="$X0" -v b="$1" -v c="$Y0" -v d="$2" 'BEGIN{print (b - a > 100 && d - c > 40) ? 1 : 0}')" "dois dedos rolam o mapa (câmera $X0,$Y0 → $1,$2)"
set -- $(campo sel); confere "$([ "$1" -ge 1 ] && echo 1)" "rolar não mexe na seleção nem dá ordem (sel $1)"

# 9. pinça: zoom 2× (carrega a arte 2× na primeira vez) e volta
gesto pinca $((W / 2)) $((H / 2)) 120 320 500
i=0; while ! grep -q "2×" /tmp/imperios-saida.txt && [ $i -lt 30 ]; do sleep 0.5; i=$((i + 1)); done; sleep 2
set -- $(campo cam); confere "$([ "$3" = 2 ] && echo 1)" "pinça abrindo: escala $4, arte 2× (zoom $3; $(grep '2×' /tmp/imperios-saida.txt))"
captura_tela 05-zoom2
gesto pinca $((W / 2)) $((H / 2)) 320 100 500; fresco
set -- $(campo cam); confere "$([ "$3" = 1 ] && echo 1)" "pinça fechando: escala $4, arte 1× (zoom $3)"

# 10. minimapa: tocar no canto do vermelho leva a câmera para lá
set -- $(campo minimapa); MX=$(($1 + $3 * 81 / 100)); MY=$(($2 + $4 / 2))
set -- $(campo cam); X0=$1
gesto toque "$MX" "$MY"; fresco
set -- $(campo cam); confere "$(awk -v a="$X0" -v b="$1" 'BEGIN{print (b - a > 300) ? 1 : 0}')" "minimapa leva a câmera (x $X0 → $1)"
captura_tela 06-vermelho
set -- $(campo minimapa); gesto toque $(($1 + $3 * 19 / 100)) $(($2 + $4 * 48 / 100)); fresco

# 11. centro: treinar aldeã e avançar de era
set -- $(awk '$1 == "ent" && $3 == "centro" && $4 == 0 { print $2, $5, $6; exit }' "$EST"); CID=$1
if [ -n "$2" ]; then
    CXX=$2; CYY=$3
    # com aldeãs selecionadas, tocar no centro é "entregar": primeiro seleciona o hoplita, depois o centro
    set -- $(ent_de hoplita 0); [ -n "$2" ] && gesto toque "$2" "$3" && fresco
    gesto toque "$CXX" "$CYY"; fresco
    set -- $(campo rec4); COM0=$2
    B=$(botao_arg $B_TREINA $T_ALDEA)
    if [ -n "$B" ]; then gesto toque $B; fresco; fi
    set -- $(campo rec4)
    confere "$([ -n "$B" ] && [ "$2" -eq $((COM0 - 50)) ] && echo 1)" "tocar no centro mostra Aldeã; treinar desconta comida ($COM0 → $2)"
    COM0=$2; set -- $(campo colet4); CL0=$2
    B=$(botao $B_ERA)
    if [ -n "$B" ]; then gesto toque $B; fresco; fi
    set -- $(campo rec4); C1=$2; set -- $(campo colet4); CL1=$2
    GASTO=$((COM0 - C1 + CL1 - CL0))   # o que saiu do estoque = queda + o que as aldeãs trouxeram no meio (rodada 5: +30)
    set -- $(ent_id "$CID")
    confere "$([ -n "$B" ] && [ "$GASTO" -ge 480 ] && [ "$GASTO" -le 520 ] && [ "$8" -ge 2 ] && echo 1)" "botão Era II: paga e entra na fila do centro (comida $COM0 → $C1, coletou $((CL1 - CL0)), gasto $GASTO de 500, fila $8)"
    captura_tela 07-centro
else confere 0 "centro azul não está na tela depois do minimapa"; confere 0 "(era) centro fora da tela"; fi

# 12. segurar no chão abre o menu de ordens: Atacar aqui, Parar, Trabalhar
set -- $(ent_de hoplita 0)
if [ -n "$1" ]; then
    HID=$1; HX=$2; HY=$3; gesto toque "$HX" "$HY"; fresco
    gesto segura $((HX + 80)) $((HY + 30)) 700; fresco
    NM=$(awk '$1 == "menub" { n++ } END { print n + 0 }' "$EST")
    confere "$([ "$(campo menu)" = 1 ] && [ "$NM" -ge 3 ] && echo 1)" "segurar 0,7 s no chão abre o menu de ordens ($NM opções)"
    captura_tela 08-menu
    set -- $(menub $B_AMOVER); gesto toque "$1" "$2"; fresco
    set -- $(ent_id "$HID")
    confere "$([ "$(campo menu)" = 0 ] && { [ "$3" = 6 ] || [ "$3" = 4 ]; } && echo 1)" "Atacar aqui: hoplita em ataque em movimento (ordem $3)"
    gesto segura $((HX + 40)) $((HY + 60)) 700; fresco
    set -- $(menub $B_PARA); gesto toque "$1" "$2"; fresco
    set -- $(ent_id "$HID"); confere "$([ "$3" = 0 ] && echo 1)" "Parar: hoplita sem ordem (ordem $3)"
else confere 0 "hoplita azul não está na tela"; confere 0 "(atacar aqui)"; confere 0 "(parar)"; fi
# aldeã longe (≥ 40 px) de qualquer hoplita: o toque não pode cair no vizinho (rodada 5: selecionou o hoplita)
# (rodada 7: a aldeã 330 vizinha da 329 → o toque pegou a 329): longe de QUALQUER unidade azul
set -- $(awk 'BEGIN { n = 0; m = 0 } $1 == "ent" && $4 == 0 && ($3 == "hoplita" || $3 == "aldea" || $3 == "arqueiro" || $3 == "cavaleiro") { hx[n] = $5; hy[n] = $6; hi[n] = $2; n++ }
             $1 == "ent" && $3 == "aldea" && $4 == 0 { ax[m] = $5; ay[m] = $6; ai[m] = $2; m++ }
             END { for (i = 0; i < m; i++) { ok = 1; for (j = 0; j < n; j++) { if (hi[j] == ai[i]) continue; dx = ax[i] - hx[j]; dy = ay[i] - hy[j]; if (dx * dx + dy * dy < 1600) ok = 0 }
                   if (ok) { print ai[i], ax[i], ay[i]; exit } } }' "$EST" 2>/dev/null)
[ -z "$1" ] && set -- $(ent_de aldea 0)
if [ -n "$1" ]; then
    AID=$1; gesto toque "$2" "$3"; fresco
    S1=$(campo sel | cut -d' ' -f2); anota "       aldeã $AID tocada; selecionado: $(campo sel)"
    set -- $(ent_id "$S1"); [ "$(awk -v i="$S1" '$1 == "ent" && $2 == i { print $3; exit }' "$EST")" = aldea ] && AID=$S1   # vale a aldeã que o toque pegou
    set -- $(botao $B_PARA); gesto toque "$1" "$2"; fresco
    set -- $(ent_id "$AID"); O1=$3
    set -- $(ent_id "$AID"); gesto segura $(($1 + 70)) $(($2 + 40)) 700; fresco
    set -- $(menub $B_TRABALHO); if [ -n "$1" ]; then gesto toque "$1" "$2"; else gesto toque 400 120; fi; fresco
    set -- $(ent_id "$AID"); O2=$3
    # com carga na mão ela primeiro leva ao centro (ordem 5) e depois volta a coletar (2): espera até 20 s (rodada 9)
    i=0; while [ "$3" != 2 ] && [ $i -lt 40 ]; do sleep 0.5; set -- $(ent_id "$AID"); i=$((i + 1)); done
    confere "$([ "$O1" = 0 ] && [ "$3" = 2 ] && echo 1)" "aldeã parada → segurar → Trabalhar: volta a coletar (ordem $O1 → $O2 → $3)"
else confere 0 "aldeã azul não está na tela"; fi

# 13. Menu → pausa → CPU em repouso → Continuar
set -- $(botao $B_MENU); gesto toque "$1" "$2"; fresco
confere "$([ "$(campo pausa)" = 1 ] && echo 1)" "botão Menu pausa o jogo"
captura_tela 09-pausa
sleep 1; P0=$(campo passo)
for t in /proc/$PJ/task/*; do echo "$(cat $t/comm | tr ' ' _) $(awk '{print $14 + $15}' $t/stat)"; done > /tmp/imperios-thr0
CPUP=$(cpu_de $PJ 10); P1=$(campo passo)
for t in /proc/$PJ/task/*; do echo "$(cat $t/comm | tr ' ' _) $(awk '{print $14 + $15}' $t/stat)"; done > /tmp/imperios-thr1
anota "       pausado, por thread em 10 s: $(paste -d' ' /tmp/imperios-thr0 /tmp/imperios-thr1 | awk '{ d = int(($4 - $2) / 10); if (d) printf "%s %d%%  ", $1, d }')| $(grep '^evpausa' "$EST")"
confere "$([ "$P0" = "$P1" ] && echo 1)" "pausado: a simulação não anda (passo $P0 = $P1)"
confere "$([ "$CPUP" -le 10 ] && echo 1)" "CPU do jogo pausado: $CPUP% (meta ≤ 10%: só desenha com evento)"
set -- $(botao $B_CONTINUA); gesto toque "$1" "$2"; fresco
confere "$([ "$(campo pausa)" = 0 ] && echo 1)" "Continuar volta ao jogo"

# 14. desempenho em jogo (IA vermelha ligada), sem tocar por 60 s (ritmo de repouso: 20 q/s)
sleep 10
CPU=$(cpu_de $PJ 50)
RSS=$(awk '/VmRSS/ {print $2}' /proc/$PJ/status)
set -- $(campo fps); fps=$1; alvo=$2
captura_tela 10-1min
confere "$(awk -v f="$fps" 'BEGIN{print (f >= 18) ? 1 : 0}')" "1 min sem tocar: $fps q/s (alvo $alvo), CPU do jogo $CPU%"
confere "$([ "$CPU" -lt 55 ] && echo 1)" "CPU do jogo sem tocar: $CPU% (meta bem abaixo de 70%)"
confere "$([ "$RSS" -lt 140000 ] && echo 1)" "RAM do jogo $RSS kB (meta ≤ 140 MB, com a arte 2× carregada)"
confere "$([ -d /proc/$PJ ] && echo 1)" "jogo vivo depois de todos os gestos"
fecha

# 15. inglês: textos da interface trocam
abre --idioma en --civ 1
sleep 4
set -- $(ent_de aldea 0); gesto toque "$2" "$3"; fresco
R=$(awk '$1 == "botao" && $2 == 6 { print $9; exit }' "$EST")
set -- $(campo civs)
confere "$([ "$(campo idioma)" = en ] && [ "$R" = Build ] && [ "$1" = 1 ] && echo 1)" "inglês e Romanos: idioma $(campo idioma), botão '$R', civs $*"
captura_tela 11-ingles
# 16. pausado, o jogo fecha com SIGTERM (o desligar do tablet e o fim dos testes dependem disso)
set -- $(botao $B_MENU); gesto toque "$1" "$2"; fresco; sleep 2
kill $PJ 2>/dev/null
i=0; while [ -d /proc/$PJ ] && [ "$(cut -d' ' -f3 /proc/$PJ/stat 2>/dev/null)" != Z ] && [ $i -lt 60 ]; do sleep 0.1; i=$((i + 1)); done
confere "$([ $i -lt 60 ] && echo 1)" "pausado, fecha com SIGTERM em $(awk -v i=$i 'BEGIN{printf "%.1f", i/10}') s (meta ≤ 6 s)"
fecha

exec 3>&-; sleep 0.5; kill $PT 2>/dev/null
[ -n "$gira" ] && [ "$gira" != normal ] && gira-tela "$gira"
CORE=$(ls /mnt/sd/logs/cores/ 2>/dev/null | grep -c imperios)
confere "$([ "$CORE" = 0 ] && echo 1)" "sem core do imperios"
anota "== $ok OK, $falha falhas ($(awk -v a=$ok -v b=$falha 'BEGIN{printf "%.1f", 100*a/(a+b)}')%)"
[ "$falha" = 0 ]

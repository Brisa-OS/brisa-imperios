#!/bin/sh
# teste-menu.sh — Fase 3 (F3.7/F3.2/F3.3): menu principal, nova partida (civilização e nível), salvar/carregar/continuar,
# opções (idioma, vagas), créditos, como jogar e tutorial; tudo pelo toque e pelo estado que o jogo publica.
#   no tablet:  DIR=/tmp/imperios flock /tmp/tablet-teste.lock sh teste-menu.sh          (dedo virtual: imperios-toque)
#   no PC/Xvfb: MODO=pc DIR=... sh teste-menu.sh                                         (xdotool: o SDL faz do mouse um toque)
# Relatório: /tmp/imperios-menu.txt; capturas em /tmp/imperios-capturas-menu/.
DIR=${DIR:-/tmp/imperios}; MODO=${MODO:-tablet}
EST=/tmp/imperios-estado-menu.txt; REL=/tmp/imperios-menu.txt; CAP=/tmp/imperios-capturas-menu; PERF=/tmp/imperios-perfil-menu
export DISPLAY=${DISPLAY:-:0}
ok=0; falha=0
: > "$REL"; rm -rf "$CAP" "$PERF"; mkdir -p "$CAP" "$PERF"; rm -f "$EST"
anota() { echo "$*" | tee -a "$REL"; }
confere() { if [ "$1" = 1 ]; then ok=$((ok + 1)); anota "OK     $2"; else falha=$((falha + 1)); anota "FALHA  $2"; fi; }
campo() { awk -v k="$1" '$1 == k { $1 = ""; sub(/^ /, ""); print; exit }' "$EST"; }
botao() { awk -v a="$1" '$1 == "botao" && $2 == a { print $3, $4; exit }' "$EST"; }
botao_arg() { awk -v a="$1" -v g="$2" '$1 == "botao" && $2 == a && $8 == g { print $3, $4; exit }' "$EST"; }
botao_ativo() { awk -v a="$1" '$1 == "botao" && $2 == a { print $7; exit }' "$EST"; }
nbot() { awk '$1 == "botao" { n++ } END { print n + 0 }' "$EST"; }
tela() { campo tela | cut -d' ' -f1; }
espera_tela() { i=0; while [ "$(tela)" != "$1" ] && [ $i -lt $(($2 * 10)) ]; do sleep 0.1; i=$((i + 1)); done; [ "$(tela)" = "$1" ] && echo 1; }
fresco() { sleep 0.8; }
captura_tela() {
    if [ "$MODO" = pc ]; then import -window root "$CAP/$1.png" 2>/dev/null
    else timeout -k 3 15 captura >/dev/null 2>&1; f=$(ls -t /root/Imagens/Capturas/*.png 2>/dev/null | head -1); [ -n "$f" ] && mv "$f" "$CAP/$1.png"; fi
}
if [ "$MODO" = pc ]; then
    toque() { xdotool mousemove "$1" "$2" click 1; sleep 0.15; }
    # arrasta X0 Y0 X1 Y1 [segura_ms]: dedo (mouse) desce, espera, anda em 12 passos e sobe
    arrasta() {
        xdotool mousemove "$1" "$2" mousedown 1; sleep "$(awk -v m="${5:-60}" 'BEGIN { print m / 1000 }')"
        for k in 1 2 3 4 5 6 7 8 9 10 11 12; do xdotool mousemove $(($1 + ($3 - $1) * k / 12)) $(($2 + ($4 - $2) * k / 12)); sleep 0.03; done
        sleep 0.08; xdotool mouseup 1; sleep 0.15; }
    digita() { xdotool type --delay 60 "$1"; }
    PT=""
else
    rm -f /tmp/imperios-fifo /tmp/imperios-toque.out; mkfifo /tmp/imperios-fifo
    "$DIR/imperios-toque" < /tmp/imperios-fifo > /tmp/imperios-toque.out 2>&1 3>&- 9>&- &
    PT=$!
    exec 3> /tmp/imperios-fifo
    n_ok=0
    gesto() { echo "$*" >&3; n_ok=$((n_ok + 1)); i=0; while [ "$(grep -c '^ok' /tmp/imperios-toque.out)" -lt "$n_ok" ] && [ $i -lt 100 ]; do sleep 0.1; i=$((i + 1)); done; }
    toque() { gesto toque "$1" "$2"; }
    arrasta() { if [ -n "$5" ]; then gesto caixa "$1" "$2" "$3" "$4" 400; else gesto arrasta "$1" "$2" "$3" "$4" 400; fi; }
    # nome pelo teclado do próprio jogo (maiúscula automática no começo da palavra)
    digita() { for k in $(echo "$1" | tr 'A-Z' 'a-z' | sed 's/./& /g'); do
        set -- $(awk -v k="$k" '$1 == "tecla" && $2 == k { print $3, $4; exit }' "$EST"); [ -n "$1" ] && gesto toque "$1" "$2"; sleep 0.3; done; }
    i=0; while ! grep -q pronto /tmp/imperios-toque.out && [ $i -lt 100 ]; do sleep 0.1; i=$((i + 1)); done
fi
PJ=""
trap 'kill $PJ $PT 2>/dev/null; sleep 1; kill -9 $PJ $PT 2>/dev/null' EXIT
trap 'exit 1' INT TERM HUP
abre() {
    rm -f "$EST"
    IMPERIOS_PERFIL=$PERF IMPERIOS_DADOS="$DIR/dados" "$DIR/imperios" --estado "$EST" --semente 7 --sem-abertura "$@" > /tmp/imperios-saida-menu.txt 2>&1 3>&- 9>&- &
    PJ=$!
    i=0; while [ ! -s "$EST" ] && [ $i -lt 300 ]; do sleep 0.1; i=$((i + 1)); done
    [ -s "$EST" ] || { anota "FALHA  o jogo não publicou o estado em 30 s; abortado ($(tail -2 /tmp/imperios-saida-menu.txt | tr '\n' ' '))"; falha=$((falha + 1)); exit 3; }
}
fecha() { kill $PJ 2>/dev/null; i=0; while kill -0 $PJ 2>/dev/null && [ $i -lt 60 ]; do sleep 0.1; i=$((i + 1)); done; kill -9 $PJ 2>/dev/null; wait $PJ 2>/dev/null; PJ=""; }
# fecha com SIGTERM e mede (20/12: no tablet, na tela de nome, levou ~7 s; meta < 1 s em qualquer tela, com o GL desmontado)
fecha_mede() {   # fecha_mede ROTULO [LIMITE_MS=1000]
    lim=${2:-1000}
    read u0 _ < /proc/uptime; kill -TERM $PJ 2>/dev/null
    i=0; while kill -0 $PJ 2>/dev/null && [ $i -lt 160 ]; do sleep 0.05; i=$((i + 1)); done
    read u1 _ < /proc/uptime
    vivo=0; kill -0 $PJ 2>/dev/null && { vivo=1; kill -9 $PJ 2>/dev/null; }
    wait $PJ 2>/dev/null; PJ=""
    ms=$(awk -v a=$u0 -v b=$u1 'BEGIN { printf "%d", (b - a) * 1000 }')
    det=$(grep "saída QuitSubSystem" /tmp/imperios-saida-menu.txt | tail -1 | sed 's/.*em //')
    confere "$([ $vivo = 0 ] && [ "$ms" -lt $lim ] && grep -q "saída QuitSubSystem" /tmp/imperios-saida-menu.txt && echo 1)" "SIGTERM na tela $1: fechou em $ms ms, GL desmontado (QuitSubSystem em ${det:-—}; meta < $lim ms)"
}
toca_botao() { set -- $(botao "$1"); [ -n "$1" ] && toque "$1" "$2"; fresco; }
toca_arg() { set -- $(botao_arg "$1" "$2"); [ -n "$1" ] && toque "$1" "$2"; fresco; }
B_MENU=5; B_CONTINUA=8; B_SAIR=10; B_SOM=11; B_RANKING=16; B_ABERTURA=17; B_RK_VOLTA=19; B_NOME_OK=20; B_NOME=23
B_INI_CONT=24; B_INI_NOVA=25; B_INI_CARREGAR=26; B_INI_OPCOES=27; B_INI_CREDITOS=28; B_INI_AJUDA=29; B_VOLTA_TELA=30
B_ESC_CIV=31; B_ESC_DIF=32; B_COMECAR=33; B_VAGA=34; B_SALVAR=35; B_MENU_PRINC=36; B_IDIOMA=37; B_VAGAS_N=38; B_TUTORIAL=39
B_INI_CEN=40; B_CEN=41; B_CEN_COMECAR=42; B_RK_CEN=43; B_DESMARCA=44; B_FUNDA=0; B_CONSTRUIR=6; B_FUND_OK=45; B_FUND_GIRA=46; B_FUND_CANCELA=47; T_CASA=7

# 1. primeira vez: nome → menu principal
# SIGTERM durante a carga da arte (rodada 11: pelo "jogar", logo depois de abrir, levou ~7 s; a carga não via o pedido)
# 20/12: no tablet o GL leva ~1 s para abrir (SDL_CreateRenderer, não dá para interromper); um SIGTERM nessa hora
# espera a abertura e desmonta na hora (meta < 1,6 s); depois disso, durante a carga da arte, meta < 1 s
rm -f "$EST"
IMPERIOS_PERFIL=$PERF IMPERIOS_DADOS="$DIR/dados" "$DIR/imperios" --estado "$EST" --semente 7 --sem-abertura > /tmp/imperios-saida-menu.txt 2>&1 3>&- 9>&- &
PJ=$!; sleep 0.3; fecha_mede abertura-gl 1600
rm -f "$EST"
IMPERIOS_PERFIL=$PERF IMPERIOS_DADOS="$DIR/dados" "$DIR/imperios" --estado "$EST" --semente 7 --sem-abertura > /tmp/imperios-saida-menu.txt 2>&1 3>&- 9>&- &
PJ=$!; sleep 2; fecha_mede carga
abre
espera_tela nome 5 >/dev/null; sleep 0.5; fecha_mede nome
abre
confere "$(espera_tela nome 5)" "1ª vez: pede o nome ($(tela))"
digita "Ana"; fresco; toca_botao $B_NOME_OK
confere "$(espera_tela inicio 3)" "depois do nome: menu principal ($(tela))"
N=$(nbot)
confere "$([ "$N" = 9 ] && [ -n "$(botao $B_INI_CEN)" ] && [ "$(botao_ativo $B_INI_CONT)" = 0 ] && [ "$(botao_ativo $B_INI_CARREGAR)" = 0 ] && echo 1)" "menu com 9 botões (com Cenários); Continuar e Carregar desligados sem partida salva ($N; $(botao_ativo $B_INI_CONT) $(botao_ativo $B_INI_CARREGAR))"
captura_tela 01-inicio
# 2. nova partida: Romanos, Difícil
toca_botao $B_INI_NOVA
confere "$(espera_tela nova 2)" "Nova partida abre a escolha ($(tela))"
toca_arg $B_ESC_CIV 1; toca_arg $B_ESC_DIF 2; captura_tela 02-nova
set -- $(campo menu_dif)
confere "$([ "$1" = 2 ] && [ "$2" = 1 ] && echo 1)" "escolhidos Romanos e Difícil (menu_dif $1, civ $2)"
toca_botao $B_COMECAR
espera_tela jogo 3 >/dev/null; sleep 1
set -- $(campo menu_dif); NV=$3; set -- $(campo civs)
confere "$([ "$(tela)" = jogo ] && [ "$1" = 1 ] && [ "$NV" = 2 ] && echo 1)" "Começar: partida com Romanos (civs $1 $2) contra a IA Difícil (nível $NV)"
# pedra e ouro à vista no começo (teste de uso 0.5: "não achei pedra"); ícones dos recursos carregados
sleep 0.6
NP=$(awk '$1 == "ent" && $3 == "pedra" { n++ } END { print n + 0 }' "$EST"); NM=$(awk '$1 == "ent" && $3 == "metal" { n++ } END { print n + 0 }' "$EST")
confere "$([ "$NP" -ge 1 ] && [ "$NM" -ge 1 ] && [ "$(campo icones)" = 1 ] && echo 1)" "começo da partida: pedra ($NP) e ouro ($NM) na tela; ícones dos recursos (icones $(campo icones))"
captura_tela 06-inicio-recursos
sleep 4
# 3. pausa = autossalvamento; Salvar na vaga 2
toca_botao $B_MENU
i=0; while [ "$(campo pausa)" != 1 ] && [ $i -lt 20 ]; do sleep 0.1; i=$((i + 1)); done
P1=$(campo passo)
set -- $(awk '$1 == "vaga" && $2 == 0 { print $3, $4; exit }' "$EST")
confere "$([ "$(campo pausa)" = 1 ] && [ "$1" = 1 ] && [ "$2" -gt 0 ] && echo 1)" "Menu pausa e salva sozinho (vaga automática: ok $1, passo $2)"
captura_tela 03-pausa
toca_botao $B_SALVAR
confere "$(espera_tela vagas 2)" "Salvar abre as vagas ($(tela))"
captura_tela 04-vagas
toca_arg $B_VAGA 2
sleep 0.5
set -- $(awk '$1 == "vaga" && $2 == 2 { print $3, $4, $6; exit }' "$EST")
confere "$([ "$(tela)" = jogo ] && [ "$1" = 1 ] && [ "$2" = "$P1" ] && [ "$3" = 2 ] && echo 1)" "salvo na vaga 2 (ok $1, passo $2 = $P1, nível $3) e volta à pausa"
# 4. Menu principal → Continuar → mesmo ponto
toca_botao $B_MENU_PRINC
confere "$([ "$(espera_tela inicio 2)" = 1 ] && [ "$(botao_ativo $B_INI_CONT)" = 1 ] && [ "$(botao_ativo $B_INI_CARREGAR)" = 1 ] && echo 1)" "Menu principal: Continuar e Carregar ligados"
toca_botao $B_INI_CONT
sleep 0.6; P2=$(campo passo)
confere "$([ "$(tela)" = jogo ] && [ "$P2" -ge "$P1" ] && [ "$P2" -le $((P1 + 20)) ] && echo 1)" "Continuar volta ao ponto salvo (passo $P1 → $P2)"
sleep 3
# 5. fechar no meio (SIGTERM) salva; reabrir → Continuar
P3=$(campo passo); fecha
abre
espera_tela inicio 5 >/dev/null
set -- $(awk '$1 == "vaga" && $2 == 0 { print $3, $4; exit }' "$EST")
confere "$([ "$(tela)" = inicio ] && [ "$1" = 1 ] && [ "$2" -ge "$P3" ] && echo 1)" "fechar no meio salva; reaberto vai direto ao menu (sem pedir nome), Continuar no passo $2 (≥ $P3)"
# 6. Carregar → vaga 2
toca_botao $B_INI_CARREGAR
confere "$(espera_tela vagas 2)" "Carregar abre as vagas"
toca_arg $B_VAGA 2
# 20/12 (rodada 12): no tablet a partida carregada leva mais de 0,6 s para publicar o passo; espera até 6 s
i=0; while { [ "$(tela)" != jogo ] || [ "$(campo passo)" -lt "$P1" ]; } && [ $i -lt 60 ]; do sleep 0.1; i=$((i + 1)); done
confere "$([ "$(tela)" = jogo ] && [ "$(campo passo)" -ge "$P1" ] && [ "$(campo passo)" -le $((P1 + 20)) ] && echo 1)" "vaga 2 carregada (passo $(campo passo), salvo em $P1)"
toca_botao $B_MENU; toca_botao $B_MENU_PRINC; espera_tela inicio 2 >/dev/null
# 7. Opções: idioma e vagas (persistem)
toca_botao $B_INI_OPCOES
confere "$(espera_tela opcoes 2)" "Opções abre ($(tela))"
toca_botao $B_IDIOMA; toca_botao $B_VAGAS_N
captura_tela 05-opcoes-en
confere "$([ "$(campo idioma)" = en ] && grep -q '^idioma=en' "$PERF/perfil" && grep -q '^vagas=4' "$PERF/perfil" && echo 1)" "idioma → inglês e vagas 3 → 4, gravados no perfil ($(campo idioma); $(grep -E '^(idioma|vagas)=' "$PERF/perfil" | tr '\n' ' '))"
toca_botao $B_IDIOMA; toca_botao $B_VOLTA_TELA
confere "$([ "$(tela)" = inicio ] && [ "$(campo idioma)" = pt ] && echo 1)" "volta ao português e ao menu"
# 8. Créditos e Como jogar
toca_botao $B_INI_CREDITOS; T1=$(tela); captura_tela 06-creditos; toca_botao $B_VOLTA_TELA; T2=$(tela)
confere "$([ "$T1" = creditos ] && [ "$T2" = inicio ] && echo 1)" "Créditos abre e volta ($T1 → $T2)"
toca_botao $B_INI_AJUDA
confere "$(espera_tela ajuda 2)" "Como jogar abre"
captura_tela 07-ajuda
# 9. tutorial: passos 1 e 2 pelo toque na seta; Pular grava no perfil
toca_botao $B_TUTORIAL; sleep 1
set -- $(campo tutorial)
confere "$([ "$(tela)" = jogo ] && [ "$1" = 1 ] && echo 1)" "Tutorial começa no passo 1 ($(campo tutorial))"
captura_tela 08-tutorial-1
set -- $(campo tut_alvo); [ -n "$1" ] && toque "$1" $(($2 + 18)); sleep 1
set -- $(campo tutorial); TP=$1
confere "$([ "$TP" = 2 ] && echo 1)" "tocar na aldeã (seta) avança para o passo 2 (passo $TP)"
set -- $(campo tut_alvo); [ -n "$1" ] && toque "$1" $(($2 + 34)); sleep 1.5
set -- $(campo tutorial); TP=$1
confere "$([ "$TP" = 3 ] && echo 1)" "tocar na árvore (seta) avança para o passo 3 (passo $TP)"
captura_tela 09-tutorial-3
set -- $(campo tut_alvo); [ -n "$1" ] && toque "$1" $(($2 + 24)); sleep 0.8      # Construir
set -- $(campo tut_alvo); [ -n "$1" ] && toque "$1" $(($2 + 24)); sleep 0.8      # Casa
toque 560 200; sleep 0.8                                                           # leva a casa para o chão livre à direita
set -- $(campo tut_alvo); [ -n "$1" ] && toque "$1" $(($2 + 24)); sleep 1.2      # ✓ Confirmar
set -- $(campo tutorial); TP=$1
confere "$([ "$TP" = 4 ] && echo 1)" "Construir → Casa → chão → ✓ Confirmar: casa fundada, passo 4 (passo $TP)"
set -- $(campo tut_alvo); [ -n "$1" ] && toque "$1" $(($2 + 60))               # centro da vila
i=0; while [ "$(campo tut_alvo | cut -d' ' -f2)" -lt 380 ] 2>/dev/null && [ $i -lt 30 ]; do sleep 0.1; i=$((i + 1)); done   # seta desce para a barra
set -- $(campo tut_alvo); [ -n "$1" ] && toque "$1" $(($2 + 24)); sleep 1.2      # botão Aldeã
set -- $(campo tutorial); TP=$1
confere "$([ "$TP" = 5 ] && echo 1)" "centro → Aldeã: treinando, passo 5 (passo $TP)"
captura_tela 10-tutorial-5
if [ "$MODO" != pc ]; then   # pinça só com o dedo virtual de verdade
    gesto pinca 400 260 120 320 500; sleep 6   # 1ª vez carrega a arte 2× (~5 s no tablet)
    set -- $(campo tutorial); TP=$1
    confere "$([ "$TP" = 6 ] && echo 1)" "pinça abrindo: zoom 2×, tutorial concluído (passo $TP)"
    sleep 7
    set -- $(campo tutorial)
    confere "$([ "$1" = 0 ] && [ "$2" = 1 ] && grep -q '^tutorial=1' "$PERF/perfil" && echo 1)" "mensagem final some sozinha e grava no perfil (tutorial $1, perfil $2)"
else
    set -- $(campo tut_pula); toque "$1" "$2"
    i=0; while [ "$(campo tutorial)" != "0 1" ] && [ $i -lt 30 ]; do sleep 0.1; i=$((i + 1)); done
    set -- $(campo tutorial)
    confere "$([ "$1" = 0 ] && [ "$2" = 1 ] && grep -q '^tutorial=1' "$PERF/perfil" && echo 1)" "Pular encerra e grava no perfil (tutorial $1, perfil $2; estado em $((i * 100)) ms)"
fi
# 10. CPU no menu, parado (só no tablet)
toca_botao $B_MENU; toca_botao $B_MENU_PRINC; espera_tela inicio 2 >/dev/null
if [ "$MODO" != pc ]; then
    for t in /proc/$PJ/task/*; do echo "${t##*/} $(awk '{print $14 + $15}' $t/stat)"; done > /tmp/imperios-fios0.txt
    c0=$(awk '{print $14 + $15}' /proc/$PJ/stat); sleep 10; c1=$(awk '{print $14 + $15}' /proc/$PJ/stat)
    for t in /proc/$PJ/task/*; do n=${t##*/}; a=$(awk -v n=$n '$1 == n { print $2 }' /tmp/imperios-fios0.txt)
        echo "  fio $(cat $t/comm): $(( ($(awk '{print $14 + $15}' $t/stat) - ${a:-0}) / 10 ))%"; done
    confere "$([ $((c1 - c0)) -le 100 ] && echo 1)" "CPU no menu principal, parado: $(( (c1 - c0) / 10 ))% (meta ≤ 10%)"
fi
# 10b. Cenários (F3.4): lista, objetivo, começa o escolhido com o prazo na barra; o salvamento automático guarda o cenário
toca_botao $B_INI_CEN
set -- $(campo cenarios); NC=$1
NB=$(awk -v a=$B_CEN '$1 == "botao" && $2 == a { n++ } END { print n + 0 }' "$EST")
confere "$([ "$(tela)" = cenarios ] && [ "$NC" = 3 ] && [ "$NB" = 3 ] && echo 1)" "Cenários abre com $NC cenários ($NB botões: $(awk '$1 == "cen" { printf "%s ", $3 }' "$EST"))"
captura_tela 07-cenarios
toca_arg $B_CEN 2
set -- $(campo cenarios); CE=$2
toca_botao $B_CEN_COMECAR
i=0; while { [ "$(tela)" != jogo ] || [ "$(campo cenario | cut -d' ' -f1)" != era ]; } && [ $i -lt 60 ]; do sleep 0.1; i=$((i + 1)); done
set -- $(campo cenario)
confere "$([ "$CE" = 2 ] && [ "$(tela)" = jogo ] && [ "$1" = era ] && [ "$2" = era ] && [ "$3" -ge 590 ] && [ "$3" -le 600 ] && echo 1)" "escolher 'era' e Começar: partida do cenário ($1, tipo $2, faltam $3 s)"
sleep 1; captura_tela 08-cenario-barra
toca_botao $B_MENU; toca_botao $B_MENU_PRINC; espera_tela inicio 2 >/dev/null
V0=$(awk '$1 == "vaga" && $2 == 0 { print $7; exit }' "$EST")
confere "$([ "$(tela)" = inicio ] && [ "$V0" = era ] && echo 1)" "Menu principal: o salvamento automático guardou o cenário ($V0)"
fecha_mede inicio
# 10c. Câmera e seleção (teste de uso, 21/12): arrastar 1 dedo move a câmera sem desfazer a seleção nem dar ordem;
#      segurar e arrastar = caixa; botão Desmarcar limpa a seleção
ent_de() { awk -v t="$1" -v d="$2" '$1 == "ent" && $3 == t && $4 == d { print $2, $5, $6, $7, $8; exit }' "$EST"; }
vazio() {   # ponto da área do mapa a ≥ 60 px de qualquer entidade e fora do minimapa/balões: "x y"
    awk -v w="$(campo janela | cut -d' ' -f1)" -v h="$(campo janela | cut -d' ' -f2)" '$1 == "ent" { n++; ex[n] = $5; ey[n] = $6 }
        END { for (y = 140; y <= h - 140; y += 20) for (x = 80; x <= w - 260; x += 20) { ok = 1
              for (i = 1; i <= n; i++) if ((ex[i]-x)*(ex[i]-x) + (ey[i]-y)*(ey[i]-y) < 3600) { ok = 0; break }
              if (ok) { print x, y; exit } } }' "$EST"; }
abre; espera_tela inicio 5 >/dev/null; toca_botao $B_INI_CONT; espera_tela jogo 3 >/dev/null; sleep 1.5
set -- $(ent_de aldea 0); AID=$1; toque "$2" "$3"; sleep 0.6
set -- $(ent_de aldea 0); ORD0=$4
set -- $(campo sel); S1="$1 $2"
set -- $(campo cam); CX0=$1; CY0=$2
set -- $(vazio); VX=$1; VY=$2
arrasta "$VX" "$VY" $((VX + 160)) $((VY + 70)); sleep 0.6
set -- $(campo cam); CX1=$1; CY1=$2
set -- $(campo sel); S2="$1 $2"
ORD1=$(awk -v id="$AID" '$1 == "ent" && $2 == id { print $7; exit }' "$EST")
MOV=$(awk -v a="$CX0" -v b="$CX1" -v c="$CY0" -v d="$CY1" 'BEGIN { x = a - b; y = c - d; print (x*x + y*y > 2500) ? 1 : 0 }')
confere "$([ "$MOV" = 1 ] && [ "$S2" = "1 $AID" ] && [ "$S1" = "$S2" ] && [ "${ORD1:-$ORD0}" = "$ORD0" ] && echo 1)" \
    "arrastar 1 dedo com aldeã selecionada: câmera ($CX0,$CY0) → ($CX1,$CY1), seleção mantida ($S2), sem ordem (ordem $ORD0 → ${ORD1:--})"
set -- $(ent_de aldea 0); AX=$2; AY=$3
set -- $(vazio); VX=$1; VY=$2
toca_botao $B_DESMARCA; sleep 0.5
set -- $(campo sel); D1=$1
confere "$([ "$D1" = 0 ] && [ -z "$(botao $B_DESMARCA)" ] && echo 1)" "Desmarcar limpa a seleção e o botão some (sel $D1)"
X0=$((AX - 70)); Y0=$((AY - 60)); [ $X0 -lt 10 ] && X0=10; [ $Y0 -lt 60 ] && Y0=60
arrasta "$X0" "$Y0" $((AX + 70)) $((AY + 60)) 700; sleep 0.6
set -- $(campo sel); NS=$1
set -- $(campo cam); CX2=$1
confere "$([ "${NS:-0}" -ge 1 ] && [ "$CX2" = "$CX1" ] && echo 1)" "segurar e arrastar: caixa selecionou $NS unidade(s), câmera parada"
captura_tela 20-caixa
# 10d. Zoom contínuo (21/12): a escala acompanha a pinça (PC: roda do mouse), o ponto sob os dedos fica parado, limites
#      0,75×–2,5×, arte 2× a partir de 1,45×
mundo_sob() { awk -v x="$1" -v y="$2" '$1 == "cam" { printf "%.1f %.1f", x / $5 + $2, y / $5 + $3; exit }' "$EST"; }
zoom_em() {   # zoom_em FATOR: PC = cliques na roda (1,15× cada); tablet = pinça proporcional
    if [ "$MODO" = pc ]; then
        n=$(awk -v f="$1" 'BEGIN { n = log(f > 1 ? f : 1 / f) / log(1.15); printf "%d", n + 0.5 }')
        b=4; awk -v f="$1" 'BEGIN { exit !(f < 1) }' && b=5
        xdotool mousemove "$ZX" "$ZY"; for k in $(seq 1 "$n"); do xdotool click "$b"; sleep 0.05; done
    else
        d0=150; d1=$(awk -v f="$1" 'BEGIN { printf "%d", 150 * f }'); [ "$d1" -gt 600 ] && { d0=$((d0 * 600 / d1)); d1=600; }
        gesto pinca "$ZX" "$ZY" "$d0" "$d1" 500
    fi
    sleep 0.8
}
W0=$(campo janela | cut -d' ' -f1); H0=$(campo janela | cut -d' ' -f2); ZX=$((W0 / 2)); ZY=$((H0 / 2 - 20))
M0=$(mundo_sob "$ZX" "$ZY")
zoom_em 1.3
set -- $(campo cam); E1=$4; Z1=$3; M1=$(mundo_sob "$ZX" "$ZY")
confere "$(awk -v e="$E1" -v z="$Z1" -v a="$M0" -v b="$M1" 'BEGIN { split(a, p, " "); split(b, q, " ");
        print (e > 1.15 && e < 1.45 && z == 1 && (p[1]-q[1])*(p[1]-q[1]) + (p[2]-q[2])*(p[2]-q[2]) < 9) ? 1 : 0 }')" \
    "zoom contínuo: escala $E1 (sem degrau; arte ${Z1}×), ponto sob os dedos parado ($M0 → $M1)"
zoom_em 3
i=0; while [ "$(campo cam | cut -d' ' -f3)" != 2 ] && [ $i -lt 60 ]; do sleep 0.2; i=$((i + 1)); done; sleep 0.5
set -- $(campo cam); E2=$4; Z2=$3
confere "$(awk -v e="$E2" -v z="$Z2" 'BEGIN { print (e >= 2.4 && e <= 2.5 && z == 2) ? 1 : 0 }')" "abrir muito: para no máximo (escala $E2, arte ${Z2}×)"
captura_tela 21-zoom-max
zoom_em 0.2
set -- $(campo cam); E3=$4; Z3=$3
confere "$(awk -v e="$E3" -v z="$Z3" 'BEGIN { print (e >= 0.75 && e <= 0.8 && z == 1) ? 1 : 0 }')" "fechar muito: para no mínimo (escala $E3, arte ${Z3}×)"
captura_tela 22-zoom-min
set -- $(campo fps); FPS=$1
anota "       q/s com a escala mínima (mais mapa na tela): $FPS"
# 10e. Construir (21/12): fantasma no mapa, verde/vermelho, arrastar, ↻ (espelha), ✕ Cancelar, ✓ Confirmar
zoom_em 1.33; sleep 0.5
set -- $(ent_de aldea 0); toque "$2" "$3"; sleep 0.6
set -- $(botao $B_CONSTRUIR); [ -n "$1" ] && toque "$1" "$2"; fresco
set -- $(campo rec4); MAD0=$1
set -- $(botao_arg $B_FUNDA $T_CASA); toque "$1" "$2"; fresco
set -- $(campo fund); F1="$*"; LX=$5; LY=$6   # lugar livre escolhido pelo jogo (perto do meio da tela)
confere "$([ "$(campo modo)" = $T_CASA ] && [ "$3" = 1 ] && [ -n "$(botao $B_FUND_OK)" ] && [ -n "$(botao $B_FUND_GIRA)" ] && [ -n "$(botao $B_FUND_CANCELA)" ] && echo 1)" \
    "Casa: fantasma no mapa em lugar livre (fund $F1), com ✓ Confirmar, ↻ Girar e ✕ Cancelar na barra"
set -- $(campo rec4); MADX=$1
set -- $(awk '$1 == "ent" && $3 == "centro" && $4 == 0 { print $5, $6 + 20; exit }' "$EST"); toque "$1" "$2"; fresco
set -- $(campo fund); F2="$*"; A2=$(botao_ativo $B_FUND_OK); set -- $(campo rec4)
confere "$([ "$(echo "$F2" | cut -d' ' -f3)" = 0 ] && [ "$A2" = 0 ] && [ "$(campo modo)" = $T_CASA ] && [ "$1" = "$MADX" ] && echo 1)" \
    "tocar no centro da vila: fantasma vermelho (fund $F2), ✓ desativado, nada fundado"
captura_tela 23-construir-vermelho
set -- $(campo fund); GX=$5; GY=$6
arrasta "$GX" "$GY" "$LX" "$LY"; sleep 0.6
set -- $(campo fund); F3="$*"
confere "$([ "$3" = 1 ] && [ "$F3" != "$F2" ] && echo 1)" "arrastar o fantasma para o chão livre: verde de novo (fund $F2 → $F3)"
set -- $(botao $B_FUND_GIRA); toque "$1" "$2"; fresco
set -- $(campo fund); confere "$([ "$4" = 1 ] && echo 1)" "↻ Girar espelha o prédio (a arte tem uma vista só; fund $*)"
captura_tela 24-construir-verde-espelhado
set -- $(botao $B_FUND_CANCELA); toque "$1" "$2"; fresco; set -- $(campo rec4)
confere "$([ "$(campo modo)" = -1 ] && [ "$(campo pagina)" = 1 ] && [ "$1" -ge "$MADX" ] && echo 1)" "✕ Cancelar: sai do fantasma, volta à lista de prédios, nada gasto"
set -- $(botao_arg $B_FUNDA $T_CASA); toque "$1" "$2"; fresco
toque "$LX" "$LY"; fresco
set -- $(botao $B_FUND_GIRA); toque "$1" "$2"; fresco
set -- $(campo fund); F4="$*"
NC0=$(awk '$1 == "ent" && $3 == "casa" && $4 == 0 { n++ } END { print n + 0 }' "$EST")
set -- $(botao $B_FUND_OK); toque "$1" "$2"; sleep 1; fresco
set -- $(campo rec4)
NC1=$(awk '$1 == "ent" && $3 == "casa" && $4 == 0 { n++ } END { print n + 0 }' "$EST")
confere "$([ "$(campo modo)" = -1 ] && [ "$1" -le $((MAD0 - 35)) ] && [ "$NC1" -gt "$NC0" ] && echo 1)" \
    "✓ Confirmar funda a casa espelhada (fund $F4; madeira $MAD0 → $1; casas na tela $NC0 → $NC1)"
captura_tela 25-construida
# 10f. Obra parada e retomada; prédio em obra clicável; vários aldeões; prédio pronto seleciona; painel do prédio (teste de uso 0.5)
B_PARA=3; B_TREINA=1
ent_campo() { awk -v id="$1" -v c="$2" '$1 == "ent" && $2 == id { print $c; exit }' "$EST"; }
CASA=$(awk '$1 == "ent" && $3 == "casa" && $4 == 0 && $11 == 0 { print $2; exit }' "$EST")
ALD=$(awk -v c="$CASA" '$1 == "ent" && $3 == "aldea" && $4 == 0 && $9 == c { print $2; exit }' "$EST")
i=0; while [ "$(ent_campo "$ALD" 8)" != 4 ] && [ $i -lt 40 ]; do sleep 0.25; i=$((i + 1)); done   # chegou e constrói
set -- $(botao $B_PARA); [ -n "$1" ] && toque "$1" "$2"; sleep 1.2
O1=$(ent_campo "$CASA" 13); sleep 1.5; O2=$(ent_campo "$CASA" 13)
confere "$([ -n "$CASA" ] && [ -n "$ALD" ] && [ "$O1" -gt 0 ] && [ "$O1" -lt 100 ] && [ "$O1" = "$O2" ] && echo 1)" "Parar no meio: obra da casa $CASA parada ($O1% → $O2%)"
CX=$(ent_campo "$CASA" 5); CY=$(ent_campo "$CASA" 6)
toque "$CX" "$CY"; sleep 1.5
OR=$(ent_campo "$ALD" 7); O3=$(ent_campo "$CASA" 13)
confere "$([ "$OR" = 3 ] && [ "$O3" -gt "$O2" ] && echo 1)" "aldeã selecionada + toque na obra (com ela em cima): volta a construir (ordem $OR; $O2% → $O3%)"
set -- $(botao $B_DESMARCA); [ -n "$1" ] && toque "$1" "$2"; fresco
toque "$CX" "$CY"; fresco
set -- $(campo painel); PK=$1; PY=$2
confere "$([ "$PK" = "$CASA" ] && [ "$(campo sel)" = "1 $CASA" ] && echo 1)" "prédio em obra é clicável: seleciona e abre o painel (painel $PK, y $PY)"
captura_tela 26-painel-obra
set -- $(botao $B_DESMARCA); [ -n "$1" ] && toque "$1" "$2"; fresco
# duas aldeãs: a construtora e outra
A2=$(awk -v a="$ALD" '$1 == "ent" && $3 == "aldea" && $4 == 0 && $2 != a { print $2; exit }' "$EST")
toque "$(ent_campo "$ALD" 5)" "$(ent_campo "$ALD" 6)"; sleep 0.5
set -- $(botao $B_PARA); [ -n "$1" ] && toque "$1" "$2"; sleep 0.5
X2=$(ent_campo "$A2" 5); Y2=$(ent_campo "$A2" 6)
# caixa em volta das duas: segurar e arrastar de um canto ao outro
XA=$(ent_campo "$ALD" 5); YA=$(ent_campo "$ALD" 6)
x0=$(( (XA < X2 ? XA : X2) - 40 )); x1=$(( (XA > X2 ? XA : X2) + 40 )); y0=$(( (YA < Y2 ? YA : Y2) - 40 )); y1=$(( (YA > Y2 ? YA : Y2) + 40 ))
[ $y0 -lt 60 ] && y0=60; arrasta "$x0" "$y0" "$x1" "$y1" 700; sleep 0.6
NS=$(campo sel | cut -d' ' -f1)
toque "$CX" "$CY"; sleep 2
OA=$(ent_campo "$ALD" 7); OB=$(ent_campo "$A2" 7); TA=$(ent_campo "$ALD" 9); TB=$(ent_campo "$A2" 9)
confere "$([ "$NS" -ge 2 ] && [ "$OA" = 3 ] && [ "$OB" = 3 ] && [ "$TA" = "$CASA" ] && [ "$TB" = "$CASA" ] && echo 1)" "várias aldeãs selecionadas + toque na obra: todas vão construir (sel $NS; ordens $OA $OB; alvos $TA $TB)"
# prédio pronto com aldeã selecionada: seleciona o prédio e esquece a aldeã
set -- $(awk '$1 == "ent" && $3 == "centro" && $4 == 0 { print $2, $5, $6; exit }' "$EST"); CEN=$1; CEX=$2; CEY=$3
OA0=$(ent_campo "$ALD" 7)
toque "$CEX" "$((CEY - 10))"; fresco
OA1=$(ent_campo "$ALD" 7)
confere "$([ "$(campo sel)" = "1 $CEN" ] && [ "$OA1" = "$OA0" ] && [ "$(campo painel | cut -d' ' -f1)" = "$CEN" ] && echo 1)" "aldeãs + toque no centro pronto: seleciona o centro, sem ordem às aldeãs (sel $(campo sel); ordem $OA0 → $OA1)"
# painel: cartão Aldeã no painel (acima da barra), treina e a fila aparece
set -- $(campo painel); PY=$2
set -- $(botao_arg $B_TREINA 0); BX=$1; BY=$2
set -- $(awk -v id="$CEN" '$1 == "ent" && $2 == id { print $12; exit }' "$EST"); F0=$1
[ -n "$BX" ] && toque "$BX" "$BY"; fresco
F1=$(ent_campo "$CEN" 12)
confere "$([ -n "$BX" ] && [ "$BY" -gt "$PY" ] && [ "$BY" -lt $(( $(campo janela | cut -d' ' -f2) - 60 )) ] && [ "$F1" -gt "$F0" ] && echo 1)" "painel do centro: cartão Aldeã no painel (y $BY > $PY) treina (fila $F0 → $F1)"
captura_tela 27-painel-centro
fecha_mede jogo
# 11. SIGTERM nas outras telas: Opções, partida andando e pausa
abre; espera_tela inicio 5 >/dev/null; toca_botao $B_INI_OPCOES; espera_tela opcoes 2 >/dev/null; fecha_mede opcoes
abre; espera_tela inicio 5 >/dev/null; toca_botao $B_INI_CONT; espera_tela jogo 3 >/dev/null; sleep 1.5; fecha_mede jogo
abre; espera_tela inicio 5 >/dev/null; toca_botao $B_INI_CONT; espera_tela jogo 3 >/dev/null; sleep 1; toca_botao $B_MENU
i=0; while [ "$(campo pausa)" != 1 ] && [ $i -lt 20 ]; do sleep 0.1; i=$((i + 1)); done; fecha_mede pausa
confere "$([ -z "$(ls /tmp/imperios-perfil-menu/*.novo 2>/dev/null)" ] && echo 1)" "sem sobra de gravação (.novo)"
anota "== $ok OK, $falha falhas ($(awk -v a=$ok -v b=$falha 'BEGIN { printf "%.1f", 100 * a / (a + b) }')%)"
[ "$falha" = 0 ]

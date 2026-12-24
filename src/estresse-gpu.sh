#!/bin/sh
# estresse-gpu.sh — reproduz o travamento da GPU (lima) com o Brisa Impérios, passo a passo, isolado (20/12).
# Cada etapa repete um padrão de uso do GL; o progresso vai para um arquivo PERSISTENTE (o vigia reinicia o tablet quando
# a GPU trava e o /tmp some): a última linha "começo" sem "fim" diz o que estava rodando.
# Uso: DIR=/tmp/imperios flock /tmp/tablet-teste.lock sh estresse-gpu.sh [etapas]   (padrão: "a1 a2 a3 n1 n2 n3")
#   a* = IMPERIOS_GL_ANTIGO=1 (como até a rodada 6); n* = GL cuidadoso (lixo de texturas + glFinish na saída)
#   *1 = abre sem abertura, 2–5 s, SIGTERM (30×); *2 = abertura + --quadros + captura, SIGTERM no fim (10×);
#   *5/*6/*7 = jogo aberto + pisca-x janela/le/tira 60× (separa o flash da leitura)
#   *3 = abre e mata com SIGKILL no meio do desenho (20×); *4 = jogo aberto e 40 capturas seguidas (captura = XGetImage)
DIR=${DIR:-/tmp/imperios}
LOG=${LOG:-/mnt/cartao/imperios-estresse-gpu.txt}; [ -d /mnt/cartao ] || LOG=/root/imperios-estresse-gpu.txt
export DISPLAY=:0
PERF=/tmp/imperios-perfil-estresse; mkdir -p "$PERF"; printf 'nome=Teste\nabertura=1\naparelho=00000000000000ee\n' > "$PERF/perfil"
EST=/tmp/imperios-estado-estresse.txt
log() { read u _ < /proc/uptime; echo "$u $*" >> "$LOG"; sync; }
falhas() { dmesg | grep -c "page fault\|job timeout"; }
mantem_acesa() { P=$(cat /tmp/standby-tela.pid 2>/dev/null); [ -n "$P" ] && [ -f /tmp/standby-tela.acende ] && kill -USR2 "$P" 2>/dev/null
    while :; do P=$(cat /tmp/standby-tela.pid 2>/dev/null); [ -n "$P" ] && kill -USR1 "$P" 2>/dev/null; sleep 10; done; }
mantem_acesa 3>&- 9>&- & MA=$!
trap 'kill $MA $PJ 2>/dev/null' EXIT
trap 'exit 1' INT TERM HUP
abre() { rm -f "$EST"; IMPERIOS_PERFIL=$PERF IMPERIOS_DADOS="$DIR/dados" "$DIR/imperios" --estado "$EST" --semente 7 "$@" > /dev/null 2>&1 3>&- 9>&- & PJ=$!
    i=0; while [ ! -s "$EST" ] && [ $i -lt 150 ]; do sleep 0.1; i=$((i + 1)); done; }
fecha() { kill -${1:-TERM} $PJ 2>/dev/null; i=0; while kill -0 $PJ 2>/dev/null && [ $i -lt 60 ]; do sleep 0.1; i=$((i + 1)); done; kill -9 $PJ 2>/dev/null; wait $PJ 2>/dev/null; }
f0=$(falhas); [ "$f0" = 0 ] || { log "GPU já com falhas ($f0): não começo"; exit 4; }
log "== início $(cat /proc/sys/kernel/random/boot_id | cut -c1-8) etapas: ${*:-a1 a2 a3 n1 n2 n3}"
for et in ${*:-a1 a2 a3 n1 n2 n3}; do
    case $et in a*) export IMPERIOS_GL_ANTIGO=1;; *) unset IMPERIOS_GL_ANTIGO;; esac
    case $et in *1) N=30;; *2) N=10;; *3) N=20;; *4) N=40;; *5|*6|*7) N=1;; esac
    n=1; while [ $n -le $N ]; do
        log "começo $et $n"
        case $et in
            *1) abre --sem-abertura; sleep $((2 + n % 4)); fecha TERM;;
            *2) rm -rf /tmp/imperios-quadros-e; mkdir -p /tmp/imperios-quadros-e; abre --quadros /tmp/imperios-quadros-e; sleep 1
                timeout -k 3 15 captura > /dev/null 2>&1; c=$(ls -t /root/Imagens/Capturas/*.png 2>/dev/null | head -1); [ -n "$c" ] && mv "$c" /tmp/imperios-estresse-cap.png; sleep 8; fecha TERM;;
            *3) abre --sem-abertura; sleep 1.$((n % 10)); fecha KILL;;
            *4) [ "$n" = 1 ] && abre --sem-abertura; timeout -k 3 15 captura > /dev/null 2>&1; c=$(ls -t /root/Imagens/Capturas/*.png 2>/dev/null | head -1); [ -n "$c" ] && mv "$c" /tmp/imperios-estresse-cap.png
                [ "$n" = "$N" ] && fecha TERM;;
            *5) abre --sem-abertura; sleep 2; timeout 120 "$DIR/pisca-x" janela 60; fecha TERM;;   # só o flash (cobre/descobre)
            *6) abre --sem-abertura; sleep 2; timeout 120 "$DIR/pisca-x" le 60; fecha TERM;;       # só a leitura
            *7) abre --sem-abertura; sleep 2; timeout 120 "$DIR/pisca-x" tira 60; fecha TERM;;     # cobre só um canto
        esac
        sleep 1
        f=$(falhas); if [ "$f" != 0 ]; then log "FALHOU $et $n: $(dmesg | grep -m1 'page fault')"; exit 1; fi
        log "fim $et $n"; n=$((n + 1))
    done
    log "== etapa $et ok ($N×)"
done
log "== tudo ok"

#!/bin/sh
# roda.sh — os testes do Brisa Impérios em sequência, no tablet (chamar com flock /tmp/tablet-teste.lock).
# Cada passo tem prazo (timeout; rc 143 = estourou) e quem chama limita o todo (timeout 2700): nunca segura a trava
# do tablet sem prazo (20/12: um teste cego segurou a fila 35 min).
# 1) simulação sem tela; 1b) menu/salvar/tutorial (Fase 3); 2) toque (uinput); 2b) telas (abertura, nome, vitória/derrota, ranking); 3) bench 60 s com a partida normal; 4) bench 60 s com 100 unidades lutando.; 5) bench 40 s nas escalas 0,75× e 1,7× (zoom contínuo).
export IMPERIOS_PERFIL=/tmp/imperios-perfil-roda   # testes nunca tocam o perfil/ranking reais (/root/.local/share/brisa-imperios)
mkdir -p "$IMPERIOS_PERFIL"
D=$(cd "$(dirname "$0")" && pwd)
cd "$D"
# nada que este script abre pode sobrar segurando a trava do flock (fd 3/9): os filhos rodam com 3>&- 9>&- e, na saída,
# qualquer imperios/imperios-toque desta pasta que tenha ficado vivo morre (kill, depois kill -9)
limpa() {
    for sinal in TERM KILL; do
        for p in /proc/[0-9]*; do
            case "$(tr '\0' ' ' < "$p/cmdline" 2>/dev/null)" in
                "$D/imperios "*|"$D/imperios-toque"*|"./imperios "*|"./imperios.n "*) kill -$sinal "${p#/proc/}" 2>/dev/null;;
            esac
        done
        [ $sinal = TERM ] && sleep 1
    done
}
# tela acesa durante a rodada: com a tela apagada o "energia" limita a CPU a 432 MHz (20/12: a rodada 4 rodou assim e
# deu a metade dos q/s); o toque virtual não conta como atividade para o standby-tela, então avisamos por sinal
# (SIGUSR2 acende, SIGUSR1 recomeça o tempo; protocolo do standby-tela)
mantem_acesa() {
    P=$(cat /tmp/standby-tela.pid 2>/dev/null)
    [ -n "$P" ] && [ -f /tmp/standby-tela.acende ] && kill -USR2 "$P" 2>/dev/null
    while :; do P=$(cat /tmp/standby-tela.pid 2>/dev/null); [ -n "$P" ] && kill -USR1 "$P" 2>/dev/null; sleep 10; done
}
mantem_acesa 3>&- 9>&- &
MA=$!
CPUF=/sys/devices/system/cpu/cpu0/cpufreq
trap 'kill $MA 2>/dev/null; limpa' EXIT
trap 'exit 1' INT TERM HUP
echo "inicio $(date)" > /tmp/imperios-roda.txt
# GPU sã? (20/12: o lima ficou travado — "pp0 job timeout" a cada 10 s — e todo teste com tela virou falha falsa)
gpu_travas() { dmesg | grep -c "job timeout"; }
g0=$(gpu_travas); sleep 12; g1=$(gpu_travas)
echo "cpu: máx $(cat $CPUF/scaling_max_freq) kHz (hw $(cat $CPUF/cpuinfo_max_freq)), agora $(cat $CPUF/scaling_cur_freq)" >> /tmp/imperios-roda.txt
[ "$(cat $CPUF/scaling_max_freq)" = "$(cat $CPUF/cpuinfo_max_freq)" ] || { echo "CPU limitada (tela apagada = energia 432 MHz): rodada abortada" >> /tmp/imperios-roda.txt; exit 5; }
if [ "$g1" -gt "$g0" ]; then echo "GPU travada (lima: $g0 → $g1 'job timeout' em 12 s): rodada abortada" >> /tmp/imperios-roda.txt; exit 4; fi
timeout -k 10 1200 ./imperios --teste > /tmp/imperios-sim.out 2>&1 3>&- 9>&-; echo "sim rc=$?" >> /tmp/imperios-roda.txt
DIR="$D" timeout -k 10 600 sh ./teste-menu.sh > /tmp/imperios-menu.out2 2>&1 3>&- 9>&-; echo "menu rc=$?" >> /tmp/imperios-roda.txt
DIR="$D" timeout -k 10 900 sh ./teste-toque.sh > /tmp/imperios-toque.out2 2>&1 3>&- 9>&-; echo "toque rc=$?" >> /tmp/imperios-roda.txt
DIR="$D" timeout -k 10 900 sh ./teste-telas.sh > /tmp/imperios-telas.out2 2>&1 3>&- 9>&-; echo "telas rc=$?" >> /tmp/imperios-roda.txt
DISPLAY=:0 IMPERIOS_DADOS="$D/dados" timeout -k 10 150 ./imperios --bench 60 > /tmp/imperios-bench.out 2>&1 3>&- 9>&-; echo "bench rc=$?" >> /tmp/imperios-roda.txt
DISPLAY=:0 IMPERIOS_DADOS="$D/dados" timeout -k 10 150 ./imperios --bench 60 --exercito 100 > /tmp/imperios-bench100.out 2>&1 3>&- 9>&-; echo "bench100 rc=$?" >> /tmp/imperios-roda.txt
# zoom contínuo (21/12): mais mapa na tela (0,75×) e escala fracionária com a arte 2× (1,7×); meta ≥ 20 q/s
DISPLAY=:0 IMPERIOS_DADOS="$D/dados" timeout -k 10 120 ./imperios --bench 40 --escala 0.75 > /tmp/imperios-bench075.out 2>&1 3>&- 9>&-; echo "bench075 rc=$?" >> /tmp/imperios-roda.txt
DISPLAY=:0 IMPERIOS_DADOS="$D/dados" timeout -k 10 120 ./imperios --bench 40 --escala 1.7 > /tmp/imperios-bench170.out 2>&1 3>&- 9>&-; echo "bench170 rc=$?" >> /tmp/imperios-roda.txt
g2=$(gpu_travas); [ "$g2" -gt "$g1" ] && echo "ATENÇÃO: a GPU travou durante a rodada ($g1 → $g2 'job timeout')" >> /tmp/imperios-roda.txt
echo "cpu no fim: máx $(cat $CPUF/scaling_max_freq) kHz" >> /tmp/imperios-roda.txt
echo "fim $(date)" >> /tmp/imperios-roda.txt

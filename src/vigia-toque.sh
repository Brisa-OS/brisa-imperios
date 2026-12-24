#!/bin/sh
# vigia-toque.sh — roda o roda.sh e aborta limpo se alguém tocar na tela (IRQ do gsl1680 sobe; o dedo virtual
# do uinput não passa por ele). Marca /tmp/imperios-humano.txt e devolve 9.
D=$(cd "$(dirname "$0")" && pwd)
irq() { awk '/gsl1680/ { print $2; exit }' /proc/interrupts; }
i0=$(irq); rm -f /tmp/imperios-humano.txt
sh "$D/roda.sh" 3>&- 9>&- &
R=$!
while kill -0 $R 2>/dev/null; do
    i=$(irq)
    if [ "$i" != "$i0" ]; then
        echo "toque humano $(date +%T): IRQ gsl1680 $i0 → $i; rodada abortada" > /tmp/imperios-humano.txt
        kill -TERM $R 2>/dev/null
        for s in TERM KILL; do
            for p in /proc/[0-9]*; do
                [ "${p#/proc/}" = $$ ] && continue
                case "$(tr '\0' ' ' < "$p/cmdline" 2>/dev/null)" in
                    *"$D/"*|*"./teste-"*|"./imperios "*) kill -$s "${p#/proc/}" 2>/dev/null;;
                esac
            done
            [ $s = TERM ] && sleep 2
        done
        exit 9
    fi
    sleep 2
done
wait $R

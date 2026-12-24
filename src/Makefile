# Brisa Impérios — Fase 2 (jogo mínimo). GPL-3.0-ou-posterior.
#   make teste            simulação sem tela, no notebook (gcc)
#   make tablet O=...     jogo + teste de toque para o tablet (toolchain do Buildroot em $(O))
#   make pc               jogo no notebook (X11), para prévias
O      ?= $(HOME)/build/ainol-a13/br-out-weston
SAI    ?= ../saida
CFLAGS ?= -O2 -g
COMUM  := -std=c11 -D_DEFAULT_SOURCE -Wall -Wextra -Wno-unused-parameter
SIM    := mapa.c caminho.c sim.c ia.c teste.c ranking.c salva.c cenario.c
JOGO   := tela.c texto.c
LIBS   := -lSDL2 -lSDL2_image -lSDL2_ttf -lSDL2_mixer -lm
XCC    := $(O)/host/bin/arm-linux-gcc
XSYS   := $(O)/staging

teste: $(SAI)/imperios-teste
	$(SAI)/imperios-teste

$(SAI)/imperios-teste: $(SIM) jogo.h ranking.h salva.h cenario.h
	mkdir -p $(SAI)
	gcc $(COMUM) $(CFLAGS) -DTESTE_SOZINHO -o $@ $(SIM) -lm

tablet: $(SAI)/arm/imperios $(SAI)/arm/imperios-toque

$(SAI)/arm/imperios: $(SIM) $(JOGO) jogo.h ranking.h salva.h cenario.h telas.inc
	mkdir -p $(SAI)/arm
	$(XCC) $(COMUM) -O2 -g -o $@ $(SIM) $(JOGO) -I$(XSYS)/usr/include/SDL2 -D_REENTRANT $(LIBS)

$(SAI)/arm/imperios-toque: toque-teste.c
	mkdir -p $(SAI)/arm
	$(XCC) $(COMUM) -O2 -o $@ toque-teste.c -lX11 -lXi -lXtst -lm

pc: $(SAI)/pc/imperios

$(SAI)/pc/imperios: $(SIM) $(JOGO) jogo.h ranking.h salva.h cenario.h telas.inc
	mkdir -p $(SAI)/pc
	gcc $(COMUM) -O2 -g -o $@ $(SIM) $(JOGO) -I/usr/include/SDL2 -D_REENTRANT $(LIBS)

clean:
	rm -rf $(SAI)
.PHONY: teste tablet pc clean

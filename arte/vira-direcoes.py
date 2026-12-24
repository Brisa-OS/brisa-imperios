#!/usr/bin/env python3
"""vira-direcoes.py — corrige a ordem das 8 direções nas folhas de sprites (dados/*_{1,2}x.txt).

O renderiza.py girava o modelo em 180 − 45·d, o que deixa a folha 180° fora da convenção do jogo (d0 = cima-direita na
tela, sentido horário; sim.c direcao()): a unidade andava "de costas" (teste de uso, 21/12). A correção troca os
blocos de quadros d ↔ d+4 de cada animação de 8 direções (só o .txt; os PNG não mudam) e marca o arquivo com a linha
"direcoes d0=cima-dir" para não girar duas vezes. O exporta.py novo já grava girado e com a marca.

Uso: python3 arte/vira-direcoes.py [pasta_dados]
"""
import glob, os, sys

MARCA = "direcoes d0=cima-dir"


def gira(fr, dirs, q, passo=4):
    blocos = [fr[6 * q * d: 6 * q * (d + 1)] for d in range(dirs)]
    return [v for d in range(dirs) for v in blocos[(d + passo) % dirs]]


def main():
    dados = sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(__file__), "..", "dados")
    n = 0
    for p in sorted(glob.glob(os.path.join(dados, "*_[12]x.txt"))):
        linhas = open(p).read().splitlines()
        if MARCA in linhas or not any(l.startswith("anim ") and l.split()[2] == "8" for l in linhas):
            continue
        saida, cab = [], None
        for l in linhas:
            if l.startswith("anim "):
                cab = l.split()
            elif l.startswith("fr ") and cab and cab[2] == "8":
                fr = l.split()[1:]
                l = "fr " + " ".join(gira(fr, 8, int(cab[3])))
            saida.append(l)
        saida.insert(2, MARCA)
        open(p, "w").write("\n".join(saida) + "\n")
        n += 1
    print(f"{n} arquivo(s) girados")


if __name__ == "__main__":
    main()

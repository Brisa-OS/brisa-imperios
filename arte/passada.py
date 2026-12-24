#!/usr/bin/env python3
"""passada.py — mede o comprimento do ciclo de passos de cada unidade e grava "passada walk <ladrilhos>" no .txt.

Teste de uso (21/12): animação do andar "escorregando". O jogo passa a avançar os quadros do walk pela distância
percorrida (tela.c), não pelo relógio; para isso precisa saber quantos ladrilhos o ciclo de 8 quadros cobre.
Medida: na vista de lado (d1 = direita na tela, sem encurtamento), a maior abertura entre os pés (3 linhas de baixo)
é um passo; o ciclo são 2 passos. 1 ladrilho percorrido na horizontal = 64/√2 = 45,25 px no 1×.
Unidades sem pernas que abrem (aríete: rodas; cavalo: cascos curtos) ficam sem a linha → o jogo usa o relógio.

Uso: python3 arte/passada.py [pasta_dados]   (rodar depois do exporta.py/vira-direcoes.py; idempotente)
"""
import glob, os, sys
from PIL import Image

PX_LADRILHO = 64 / 2 ** 0.5


def abertura(im, fr, q, d, k):
    x, y, w, h = fr[6 * (d * q + k): 6 * (d * q + k) + 4]
    a = im.crop((x, y, x + w, y + h)).split()[3]
    pts = [xx for yy in range(max(0, h - 3), h) for xx in range(w) if a.getpixel((xx, yy)) > 128]
    return max(pts) - min(pts) if pts else 0


def main():
    dados = sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(__file__), "..", "dados")
    for p in sorted(glob.glob(os.path.join(dados, "*_1x.txt"))):
        linhas = [l for l in open(p).read().splitlines() if not l.startswith("passada ")]
        arq = next(l.split()[1] for l in linhas if l.startswith("arquivo "))
        valor = None
        for i, l in enumerate(linhas):
            c = l.split()
            if c[0] == "anim" and c[1] == "walk" and c[2] == "8":
                q = int(c[3]); fr = list(map(int, linhas[i + 1].split()[1:]))
                im = Image.open(os.path.join(dados, arq)).convert("RGBA")
                ab = [abertura(im, fr, q, d, k) for d in (1, 5) for k in range(q)]
                if max(ab) - min(ab) >= 8:          # pernas abrindo e fechando
                    valor = round(2 * max(ab) / PX_LADRILHO, 2)
        for z in (1, 2):
            pz = p.replace("_1x.txt", f"_{z}x.txt")
            ls = [l for l in open(pz).read().splitlines() if not l.startswith("passada ")]
            if valor:
                ls.insert(3, f"passada walk {valor}")
            open(pz, "w").write("\n".join(ls) + "\n")
        print(f"{os.path.basename(p)[:-7]:22s} {'passada ' + str(valor) + ' ladrilho/ciclo' if valor else 'sem passada (relógio)'}")


if __name__ == "__main__":
    main()

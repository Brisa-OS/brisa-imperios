#!/usr/bin/env python3
"""gif.py — junta capturas do tablet (PNG 800x480) num GIF para o caderno de testes.

Uso: python3 arte/gif.py SAIDA.gif ms_por_quadro LARGURA PNG...
Os quadros mantêm a ordem dada; reduz para LARGURA (proporcional) e usa uma paleta adaptativa por quadro.
"""
import sys
from PIL import Image


def main():
    if len(sys.argv) < 5:
        print(__doc__)
        return 2
    saida, ms, larg = sys.argv[1], int(sys.argv[2]), int(sys.argv[3])
    quadros = []
    for p in sys.argv[4:]:
        im = Image.open(p).convert("RGB")
        if im.width != larg:
            im = im.resize((larg, im.height * larg // im.width), Image.LANCZOS)
        quadros.append(im.convert("P", palette=Image.ADAPTIVE, colors=128))
    quadros[0].save(saida, save_all=True, append_images=quadros[1:], duration=ms, loop=0, optimize=True)
    print(f"{saida}: {len(quadros)} quadros, {ms} ms cada")
    return 0


if __name__ == "__main__":
    sys.exit(main())

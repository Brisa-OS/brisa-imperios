#!/usr/bin/env python3
"""Ícones dos recursos e pedra nova (teste de uso 0.5, 22/12).

1. dados/icones.png: 4 ícones 48×48 (madeira, comida, pedra, ouro), na ordem de R_MADEIRA..R_METAL, desenhados aqui
   (supersampling 4× e redução), para a barra de cima, os custos dos botões e o painel do prédio.
2. Pedra no mapa: a arte antiga (bloco cortado alto) parecia um prédio/ruína e ninguém achava a pedra; a do metal é um
   monte de rochas com veios dourados ("ouro"). A pedra nova é o mesmo monte SEM os veios, mais clara (calcário),
   espelhado e um pouco menor, para se distinguir do ouro pela cor e pela forma. Gravada no fim do atlas
   arvores_{1,2}x(.png, _m.png) e apontada pela linha "anim pedra"; a marca "pedra v2" evita refazer.

Uso: python3 arte/recursos-icones.py   (da pasta projetos/brisa-imperios)
"""
import math
import os
import sys

from PIL import Image, ImageDraw, ImageFilter

D = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'dados')
S = 4            # supersampling
T = 48           # lado do ícone


def tela(cor=(0, 0, 0, 0)):
    return Image.new('RGBA', (T * S, T * S), cor)


def reduz(im):
    return im.resize((T, T), Image.LANCZOS)


def madeira():
    im = tela(); d = ImageDraw.Draw(im)
    # 3 toras empilhadas vistas de frente: corpo + topo com anéis
    for (cx, cy) in ((14, 31), (34, 31), (24, 15)):
        cx *= S; cy *= S; r = 11 * S
        d.ellipse((cx - r, cy - r, cx + r, cy + r), fill=(120, 72, 36, 255), outline=(60, 34, 16, 255), width=2 * S)
        r2 = r - 3 * S
        d.ellipse((cx - r2, cy - r2, cx + r2, cy + r2), fill=(214, 170, 110, 255))
        for k in (6, 3):
            rr = k * S
            d.ellipse((cx - rr, cy - rr, cx + rr, cy + rr), outline=(160, 110, 60, 255), width=S)
    return reduz(im)


def comida():
    im = tela(); d = ImageDraw.Draw(im)
    # maçã vermelha com folha + pão ao lado
    d.ellipse((4 * S, 18 * S, 30 * S, 44 * S), fill=(196, 140, 70, 255), outline=(110, 70, 30, 255), width=2 * S)   # pão
    for k in range(3):
        x = (10 + 7 * k) * S
        d.line((x, 24 * S, x + 4 * S, 34 * S), fill=(150, 95, 40, 255), width=2 * S)
    d.ellipse((20 * S, 12 * S, 44 * S, 38 * S), fill=(200, 40, 40, 255), outline=(110, 15, 15, 255), width=2 * S)    # maçã
    d.ellipse((26 * S, 17 * S, 32 * S, 23 * S), fill=(255, 170, 160, 255))                                         # brilho
    d.line((32 * S, 13 * S, 34 * S, 6 * S), fill=(90, 60, 30, 255), width=2 * S)
    d.ellipse((34 * S, 4 * S, 44 * S, 11 * S), fill=(70, 150, 60, 255))
    return reduz(im)


def pedra():
    im = tela(); d = ImageDraw.Draw(im)
    for (x0, y0, x1, y1, c) in ((4, 22, 26, 44, 150), (20, 20, 44, 44, 175), (12, 8, 34, 30, 200)):
        d.polygon([(x0 * S, ((y0 + y1) // 2) * S), (((x0 + x1) // 2 - 3) * S, y0 * S), ((x1 - 2) * S, (y0 + 4) * S),
                   (x1 * S, (y1 - 6) * S), (((x0 + x1) // 2 + 2) * S, y1 * S), ((x0 + 2) * S, (y1 - 3) * S)],
                  fill=(c, c, c - 6, 255), outline=(70, 70, 66, 255))
        d.line(((x0 + 4) * S, ((y0 + y1) // 2) * S, ((x0 + x1) // 2) * S, (y0 + 5) * S), fill=(c + 40, c + 40, c + 34, 255), width=S)
    return reduz(im)


def ouro():
    im = tela(); d = ImageDraw.Draw(im)
    # 3 lingotes em pirâmide
    def lingote(x, y):
        x *= S; y *= S; w = 20 * S; h = 10 * S; b = 3 * S
        d.polygon([(x, y + h), (x + w, y + h), (x + w - b, y), (x + b, y)], fill=(232, 186, 40, 255), outline=(130, 90, 10, 255))
        d.line((x + b + S, y + 2 * S, x + w - b - S, y + 2 * S), fill=(255, 238, 150, 255), width=2 * S)
    lingote(3, 32); lingote(25, 32); lingote(14, 20)
    d.polygon([(38 * S, 6 * S), (40 * S, 12 * S), (46 * S, 14 * S), (40 * S, 16 * S), (38 * S, 22 * S), (36 * S, 16 * S),
               (30 * S, 14 * S), (36 * S, 12 * S)], fill=(255, 250, 210, 255))   # brilho
    return reduz(im)


def icones():
    out = Image.new('RGBA', (4 * T, T), (0, 0, 0, 0))
    for k, f in enumerate((madeira, comida, pedra, ouro)):
        out.paste(f(), (k * T, 0))
    caminho = os.path.join(D, 'icones.png')
    out.save(caminho, optimize=True)
    print('ícones:', caminho)


def pedra_nova(z):
    txt = os.path.join(D, 'arvores_%dx.txt' % z)
    linhas = open(txt).read().split('\n')
    if any(l.startswith('# pedra v2') for l in linhas):
        print('arvores_%dx: pedra já é a v2' % z); return
    png = os.path.join(D, 'arvores_%dx.png' % z); msk = os.path.join(D, 'arvores_%dx_m.png' % z)
    atl = Image.open(png).convert('RGBA'); m = Image.open(msk).convert('RGBA')
    # quadro do metal
    k = next(i for i, l in enumerate(linhas) if l.startswith('anim metal'))
    ax, ay = map(int, linhas[k].split()[4:6]); fx, fy, fw, fh, ox, oy = map(int, linhas[k + 1].split()[1:7])
    src = atl.crop((fx, fy, fx + fw, fy + fh))
    px = src.load()
    for y in range(fh):
        for x in range(fw):
            r, g, b, a = px[x, y]
            if not a:
                continue
            amarelo = r > 120 and g > 100 and b < 0.6 * g and r - b > 60   # veio dourado → cinza da rocha em volta
            if amarelo:
                r = g = b = 118
            lum = int(0.3 * r + 0.59 * g + 0.11 * b)
            # calcário: claro, levemente quente, sem saturação
            v = min(255, int(lum * 1.22 + 22))
            px[x, y] = (v, v, max(0, v - 8), a)
    src = src.filter(ImageFilter.SMOOTH)
    src = src.transpose(Image.FLIP_LEFT_RIGHT)
    esc = 0.85
    nw, nh = max(1, int(fw * esc)), max(1, int(fh * esc))
    src = src.resize((nw, nh), Image.LANCZOS)
    nax = int((fw - ax) * esc); nay = int(ay * esc)   # âncora espelhada e reduzida
    y0 = atl.height
    novo = Image.new('RGBA', (max(atl.width, nw), y0 + nh), (0, 0, 0, 0)); novo.paste(atl, (0, 0)); novo.paste(src, (0, y0))
    nm = Image.new('RGBA', novo.size, (0, 0, 0, 0)); nm.paste(m, (0, 0))
    novo.save(png, optimize=True); nm.save(msk, optimize=True)
    k = next(i for i, l in enumerate(linhas) if l.startswith('anim pedra'))
    p = linhas[k].split(); p[4] = str(nax); p[5] = str(nay); linhas[k] = ' '.join(p)
    linhas[k + 1] = 'fr 0 %d %d %d 0 0' % (y0, nw, nh)
    linhas.insert(k, '# pedra v2 (22/12): monte claro sem veios, ver arte/recursos-icones.py')
    open(txt, 'w').write('\n'.join(linhas))
    print('arvores_%dx: pedra v2 em y=%d (%dx%d)' % (z, y0, nw, nh))


def ouro_forte(z):
    """metal = "ouro": veios dourados mais grossos e mais vivos (na arte original somem no 1×)"""
    txt = os.path.join(D, 'arvores_%dx.txt' % z)
    linhas = open(txt).read().split('\n')
    if any(l.startswith('# ouro v2') for l in linhas):
        print('arvores_%dx: ouro já é o v2' % z); return
    png = os.path.join(D, 'arvores_%dx.png' % z)
    atl = Image.open(png).convert('RGBA')
    k = next(i for i, l in enumerate(linhas) if l.startswith('anim metal'))
    fx, fy, fw, fh = map(int, linhas[k + 1].split()[1:5])
    src = atl.crop((fx, fy, fx + fw, fy + fh)); px = src.load()
    veio = Image.new('L', (fw, fh), 0); pv = veio.load()
    for y in range(fh):
        for x in range(fw):
            r, g, b, a = px[x, y]
            if a and r > 120 and g > 100 and b < 0.6 * g and r - b > 60:
                pv[x, y] = 255
    veio = veio.filter(ImageFilter.MaxFilter(3 if z == 1 else 5))
    for y in range(fh):
        for x in range(fw):
            r, g, b, a = px[x, y]
            if a and pv[x, y]:
                px[x, y] = (255, 206, 40, a)
            elif a:   # rocha levemente mais escura e quente: o ouro salta
                px[x, y] = (int(r * 0.85), int(g * 0.82), int(b * 0.75), a)
    atl.paste(src, (fx, fy)); atl.save(png, optimize=True)
    linhas.insert(k, '# ouro v2 (22/12): veios mais grossos e vivos, ver arte/recursos-icones.py')
    open(txt, 'w').write('\n'.join(linhas))
    print('arvores_%dx: ouro v2' % z)


if __name__ == '__main__':
    icones()
    for z in (1, 2):
        pedra_nova(z)
        ouro_forte(z)
    sys.exit(0)

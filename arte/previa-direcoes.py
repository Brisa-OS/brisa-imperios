#!/usr/bin/env python3
"""grade.py ANTES DEPOIS GRUPO SAIDA.png [SAIDA.gif] — prévia legível das 8 direções do andar: uma célula por direção,
"antes" e "depois" lado a lado, rótulo e seta de movimento dentro da célula, sprite inteiro em 4× (2× da arte, ampliado 2×)."""
import sys, math
from PIL import Image, ImageDraw, ImageFont
antes, depois, grupo, saida = sys.argv[1:5]
gif = sys.argv[5] if len(sys.argv) > 5 else None
F = "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf"; FB = F.replace("Sans.ttf", "Sans-Bold.ttf")
f_rot, f_tit, f_cab = ImageFont.truetype(FB, 17), ImageFont.truetype(FB, 22), ImageFont.truetype(F, 15)
AMP = 2
def carrega(dados):
    txt = open(f"{dados}/{grupo}_2x.txt").read().splitlines()
    arq = [l.split()[1] for l in txt if l.startswith("arquivo ")][0]
    for i, l in enumerate(txt):
        if l.startswith("anim walk "):
            p = l.split(); q = int(p[3]); fr = list(map(int, txt[i + 1].split()[1:]))
            return Image.open(f"{dados}/{arq}").convert("RGBA"), q, fr
def sprite(dd, d, k):
    im, q, fr = dd
    x, y, w, h, dx, dy = fr[6 * (d * q + k): 6 * (d * q + k) + 6]
    s = im.crop((x, y, x + w, y + h))
    return s.resize((w * AMP, h * AMP), Image.NEAREST)
A, D = carrega(antes), carrega(depois)
# direção do movimento na tela (d0 = cima-direita, horário); vetor em pixels de tela do losango 2:1
s2 = 1 / math.sqrt(2)
MAPA = [(0, -1), (s2, -s2), (1, 0), (s2, s2), (0, 1), (-s2, s2), (-1, 0), (-s2, -s2)]
NOME = ["cima-direita", "direita", "baixo-direita", "baixo", "baixo-esquerda", "esquerda", "cima-esquerda", "cima"]
CW, CH, TOPO = 230, 250, 70
def seta(dr, cx, cy, d, cor):
    di, dj = MAPA[d]; vx, vy = (di - dj) * 32, (di + dj) * 16
    n = math.hypot(vx, vy); vx, vy = vx / n, vy / n
    L = 34; x0, y0, x1, y1 = cx - vx * L, cy - vy * L, cx + vx * L, cy + vy * L
    dr.line([x0, y0, x1, y1], fill=cor, width=5)
    a = math.atan2(vy, vx)
    for s in (2.6, -2.6):
        dr.line([x1, y1, x1 + 16 * math.cos(a + s), y1 + 16 * math.sin(a + s)], fill=cor, width=5)
def quadro(k):
    tela = Image.new("RGB", (4 * CW, TOPO + 4 * CH), (40, 44, 36))
    dr = ImageDraw.Draw(tela)
    dr.text((12, 8), f"{grupo}: andar nas 8 direções", font=f_tit, fill=(255, 255, 255))
    dr.text((12, 40), "em cada par: ANTES (vermelho: anda de costas) | DEPOIS (verde). A seta amarela é para onde a unidade anda.",
            font=f_cab, fill=(220, 220, 200))
    for d in range(8):
        for lado, dd in enumerate((A, D)):
            col, lin = (d % 2) * 2 + lado, d // 2
            x0, y0 = col * CW, TOPO + lin * CH
            fundo = (92, 70, 64) if lado == 0 else (70, 96, 66)
            dr.rectangle([x0 + 3, y0 + 3, x0 + CW - 4, y0 + CH - 4], fill=fundo, outline=(20, 20, 20), width=2)
            dr.text((x0 + 12, y0 + 10), NOME[d], font=f_rot, fill=(255, 255, 255))
            dr.text((x0 + 12, y0 + 32), "ANTES" if lado == 0 else "DEPOIS", font=f_rot,
                    fill=(255, 150, 140) if lado == 0 else (160, 255, 150))
            seta(dr, x0 + CW - 52, y0 + 48, d, (255, 220, 40))
            sp = sprite(dd, d, k)
            px, py = x0 + (CW - sp.width) // 2, y0 + CH - 14 - sp.height
            dr.ellipse([x0 + CW // 2 - 34, y0 + CH - 30, x0 + CW // 2 + 34, y0 + CH - 6], fill=tuple(c - 22 for c in fundo))
            tela.paste(sp, (px, py), sp)
    return tela
quadro(2).save(saida)
if gif:
    q = A[1]
    fs = [quadro(k).convert("P", palette=Image.ADAPTIVE, colors=128) for k in range(q)]
    fs[0].save(gif, save_all=True, append_images=fs[1:], duration=140, loop=0, optimize=True)
print(saida, gif or "")

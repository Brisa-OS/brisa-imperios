import sys, math, os
from PIL import Image, ImageDraw
P = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))   # projetos/brisa-imperios
antes_dir, depois_dir, grupo, vel, saida = sys.argv[1], sys.argv[2], sys.argv[3], int(sys.argv[4]), sys.argv[5]
Z = 2
def carrega(dados):
    txt = open(f"{dados}/{grupo}_{Z}x.txt").read().splitlines()
    arq = [l.split()[1] for l in txt if l.startswith("arquivo ")][0]
    pas = [float(l.split()[2]) for l in txt if l.startswith("passada walk ")]
    for i, l in enumerate(txt):
        if l.startswith("anim walk "):
            p = l.split(); dirs, q, ms, ax, ay = map(int, p[2:7]); fr = list(map(int, txt[i + 1].split()[1:]))
            return Image.open(f"{dados}/{arq}").convert("RGBA"), q, ms, ax, ay, fr, (pas[0] if pas else 0)
A = carrega(antes_dir); D = carrega(depois_dir)
s2 = 1 / math.sqrt(2)
VET = [(0, -1), (s2, -s2), (1, 0), (s2, s2), (0, 1), (-s2, s2), (-1, 0), (-s2, -s2)]
NOME = ["cima-dir", "direita", "baixo-dir", "baixo", "baixo-esq", "esquerda", "cima-esq", "cima"]
W, H = 230, 150
v = vel / 256 / 0.1          # ladrilhos por segundo
FPS = 25; N = int(FPS * 3.2)
quadros = []
for n in range(N):
    t = n / FPS
    tela = Image.new("RGBA", (W * 4, H * 4 + 30), (76, 96, 58, 255))
    dr = ImageDraw.Draw(tela)
    dr.text((6, 4), f"{grupo}  —  esquerda de cada par: ANTES (folha girada 180°, quadro pelo relógio)   direita: DEPOIS (folha certa, quadro pela distância)", fill=(255, 255, 255, 255))
    for d in range(8):
        for lado, (im, q, ms, ax, ay, fr, pas) in enumerate((A, D)):
            col = (d % 2) * 2 + lado; lin = d // 2
            ox, oy = col * W, 30 + lin * H
            # chão marcado: pontos fixos a cada 1/2 ladrilho
            for a in range(-6, 7):
                for b in range(-6, 7):
                    sx = ox + W / 2 + (a - b) * 16 * Z * 0.5; sy = oy + H / 2 + (a + b) * 8 * Z * 0.5
                    if ox < sx < ox + W and oy < sy < oy + H: dr.point((sx, sy), fill=(150, 170, 120, 255))
            dr.rectangle([ox, oy, ox + W - 1, oy + H - 1], outline=(40, 50, 30, 255))
            dr.text((ox + 4, oy + 3), f"{NOME[d]} {'antes' if lado == 0 else 'depois'}", fill=(255, 255, 210, 255))
            # posição: vai e volta pelo centro (sai de -L a +L ladrilhos)
            L = 2.2; per = 2 * L / v
            s = (t % per) * v - L
            di, dj = VET[d][0] * s, VET[d][1] * s
            sx = ox + W / 2 + (di - dj) * 32 * Z / 2 * 1.0; sy = oy + H / 2 + 10 + (di + dj) * 16 * Z / 2
            if lado == 0: k = int(t * 1000 / ms) % q
            else: k = int(((t % per) * v) / pas * q) % q if pas else int(t * 1000 / ms) % q
            x, y, w, h, dx, dy = fr[6 * (d * q + k): 6 * (d * q + k) + 6]
            sp = im.crop((x, y, x + w, y + h))
            tela.alpha_composite(sp, (int(sx - ax + dx), int(sy - ay + dy)))
    quadros.append(tela.convert("RGB").convert("P", palette=Image.ADAPTIVE, colors=96))
quadros[0].save(saida, save_all=True, append_images=quadros[1:], duration=int(1000 / FPS), loop=0, optimize=True)
quadros[int(FPS * 0.6)].convert("RGB").save(saida.replace(".gif", ".png"))
print(saida, len(quadros))

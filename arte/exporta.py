#!/usr/bin/env python3
# exporta.py — leva os atlas da linha de arte (saida/<data>/final) para o formato que o jogo lê (dados/).
# Uso: exporta.py FINAL DADOS
# Fase 2: cada quadro é recortado no que tem pixel (alfa > 0) e reempacotado em faixas por animação — a memória de
# texturas cai ~45% (as células do render são do tamanho do maior quadro). Formato .txt (o jogo não tem parser JSON):
#   arquivo X / mascara Y
#   anim NOME DIRS QUADROS MS AX AY            (âncora relativa à célula original)
#   fr x y w h dx dy  (DIRS*QUADROS vezes)     (retângulo no PNG e deslocamento do recorte dentro da célula)
import json, os, shutil, sys
from PIL import Image

FINAL, DADOS = sys.argv[1], sys.argv[2]
os.makedirs(DADOS, exist_ok=True)
CIVS = {"atenas": ["aldea", "hoplita", "escaramucador", "arqueiro", "cavaleiro", "ariete"],
        "roma": ["aldea", "legionario", "escaramucador", "triario", "cavaleiro", "ariete"]}
PREDIOS = ["centro", "casa", "armazem", "celeiro", "quartel", "torre", "templo"]
GRUPOS = [f"{u}_{c}" for c, us in CIVS.items() for u in us] + [f"{p}_{c}" for c in CIVS for p in PREDIOS] + ["fazenda", "arvores"]
LARG = {1: 1024, 2: 2048}

def exporta(g, z):
    j = json.load(open(os.path.join(FINAL, f"{g}_{z}x.json")))
    im = Image.open(os.path.join(FINAL, j["arquivo"]))
    mk = Image.open(os.path.join(FINAL, j["mascara"]))
    alfa = im.convert("RGBA").getchannel("A")
    quadros, y = [], 0          # (anim, [(x, y, w, h, dx, dy, caixa_origem)])
    for nome, a in j["anims"].items():
        cw, ch = a["celula"]
        caixas = []
        for (ox, oy) in a["xy"]:
            b = alfa.crop((ox, oy, ox + cw, oy + ch)).getbbox() or (0, 0, 1, 1)
            caixas.append((b[2] - b[0], b[3] - b[1], b[0], b[1], (ox + b[0], oy + b[1], ox + b[2], oy + b[3])))
        # prateleiras: quadros do mais alto ao mais baixo; tenta várias larguras e fica com a menor área
        ordem = sorted(range(len(caixas)), key=lambda k: -caixas[k][1])
        melhor = None
        for larg_max in range(max(c[0] for c in caixas), LARG[z] + 1, 16):
            pos, x, yy, alt, lmax = {}, 0, 0, 0, 0
            for k in ordem:
                w, h = caixas[k][0], caixas[k][1]
                if x + w > larg_max: x, yy, alt = 0, yy + alt + 1, 0
                if alt == 0: alt = h
                pos[k] = (x, yy); x += w + 1; lmax = max(lmax, x)
            area = lmax * (yy + alt)
            if melhor is None or area < melhor[0]: melhor = (area, pos, yy + alt)
        _, pos, altura = melhor
        lista = [(pos[k][0], y + pos[k][1]) + caixas[k] for k in range(len(caixas))]
        lista = [(x, yy, w, h, dx, dy, cx) for (x, yy, w, h, dx, dy, cx) in lista]
        y += altura + 1
        quadros.append((nome, a, lista))
    larg = max(q[0] + q[2] for _, _, l in quadros for q in l)
    novo = Image.new(im.mode, (larg, y), 0)
    nm = Image.new(mk.mode, (larg, y), 0)
    if im.mode == "P":
        novo.putpalette(im.getpalette())
        if "transparency" in im.info: novo.info["transparency"] = im.info["transparency"]
    if mk.mode == "P": nm.putpalette(mk.getpalette())
    for _, _, l in quadros:
        for (x, yy, w, h, dx, dy, cx) in l:
            novo.paste(im.crop(cx), (x, yy))
            nm.paste(mk.crop(cx), (x, yy))
    arq, masc = f"{g}_{z}x.png", f"{g}_{z}x_m.png"
    kw = {"optimize": True}
    if "transparency" in novo.info: kw["transparency"] = novo.info["transparency"]
    novo.save(os.path.join(DADOS, arq), **kw)
    nm.save(os.path.join(DADOS, masc), optimize=True)
    with open(os.path.join(DADOS, f"{g}_{z}x.txt"), "w") as f:
        f.write(f"arquivo {arq}\nmascara {masc}\ndirecoes d0=cima-dir\n")
        for nome, a, l in quadros:
            if a["direcoes"] == 8 and j.get("d0") != "cima-dir":   # render antigo (180 − 45·d): gira 180° (vira-direcoes.py)
                q = a["quadros"]; l = [c for d in range(8) for c in l[q * ((d + 4) % 8): q * ((d + 4) % 8 + 1)]]
            f.write(f"anim {nome} {a['direcoes']} {a['quadros']} {a['ms'] or 0} {a['ancora'][0]} {a['ancora'][1]}\n")
            f.write("fr " + " ".join(f"{x} {yy} {w} {h} {dx} {dy}" for (x, yy, w, h, dx, dy, _) in l) + "\n")
    return sum(q[2] * q[3] for _, _, l in quadros for q in l)

px = {1: 0, 2: 0}
for g in GRUPOS:
    for z in (1, 2):
        px[z] += exporta(g, z)
for z in (1, 2):
    j = json.load(open(os.path.join(FINAL, f"terreno_{z}x.json")))
    with open(os.path.join(DADOS, f"terreno_{z}x.txt"), "w") as f:
        f.write(f"arquivo terreno_{z}x.png\ntile {j['tile'][0]} {j['tile'][1]} {j['sangria']} {j['bloco']} {len(j['ordem'])}\n")
    shutil.copy(os.path.join(FINAL, f"terreno_{z}x.png"), DADOS)
tam = sum(os.path.getsize(os.path.join(DADOS, a)) for a in os.listdir(DADOS))
print(f"exportados {len(GRUPOS)} grupos + terreno em {DADOS} ({tam / 1e6:.2f} MB); "
      f"quadros recortados: {px[1] / 1e6:.2f} Mpx (1×), {px[2] / 1e6:.2f} Mpx (2×)")
# ciclo de passos medido na arte (tela.c avança o walk pela distância): "passada walk <ladrilhos>" nos .txt
import subprocess
subprocess.run([sys.executable, os.path.join(os.path.dirname(os.path.abspath(__file__)), "passada.py"), DADOS], check=True)

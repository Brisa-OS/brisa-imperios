#!/usr/bin/env python3
# pos.py — pós-processamento da Fase 0 do Brisa Impérios (PIL).
# Uso: pos.py RENDER FINAL
#   RENDER: saída do renderiza.py (quadros a 4× da escala do jogo, RGBA + máscara _m)
#   FINAL : atlas 1× e 2× (PNG paletizado + máscara + JSON), cena de prova 800×480 (e 2×), GIF, relatório.
# Sai com código 1 se alguma conferência automática falhar.
import os, sys, json, glob, random, math
from PIL import Image, ImageDraw, ImageFilter, ImageChops

RENDER, FINAL = sys.argv[1], sys.argv[2]
os.makedirs(FINAL, exist_ok=True)
ESCALA_RENDER = 4                  # os quadros saem a 4× da escala 1× do jogo
CORES = {"azul": (46, 104, 222), "vermelho": (214, 48, 38)}

# atlas = unidade do jogo; cada entrada junta trabalhos do renderiza.py
# Fase 1 (20/12): se a renderização tem os trabalhos da fase1.json, junta coleta de frutas, obra, morte, centro e arbusto.
FASE1 = int(os.path.isdir(os.path.join(RENDER, "centro_atenas")))
GRUPOS = {
    "aldea_atenas": [("aldea_atenas", None), ("aldea_atenas_lenha", None), ("aldea_atenas_ataque", None)]
                    + FASE1 * [("aldea_atenas_fruta", None), ("aldea_atenas_obra", None), ("aldea_atenas_morte", None)],
    "hoplita_atenas": [("hoplita_atenas", None), ("hoplita_atenas_ataque", None)] + FASE1 * [("hoplita_atenas_morte", None)],
    "casa_atenas": [("casa_atenas_fundacao", "fundacao"), ("casa_atenas_obra", "obra"), ("casa_atenas", "pronta")],
    "arvores": [("arvore_oliveira", "oliveira"), ("arvore_pinheiro", "pinheiro")] + FASE1 * [("arbusto_frutas", "arbusto")],
}
if FASE1:
    GRUPOS["centro_atenas"] = [("centro_atenas_fundacao", "fundacao"), ("centro_atenas_obra", "obra"), ("centro_atenas", "pronta")]
CONTORNO = {"aldea_atenas": True, "hoplita_atenas": True}
# Fase 2 (20/12): GRUPOS_JSON=grupos2.json troca a lista de atlas (2 civilizações, 6 unidades, 8 prédios, recursos)
if os.environ.get("GRUPOS_JSON"):
    _g = json.load(open(os.environ["GRUPOS_JSON"]))
    GRUPOS = {k: [tuple(x) for x in v] for k, v in _g["grupos"].items()}
    CONTORNO = {k: True for k in _g["contorno"]}
TILES = ["tile_grama", "tile_grama2", "tile_terra", "tile_areia", "tile_agua", "tile_floresta"]
falhas, oks = [], []


def confere(cond, msg):
    (oks if cond else falhas).append(msg)
    return cond


def reduz(im, z):
    """4× → z× com LANCZOS em alfa pré-multiplicado; alfa vira 1 bit (blit simples no tablet)."""
    f = ESCALA_RENDER // z
    w, h = im.size
    r = im.convert("RGBa").resize((w // f, h // f), Image.LANCZOS).convert("RGBA")
    a = r.getchannel("A").point(lambda v: 255 if v >= 110 else 0)
    r.putalpha(a)
    return r


def nitidez(im, z):
    rgb = im.convert("RGB").filter(ImageFilter.UnsharpMask(radius=1 if z == 1 else 1.5, percent=90 if z == 1 else 60, threshold=2))
    rgb.putalpha(im.getchannel("A"))
    return rgb


def contorno(im):
    """Contorno escuro de 1 px por fora da silhueta (legibilidade a 32 px)."""
    a = im.getchannel("A")
    borda = ImageChops.subtract(a.filter(ImageFilter.MaxFilter(3)), a)
    escuro = Image.new("RGBA", im.size, (28, 22, 16, 255))
    out = im.copy()
    out.paste(escuro, (0, 0), borda)
    return out


def le_trabalho(nome):
    info = json.load(open(os.path.join(RENDER, nome, "quadros.json")))
    return info


def processa_grupo(gnome, trabalhos, z):
    """Devolve (atlas RGBA, máscara L, json) para o zoom z."""
    blocos = []      # (anim, dirs, n, ms, [ (img, mask, ax, ay) ... ] dir-major)
    d0s = set()      # convenção das direções do render (renderiza.py "d0"; ausente = antiga, 180 − 45·d)
    for tnome, apelido in trabalhos:
        info = le_trabalho(tnome)
        d0s.add(info.get("d0"))
        ax4, ay4 = info["ancora"]
        for anim, a in info["anims"].items():
            ims = []
            for d in range(a["direcoes"]):
                for q in range(a["quadros"]):
                    base = os.path.join(RENDER, tnome, f"{anim}_d{d}_f{q}")
                    im = reduz(Image.open(base + ".png").convert("RGBA"), z)
                    if os.path.exists(base + "_m.png"):
                        m = Image.open(base + "_m.png").convert("L").resize(im.size, Image.BILINEAR)
                        m = m.point(lambda v: 255 if v >= 128 else 0)
                        m = ImageChops.multiply(m, im.getchannel("A"))
                    else:
                        m = Image.new("L", im.size, 0)
                    im = nitidez(im, z)
                    if CONTORNO.get(gnome):
                        im = contorno(im)
                    ims.append((im, m))
            # recorte comum (união das caixas) => célula fixa e âncora única por animação
            caixa = None
            for im, _ in ims:
                b = im.getbbox()
                if b:
                    caixa = b if caixa is None else (min(caixa[0], b[0]), min(caixa[1], b[1]), max(caixa[2], b[2]), max(caixa[3], b[3]))
            confere(caixa is not None, f"{tnome}/{anim} {z}x: quadros não vazios")
            caixa = caixa or (0, 0, 1, 1)
            ims = [(im.crop(caixa), m.crop(caixa)) for im, m in ims]
            ax, ay = ax4 / (ESCALA_RENDER // z) - caixa[0], ay4 / (ESCALA_RENDER // z) - caixa[1]
            blocos.append((apelido or anim, a["direcoes"], a["quadros"], a.get("ms_quadro"), ims, (round(ax), round(ay))))
    # empacota: uma linha por (anim, direção)
    larg = max(len(ims) // dirs * ims[0][0].width for _, dirs, _, _, ims, _ in blocos)
    alt = sum(dirs * ims[0][0].height for _, dirs, _, _, ims, _ in blocos)
    atlas = Image.new("RGBA", (larg, alt), (0, 0, 0, 0))
    masc = Image.new("L", (larg, alt), 0)
    js = {"zoom": z, "anims": {}}
    if d0s == {"cima-dir"}: js["d0"] = "cima-dir"   # o exporta.py só gira a folha antiga
    y = 0
    for nome, dirs, n, ms, ims, (ax, ay) in blocos:
        cw, ch = ims[0][0].size
        q = []
        for d in range(dirs):
            for k in range(n):
                im, m = ims[d * n + k]
                atlas.paste(im, (k * cw, y))
                masc.paste(m, (k * cw, y))
                q.append([k * cw, y])
            y += ch
        js["anims"][nome] = {"direcoes": dirs, "quadros": n, "ms": round(ms) if ms else None,
                             "celula": [cw, ch], "ancora": [ax, ay], "xy": q}
    return atlas, masc, js


def salva_atlas(gnome, z, atlas, masc, js):
    base = os.path.join(FINAL, f"{gnome}_{z}x")
    # paleta de 63 cores + transparente (alfa 1 bit): bom para 16 bits do tablet
    pal = atlas.quantize(colors=64, method=Image.Quantize.FASTOCTREE, dither=Image.Dither.NONE)
    pal.save(base + ".png", optimize=True)
    masc.convert("1").save(base + "_m.png", optimize=True)
    js["arquivo"], js["mascara"] = os.path.basename(base) + ".png", os.path.basename(base) + "_m.png"
    json.dump(js, open(base + ".json", "w"), indent=1)
    return os.path.getsize(base + ".png") + os.path.getsize(base + "_m.png") + os.path.getsize(base + ".json")


def quadro(js, atlas, masc, anim, d, k):
    a = js["anims"][anim]
    x, y = a["xy"][(d % a["direcoes"]) * a["quadros"] + (k % a["quadros"])]
    cw, ch = a["celula"]
    return atlas.crop((x, y, x + cw, y + ch)), masc.crop((x, y, x + cw, y + ch)), a["ancora"]


def tinge(im, m, cor):
    """Pinta a área da máscara com a cor do jogador mantendo o sombreado (luminância do cinza neutro)."""
    if cor is None:
        return im
    l = im.convert("L")
    cor_im = Image.merge("RGB", [l.point(lambda v, c=c: min(255, int(c * v / 190))) for c in cor])
    out = im.copy()
    out.paste(cor_im, (0, 0), m)
    return out


# ---------------- tiles ----------------

def tiles(z):
    """Corta cada bloco B×B em B² losangos de 64×32 (1×) / 128×64 (2×). Devolve {terreno: [[tile]*B]*B}."""
    w, h = 64 * z, 32 * z
    tw, th = w // 2, h // 2
    # losango 1 px mais generoso: vizinhos têm o mesmo conteúdo na borda, então a sobreposição não aparece
    losango = Image.new("L", (w + 2, h + 2), 0)
    ImageDraw.Draw(losango).polygon([(tw + 1, 0), (w + 2, th + 1), (tw + 1, h + 2), (0, th + 1)], fill=255)
    out = {}
    for t in TILES:
        info = le_trabalho(t)
        B = info["bloco"]
        big = Image.open(os.path.join(RENDER, t, "bloco.png")).convert("RGB").resize((w * B, h * B), Image.LANCZOS)
        if info.get("agua"):
            big = Image.blend(big, Image.new("RGB", big.size, (34, 86, 132)), 0.72)
        big = big.filter(ImageFilter.UnsharpMask(radius=1, percent=40, threshold=3))
        grade = [[None] * B for _ in range(B)]
        for i in range(B):
            for j in range(B):
                x, y = w * B // 2 + (i - j) * tw - tw, (i + j) * th      # canto sup. esq. da caixa do losango
                caixa = Image.new("RGB", (w + 2, h + 2))
                caixa.paste(big.crop((x - 1, y - 1, x + w + 1, y + h + 1)), (0, 0))
                tile = caixa.convert("RGBA")
                tile.putalpha(losango)
                grade[i][j] = tile
        out[t] = grade
        confere(grade[0][0].size == (w + 2, h + 2), f"{t} {z}x: {B}x{B} tiles de {w}x{h} (+1 px de sangria)")
    B = len(next(iter(out.values())))
    atlas = Image.new("RGBA", ((w + 2) * B * B, (h + 2) * len(TILES)))
    for k, t in enumerate(TILES):
        for i in range(B):
            for j in range(B):
                atlas.paste(out[t][i][j], (((i * B) + j) * (w + 2), k * (h + 2)))
    pal = atlas.quantize(colors=128, method=Image.Quantize.FASTOCTREE, dither=Image.Dither.NONE)
    pal.save(os.path.join(FINAL, f"terreno_{z}x.png"), optimize=True)
    json.dump({"zoom": z, "tile": [w, h], "sangria": 1, "bloco": B, "ordem": TILES,
               "uso": "tile (i mod B, j mod B); topo do losango em x=(i-j)*w/2, y=(i+j)*h/2"},
              open(os.path.join(FINAL, f"terreno_{z}x.json"), "w"), indent=1)
    return out


# ---------------- cena de prova ----------------

def cena(z, A, T):
    """Cena 800×480 (z=1) ou 1600×960 (z=2). Tela: x = 400 + (i-j)*32, y = -96 + (i+j)*16 (em 1×)."""
    W, H = 800 * z, 480 * z
    tw, th = 32 * z, 16 * z
    ox, oy = W // 2, -6 * th
    img = Image.new("RGBA", (W, H), (104, 112, 64, 255))   # fundo = tom médio da grama (cantos de losango)
    rnd = random.Random(7)

    def tela(i, j):
        return ox + (i - j) * tw, oy + (i + j) * th

    def tipo(i, j):
        if i - j > 6 and i + j > 26:
            return "tile_agua"
        if i - j > 4 and i + j > 23:
            return "tile_areia"
        if j - i > 4 and i + j < 26:
            return "tile_floresta"
        if 10 <= i <= 15 and 6 <= j <= 11:
            return "tile_terra"
        return "tile_grama2" if (i * 7 + j * 3) % 11 == 0 or rnd.random() < 0.08 else "tile_grama"

    for s_ in range(-4, 70):
        for i in range(-30, 70):
            j = s_ - i
            x, y = tela(i, j)
            if -tw * 3 < x < W + tw * 3 and -th * 3 < y < H + th:
                g = T[tipo(i, j)]
                B = len(g)
                img.alpha_composite(g[i % B][j % B], (x - tw - 1, y - 1)) if x - tw - 1 >= 0 and y - 1 >= 0 else \
                    img.paste(g[i % B][j % B], (x - tw - 1, y - 1), g[i % B][j % B])
    sprites = []

    def poe(grupo, anim, d, k, i, j, cor=None):
        atlas, masc, js = A[grupo]
        im, m, (ax, ay) = quadro(js, atlas, masc, anim, d, k)
        im = tinge(im, m, CORES.get(cor))
        x, y = tela(i + 0.5, j + 0.5)            # centro do tile
        sprites.append((y, x, im, ax, ay))

    # bosque (canto esquerdo): árvores e 2 aldeãs cortando lenha
    for (i, j, a) in [(4, 13, "oliveira"), (6, 16, "pinheiro"), (3, 16, "pinheiro"), (8, 18, "oliveira"), (5, 19, "pinheiro"),
                      (2, 12, "oliveira"), (9, 21, "pinheiro"), (7, 13, "pinheiro"), (1, 9, "pinheiro"), (10, 16, "oliveira")]:
        poe("arvores", a, 0, 0, i, j)
    poe("casa_atenas", "pronta", 0, 0, 12, 8)
    poe("casa_atenas", "obra", 0, 0, 15, 4)
    poe("casa_atenas", "fundacao", 0, 0, 8, 4)
    poe("aldea_atenas", "gather_tree", 5, 2, 7.3, 14.4, "azul")
    poe("aldea_atenas", "gather_tree", 2, 5, 4.6, 14.2, "azul")
    poe("aldea_atenas", "walk", 5, 1, 9.5, 11.5, "azul")
    poe("aldea_atenas", "walk", 1, 5, 12.4, 4.6, "azul")
    poe("aldea_atenas", "idle", 0, 0, 13.5, 11.2, "azul")
    # 3 hoplitas vermelhos chegando pela direita
    poe("hoplita_atenas", "walk", 6, 0, 15.2, 6.4, "vermelho")
    poe("hoplita_atenas", "walk", 6, 3, 16.4, 7.4, "vermelho")
    poe("hoplita_atenas", "attack_melee", 6, 2, 14.6, 7.9, "vermelho")
    for y, x, im, ax, ay in sorted(sprites, key=lambda s: s[0]):
        img.alpha_composite(im, (int(x - ax), int(y - ay))) if x - ax >= 0 and y - ay >= 0 else img.paste(im, (int(x - ax), int(y - ay)), im)
    return img.convert("RGB")


def main():
    A1, A2, tam = {}, {}, {}
    for g, trabs in GRUPOS.items():
        for z, A in ((1, A1), (2, A2)):
            atlas, masc, js = processa_grupo(g, trabs, z)
            tam[(g, z)] = salva_atlas(g, z, atlas, masc, js)
            A[g] = (atlas, masc, js)
    T1, T2 = tiles(1), tiles(2)
    c1, c2 = cena(1, A1, T1), cena(2, A2, T2)
    c1.save(os.path.join(FINAL, "cena_800x480.png"))
    c2.save(os.path.join(FINAL, "cena_1600x960.png"))
    confere(c1.size == (800, 480), "cena 1×: 800x480")
    confere(c2.size == (1600, 960), "cena 2×: 1600x960")
    # GIF: aldeã andando nas 8 direções (2×) sobre grama
    atlas, masc, js = A2["aldea_atenas"]
    a = js["anims"]["walk"]
    cw, ch = a["celula"]
    fundo = Image.new("RGBA", (cw * 4, ch * 2))
    gg = T2["tile_grama"]
    B = len(gg)
    for i in range(-2, 16):
        for j in range(-2, 16):
            x, y = fundo.width // 2 + (i - j) * 64 - 64, -fundo.height // 2 + (i + j) * 32
            if -140 < x < fundo.width and -70 < y < fundo.height:
                t = gg[i % B][j % B]
                fundo.paste(t, (x - 1, y - 1), t)
    quadros = []
    for k in range(a["quadros"]):
        f = fundo.copy()
        for d in range(8):
            im, m, _ = quadro(js, atlas, masc, "walk", d, k)
            f.alpha_composite(tinge(im, m, CORES["azul"]), ((d % 4) * cw, (d // 4) * ch))
        quadros.append(f.convert("RGB").resize((f.width * 2, f.height * 2), Image.NEAREST))   # 2× ampliado p/ ver
    quadros[0].save(os.path.join(FINAL, "aldea_andando_8dir.gif"), save_all=True, append_images=quadros[1:],
                    duration=a["ms"] or 120, loop=0)
    # folha de contato 2× (todas as animações da aldeã, azul)
    folhas = []
    for gname in ("aldea_atenas", "hoplita_atenas"):
        atlas, masc, js = A2[gname]
        folhas.append(tinge(atlas, masc, CORES["azul" if gname.startswith("aldea") else "vermelho"]))
    fw = sum(f.width for f in folhas) + 8
    fh = max(f.height for f in folhas)
    folha = Image.new("RGB", (fw, fh), (70, 96, 60))
    x = 0
    for f in folhas:
        folha.paste(f, (x, 0), f)
        x += f.width + 8
    folha.save(os.path.join(FINAL, "folha_unidades_2x.png"))

    # conferências e medidas
    total_quadros, tempo = 0, 0.0
    for d in sorted(os.listdir(RENDER)):
        qj = os.path.join(RENDER, d, "quadros.json")
        if not os.path.exists(qj):
            continue
        info = json.load(open(qj))
        if "anims" in info:
            esperado = sum(a["direcoes"] * a["quadros"] for a in info["anims"].values())
            cores = [f for f in glob.glob(os.path.join(RENDER, d, "*.png")) if not f.endswith("_m.png")]
            confere(len(cores) == esperado == info["renders"], f"{d}: {len(cores)} quadros (esperado {esperado})")
            tamanhos = {Image.open(f).size for f in cores}
            confere(tamanhos == {tuple(info["canvas"])}, f"{d}: todos {info['canvas'][0]}x{info['canvas'][1]}")
        total_quadros += info["renders"]
        tempo += info["renders"] * info["tempo_quadro_s"]
    js1 = A1["aldea_atenas"][2]
    alt_aldea = A1["aldea_atenas"][0].crop((0, 0) + tuple(js1["anims"]["idle"]["celula"])).getbbox()
    alt = alt_aldea[3] - alt_aldea[1] if alt_aldea else 0
    confere(28 <= alt <= 36, f"aldeã 1×: {alt} px de altura (alvo ~32)")
    for g in GRUPOS:
        for z in (1, 2):
            js = json.load(open(os.path.join(FINAL, f"{g}_{z}x.json")))
            n = sum(a["direcoes"] * a["quadros"] for a in js["anims"].values())
            nx = sum(len(a["xy"]) for a in js["anims"].values())
            confere(n == nx, f"atlas {g} {z}x: {nx} quadros")
    rel = {"quadros_renderizados": total_quadros, "tempo_render_s": round(tempo, 1),
           "s_por_quadro_unidade": {}, "atlas_bytes": {f"{g}_{z}x": b for (g, z), b in tam.items()},
           "aldea_altura_1x": alt}
    for d in ("aldea_atenas", "hoplita_atenas", "casa_atenas"):
        rel["s_por_quadro_unidade"][d] = json.load(open(os.path.join(RENDER, d, "quadros.json")))["tempo_quadro_s"]
    # projeção por civilização: 2 tipos de apoio (aldeã/homem com 6 coletas), 10 militares, 22 prédios (3 estados)
    q_aldea = sum(a["direcoes"] * a["quadros"] for a in A1["aldea_atenas"][2]["anims"].values())
    q_hop = sum(a["direcoes"] * a["quadros"] for a in A1["hoplita_atenas"][2]["anims"].values())
    q_apoio = q_aldea + 5 * 8 * 8 + 6 * 8          # + 5 coletas de 8 quadros e morte de 6
    q_mil = q_hop + 6 * 8                           # + morte
    q_civ = 2 * q_apoio + 10 * q_mil + 22 * 3
    s_un = max(rel["s_por_quadro_unidade"]["aldea_atenas"], rel["s_por_quadro_unidade"]["hoplita_atenas"])
    b_un = (tam[("aldea_atenas", 1)] + tam[("aldea_atenas", 2)]) / q_aldea
    b_hop = (tam[("hoplita_atenas", 1)] + tam[("hoplita_atenas", 2)]) / q_hop
    b_casa = (tam[("casa_atenas", 1)] + tam[("casa_atenas", 2)]) / 3
    rel["projecao_civ"] = {
        "quadros": q_civ,
        "render_min": round((2 * q_apoio + 10 * q_mil) * s_un * 2.2 / 60 + 22 * 3 * rel["s_por_quadro_unidade"]["casa_atenas"] * 2.2 / 60, 1),
        "atlas_mb_1x_2x": round((2 * q_apoio * b_un + 10 * q_mil * b_hop + 22 * 3 * b_casa) / 1e6, 2),
        "premissas": "2 apoio (idle4+walk8+ataque6+6 coletas×8+morte6, 8 dir), 10 militares (idle4+walk8+ataque6+morte6, 8 dir), "
                     "22 prédios × 3 estados × 1 dir; render ×2,2 pela máscara; atlas 1×+2× paletizados"}
    rel["conferencias"] = {"ok": len(oks), "falhas": falhas, "pct": round(100 * len(oks) / max(1, len(oks) + len(falhas)), 1)}
    json.dump(rel, open(os.path.join(FINAL, "relatorio.json"), "w"), indent=1, ensure_ascii=False)
    with open(os.path.join(FINAL, "relatorio.txt"), "w") as f:
        for m in oks:
            f.write("OK     " + m + "\n")
        for m in falhas:
            f.write("FALHA  " + m + "\n")
        f.write(json.dumps({k: v for k, v in rel.items() if k != "conferencias"}, indent=1, ensure_ascii=False) + "\n")
    print(open(os.path.join(FINAL, "relatorio.txt")).read())
    print(f"conferências: {len(oks)} OK, {len(falhas)} falhas")
    sys.exit(1 if falhas else 0)


main()

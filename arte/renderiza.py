# renderiza.py — Blender sem tela: actor do 0 A.D. → quadros isométricos (cor + máscara da cor do jogador).
# Uso: blender -b --factory-startup -P renderiza.py -- trabalhos.json SAIDA
#
# Câmera (fixa para todo o jogo, documentada no LEIA-ME):
#   ortográfica, elevação 30° (o chão vira losango 2:1 — tile 64×32), azimute 45°;
#   PPM = pixels por unidade do 0 A.D. na escala de render (4× a do jogo); "escala" do trabalho multiplica o PPM
#   (prédios e árvores ficam menores que o real, como em todo RTS 2D).
# Luz fixa: sol vindo da esquerda-cima (oeste-noroeste da tela) + céu neutro; sem sombras projetadas no chão
# (o jogo desenha a sombra elíptica dele).
# Saída por quadro: <nome>/<anim>_d<dir>_f<q>.png (RGBA) e <nome>/<anim>_d<dir>_f<q>_m.png (máscara: branco = cor
# do jogador). JSON <nome>/quadros.json com a âncora (pixel do pé/centro do prédio) e o tempo de render.
import bpy, sys, os, json, math, time
import numpy as np
from mathutils import Vector, Matrix
from bpy_extras.object_utils import world_to_camera_view

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import zad

argv = sys.argv[sys.argv.index("--") + 1:]
TRAB, SAIDA = argv[0], argv[1]
ELEV, AZIM = 30.0, 45.0
PPM_BASE = float(os.environ.get("PPM", "30.0"))      # px por unidade do 0 A.D. no render 4× (aldeã ≈ 125 px → ~32 px no 1×)
THREADS = int(os.environ.get("THREADS", "6"))
AMOSTRAS = int(os.environ.get("AMOSTRAS", "24"))

# 0 A.D. (Y para cima, destro) → Blender (Z para cima): (x, y, z) → (x, -z, y)
CONV = np.array([[1, 0, 0], [0, 0, -1], [0, 1, 0]], dtype=np.float64)


def limpa():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    sc = bpy.context.scene
    sc.render.engine = "CYCLES"
    sc.cycles.device = "CPU"
    sc.cycles.samples = AMOSTRAS
    sc.cycles.use_denoising = False
    sc.cycles.max_bounces = 2
    sc.render.threads_mode = "FIXED"
    sc.render.threads = THREADS
    sc.render.film_transparent = True
    sc.render.image_settings.file_format = "PNG"
    sc.render.image_settings.color_mode = "RGBA"
    sc.view_settings.view_transform = "Standard"
    sc.render.filter_size = 1.0
    w = bpy.data.worlds.new("ceu")
    sc.world = w
    w.use_nodes = True
    w.node_tree.nodes["Background"].inputs[0].default_value = (0.62, 0.66, 0.72, 1)
    w.node_tree.nodes["Background"].inputs[1].default_value = 0.55
    sol = bpy.data.lights.new("sol", "SUN")
    sol.energy = 3.2
    sol.angle = math.radians(8)
    o = bpy.data.objects.new("sol", sol)
    o.rotation_euler = (math.radians(50), 0, math.radians(-60))   # vem da esquerda-cima da tela
    sc.collection.objects.link(o)
    return sc


def camera(sc, w, h, ppm, alvo_z):
    cam = bpy.data.cameras.new("cam")
    cam.type = "ORTHO"
    cam.ortho_scale = max(w, h) / ppm
    co = bpy.data.objects.new("cam", cam)
    sc.collection.objects.link(co)
    sc.camera = co
    el, az = math.radians(ELEV), math.radians(AZIM)
    co.rotation_euler = (math.pi / 2 - el, 0, az)
    d = Vector((math.sin(az) * math.cos(el), -math.cos(az) * math.cos(el), math.sin(el)))
    co.location = Vector((0, 0, alvo_z)) + d * 50
    sc.render.resolution_x, sc.render.resolution_y = w, h
    cam.clip_end = 200
    return co


def imagem(caminho):
    if not caminho:
        return None
    try:
        return bpy.data.images.load(caminho, check_existing=True)
    except Exception:
        return None


def material(parte, modo, corte):
    """modo 'cor' ou 'mascara'. corte: altura (Blender Z) acima da qual a malha some (obra a 50%) ou None."""
    mt = bpy.data.materials.new(parte.actor + modo)
    mt.use_nodes = True
    nt = mt.node_tree
    N, L = nt.nodes, nt.links
    for n in list(N):
        N.remove(n)
    out = N.new("ShaderNodeOutputMaterial")
    img = imagem(parte.tex)
    tex = None
    if img is not None:
        tex = N.new("ShaderNodeTexImage")
        tex.image = img
        tex.interpolation = "Linear"
        img.alpha_mode = "CHANNEL_PACKED"
    kind = parte.material or ""
    jogador = "player" in kind
    recorte = ("basic_trans" in kind) or ("alphatest" in kind) or ("trans" in kind and not jogador and "no_trans" not in kind)
    if modo == "mascara":
        em = N.new("ShaderNodeEmission")
        if jogador and tex is not None:
            inv = N.new("ShaderNodeMath"); inv.operation = "SUBTRACT"; inv.inputs[0].default_value = 1.0
            L.new(tex.outputs["Alpha"], inv.inputs[1])
            L.new(inv.outputs[0], em.inputs["Color"])
        else:
            em.inputs["Color"].default_value = (0, 0, 0, 1)
        sh = em
    else:
        bsdf = N.new("ShaderNodeBsdfPrincipled")
        bsdf.inputs["Roughness"].default_value = 0.8
        if "Specular IOR Level" in bsdf.inputs:
            bsdf.inputs["Specular IOR Level"].default_value = 0.15
        if tex is not None:
            if jogador:
                # área da cor do jogador sai cinza-clara neutra; o jogo tinge pela máscara
                mix = N.new("ShaderNodeMix"); mix.data_type = "RGBA"
                mix.inputs[6].default_value = (0.82, 0.82, 0.82, 1)
                L.new(tex.outputs["Alpha"], mix.inputs[0])
                L.new(tex.outputs["Color"], mix.inputs[7])
                L.new(mix.outputs[2], bsdf.inputs["Base Color"])
            elif parte.cor and "objectcolor" in kind:
                mix = N.new("ShaderNodeMix"); mix.data_type = "RGBA"; mix.blend_type = "MULTIPLY"
                mix.inputs[7].default_value = tuple(parte.cor) + (1,)
                inv = N.new("ShaderNodeMath"); inv.operation = "SUBTRACT"; inv.inputs[0].default_value = 1.0
                L.new(tex.outputs["Alpha"], inv.inputs[1])
                L.new(inv.outputs[0], mix.inputs[0])
                L.new(tex.outputs["Color"], mix.inputs[6])
                L.new(mix.outputs[2], bsdf.inputs["Base Color"])
            else:
                L.new(tex.outputs["Color"], bsdf.inputs["Base Color"])
        else:
            bsdf.inputs["Base Color"].default_value = (0.7, 0.7, 0.7, 1)
        sh = bsdf
    # recorte por alfa (folhas, palha) e corte da obra
    alfa = None
    if recorte and tex is not None:
        gt = N.new("ShaderNodeMath"); gt.operation = "GREATER_THAN"; gt.inputs[1].default_value = 0.5
        L.new(tex.outputs["Alpha"], gt.inputs[0])
        alfa = gt.outputs[0]
    if corte is not None:
        geo = N.new("ShaderNodeNewGeometry")
        sep = N.new("ShaderNodeSeparateXYZ")
        L.new(geo.outputs["Position"], sep.inputs[0])
        lt = N.new("ShaderNodeMath"); lt.operation = "LESS_THAN"; lt.inputs[1].default_value = corte
        L.new(sep.outputs["Z"], lt.inputs[0])
        if alfa is not None:
            mul = N.new("ShaderNodeMath"); mul.operation = "MULTIPLY"
            L.new(alfa, mul.inputs[0]); L.new(lt.outputs[0], mul.inputs[1]); alfa = mul.outputs[0]
        else:
            alfa = lt.outputs[0]
    if alfa is not None:
        tr = N.new("ShaderNodeBsdfTransparent")
        mx = N.new("ShaderNodeMixShader")
        L.new(alfa, mx.inputs[0]); L.new(tr.outputs[0], mx.inputs[1]); L.new(sh.outputs[0], mx.inputs[2])
        sh = mx
    L.new(sh.outputs[0], out.inputs["Surface"])
    return mt


def cria_objetos(sc, partes_pos, pivo):
    objs = []
    for parte, pos in partes_pos:
        me = bpy.data.meshes.new(parte.actor)
        v = pos @ CONV.T
        me.from_pydata(v.tolist(), [], parte.pmd.faces.tolist())
        uvl = me.uv_layers.new()
        uv = parte.pmd.uv
        lu = np.empty(len(me.loops) * 2)
        idx = np.empty(len(me.loops), dtype=np.int64)
        me.loops.foreach_get("vertex_index", idx)
        lu[0::2] = uv[idx, 0]
        lu[1::2] = uv[idx, 1] if os.environ.get("UV_DIRETO", "1") == "1" else 1.0 - uv[idx, 1]
        uvl.data.foreach_set("uv", lu)
        nor = parte.pmd.nor @ CONV.T
        me.update()
        me.polygons.foreach_set("use_smooth", [True] * len(me.polygons))
        ob = bpy.data.objects.new(parte.actor, me)
        sc.collection.objects.link(ob)
        ob.parent = pivo
        objs.append((parte, ob))
    return objs


def atualiza(objs, partes_pos):
    for (parte, ob), (_, pos) in zip(objs, partes_pos):
        v = (pos @ CONV.T).astype(np.float32).ravel()
        ob.data.vertices.foreach_set("co", v)
        ob.data.update()


def poe_materiais(objs, modo, corte):
    for parte, ob in objs:
        c = corte if getattr(parte, "corta", True) else None
        key = (modo, c)
        cache = getattr(parte, "_mats", {})
        if key not in cache:
            cache[key] = material(parte, modo, c)
            parte._mats = cache
        ob.data.materials.clear()
        ob.data.materials.append(cache[key])


def renderiza(sc, arquivo):
    sc.render.filepath = arquivo
    bpy.ops.render.render(write_still=True)


def faz_terreno(sc, trab, pasta, ppm):
    """Bloco de B×B tiles isométricos (canvas = tamanho de 1 tile a 4×) com a textura do 0 A.D. repetindo uma vez
    por bloco. O pós-processamento corta os B² losangos: o tile (i mod B, j mod B) emenda sem costura com os vizinhos
    e a repetição da textura só aparece a cada B tiles."""
    tw, th = trab["canvas"]
    B = trab.get("bloco", 4)
    W, H = tw * B, th * B
    S = W / (math.sqrt(2) * ppm)                  # lado do bloco no chão (unidades do 0 A.D.)
    me = bpy.data.meshes.new("chao")
    a = S * 1.5                                    # plano 3×3 blocos: o bloco central fica coberto até a borda
    me.from_pydata([(-a, -a, 0), (a, -a, 0), (a, a, 0), (-a, a, 0)], [], [(0, 1, 2, 3)])
    uvl = me.uv_layers.new()
    for i, (u, v) in enumerate([(0, 0), (3, 0), (3, 3), (0, 3)]):
        uvl.data[i].uv = (u, v)
    ob = bpy.data.objects.new("chao", me)
    sc.collection.objects.link(ob)
    class P:  # parte mínima para o material()
        pass
    p = P(); p.actor = "chao"; p.tex = os.path.join(zad.RAIZ, "textures", "terrain", "types", trab["terreno"])
    p.material = "no_trans"; p.cor = None
    me.materials.append(material(p, "cor", None))
    camera(sc, W, H, ppm, 0.0)
    t0 = time.time()
    renderiza(sc, os.path.join(pasta, "bloco.png"))
    json.dump({"nome": trab["nome"], "terreno": trab["terreno"], "agua": trab.get("agua", False), "canvas": [tw, th],
               "bloco": B, "ppm": ppm, "lado_tile": S / B, "tempo_quadro_s": round(time.time() - t0, 3), "renders": 1},
              open(os.path.join(pasta, "quadros.json"), "w"), indent=1)
    print("FEITO", trab["nome"], "bloco", B, "x", B)


def faz(trab):
    sc = limpa()
    nome = trab["nome"]
    pasta = os.path.join(SAIDA, nome)
    os.makedirs(pasta, exist_ok=True)
    w, h = trab["canvas"]
    ppm = PPM_BASE * trab.get("escala", 1.0)
    pivo = bpy.data.objects.new("pivo", None)
    sc.collection.objects.link(pivo)
    if "terreno" in trab:
        return faz_terreno(sc, trab, pasta, ppm)
    partes, anims = zad.monta(trab["actor"], trab.get("selecoes", []), trab.get("semente", 1))
    for p in partes:
        p.corta = True
    # extras: outros actors no mesmo quadro (ex.: andaime da obra), sem corte
    extras = [zad.monta(e["actor"], e.get("selecoes", []), e.get("semente", 1))[0] for e in trab.get("extras", [])]
    for ex in extras:
        for p in ex:
            p.corta = False

    def posa_tudo(psa, f):
        r = zad.posa(partes, psa, f)
        for ex in extras:
            r += zad.posa(ex, None, 0.0)
        return r
    info = {"nome": nome, "actor": trab["actor"], "canvas": [w, h], "ppm": ppm, "elev": ELEV, "azim": AZIM, "d0": "cima-dir",
            "anims": {}, "tempo_quadro_s": None}
    t_total, n_total = 0.0, 0
    lista = trab.get("anims") or {"_estatico": 1}
    objs = None
    for anim_nome, nq in lista.items():
        psa = None
        if anim_nome != "_estatico":
            arq = anims.get(anim_nome.lower())
            if not arq:
                print("AVISO: sem animação", anim_nome, "em", trab["actor"]); continue
            psa = zad.PSA(zad.arq_anim(arq[0]))
        pp0 = posa_tudo(psa, 0.0)
        if objs is None:
            objs = cria_objetos(sc, pp0, pivo)
            todos = np.vstack([p for _, p in pp0]) @ CONV.T
            alvo_z = trab.get("alvo_z", float((todos[:, 2].max() + todos[:, 2].min()) / 2))
            cam = camera(sc, w, h, ppm, alvo_z)
            bpy.context.view_layer.update()
            a = world_to_camera_view(sc, cam, Vector((0, 0, 0)))
            info["ancora"] = [round(a.x * w, 1), round((1 - a.y) * h, 1)]
        corte = trab.get("corte")
        if corte is not None:
            todos = np.vstack([p for pt, p in pp0 if pt.corta]) @ CONV.T
            corte = float(todos[:, 2].min() + (todos[:, 2].max() - todos[:, 2].min()) * corte)
        quadros = []
        dirs = trab.get("direcoes", 8)
        for d in range(dirs):
            pivo.rotation_euler = (0, 0, math.radians(-45 * d))   # d0 = cima-direita na tela, horário (sim.c direcao(); era 180 − 45·d até 21/12: unidades de costas)
            for q in range(nq):
                f = q / nq
                if psa is not None:
                    atualiza(objs, posa_tudo(psa, f))
                base = os.path.join(pasta, f"{anim_nome}_d{d}_f{q}")
                t0 = time.time()
                poe_materiais(objs, "cor", corte)
                sc.cycles.samples = AMOSTRAS
                renderiza(sc, base + ".png")
                t_total += time.time() - t0; n_total += 1
                if trab.get("mascara", True):
                    poe_materiais(objs, "mascara", corte)
                    sc.cycles.samples = 4
                    renderiza(sc, base + "_m.png")
                quadros.append(os.path.basename(base))
        info["anims"][anim_nome] = {"direcoes": dirs, "quadros": nq,
                                    "ms_quadro": (psa.ms * psa.nquadros / nq) if psa else None}
    info["tempo_quadro_s"] = round(t_total / max(n_total, 1), 3)
    info["renders"] = n_total
    json.dump(info, open(os.path.join(pasta, "quadros.json"), "w"), indent=1)
    print("FEITO", nome, n_total, "quadros", info["tempo_quadro_s"], "s/quadro")


for t in json.load(open(TRAB)):
    faz(t)

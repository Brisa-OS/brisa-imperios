# zad.py — leitura dos dados do 0 A.D. (arte CC BY-SA 3.0, Wildfire Games) para o Brisa Impérios.
# Lê os modelos já convertidos que vêm no public.zip: malhas .pmd, animações .psa e "actors" XML.
# Não depende do Blender (só numpy); o renderiza.py usa este módulo dentro do Blender.
#
# Formatos (ver source/graphics/ModelDef.cpp e SkeletonAnimDef.cpp do 0 A.D.):
#   PMD  "PSMD" u32 versão u32 tamanho | u32 nVert [u32 nUV (v>=4)] | vértices: pos3 normal3 uv2*nUV
#        ossos u8[4] pesos f32[4] | u32 nFaces u16[3]*n | u32 nOssos (t3 q4)*n | u32 nProps (nome t3 q4 osso u8)*n
#   PSA  "PSSA" u32 versão u32 tamanho | u32 len nome | f32 msPorQuadro u32 nOssos u32 nQuadros | (t3 q4)*nOssos*nQuadros
# Espaço do 0 A.D.: Y para cima. Os ossos (pose de repouso e chaves da animação) são transformações absolutas no
# espaço do modelo; os prop points já vêm relativos ao osso (conferido: cabeça e escudo no lugar).
import os, struct, random, xml.etree.ElementTree as ET
import numpy as np

RAIZ = os.environ.get("ZAD_RAIZ", "/srv/brisa-imperios/0ad/art")


def _quat_mat(q):
    x, y, z, w = q
    return np.array([
        [1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)],
        [2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)],
        [2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)]])


def mat44(t, q):
    m = np.eye(4)
    m[:3, :3] = _quat_mat(q)
    m[:3, 3] = t
    return m


class PMD:
    def __init__(self, caminho):
        d = open(caminho, "rb").read()
        assert d[:4] == b"PSMD", caminho
        ver, = struct.unpack_from("<I", d, 4)
        o = 12
        nv, = struct.unpack_from("<I", d, o); o += 4
        nuv = 1
        if ver >= 4:
            nuv, = struct.unpack_from("<I", d, o); o += 4
        tam = 24 + 8 * nuv + 4 + 16
        dt = np.dtype([("pos", "<f4", 3), ("nor", "<f4", 3), ("uv", "<f4", (nuv, 2)),
                       ("ossos", "u1", 4), ("pesos", "<f4", 4)])
        assert dt.itemsize == tam
        v = np.frombuffer(d, dt, nv, o); o += nv * tam
        self.pos = v["pos"].astype(np.float64)
        self.nor = v["nor"].astype(np.float64)
        self.uv = v["uv"][:, 0, :].astype(np.float64)
        self.ossos = v["ossos"].copy()
        self.pesos = v["pesos"].astype(np.float64)
        nf, = struct.unpack_from("<I", d, o); o += 4
        self.faces = np.frombuffer(d, "<u2", nf * 3, o).reshape(-1, 3).astype(np.int64); o += nf * 6
        nb, = struct.unpack_from("<I", d, o); o += 4
        self.repouso = []
        for i in range(nb):
            t = struct.unpack_from("<3f", d, o); q = struct.unpack_from("<4f", d, o + 12); o += 28
            self.repouso.append(mat44(t, q))
        self.inv_rep = [np.linalg.inv(m) for m in self.repouso]
        npp, = struct.unpack_from("<I", d, o); o += 4
        self.props = {}
        for i in range(npp):
            n, = struct.unpack_from("<I", d, o); o += 4
            nome = d[o:o + n].decode("latin1"); o += n
            t = struct.unpack_from("<3f", d, o); q = struct.unpack_from("<4f", d, o + 12); o += 28
            osso = d[o]; o += 1
            self.props[nome] = (osso, mat44(t, q))   # já relativo ao osso (ou ao modelo, se osso = 0xFF)

    def pose(self, ossos_anim):
        """ossos_anim: lista de matrizes absolutas (uma por osso) ou None (pose de repouso).
        Devolve (posições, matrizes dos ossos) — skinning linear como no 0 A.D."""
        if not self.repouso or ossos_anim is None:
            return self.pos.copy(), self.repouso
        n = len(self.repouso)
        pele = np.stack([ossos_anim[i] @ self.inv_rep[i] for i in range(n)] + [np.eye(4)])
        idx = np.where(self.ossos == 0xFF, n, self.ossos).astype(np.int64)
        w = self.pesos.copy()
        semosso = (self.ossos == 0xFF).all(axis=1)
        w[semosso, 0] = 1.0
        p4 = np.c_[self.pos, np.ones(len(self.pos))]
        out = np.zeros_like(p4)
        for k in range(4):
            mk = pele[idx[:, k]]
            out += w[:, k:k + 1] * np.einsum("nij,nj->ni", mk, p4)
        return out[:, :3], list(ossos_anim)


class PSA:
    def __init__(self, caminho):
        d = open(caminho, "rb").read()
        assert d[:4] == b"PSSA", caminho
        o = 12
        n, = struct.unpack_from("<I", d, o); o += 4 + n
        self.ms, self.nossos, self.nquadros = struct.unpack_from("<fII", d, o); o += 12
        a = np.frombuffer(d, "<f4", self.nossos * self.nquadros * 7, o).reshape(self.nquadros, self.nossos, 7)
        self.chaves = a.astype(np.float64)

    def quadro(self, f):
        """f em [0,1): interpola entre quadros (t linear, q por nlerp)."""
        x = (f % 1.0) * self.nquadros
        i0 = int(x) % self.nquadros
        i1 = (i0 + 1) % self.nquadros
        a = x - int(x)
        k0, k1 = self.chaves[i0], self.chaves[i1]
        out = []
        for b in range(self.nossos):
            t = k0[b, :3] * (1 - a) + k1[b, :3] * a
            q0, q1 = k0[b, 3:], k1[b, 3:]
            if np.dot(q0, q1) < 0:
                q1 = -q1
            q = q0 * (1 - a) + q1 * a
            q /= np.linalg.norm(q)
            out.append(mat44(t, q))
        return out


# ---------------- actors ----------------

def _xml(rel):
    return ET.parse(os.path.join(RAIZ, rel)).getroot()


def arq_malha(rel):
    return os.path.join(RAIZ, "meshes", rel + ".cached.pmd")


def arq_anim(rel):
    return os.path.join(RAIZ, "animation", rel + ".cached.psa")


def arq_tex(rel):
    base = os.path.join(RAIZ, "textures", "skins", rel)
    for c in (base + ".cached.dds", base, os.path.splitext(base)[0] + ".dds.cached.dds",
              os.path.splitext(base)[0] + ".png.cached.dds"):
        if os.path.exists(c):
            return c
    return None


class Parte:
    """Uma malha a desenhar: o actor resolvido + onde ela se prende."""
    def __init__(self, actor, malha, tex, material, cor, pai, ponto):
        self.actor, self.malha, self.tex, self.material, self.cor = actor, malha, tex, material, cor
        self.pai, self.ponto = pai, ponto       # índice da parte pai (ou None) e nome do prop point
        self.pmd = PMD(arq_malha(malha)) if malha else None


def _mescla_variante(acc, v):
    """Junta numa variante acumulada: malha, texturas, props, animações, cor."""
    if "file" in v.attrib:
        f = _xml(os.path.join("variants", v.attrib["file"]))
        _mescla_variante(acc, f)
    for e in v:
        if e.tag == "mesh":
            acc["malha"] = (e.text or "").strip()
        elif e.tag == "textures":
            for t in e:
                acc["tex"][t.attrib.get("name", "baseTex")] = t.attrib.get("file")
        elif e.tag == "props":
            for p in e:
                ap = p.attrib.get("attachpoint")
                ac = p.attrib.get("actor")
                if not ac:   # actor vazio = tira os props daquele ponto
                    acc["props"] = [x for x in acc["props"] if x[0] != ap]
                else:        # vários props no mesmo ponto (ex.: 'root' dos prédios) valem todos
                    acc["props"].append((ap, ac))
        elif e.tag == "animations":
            for a in e:
                if "file" in a.attrib and "name" in a.attrib:   # prédios trazem <animation> sem arquivo (só eventos)
                    acc["anims"].setdefault(a.attrib["name"].lower(), []).append(a.attrib["file"])
        elif e.tag == "color":
            acc["cor"] = [int(x) / 255.0 for x in e.text.split()]


def resolve_actor(rel, selecoes=(), semente=1):
    """Escolhe uma variante por grupo (as das 'selecoes' têm prioridade; senão a 1ª/sorteada) e devolve o dict
    com malha, texturas, props, animações, material."""
    r = _xml(os.path.join("actors", rel))
    rnd = random.Random(semente)
    acc = {"malha": None, "tex": {}, "props": [], "anims": {}, "cor": None, "material": ""}
    sel = [s.lower() for s in selecoes]
    for g in r.findall("group"):
        vs = g.findall("variant")
        if not vs:
            continue
        esc = None
        for v in vs:
            nome = (v.attrib.get("name") or os.path.splitext(os.path.basename(v.attrib.get("file", "")))[0]).lower()
            if nome in sel:
                esc = v
                break
            if "file" in v.attrib and "name" not in v.attrib:
                fn = _xml(os.path.join("variants", v.attrib["file"])).attrib.get("name", "").lower()
                if fn in sel:
                    esc = v
                    break
        if esc is None:
            pesos = [float(v.attrib.get("frequency", "0")) for v in vs]
            # grupos de estado (Idle/alive/ungarrisoned) e "Base" vêm com frequência; sem frequência = 0
            if sum(pesos) == 0:
                esc = vs[0]
            else:
                esc = rnd.choices(vs, weights=pesos)[0]
        _mescla_variante(acc, esc)
    m = r.find("material")
    acc["material"] = m.text.strip() if m is not None and m.text else ""
    return acc


def monta(rel, selecoes=(), semente=1):
    """Árvore de partes de um actor (com props aninhados). Devolve (partes, anims do actor principal)."""
    partes = []

    def visita(rel, pai, ponto, nivel):
        a = resolve_actor(rel, selecoes, semente + nivel * 7 + len(partes))
        tex = a["tex"].get("baseTex")
        idx = len(partes)
        partes.append(Parte(rel, a["malha"], arq_tex(tex) if tex else None, a["material"], a["cor"], pai, ponto))
        for ap, pr in a["props"]:
            if pr:
                visita(pr, idx, ap, nivel + 1)
        return a

    a = visita(rel, None, None, 0)
    return partes, a["anims"]


def posa(partes, anim=None, f=0.0):
    """Posiciona todas as partes: devolve lista de (parte, posições Nx3 no espaço do modelo) — partes sem malha
    (só props) são puladas. anim: objeto PSA aplicado à 1ª parte com esqueleto."""
    mats = {}      # índice -> (matriz do modelo da parte, ossos posados)
    saida = []
    for i, p in enumerate(partes):
        if p.pai is None:
            base = np.eye(4)
        else:
            mpai, ossos_pai, pmd_pai = mats[p.pai]
            base = mpai
            achou = False
            if pmd_pai is not None and p.ponto in pmd_pai.props:
                osso, m = pmd_pai.props[p.ponto]
                if osso != 0xFF and ossos_pai:
                    base = mpai @ ossos_pai[osso] @ m
                else:
                    base = mpai @ m
                achou = True
            if not achou and p.ponto not in (None, "root"):
                # ponto não existe nesta malha: procura nos ancestrais (o 0 A.D. faz o mesmo com props "herdados")
                j = p.pai
                while j is not None and not achou:
                    mj, oj, pj = mats[j]
                    if pj is not None and p.ponto in pj.props:
                        osso, m = pj.props[p.ponto]
                        base = mj @ (oj[osso] if osso != 0xFF and oj else np.eye(4)) @ m
                        achou = True
                    j = partes[j].pai
            if not achou and p.ponto not in (None, "root"):
                p.oculta = True
        ossos = None
        if p.pmd is not None and p.pmd.repouso:
            ossos_anim = anim.quadro(f) if (anim is not None and anim.nossos == len(p.pmd.repouso)) else None
            pos, ossos = p.pmd.pose(ossos_anim)
        elif p.pmd is not None:
            pos = p.pmd.pos.copy()
        mats[i] = (base, ossos, p.pmd)
        if p.pmd is None or getattr(p, "oculta", False):
            continue
        p4 = np.c_[pos, np.ones(len(pos))] @ base.T
        saida.append((p, p4[:, :3]))
    return saida

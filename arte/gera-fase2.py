#!/usr/bin/env python3
# gera-fase2.py — escreve fase2.json (trabalhos novos do renderiza.py) e grupos2.json (atlas do pos.py) da Fase 2:
# 2 civilizações × 6 unidades × 8 prédios + pedra e metal. Os trabalhos das fases 0/1 são reaproveitados (mesmos nomes).
import json, os
AQUI = os.path.dirname(os.path.abspath(__file__))
U = "units/{c}/{a}.xml"
CIVS = {
    "atenas": {"pasta": "athenians", "pr": "hellenes", "civpr": "athenians",
               "inf": ("hoplita", "infantry_spearman_b", "attack_melee"),
               "quarta": ("arqueiro", "infantry_archer_b", "attack_ranged"),
               "ariete": "structures/athenians/siege_ram.xml", "casa_sel": ["Hellenes House A"]},
    "roma": {"pasta": "romans", "pr": "romans", "civpr": "romans",
             "inf": ("legionario", "infantry_swordsman_b", "attack_melee"),
             "quarta": ("triario", "infantry_spearman_b", "attack_melee"),
             "ariete": "units/romans/siege_ram.xml", "casa_sel": []},
}
FAZER_JA = {"aldea_atenas", "aldea_atenas_lenha", "aldea_atenas_ataque", "aldea_atenas_fruta", "aldea_atenas_obra",
            "aldea_atenas_morte", "hoplita_atenas", "hoplita_atenas_ataque", "hoplita_atenas_morte", "casa_atenas",
            "casa_atenas_fundacao", "casa_atenas_obra", "centro_atenas", "centro_atenas_fundacao", "centro_atenas_obra",
            "arvore_oliveira", "arvore_pinheiro", "arbusto_frutas"}
MORTE = ["female_death", "death_infantry", "death"]
trab, grupos = [], {}

def un(nome, actor, canvas, alvo_z, anims, selecoes=()):
    t = {"nome": nome, "actor": actor, "canvas": canvas, "alvo_z": alvo_z, "anims": anims}
    if selecoes:
        t["selecoes"] = list(selecoes)
    if nome not in FAZER_JA:
        trab.append(t)
    return (nome, None)

def predio(g, actor, fund, tam_canvas, sel=(), alvo_z=3.0):
    for suf, apel, extra in (("_fundacao", "fundacao", None), ("_obra", "obra", fund), ("", "pronta", None)):
        nome = g + suf
        if suf == "_fundacao":
            t = {"nome": nome, "actor": fund, "escala": 0.6, "canvas": tam_canvas, "direcoes": 1, "alvo_z": alvo_z}
        else:
            t = {"nome": nome, "actor": actor, "escala": 0.6, "canvas": tam_canvas, "direcoes": 1, "alvo_z": alvo_z}
            if sel:
                t["selecoes"] = list(sel)
            if extra:
                t["corte"] = 0.45
                t["extras"] = [{"actor": fund, "selecoes": ["scaffold"]}]
        if nome not in FAZER_JA:
            trab.append(t)
        grupos.setdefault(g, []).append((nome, apel))

for c, C in CIVS.items():
    p = C["pasta"]
    fem = U.format(c=p, a="female_citizen")
    g = f"aldea_{c}"
    grupos[g] = [un(g, fem, [160, 160], 1.9, {"idle": 4, "walk": 8})]
    for suf, sel, anim, n in (("lenha", "gather_tree", "gather_tree", 8), ("ataque", "attack_melee", "attack_melee", 6),
                              ("fruta", "gather_fruit", "gather_fruit", 8), ("obra", "build", "build", 8),
                              ("morte", None, "death", 6), ("grao", "gather_grain", "gather_grain", 8),
                              ("pedra", "gather_rock", "gather_rock", 8), ("metal", "gather_ore", "gather_ore", 8)):
        s = MORTE if anim == "death" else [sel, "female_" + sel] if sel == "build" else [sel]
        grupos[g].append(un(f"{g}_{suf}", fem, [160, 160], 1.9, {anim: n}, s))
    for papel, actor, atk in (C["inf"], C["quarta"], ("escaramucador", "infantry_javelinist_b", "attack_ranged")):
        g = f"{papel}_{c}"
        a = U.format(c=p, a=actor)
        grupos[g] = [un(g, a, [224, 224], 2.6, {"idle": 4, "walk": 8}),
                     un(f"{g}_ataque", a, [224, 224], 2.6, {atk: 6}, [atk]),
                     un(f"{g}_morte", a, [224, 224], 2.6, {"death": 6}, ["death_infantry", "death"])]
    g = f"cavaleiro_{c}"
    a = U.format(c=p, a="cavalry_javelinist_b_r")
    grupos[g] = [un(g, a, [320, 320], 2.6, {"idle": 4, "walk": 8}),
                 un(f"{g}_ataque", a, [320, 320], 2.6, {"attack_ranged": 6}, ["attack_ranged"]),
                 un(f"{g}_morte", a, [320, 320], 2.6, {"death": 6}, ["death"])]
    g = f"ariete_{c}"
    grupos[g] = [un(g, C["ariete"], [384, 384], 2.0, {"idle": 1, "walk": 8}),
                 un(f"{g}_ataque", C["ariete"], [384, 384], 2.0, {"attack_melee": 6}, ["attack_melee"])]
    pr, cp = C["pr"], C["civpr"]
    S3, S2, S1 = [1100, 900], [480, 400], [360, 640]
    predio(f"centro_{c}", f"structures/{cp}/civil_centre.xml" if c == "atenas" else "structures/romans/civic_centre.xml", "structures/fndn_6x6.xml", S3)
    predio(f"casa_{c}", f"structures/{pr}/house.xml", "structures/fndn_4x4.xml", S2, C["casa_sel"])
    predio(f"armazem_{c}", f"structures/{pr}/storehouse.xml", "structures/fndn_4x4.xml", S2)
    predio(f"celeiro_{c}", f"structures/{pr}/farmstead.xml", "structures/fndn_4x4.xml", S2)
    predio(f"quartel_{c}", f"structures/{cp if c == 'atenas' else pr}/barracks.xml", "structures/fndn_6x6.xml", S3)
    predio(f"torre_{c}", f"structures/{pr}/scout_tower.xml", "structures/fndn_2x2.xml", S1, alvo_z=5.0)
    predio(f"templo_{c}", f"structures/{cp if c == 'atenas' else pr}/temple.xml", "structures/fndn_6x6.xml", [1100, 1000])
# fazenda (neutra): só pronta e fundação
predio("fazenda", "structures/plot_field_medit.xml", "structures/fndn_6x6.xml", [1100, 900])
grupos["fazenda"] = [x for x in grupos["fazenda"] if x[1] != "obra"]
trab[:] = [t for t in trab if t["nome"] != "fazenda_obra"]
# recursos (sem máscara)
grupos["arvores"] = [("arvore_oliveira", "oliveira"), ("arvore_pinheiro", "pinheiro"), ("arbusto_frutas", "arbusto"),
                     ("rocha_pedra", "pedra"), ("rocha_metal", "metal")]
for nome, actor in (("rocha_pedra", "geology/stone_aegean_quarried.xml"), ("rocha_metal", "geology/metal_aegean_round.xml")):
    trab.append({"nome": nome, "actor": actor, "escala": 0.6, "canvas": [320, 300], "direcoes": 1, "mascara": False})
contorno = [g for g in grupos if g.split("_")[0] in ("aldea", "hoplita", "legionario", "arqueiro", "triario", "escaramucador", "cavaleiro", "ariete")]
json.dump(trab, open(os.path.join(AQUI, "fase2.json"), "w"), indent=0, ensure_ascii=False)
json.dump({"grupos": grupos, "contorno": contorno}, open(os.path.join(AQUI, "grupos2.json"), "w"), indent=1, ensure_ascii=False)
print(len(trab), "trabalhos novos,", len(grupos), "atlas")

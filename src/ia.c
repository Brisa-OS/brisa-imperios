/* ia.c — IA em 3 níveis (Fase 3; o "Normal" é a IA da Fase 2): economia com 4 recursos em proporções, casas, armazém perto da
 * madeira, celeiro e fazendas quando as frutas acabam, quartel, avanço de era, exército misto e ondas de ataque
 * (ataque em movimento até a base inimiga). Pensa uma vez por segundo e só manda comandos, como o jogador. */
#include "jogo.h"
#include <stdlib.h>

/* Níveis (F3.1). Nenhum trapaceia nos recursos: a diferença é de ritmo, tamanho da economia e agressividade.
 *   Fácil: pensa a cada 2 s, poucas aldeãs, 1 quartel, sem torre, 1º ataque só depois de 12 min, ondas grandes e sem
 *          "vai com tudo"; treina um soldado por vez.
 *   Normal: a IA da Fase 2 (ondas 6→18, vai com tudo com 1,5× de vantagem).
 *   Difícil: pensa a cada 0,5 s, economia maior, até 5 quartéis, 2 torres, rebalanceia mais, ondas desde 5. */
typedef struct { int pensa, aldeas1, aldeas2, quarteis, torres, limiar0, limiar_max, vantagem, ataque_min_s, fila_mil, reb; } NivelIA;
static const NivelIA NIVEIS[NIVEL_N] = {
    [NIVEL_FACIL]   = {20, 12, 14, 1, 0, 10, 20, 0, 720, 1, 100},
    [NIVEL_NORMAL]  = {10, 16, 20, 4, 1,  6, 18, 1,   0, 2,  50},
    [NIVEL_DIFICIL] = { 5, 20, 26, 5, 2,  5, 16, 1,   0, 2,  25},
};
static const NivelIA *nivel_de(const Jogo *g, int jog)
{
    int n = g->ia_nivel[jog]; if (n < 0 || n >= NIVEL_N) n = NIVEL_NORMAL;
    return &NIVEIS[n];
}
int ia_intervalo(const Jogo *g, int jog) { return nivel_de(g, jog)->pensa; }

/* Névoa (F3.6): a IA que está pensando ("quem") só considera inimigos que vê agora (prédios: já explorados) e prefere
 * recursos em área explorada; sem nenhum explorado no raio, aceita um inexplorado (é como mandar a aldeã explorar). */
static int quem = -1, so_explorado;
int ia_trapacas;   /* ordens que miraram inimigo fora da vista (deve ficar 0; teste.c confere) */
static int perto_(Jogo *g, int x, int y, int filtro, int dono, int raio_t)
{
    int melhor = NADA, md = raio_t > 0 ? raio_t * raio_t * 64 * 64 : 0x7fffffff;
    for (int k = 0; k < g->nent; k++) {
        const Ent *e = &g->e[k];
        if (!e->vivo || e->estado == E_MORTO) continue;
        if (quem >= 0 && e->dono != quem) {
            if (e->dono == DONO_NATUREZA) { if (so_explorado && !jogo_conhece(g, quem, e)) continue; }
            else if (!jogo_conhece(g, quem, e)) continue;
        }
        if (filtro <= -10) {              /* recurso do tipo -10 - r (inclui fazenda própria) */
            int r = -10 - filtro;
            int ok = (ent_eh_recurso(e->tipo) && TIPOS_CIV[0][e->tipo].rtipo == r) ||
                     (r == R_COMIDA && e->tipo == T_FAZENDA && e->dono == dono && ent_pronto(e));
            if (!ok) continue;
        } else if (filtro == -2) {        /* qualquer coisa do inimigo */
            if (e->dono == dono || e->dono == DONO_NATUREZA) continue;
        } else if (e->tipo != filtro || e->dono != dono) continue;
        int dx = (e->x - x) / 4, dy = (e->y - y) / 4, d = dx * dx + dy * dy;
        if (d < md) { md = d; melhor = k; }
    }
    return melhor;
}
static int perto(Jogo *g, int x, int y, int filtro, int dono, int raio_t)
{
    if (quem < 0 || !g->nevoa || filtro > -10) return perto_(g, x, y, filtro, dono, raio_t);
    so_explorado = 1; int r = perto_(g, x, y, filtro, dono, raio_t); so_explorado = 0;
    return r != NADA ? r : perto_(g, x, y, filtro, dono, raio_t);
}

/* lugar livre com 1 ladrilho de folga, procurando em anéis a partir de (ci,cj) */
static int acha_lugar(Jogo *g, int tipo, int ci, int cj, int r0, int r1, int *oi, int *oj)
{
    int t = TIPOS_CIV[0][tipo].tam;
    for (int r = r0; r <= r1; r++)
        for (int a = -r; a <= r; a++)
            for (int q = 0; q < 4; q++) {
                int i = q == 0 ? ci + a : q == 1 ? ci + r : q == 2 ? ci - a : ci - r;
                int j = q == 0 ? cj - r : q == 1 ? cj + a : q == 2 ? cj + r : cj - a;
                i -= t / 2; j -= t / 2;
                int ok = pode_fundar(g, tipo, i, j);
                for (int b = j - 1; ok && b <= j + t; b++)
                    for (int c = i - 1; ok && c <= i + t; c++)
                        if (c >= 0 && b >= 0 && c < MAPA && b < MAPA && g->ocup[b * MAPA + c] != NADA) ok = 0;
                if (ok) { *oi = i; *oj = j; return 1; }
            }
    return 0;
}

static int obra_em_andamento(Jogo *g, int jog, int tipo)
{
    for (int k = 0; k < g->nent; k++) {
        const Ent *e = &g->e[k];
        if (e->vivo && e->dono == jog && e->tipo == tipo && !ent_pronto(e)) return 1;
    }
    return 0;
}

static void funda(Jogo *g, int jog, int tipo, int i, int j, int n_obreiras)
{
    Cmd m = {C_FUNDA, jog, 0, {0}, i, j, NADA, tipo};
    int32_t x = i * SUB, y = j * SUB;
    for (int q = 0; q < n_obreiras; q++) {   /* as aldeãs mais perto do lugar, que não estejam construindo */
        int melhor = NADA, md = 0x7fffffff;
        for (int k = 0; k < g->nent; k++) {
            const Ent *e = &g->e[k];
            if (!e->vivo || e->dono != jog || e->tipo != T_ALDEA || e->estado == E_MORTO || e->ordem == O_CONSTRUIR) continue;
            int ja = 0; for (int n = 0; n < m.n; n++) if (m.ids[n] == k) ja = 1;
            if (ja) continue;
            int dx = (e->x - x) / 4, dy = (e->y - y) / 4, d = dx * dx + dy * dy;
            if (d < md) { md = d; melhor = k; }
        }
        if (melhor != NADA) m.ids[m.n++] = (int16_t)melhor;
    }
    if (m.n) jogo_comando(g, &m);
}

static void ia_pensa_(Jogo *g, int jog);
void ia_pensa(Jogo *g, int jog)
{
    quem = g->nevoa ? jog : -1;
    int n0 = g->ncmds;
    ia_pensa_(g, jog);
    quem = -1;
    /* conferência (teste): nenhuma ordem da IA mira um inimigo que ela não conhece */
    for (int n = n0; g->nevoa && n < g->ncmds; n++) {
        const Cmd *c = &g->cmds[n];
        if (c->tipo == C_ALVO && c->alvo >= 0 && g->e[c->alvo].dono != jog && g->e[c->alvo].dono != DONO_NATUREZA && !jogo_conhece(g, jog, &g->e[c->alvo])) ia_trapacas++;
    }
}
static void ia_pensa_(Jogo *g, int jog)
{
    Jogador *J = &g->jog[jog];
    const NivelIA *NV = nivel_de(g, jog);
    int centro = NADA, quartel = NADA, n[T_N] = {0}, pronto[T_N] = {0}, aldeas = 0, nar[R_N] = {0};
    int parados[64], npar = 0, militares = 0, fila_c = 0, fila_q = 0, era_na_fila = 0;
    for (int k = 0; k < g->nent; k++) {
        Ent *e = &g->e[k];
        if (!e->vivo || e->dono != jog || e->estado == E_MORTO) continue;
        n[e->tipo]++;
        if (ent_pronto(e)) pronto[e->tipo]++;
        for (int f = 0; f < e->nfila; f++) if (e->fila[f] == 99) era_na_fila = 1;
        if (e->tipo == T_CENTRO && ent_pronto(e)) { if (centro == NADA || e->nfila < fila_c) { centro = k; fila_c = e->nfila; } }
        if (e->tipo == T_QUARTEL && ent_pronto(e)) { if (quartel == NADA || e->nfila < fila_q) { quartel = k; fila_q = e->nfila; } }
        if (e->tipo == T_ALDEA) {
            aldeas++;
            if (e->ordem == O_COLETAR || e->ordem == O_LEVAR) {
                int rt = e->carga ? e->carga_tipo : (e->alvo >= 0 && g->e[e->alvo].vivo ? TIPOS_CIV[0][g->e[e->alvo].tipo].rtipo : R_MADEIRA);
                if (e->ordem == O_LEVAR && e->ultimo_rec >= 0 && g->e[e->ultimo_rec].vivo) rt = TIPOS_CIV[0][g->e[e->ultimo_rec].tipo].rtipo;
                nar[rt]++;
            }
        } else if (e->tipo < T_UNID_N) {
            militares++;
            if (e->ordem == O_NADA && npar < 64) parados[npar++] = k;
        }
    }
    if (centro == NADA) {   /* sem centro: tudo para o ataque, nada a construir */
        centro = perto(g, 32 * SUB, 32 * SUB, T_CENTRO, jog, 0);
        if (centro == NADA) return;
    }
    Ent *c = &g->e[centro];
    int ci = c->x / SUB, cj = c->y / SUB;
    int sg = cj > MAPA / 2 ? 1 : -1;               /* lado "de dentro" do mapa */
    /* 1. aldeãs paradas: recurso que mais falta em relação à meta (corrigida pelo estoque) */
    static const int meta_era1[R_N] = {35, 45, 10, 10}, meta_era2[R_N] = {35, 35, 12, 18};
    const int *meta0 = J->era >= 2 ? meta_era2 : meta_era1;
    int meta[R_N];
    for (int r = 0; r < R_N; r++) {
        int est = J->recursos[r] / 10;
        meta[r] = est > 600 ? meta0[r] / 4 : est > 300 ? meta0[r] / 2 : est < 100 ? meta0[r] * 2 : meta0[r];
    }
    int tot = 1, mt = 0; for (int r = 0; r < R_N; r++) { tot += nar[r]; mt += meta[r]; }
    /* rebalanceia a cada 10 s: uma aldeã do recurso que sobra (acima da meta e com estoque) para o que falta */
    if (g->passo % NV->reb < (unsigned)NV->pensa) {
        int rico = NADA, pobre = NADA, quer[R_N];
        for (int r = 0; r < R_N; r++) quer[r] = (tot - 1) * meta[r] / mt;
        for (int r = 0; r < R_N; r++) {
            int est = J->recursos[r] / 10;
            if (nar[r] > 1 && ((est > 400 && nar[r] > quer[r]) || est > 800) && (rico == NADA || J->recursos[r] > J->recursos[rico])) rico = r;
            if (((est < 200 && nar[r] < quer[r]) || est < 80) && (pobre == NADA || J->recursos[r] < J->recursos[pobre])) pobre = r;
        }
        if (rico != NADA && pobre != NADA)
            for (int k = 0; k < g->nent; k++) {
                Ent *e = &g->e[k];
                if (!e->vivo || e->dono != jog || e->tipo != T_ALDEA || e->ordem != O_COLETAR) continue;
                if (e->alvo < 0 || !g->e[e->alvo].vivo || TIPOS_CIV[0][g->e[e->alvo].tipo].rtipo != rico) continue;
                int alvo = perto(g, e->x, e->y, -10 - pobre, jog, 25);
                if (alvo == NADA) break;
                Cmd m = {C_ALVO, jog, 1, {(int16_t)k}, 0, 0, alvo, 0};
                jogo_comando(g, &m); nar[rico]--; nar[pobre]++;
                break;
            }
    }
    for (int k = 0; k < g->nent; k++) {
        Ent *e = &g->e[k];
        if (!e->vivo || e->dono != jog || e->tipo != T_ALDEA || e->estado == E_MORTO || e->ordem != O_NADA) continue;
        int rt = R_MADEIRA, pior = 1 << 30;
        for (int r = 0; r < R_N; r++) { int d = nar[r] * 100 / tot - meta[r] * 100 / mt; if (d < pior) { pior = d; rt = r; } }
        int alvo = perto(g, e->x, e->y, -10 - rt, jog, 25);
        for (int r = 0; alvo == NADA && r < R_N; r++) alvo = perto(g, e->x, e->y, -10 - r, jog, 25);
        if (alvo == NADA) continue;
        Cmd m = {C_ALVO, jog, 1, {(int16_t)k}, 0, 0, alvo, 0};
        jogo_comando(g, &m);
        nar[TIPOS_CIV[0][g->e[alvo].tipo].rtipo]++; tot++;
    }
    int mad = J->recursos[R_MADEIRA] / 10, ped = J->recursos[R_PEDRA] / 10, met = J->recursos[R_METAL] / 10, com = J->recursos[R_COMIDA] / 10;
    int i, j, gasto = 0;
    /* 2. construções (uma por vez por tipo; casas têm prioridade) */
    if (J->pop_max - J->pop <= 3 && J->pop_max < 75 && !obra_em_andamento(g, jog, T_CASA) && mad >= 50) {
        if (acha_lugar(g, T_CASA, ci + 3 * sg, cj + 3 * sg, 2, 9, &i, &j)) { funda(g, jog, T_CASA, i, j, 1); mad -= 50; gasto = 1; }
    }
    if (!gasto && aldeas >= 6 && mad >= 100 && n[T_ARMAZEM] < 5 && !obra_em_andamento(g, jog, T_ARMAZEM)) {
        /* armazém novo quando 3+ aldeãs coletam (madeira, pedra, metal) longe de qualquer depósito */
        int longe = 0, onde = NADA;
        for (int k = 0; k < g->nent; k++) {
            Ent *e = &g->e[k];
            if (!e->vivo || e->dono != jog || e->tipo != T_ALDEA || e->ordem != O_COLETAR || e->alvo < 0 || !g->e[e->alvo].vivo) continue;
            Ent *r = &g->e[e->alvo];
            int rt = TIPOS_CIV[0][r->tipo].rtipo;
            if (rt == R_COMIDA || !ent_eh_recurso(r->tipo)) continue;
            int d = deposito_mais_perto(g, r, rt);
            if (d == NADA || dist2(r, &g->e[d]) > 8 * 8 * 64 * 64) { longe++; onde = e->alvo; }
        }
        if (longe >= (n[T_ARMAZEM] ? 3 : 2) && onde != NADA &&
            acha_lugar(g, T_ARMAZEM, g->e[onde].x / SUB, g->e[onde].y / SUB, 2, 6, &i, &j)) { funda(g, jog, T_ARMAZEM, i, j, 2); mad -= 100; gasto = 1; }
    }
    int frutas = perto(g, c->x, c->y, T_ARBUSTO, DONO_NATUREZA, 12);
    if (!gasto && frutas == NADA && !n[T_CELEIRO] && mad >= 100 && aldeas >= 6) {
        if (acha_lugar(g, T_CELEIRO, ci - 3 * sg, cj + 2 * sg, 3, 9, &i, &j)) { funda(g, jog, T_CELEIRO, i, j, 1); mad -= 100; gasto = 1; }
    }
    int fazendas_quero = frutas == NADA ? (aldeas * meta0[R_COMIDA] / 100 + 1) / 2 : 0;   /* 2 aldeãs por fazenda */
    if (!gasto && n[T_FAZENDA] < fazendas_quero && n[T_FAZENDA] < 6 && !obra_em_andamento(g, jog, T_FAZENDA) && mad >= 100) {
        int base = n[T_CELEIRO] ? perto(g, c->x, c->y, T_CELEIRO, jog, 0) : centro;
        if (acha_lugar(g, T_FAZENDA, g->e[base].x / SUB, g->e[base].y / SUB, 3, 9, &i, &j)) { funda(g, jog, T_FAZENDA, i, j, 2); mad -= 100; gasto = 1; }
    }
    if (!gasto && !n[T_QUARTEL] && aldeas >= 8 && mad >= 200 && ped >= 100) {
        if (acha_lugar(g, T_QUARTEL, ci + 5 * sg, cj - 1 * sg, 2, 10, &i, &j)) { funda(g, jog, T_QUARTEL, i, j, 2); mad -= 200; ped -= 100; gasto = 1; }
    }
    if (!gasto && J->era >= 2 && n[T_QUARTEL] < NV->quarteis && pronto[T_QUARTEL] == n[T_QUARTEL] && mad >= 200 + 150 * n[T_QUARTEL] && ped >= 150) {
        if (acha_lugar(g, T_QUARTEL, ci + 4 * sg, cj - 6 * sg, 2, 10, &i, &j)) { funda(g, jog, T_QUARTEL, i, j, 2); mad -= 200; ped -= 100; gasto = 1; }
    }
    if (!gasto && J->era >= 2 && !n[T_TEMPLO] && ped >= 300 && met >= 100) {
        if (acha_lugar(g, T_TEMPLO, ci - 5 * sg, cj - 2 * sg, 2, 10, &i, &j)) { funda(g, jog, T_TEMPLO, i, j, 2); ped -= 300; met -= 100; gasto = 1; }
    }
    if (!gasto && pronto[T_QUARTEL] && n[T_TORRE] < NV->torres && mad >= 150 && ped >= 150) {
        if (acha_lugar(g, T_TORRE, ci + 5 * sg, cj + 5 * sg * -1, 2, 8, &i, &j)) { funda(g, jog, T_TORRE, i, j, 1); mad -= 100; ped -= 100; }
    }
    /* 3. treino */
    int quer_aldeas = J->era >= 2 ? NV->aldeas2 : NV->aldeas1;
    if (fila_c < 2 && aldeas < quer_aldeas && com >= 50 && !era_na_fila) { Cmd m = {C_TREINA, jog, 0, {0}, 0, 0, centro, T_ALDEA}; jogo_comando(g, &m); com -= 50; }
    /* 4. era */
    if (J->era < 2 && !era_na_fila && aldeas >= (NV->aldeas1 < 10 ? NV->aldeas1 : 10) && pronto[T_QUARTEL] && fila_c == 0 &&
        mad >= custo_era(R_MADEIRA) && com >= custo_era(R_COMIDA) && met >= custo_era(R_METAL)) {
        Cmd m = {C_ERA, jog, 0, {0}, 0, 0, centro, 0}; jogo_comando(g, &m);
        com -= custo_era(R_COMIDA);
    }
    if (quartel != NADA && aldeas >= 8 && !(J->era < 2 && aldeas >= (NV->aldeas1 < 10 ? NV->aldeas1 : 10) && com < custo_era(R_COMIDA) + 100 && !era_na_fila)) {
        static const int era1[4] = {T_INF, T_ESCAR, T_INF, T_ESCAR};
        static const int era2[8] = {T_INF, T_QUARTA, T_CAVAL, T_ARIETE, T_INF, T_CAVAL, T_QUARTA, T_ARIETE};
        int v = J->treinou + jog;
        for (int k = 0; k < g->nent; k++) {
            Ent *q = &g->e[k];
            if (!q->vivo || q->dono != jog || q->tipo != T_QUARTEL || !ent_pronto(q) || q->nfila >= NV->fila_mil) continue;
            int tipo = J->era >= 2 ? era2[v++ % 8] : era1[v++ % 4];
            if (tipo == T_ARIETE && n[T_ARIETE] >= 4) tipo = T_INF;
            static const int alt[3] = {0, T_INF, T_ESCAR};
            for (int a = 0; a < 3; a++) {
                int t = a ? alt[a] : tipo;
                if (pode_pagar(g, jog, t)) { Cmd m = {C_TREINA, jog, 0, {0}, 0, 0, k, t}; jogo_comando(g, &m); break; }
            }
        }
    }
    /* 5. defesa: inimigo perto do centro → os militares parados perto de casa vão nele */
    int inv = perto(g, c->x, c->y, -2, jog, 10);
    if (inv != NADA && npar) {
        Cmd m = {C_ALVO, jog, 0, {0}, 0, 0, inv, 0};
        for (int q = 0; q < npar; q++) if (dist2(&g->e[parados[q]], c) < 16 * 16 * 64 * 64) m.ids[m.n++] = (int16_t)parados[q];
        if (m.n) { jogo_comando(g, &m); return; }
    }
    /* 6. ondas de ataque: 6, 9, 12… até 18 militares parados (ou todos, com 25+ militares); ataque em movimento até o
     * centro inimigo; os aríetes vão direto no centro (ou na torre/prédio mais perto dele) */
    int limiar = NV->limiar0 + 3 * g->ia_ataques[jog];
    if (limiar > NV->limiar_max) limiar = NV->limiar_max;
    if (g->passo / 10 < (uint32_t)NV->ataque_min_s) return;   /* Fácil: dá tempo ao jogador */
    int mil_inim = 0;   /* exército inimigo: com névoa, o maior que ela já viu (não conta o que não vê); com 1,5× de vantagem, vai com tudo */
    for (int k = 0; k < g->nent; k++) { Ent *e = &g->e[k]; if (e->vivo && e->dono == 1 - jog && e->estado != E_MORTO && e->tipo != T_ALDEA && e->tipo < T_UNID_N && jogo_ve(g, jog, e)) mil_inim++; }
    if (g->nevoa) {   /* estimativa: maior exército visto, descontadas as baixas do inimigo (as lutas acontecem à vista) */
        int mortes = g->jog[1 - jog].mortes, est = g->ia_mil_visto[jog] - (mortes - g->ia_mortes_vistas[jog]);
        g->ia_mortes_vistas[jog] = mortes;
        g->ia_mil_visto[jog] = est > mil_inim ? est : mil_inim;
        mil_inim = g->ia_mil_visto[jog];
    }
    int vantagem = NV->vantagem && militares >= 10 && militares * 2 >= mil_inim * 3;
    if (npar >= limiar || (militares >= 25 && npar >= 8) || (vantagem && npar >= 4)) {
        int alvo = perto(g, c->x, c->y, T_CENTRO, 1 - jog, 0);
        if (alvo == NADA) alvo = perto(g, c->x, c->y, -2, jog, 0);
        /* com névoa e nada inimigo conhecido: o mapa é espelhado, a base inimiga fica no ponto oposto ao próprio centro */
        int32_t ax = alvo != NADA ? g->e[alvo].x : MAPA * SUB - c->x, ay = alvo != NADA ? g->e[alvo].y : MAPA * SUB - c->y;
        if (alvo != NADA || g->nevoa) {
            Cmd m = {C_AMOVER, jog, 0, {0}, ax, ay, NADA, 0};
            Cmd r = {C_ALVO, jog, 0, {0}, 0, 0, alvo, 0};
            for (int q = 0; q < npar; q++) {
                if (alvo != NADA && g->e[parados[q]].tipo == T_ARIETE && ent_eh_predio(g->e[alvo].tipo)) r.ids[r.n++] = (int16_t)parados[q];
                else m.ids[m.n++] = (int16_t)parados[q];
            }
            if (m.n) jogo_comando(g, &m);
            if (r.n) jogo_comando(g, &r);
            g->ia_ataques[jog]++;
        }
    }
    (void)militares;
}

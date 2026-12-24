/* teste.c — teste automático da simulação (Fase 2, sem tela): mapa, recursos, prédios, eras, unidades, combate,
 * ordens novas, invariantes, determinismo, equilíbrio da IA em várias sementes e tempo com 100 unidades.
 * `imperios --teste` (tablet) ou `imperios-teste` (notebook). Sai com 1 se alguma conferência falhar. */
#include "jogo.h"
#include "ranking.h"
#include "salva.h"
#include "cenario.h"
#include <unistd.h>
#include <sys/stat.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <math.h>
#include <time.h>

static int oks, falhas;
static FILE *saida;
static void confere(int cond, const char *fmt, ...) __attribute__((format(printf, 2, 3)));
static void confere(int cond, const char *fmt, ...)
{
    va_list ap; va_start(ap, fmt);
    fprintf(saida, "%s ", cond ? "OK    " : "FALHA ");
    vfprintf(saida, fmt, ap); fputc('\n', saida); va_end(ap);
    fflush(saida);
    if (cond) oks++; else falhas++;
}
static double agora(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec + t.tv_nsec / 1e9; }

static Jogo G, H;
static char msg[200];

static int acha(Jogo *g, int tipo, int dono, int n)
{
    for (int k = 0; k < g->nent; k++)
        if (g->e[k].vivo && g->e[k].tipo == tipo && g->e[k].dono == dono && g->e[k].estado != E_MORTO && n-- == 0) return k;
    return NADA;
}
static int conta(Jogo *g, int tipo, int dono)
{
    int n = 0;
    for (int k = 0; k < g->nent; k++)
        if (g->e[k].vivo && g->e[k].tipo == tipo && (dono < 0 || g->e[k].dono == dono) && g->e[k].estado != E_MORTO) n++;
    return n;
}
static int mais_perto(Jogo *g, int tipo, int dono, int de)
{
    int melhor = NADA, md = 1 << 30;
    for (int k = 0; k < g->nent; k++)
        if (g->e[k].vivo && g->e[k].tipo == tipo && (dono < 0 || g->e[k].dono == dono) && dist2(&g->e[k], &g->e[de]) < md) { md = dist2(&g->e[k], &g->e[de]); melhor = k; }
    return melhor;
}
static int invariantes(Jogo *g)
{
    int v = 0;
    for (int j = 0; j < MAX_JOG; j++) {
        for (int r = 0; r < R_N; r++) if (g->jog[j].recursos[r] < 0) { v++; snprintf(msg, sizeof msg, "recurso %d negativo j%d", r, j); }
        if (g->jog[j].pop_max > 75) { v++; snprintf(msg, sizeof msg, "pop_max > 75"); }
        if (g->jog[j].era < 1 || g->jog[j].era > ERA_MAX) { v++; snprintf(msg, sizeof msg, "era %d", g->jog[j].era); }
    }
    for (int k = 0; k < g->nent; k++) {
        Ent *e = &g->e[k];
        if (!e->vivo) continue;
        if (e->hp > TI(g, e)->hp) { v++; snprintf(msg, sizeof msg, "hp %d > máx (ent %d %s)", e->hp, k, TI(g, e)->nome); }
        if (e->x < 0 || e->y < 0 || e->x >= MAPA * SUB || e->y >= MAPA * SUB) { v++; snprintf(msg, sizeof msg, "fora do mapa ent %d", k); }
        if (ent_eh_unidade(e) && e->estado != E_MORTO) {
            int t = (e->y / SUB) * MAPA + e->x / SUB;
            if (g->ter[t] == TER_AGUA) { v++; snprintf(msg, sizeof msg, "unidade %d na água", k); }
            else if (g->ocup[t] != NADA) { v++; snprintf(msg, sizeof msg, "unidade %d dentro de %s (passo %u)", k, TI(g, &g->e[g->ocup[t]])->nome, g->passo); }
        }
        if (e->carga < 0 || e->carga > 100) { v++; snprintf(msg, sizeof msg, "carga %d", e->carga); }
    }
    return v;
}
static int viol;
/* coleta junto ao recurso (teste de uso, 21/12): distância da aldeã que coleta à borda do recurso, em 1/256 ladrilho */
static int col_max, col_amostras, col_longe;
static void mede_coleta(Jogo *g)
{
    for (int k = 0; k < g->nent; k++) {
        const Ent *u = &g->e[k];
        if (!u->vivo || u->estado != E_COLETANDO || u->alvo < 0) continue;
        const Ent *t = &g->e[u->alvo];
        if (u->ordem != O_COLETAR || !t->vivo || !(t->tipo >= T_ARVORE || t->tipo == T_FAZENDA)) continue;
        int tam = TIPOS_CIV[0][t->tipo].tam;
        long long dx, dy;
        if (!tam) { dx = u->x - t->x; dy = u->y - t->y; }
        else {
            int x0 = (t->x / SUB - tam / 2) * SUB, y0 = (t->y / SUB - tam / 2) * SUB, x1 = x0 + tam * SUB, y1 = y0 + tam * SUB;
            dx = u->x < x0 ? x0 - u->x : (u->x > x1 ? u->x - x1 : 0); dy = u->y < y0 ? y0 - u->y : (u->y > y1 ? u->y - y1 : 0);
        }
        int d = (int)sqrt((double)(dx * dx + dy * dy));
        col_amostras++;
        if (d > col_max) col_max = d;
        if (d > 192) col_longe++;
    }
}
static void roda(Jogo *g, int passos) { for (int n = 0; n < passos; n++) { jogo_passo(g); viol += invariantes(g); mede_coleta(g); } }
static void cmd(Jogo *g, int tipo, int jog, int id, int alvo, int32_t x, int32_t y, int arg)
{
    Cmd c; memset(&c, 0, sizeof c);
    c.tipo = tipo; c.jog = jog; c.alvo = alvo; c.x = x; c.y = y; c.arg = arg;
    if (id >= 0) { c.ids[0] = (int16_t)id; c.n = 1; }
    jogo_comando(g, &c);
}
static void rico(Jogo *g, int jog) { for (int r = 0; r < R_N; r++) g->jog[jog].recursos[r] = 50000; }
/* funda perto de (ci,cj) em anel; devolve o índice do prédio ou NADA */
static int funda_perto(Jogo *g, int jog, int tipo, int ci, int cj, int obreira)
{
    int t = TIPOS_CIV[0][tipo].tam;
    for (int r = 2; r < 12; r++)
        for (int a = -r; a <= r; a++)
            for (int q = 0; q < 4; q++) {
                int i = (q == 0 ? ci + a : q == 1 ? ci + r : q == 2 ? ci - a : ci - r) - t / 2;
                int j = (q == 0 ? cj - r : q == 1 ? cj + a : q == 2 ? cj + r : cj - a) - t / 2;
                if (!pode_fundar(g, tipo, i, j)) continue;
                int antes = conta(g, tipo, jog);
                cmd(g, C_FUNDA, jog, obreira, NADA, i, j, tipo);
                jogo_passo(g);
                if (conta(g, tipo, jog) == antes + 1) return g->ocup[j * MAPA + i];
                return NADA;
            }
    return NADA;
}
static int espera_pronto(Jogo *g, int k, int max)
{
    for (int n = 0; n < max; n++) { if (g->e[k].vivo && ent_pronto(&g->e[k])) return 1; jogo_passo(g); viol += invariantes(g); }
    return g->e[k].vivo && ent_pronto(&g->e[k]);
}

int teste_roda(FILE *f)
{
    saida = f;
    oks = falhas = 0; msg[0] = 0; viol = 0;
    fprintf(f, "== Brisa Impérios — teste da simulação (Fase 2: jogo mínimo)\n");

    /* 1. mapa e início */
    jogo_novo(&G, 7, CIV_ATENAS, CIV_ROMA);
    int sim = 1;
    for (int j = 0; j < MAPA; j++) for (int i = 0; i < MAPA; i++)
        if (j != i && G.ter[j * MAPA + i] != G.ter[(MAPA - 1 - j) * MAPA + (MAPA - 1 - i)]) sim = 0;
    confere(sim, "mapa simétrico por ponto (bases iguais)");
    int esp = 1;
    for (int k = 0; k < G.nent; k++) {
        Ent *e = &G.e[k];
        if (!e->vivo || e->dono != DONO_NATUREZA) continue;
        int t = TIPOS_CIV[0][e->tipo].tam, mi = MAPA * SUB - e->x, mj = MAPA * SUB - e->y;
        int i = mi / SUB - t / 2 + (t % 2 ? 0 : 0), j = mj / SUB - t / 2;
        (void)i; (void)j;
        int o = G.ocup[(mj / SUB) * MAPA + mi / SUB];
        if (o == NADA || G.e[o].tipo != e->tipo) { esp = 0; snprintf(msg, sizeof msg, "%s em %d,%d sem par", TI(&G, e)->nome, e->x / SUB, e->y / SUB); }
    }
    confere(esp, "recursos espelhados (árvores, frutas, pedra, metal) %s", esp ? "" : msg);
    confere(conta(&G, T_PEDRA, -1) == 4 && conta(&G, T_METAL, -1) == 4, "pedra (%d) e metal (%d): 1 de cada por base + 2 no meio", conta(&G, T_PEDRA, -1), conta(&G, T_METAL, -1));
    confere(conta(&G, T_ALDEA, 0) == 4 && conta(&G, T_ALDEA, 1) == 4 && conta(&G, T_CENTRO, -1) == 2 && conta(&G, T_INF, -1) == 2, "início: 4 aldeãs, 1 soldado e 1 centro por jogador");
    confere(G.jog[0].pop == 5 && G.jog[0].pop_max == 10 && G.jog[0].era == 1, "população 5/10, era 1");
    confere(!strcmp(TI(&G, &G.e[acha(&G, T_INF, 0, 0)])->nome, "hoplita") && !strcmp(TI(&G, &G.e[acha(&G, T_INF, 1, 0)])->nome, "legionario"),
            "civilizações: azul tem hoplita (Atenas), vermelho tem legionário (Roma)");
    viol = invariantes(&G);
    confere(viol == 0, "invariantes no início %s", msg);

    /* 2. economia: 4 recursos */
    jogo_novo(&G, 7, CIV_ATENAS, CIV_ROMA); viol = 0;
    int a0 = acha(&G, T_ALDEA, 0, 0), a1 = acha(&G, T_ALDEA, 0, 1), a2 = acha(&G, T_ALDEA, 0, 2), a3 = acha(&G, T_ALDEA, 0, 3);
    cmd(&G, C_ALVO, 0, a0, mais_perto(&G, T_ARBUSTO, -1, a0), 0, 0, 0);
    cmd(&G, C_ALVO, 0, a1, mais_perto(&G, T_ARVORE, -1, a1), 0, 0, 0);
    cmd(&G, C_ALVO, 0, a2, mais_perto(&G, T_PEDRA, -1, a2), 0, 0, 0);
    cmd(&G, C_ALVO, 0, a3, mais_perto(&G, T_METAL, -1, a3), 0, 0, 0);
    roda(&G, 900);
    Jogador *J = &G.jog[0];
    confere(J->coletado[R_COMIDA] >= 100, "frutas → centro em 90 s (%d)", J->coletado[R_COMIDA] / 10);
    confere(J->coletado[R_MADEIRA] >= 100, "madeira → centro em 90 s (%d)", J->coletado[R_MADEIRA] / 10);
    confere(J->coletado[R_PEDRA] >= 50, "pedra → centro em 90 s (%d)", J->coletado[R_PEDRA] / 10);
    confere(J->coletado[R_METAL] >= 50, "metal → centro em 90 s (%d)", J->coletado[R_METAL] / 10);
    /* armazém perto da madeira: aldeã que constrói volta a coletar sozinha (pendência da Fase 1) */
    rico(&G, 0);
    Ent *arv = &G.e[mais_perto(&G, T_ARVORE, -1, a1)];
    int arm = funda_perto(&G, 0, T_ARMAZEM, arv->x / SUB, arv->y / SUB, a1);
    confere(arm != NADA, "fundou armazém perto da madeira");
    if (arm != NADA) {
        confere(espera_pronto(&G, arm, 400), "aldeã terminou o armazém");
        roda(&G, 5);
        confere(G.e[a1].ordem == O_COLETAR, "depois da obra a aldeã voltou a coletar sozinha (ordem %d)", G.e[a1].ordem);
        int m0 = J->coletado[R_MADEIRA];
        roda(&G, 400);
        confere(J->coletado[R_MADEIRA] > m0, "madeira entregue no armazém (+%d)", (J->coletado[R_MADEIRA] - m0) / 10);
    }
    int ce = acha(&G, T_CENTRO, 0, 0);
    int cx = G.e[ce].x / SUB, cy = G.e[ce].y / SUB;
    int cel = funda_perto(&G, 0, T_CELEIRO, cx - 4, cy - 2, a0);
    confere(cel != NADA && espera_pronto(&G, cel, 400), "celeiro construído");
    int faz = funda_perto(&G, 0, T_FAZENDA, cx - 5, cy - 6, a0);
    confere(faz != NADA && espera_pronto(&G, faz, 500), "fazenda construída");
    if (faz != NADA) {
        roda(&G, 5);
        confere(G.e[a0].ordem == O_COLETAR && G.e[a0].alvo == faz, "quem construiu a fazenda já trabalha nela");
        int c0 = J->coletado[R_COMIDA];
        roda(&G, 600);
        confere(J->coletado[R_COMIDA] > c0 && G.e[faz].vivo, "fazenda dá comida sem acabar (+%d)", (J->coletado[R_COMIDA] - c0) / 10);
    }
    /* obra parada pela metade e retomada (teste de uso 0.5, 22/12); 2 aldeãs constroem mais rápido que 1 */
    {
        int ob = funda_perto(&G, 0, T_CASA, cx + 5, cy - 4, a2);
        int tp = ob != NADA ? TIPOS_CIV[0][T_CASA].tempo : 0, n = 0;
        while (ob != NADA && G.e[ob].obra < tp / 2 && n++ < 600) { jogo_passo(&G); viol += invariantes(&G); }
        cmd(&G, C_PARA, 0, a2, NADA, 0, 0, 0);
        roda(&G, 3);
        int o1 = ob != NADA ? G.e[ob].obra : -1;
        roda(&G, 60);
        int o2 = ob != NADA ? G.e[ob].obra : -1;
        confere(ob != NADA && o1 > 0 && o1 < tp && o2 == o1, "obra parada pela metade fica parada (%d/%d → %d)", o1, tp, o2);
        cmd(&G, C_ALVO, 0, a2, ob, 0, 0, 0);
        roda(&G, 3);
        int ord = G.e[a2].ordem;
        confere(ob != NADA && ord == O_CONSTRUIR && espera_pronto(&G, ob, 600), "aldeã retoma a obra parada e termina (ordem %d)", ord);
        /* velocidade: quartel novo; ritmo da obra (passos de obra por passo) com 1 e depois com 2 aldeãs construindo */
        int c2 = funda_perto(&G, 0, T_QUARTEL, cx + 10, cy + 2, a2), r1 = -1, r2 = -1;   /* obra longa */
        if (c2 != NADA) {   /* a2 para assim que chega; a3 (que vem de longe) mede sozinha; depois a2 volta e mede a dupla */
            int pas = 0;
            cmd(&G, C_ALVO, 0, a3, c2, 0, 0, 0);
            while (G.e[a2].estado != E_CONSTRUINDO && pas++ < 300) jogo_passo(&G);
            cmd(&G, C_PARA, 0, a2, NADA, 0, 0, 0);
            pas = 0;
            while (G.e[a3].estado != E_CONSTRUINDO && pas++ < 900) jogo_passo(&G);
            roda(&G, 2);
            int o0 = G.e[c2].obra; roda(&G, 10); r1 = G.e[c2].obra - o0;
            cmd(&G, C_ALVO, 0, a2, c2, 0, 0, 0);
            pas = 0;
            while (G.e[a2].estado != E_CONSTRUINDO && pas++ < 300) jogo_passo(&G);
            roda(&G, 2);
            o0 = G.e[c2].obra; roda(&G, 20); r2 = (G.e[c2].obra - o0) / 2;
            espera_pronto(&G, c2, 400);
        }
        confere(r1 > 0 && r2 >= 2 * r1 - 1, "2 aldeãs constroem mais rápido que 1 (obra em 10 passos: %d → %d)", r1, r2);
    }
    /* casa e população */
    int pm = J->pop_max;
    int casa = funda_perto(&G, 0, T_CASA, cx + 3, cy - 4, a3);
    confere(casa != NADA && espera_pronto(&G, casa, 400) && J->pop_max == pm + 5, "casa: população máxima %d → %d", pm, J->pop_max);
    /* quartel, treino, era */
    int q = funda_perto(&G, 0, T_QUARTEL, cx + 5, cy - 6, a3);
    confere(q != NADA && espera_pronto(&G, q, 800), "quartel construído");
    if (q != NADA) {
        int n0 = conta(&G, T_CAVAL, 0);
        cmd(&G, C_TREINA, 0, -1, q, 0, 0, T_CAVAL); roda(&G, 200);
        confere(conta(&G, T_CAVAL, 0) == n0 && !G.e[q].nfila, "cavaleiro recusado na era 1");
        cmd(&G, C_TREINA, 0, -1, q, 0, 0, T_ESCAR); roda(&G, 130);
        confere(conta(&G, T_ESCAR, 0) == 1, "quartel treinou escaramuçador");
        cmd(&G, C_TREINA, 0, -1, q, 0, 0, T_INF); roda(&G, 150);
        confere(conta(&G, T_INF, 0) == 2, "quartel treinou hoplita");
        cmd(&G, C_ERA, 0, -1, ce, 0, 0, 0); roda(&G, 5);
        cmd(&G, C_ERA, 0, -1, ce, 0, 0, 0); roda(&G, 5);
        int fila_era = 0; for (int k = 0; k < G.e[ce].nfila; k++) fila_era += G.e[ce].fila[k] == T_ERA_FILA;
        confere(fila_era == 1, "avanço de era na fila (uma vez só)");
        roda(&G, 420);
        confere(J->era == 2, "era 2 em 40 s (era %d)", J->era);
        cmd(&G, C_TREINA, 0, -1, q, 0, 0, T_CAVAL); cmd(&G, C_TREINA, 0, -1, q, 0, 0, T_QUARTA); cmd(&G, C_TREINA, 0, -1, q, 0, 0, T_ARIETE);
        roda(&G, 560);
        confere(conta(&G, T_CAVAL, 0) == 1 && conta(&G, T_QUARTA, 0) == 1 && conta(&G, T_ARIETE, 0) == 1,
                "era 2: cavaleiro, arqueiro e aríete treinados (%d %d %d)", conta(&G, T_CAVAL, 0), conta(&G, T_QUARTA, 0), conta(&G, T_ARIETE, 0));
        int tp = funda_perto(&G, 0, T_TEMPLO, cx - 7, cy - 8, a2);
        confere(tp != NADA && espera_pronto(&G, tp, 900), "templo construído (era 2)");
        if (tp != NADA) {
            int h = acha(&G, T_INF, 0, 0);
            G.e[h].hp = 20; G.e[h].x = G.e[tp].x + 2 * SUB + 128; G.e[h].y = G.e[tp].y; G.e[h].ordem = O_NADA; G.e[h].ncam = 0;
            while (!mapa_livre(&G, G.e[h].x / SUB, G.e[h].y / SUB)) G.e[h].x += SUB;
            roda(&G, 100);
            confere(G.e[h].hp > 30, "templo cura: hoplita 20 → %d", G.e[h].hp);
        }
    }
    /* 3. combate */
    int esc = acha(&G, T_ESCAR, 0, 0), alvo = acha(&G, T_ALDEA, 1, 0);
    if (esc != NADA && alvo != NADA) {
        /* longe das bases (o centro atira): os dois no meio do mapa */
        int pi = 30, pj = 36;
        while (!mapa_livre(&G, pi, pj) || !mapa_livre(&G, pi - 4, pj)) pj--;
        G.e[alvo].x = pi * SUB + 128; G.e[alvo].y = pj * SUB + 128;
        G.e[esc].x = G.e[alvo].x - 4 * SUB; G.e[esc].y = G.e[alvo].y; G.e[esc].ncam = 0;
        while (!mapa_livre(&G, G.e[esc].x / SUB, G.e[esc].y / SUB)) G.e[esc].x -= SUB;
        G.e[alvo].ordem = O_NADA; G.e[alvo].ncam = 0;
        int m0 = G.jog[1].mortes;
        cmd(&G, C_ALVO, 0, esc, alvo, 0, 0, 0);
        int dmax = 0;
        for (int n = 0; n < 300 && G.jog[1].mortes == m0; n++) {
            jogo_passo(&G); viol += invariantes(&G);
            if (G.e[esc].estado == E_ATACANDO) { int d = abs(G.e[esc].x - G.e[alvo].x) / SUB; if (d > dmax) dmax = d; }
        }
        confere(G.jog[1].mortes > m0 && dmax >= 3, "escaramuçador matou à distância (atirou a %d ladrilhos)", dmax);
    }
    int ar = acha(&G, T_ARIETE, 0, 0), cv = acha(&G, T_CENTRO, 1, 0);
    if (ar != NADA && cv != NADA) {
        int hp0 = G.e[cv].hp;
        cmd(&G, C_ALVO, 0, ar, cv, 0, 0, 0);
        roda(&G, 1500);
        confere(!G.e[cv].vivo || G.e[cv].hp < hp0 - 300, "aríete atravessou o mapa e bateu no centro vermelho (%d → %d)", hp0, G.e[cv].vivo ? G.e[cv].hp : 0);
        int vv = acha(&G, T_ALDEA, 1, 0);
        if (vv != NADA && G.e[ar].vivo) { cmd(&G, C_ALVO, 0, ar, vv, 0, 0, 0); jogo_passo(&G); confere(G.e[ar].ordem != O_ATACAR, "aríete não ataca unidade (só prédio)"); }
    }
    /* torre atira */
    jogo_novo(&G, 7, CIV_ATENAS, CIV_ROMA); rico(&G, 0);
    ce = acha(&G, T_CENTRO, 0, 0); cx = G.e[ce].x / SUB; cy = G.e[ce].y / SUB;
    int tor = funda_perto(&G, 0, T_TORRE, cx + 6, cy - 6, acha(&G, T_ALDEA, 0, 0));
    if (tor != NADA && espera_pronto(&G, tor, 600)) {
        int inim = acha(&G, T_INF, 1, 0);
        G.e[inim].x = G.e[tor].x + 4 * SUB; G.e[inim].y = G.e[tor].y; G.e[inim].ncam = 0; G.e[inim].ordem = O_MOVER;
        G.e[inim].tx = G.e[inim].x; G.e[inim].ty = G.e[inim].y;
        while (!mapa_livre(&G, G.e[inim].x / SUB, G.e[inim].y / SUB)) G.e[inim].x += SUB;
        int hp0 = G.e[inim].hp;
        roda(&G, 60);
        confere(G.e[inim].hp < hp0, "torre atira em quem chega perto (%d → %d)", hp0, G.e[inim].hp);
    } else confere(0, "torre não ficou pronta");
    /* 4. ordens novas (menu de segurar): ataque em movimento, voltar ao trabalho, recuar */
    jogo_novo(&G, 7, CIV_ATENAS, CIV_ROMA);
    int h0 = acha(&G, T_INF, 0, 0), rv = acha(&G, T_CENTRO, 1, 0);
    cmd(&G, C_AMOVER, 0, h0, NADA, G.e[rv].x, G.e[rv].y, 0);
    int bateu = 0;
    for (int n = 0; n < 1500 && !bateu; n++) { jogo_passo(&G); if (G.e[h0].estado == E_ATACANDO) bateu = 1; }
    confere(bateu, "ataque em movimento: soldado parou para lutar no caminho/na base inimiga");
    cmd(&G, C_RECUA, 0, h0, NADA, 0, 0, 0);
    roda(&G, 900);
    ce = acha(&G, T_CENTRO, 0, 0);
    confere(!G.e[h0].vivo || G.e[h0].estado == E_MORTO || ent_alcanca(&G, &G.e[h0], &G.e[ce], 3 * SUB), "recuar: voltou para perto do centro");
    a0 = acha(&G, T_ALDEA, 0, 0);
    cmd(&G, C_TRABALHO, 0, a0, NADA, 0, 0, 0); roda(&G, 3);
    confere(G.e[a0].ordem == O_COLETAR, "voltar ao trabalho: aldeã parada foi coletar (ordem %d)", G.e[a0].ordem);
    confere(viol == 0, "invariantes nos testes de comando: %d violações %s", viol, msg);

    /* 5. IA × IA: determinismo */
    jogo_novo(&G, 11, CIV_ATENAS, CIV_ROMA); G.ia_ligada[0] = G.ia_ligada[1] = 1;
    jogo_novo(&H, 11, CIV_ATENAS, CIV_ROMA); H.ia_ligada[0] = H.ia_ligada[1] = 1;
    viol = 0;
    double t0 = agora(), pior = 0;
    for (int n = 0; n < 9000; n++) {
        double a = agora(); jogo_passo(&G); double d = agora() - a;
        if (d > pior) pior = d;
        viol += invariantes(&G);
        mede_coleta(&G);
    }
    double tg = agora() - t0;
    for (int n = 0; n < 9000; n++) jogo_passo(&H);
    confere(jogo_hash(&G) == jogo_hash(&H), "determinismo: duas partidas de 15 min iguais (%08x)", jogo_hash(&G));
    confere(viol == 0, "invariantes em 15 min de IA × IA: %d violações %s", viol, msg);
    for (int j = 0; j < 2; j++) {
        Jogador *P = &G.jog[j];
        fprintf(f, "       jogador %d (%s): madeira %d comida %d pedra %d metal %d, era %d, treinou %d, construiu %d, matou %d, perdeu %d, pop %d/%d, ataques %d\n",
                j, NOME_CIV[P->civ], P->coletado[0] / 10, P->coletado[1] / 10, P->coletado[2] / 10, P->coletado[3] / 10, P->era,
                P->treinou, P->construiu, P->matou, P->mortes, P->pop, P->pop_max, G.ia_ataques[j]);
    }
    int ok_eco = 1, ok_era = 1;
    for (int j = 0; j < 2; j++) {
        for (int r = 0; r < R_N; r++) if (G.jog[j].coletado[r] < (r < 2 ? 3000 : 500)) ok_eco = 0;
        if (G.jog[j].era < 2 && G.vencedor != 1 - j) ok_era = 0;
    }
    confere(ok_eco, "as duas IAs coletaram os 4 recursos");
    confere(col_amostras > 10000 && col_max <= 192, "coleta junto ao recurso: distância máx %.2f ladrilho da borda (meta ≤ 0,75), "
            "%d amostras, %d longe", col_max / 256.0, col_amostras, col_longe);
    confere(ok_era, "as IAs chegaram à era 2 (ou perderam antes)");
    confere(G.ia_ataques[0] + G.ia_ataques[1] >= 2 && G.jog[0].matou + G.jog[1].matou >= 10, "IAs atacaram (%d ondas, %d baixas)",
            G.ia_ataques[0] + G.ia_ataques[1], G.jog[0].matou + G.jog[1].matou);
    double ms_medio = tg * 1000 / 9000;
    fprintf(f, "       tempo: %.3f ms/passo em média, pior %.2f ms, %d caminhos, %d entidades\n", ms_medio, pior * 1000, G.caminhos, G.nent);
    confere(ms_medio < 10.0, "simulação cabe no passo: %.3f ms de 100 ms", ms_medio);

    /* 6. equilíbrio: 6 sementes × 2 lados (Atenas azul e Roma azul), 30 min no máximo */
    int vit_azul = 0, vit_verm = 0, vit_civ[CIV_N] = {0}, empates = 0, abertas = 0, claras = 0;
    for (int sm = 1; sm <= 6; sm++)
        for (int lado = 0; lado < 2; lado++) {
            int ca = lado ? CIV_ROMA : CIV_ATENAS, cv2 = lado ? CIV_ATENAS : CIV_ROMA;
            jogo_novo(&G, 100 + sm, ca, cv2); G.ia_ligada[0] = G.ia_ligada[1] = 1;
            for (int n = 0; n < 18000 && G.vencedor < 0; n++) jogo_passo(&G);
            int v = G.vencedor;
            if (v == 0) { vit_azul++; vit_civ[ca]++; }
            else if (v == 1) { vit_verm++; vit_civ[cv2]++; }
            else if (v == 2) empates++;
            else {   /* sem vencedor em 30 min: decide por pontos (militares + prédios) */
                int pts[2] = {0, 0};
                for (int k = 0; k < G.nent; k++) if (G.e[k].vivo && G.e[k].dono < 2 && G.e[k].estado != E_MORTO) pts[G.e[k].dono] += ent_eh_predio(G.e[k].tipo) ? 3 : 1;
                abertas++;
                if (pts[0] * 2 >= pts[1] * 3 || pts[1] * 2 >= pts[0] * 3) claras++;
                fprintf(f, "       pontos %d × %d\n", pts[0], pts[1]);
                if (pts[0] > pts[1]) { vit_azul++; vit_civ[ca]++; } else if (pts[1] > pts[0]) { vit_verm++; vit_civ[cv2]++; } else empates++;
            }
            fprintf(f, "       semente %d, %s (azul) × %s: %s em %u s\n", 100 + sm, NOME_CIV[ca], NOME_CIV[cv2],
                    v == 0 ? "azul venceu" : v == 1 ? "vermelho venceu" : v == 2 ? "empate" : "30 min sem fim (pontos)", G.passo / 10);
        }
    int tot = vit_azul + vit_verm;
    confere(tot && vit_azul * 4 >= tot && vit_verm * 4 >= tot, "equilíbrio por lado: azul %d × vermelho %d (empates %d)", vit_azul, vit_verm, empates);
    confere(tot && vit_civ[0] * 4 >= tot && vit_civ[1] * 4 >= tot, "equilíbrio por civilização: Atenas %d × Roma %d", vit_civ[0], vit_civ[1]);
    confere(12 - abertas >= 8, "partidas fechadas por conquista em ≤ 30 min: %d de 12 (meta ≥ 8; %d com vantagem ≥ 1,5× nos pontos)", 12 - abertas, claras);

    /* 6b. níveis da IA (F3.1): 6 sementes × 2 lados; o nível mais forte tem de vencer (conquista ou pontos em 30 min) */
    {
        static const int pares[3][2] = {{NIVEL_DIFICIL, NIVEL_FACIL}, {NIVEL_NORMAL, NIVEL_FACIL}, {NIVEL_DIFICIL, NIVEL_NORMAL}};
        static const int meta[3] = {11, 10, 8};
        static const char *nome[NIVEL_N] = {"Fácil", "Normal", "Difícil"};
        for (int pr = 0; pr < 3; pr++) {
            int forte = 0, conq = 0; double tmed = 0;
            for (int sm = 1; sm <= 6; sm++)
                for (int lado = 0; lado < 2; lado++) {
                    jogo_novo(&G, 200 + sm, lado ? CIV_ROMA : CIV_ATENAS, lado ? CIV_ATENAS : CIV_ROMA);
                    G.ia_ligada[0] = G.ia_ligada[1] = 1;
                    int jf = lado;   /* o forte joga de azul numa volta e de vermelho na outra */
                    G.ia_nivel[jf] = pares[pr][0]; G.ia_nivel[1 - jf] = pares[pr][1];
                    for (int n = 0; n < 18000 && G.vencedor < 0; n++) jogo_passo(&G);
                    int v = G.vencedor;
                    if (v < 0) v = jogo_pontos_feito(&G, 0) >= jogo_pontos_feito(&G, 1) ? 0 : 1; else { conq++; tmed += G.passo / 10.0; }
                    if (v == jf) forte++;
                }
            fprintf(f, "       %s × %s: %d de 12, %d por conquista (média %.0f s)\n", nome[pares[pr][0]], nome[pares[pr][1]], forte, conq, conq ? tmed / conq : 0);
            confere(forte >= meta[pr], "IA %s vence a %s: %d de 12 (meta ≥ %d)", nome[pares[pr][0]], nome[pares[pr][1]], forte, meta[pr]);
        }
    }

    /* 6d. névoa de guerra (F3.6) */
    {
        jogo_novo(&G, 7, CIV_ATENAS, CIV_ROMA);
        int cv = NADA, ca = NADA, explorados = 0;
        for (int k = 0; k < G.nent; k++) if (G.e[k].vivo && G.e[k].tipo == T_CENTRO) { if (G.e[k].dono == 1) cv = k; else ca = k; }
        for (int t = 0; t < MAPA * MAPA; t++) explorados += (G.vis[0][t] & VIS_EXPLORADO) != 0;
        confere(G.nevoa && cv != NADA && !jogo_ve(&G, 0, &G.e[cv]) && !jogo_conhece(&G, 0, &G.e[cv]) && jogo_ve(&G, 0, &G.e[ca]),
                "início: o azul vê a própria base e não vê o centro vermelho");
        confere(explorados > 100 && explorados < MAPA * MAPA / 4, "início: %d de %d ladrilhos explorados (só em volta da base)", explorados, MAPA * MAPA);
        /* uma unidade azul andando até perto do centro vermelho passa a vê-lo; depois de destruída a unidade, o centro
         * continua conhecido (prédio em área explorada), mas unidades vermelhas lá deixam de ser vistas */
        int esp = ent_cria(&G, T_CAVAL, 0, G.e[cv].x - 4 * SUB, G.e[cv].y - 4 * SUB);
        nevoa_atualiza(&G);
        int viu = jogo_ve(&G, 0, &G.e[cv]);
        int uv = NADA; for (int k = 0; k < G.nent; k++) if (G.e[k].vivo && G.e[k].dono == 1 && G.e[k].tipo == T_ALDEA) { uv = k; break; }
        int viu_u = uv != NADA && jogo_ve(&G, 0, &G.e[uv]);
        G.e[esp].vivo = 0; nevoa_atualiza(&G);
        confere(viu && viu_u && jogo_conhece(&G, 0, &G.e[cv]) && !jogo_ve(&G, 0, &G.e[cv]) && !jogo_conhece(&G, 0, &G.e[uv]),
                "batedor revela a base; depois que sai, o centro fica na memória e as aldeãs somem (%d %d)", viu, viu_u);
        /* IA × IA 20 min com névoa: nenhuma ordem mira inimigo fora da vista; ela ataca mesmo sem ver a base (mapa espelhado) */
        int lim0 = ia_trapacas, ataques = 0, conq = 0;
        for (int sm = 1; sm <= 3; sm++) {
            jogo_novo(&G, 300 + sm, CIV_ATENAS, CIV_ROMA); G.ia_ligada[0] = G.ia_ligada[1] = 1;
            for (int n = 0; n < 12000 && G.vencedor < 0; n++) jogo_passo(&G);
            ataques += G.ia_ataques[0] + G.ia_ataques[1]; conq += G.vencedor >= 0;
        }
        confere(ia_trapacas == lim0, "IA com névoa: %d ordens contra inimigo fora da vista (meta 0)", ia_trapacas - lim0);
        confere(ataques >= 6, "IA com névoa ainda ataca: %d ondas em 3 partidas de 20 min (%d por conquista)", ataques, conq);
        /* custo: névoa com 100 unidades no meio do mapa */
        jogo_novo(&G, 9, CIV_ATENAS, CIV_ROMA); jogo_exercito(&G, 50);
        struct timespec t0, t1; clock_gettime(CLOCK_MONOTONIC, &t0);
        for (int n = 0; n < 200; n++) nevoa_atualiza(&G);
        clock_gettime(CLOCK_MONOTONIC, &t1);
        double ms = ((t1.tv_sec - t0.tv_sec) * 1e3 + (t1.tv_nsec - t0.tv_nsec) / 1e6) / 200;
        confere(ms < 2.0, "névoa com 100 unidades: %.3f ms por atualização (a cada 2 passos; meta < 2 ms)", ms);
    }

    /* 6c. salvar e carregar (F3.2): a partida carregada segue idêntica (mesmo hash 600 passos depois) */
    {
        static Jogo A, B;
        char dir[] = "/tmp/imperios-teste-salvaXXXXXX";
        if (!mkdtemp(dir)) snprintf(dir, sizeof dir, "/tmp");
        char arq[220], tmp[240]; snprintf(arq, sizeof arq, "%s/salva-1.bimp", dir);
        jogo_novo(&A, 31, CIV_ROMA, CIV_ATENAS); A.ia_ligada[0] = A.ia_ligada[1] = 1; A.ia_nivel[1] = NIVEL_DIFICIL;
        for (int n = 0; n < 4000; n++) jogo_passo(&A);
        SalvaInfo si = {0}; snprintf(si.nome, sizeof si.nome, "Conceição"); snprintf(si.data, sizeof si.data, "2026-12-20T16:00");
        si.civ = A.jog[0].civ; si.dif = A.ia_nivel[1]; si.passo = A.passo; si.era = A.jog[0].era; si.pop = A.jog[0].pop;
        int rg = salva_grava(arq, &A, &si);
        struct stat st; long tam = stat(arq, &st) == 0 ? (long)st.st_size : -1;
        snprintf(tmp, sizeof tmp, "%s.novo", arq);
        memset(&B, 0x5a, sizeof B);
        SalvaInfo li; int rc = salva_carrega(arq, &B, &li);
        for (int n = 0; n < 600; n++) { jogo_passo(&A); if (!rc) jogo_passo(&B); }
        confere(rg == 0 && rc == 0 && jogo_hash(&A) == jogo_hash(&B) && !memcmp(&A, &B, sizeof A) && access(tmp, F_OK) != 0,
                "salvar aos %u s e carregar: 600 passos depois, mesma partida (hash %08x = %08x), arquivo %ld bytes", si.passo / 10, jogo_hash(&A), jogo_hash(&B), tam);
        confere(tam > 0 && tam < 150000, "arquivo comprimido: %ld bytes (Jogo tem %zu)", tam, sizeof(Jogo));
        SalvaInfo i2; int ri = salva_info(arq, &i2);
        confere(ri == 0 && !strcmp(i2.nome, "Conceição") && i2.dif == NIVEL_DIFICIL && i2.passo == 4000 && i2.civ == CIV_ROMA,
                "resumo da vaga: '%s', %s, %u s, nível %d", i2.nome, i2.data, i2.passo / 10, i2.dif);
        /* defeitos: byte trocado no meio, arquivo cortado, versão outra, sem arquivo — recusados, sem tocar na partida */
        uint32_t h0 = jogo_hash(&B);
        FILE *x = fopen(arq, "r+b"); int rest = 0, rcor = 0, rver = 0, rsem = 0, rcort = 0;
        if (x) { fseek(x, tam / 2, SEEK_SET); int ch = fgetc(x); fseek(x, tam / 2, SEEK_SET); fputc(ch ^ 0x41, x); fclose(x); }
        rcor = salva_carrega(arq, &B, NULL);
        salva_grava(arq, &A, &si); if (truncate(arq, tam / 3) == 0) rcort = salva_carrega(arq, &B, NULL);
        salva_grava(arq, &A, &si); x = fopen(arq, "r+b"); if (x) { fseek(x, 8, SEEK_SET); fputc(99, x); fclose(x); } rver = salva_carrega(arq, &B, NULL);
        unlink(arq); rsem = salva_carrega(arq, &B, NULL);
        rest = jogo_hash(&B) == h0;
        confere(rcor == SALVA_ESTRAGADO && rcort == SALVA_ESTRAGADO && rver == SALVA_OUTRA_VERSAO && rsem == SALVA_SEM_ARQUIVO && rest,
                "arquivos com defeito recusados sem tocar na partida: trocado '%s', cortado '%s', versão '%s', ausente '%s'",
                salva_erro(rcor), salva_erro(rcort), salva_erro(rver), salva_erro(rsem));
        /* vagas: perfil (padrão 3, limitado a 1–9); nome do arquivo de cada vaga dentro da pasta do perfil */
        setenv("IMPERIOS_PERFIL", dir, 1);
        Perfil pv; perfil_carrega(&pv); int v0 = pv.vagas;
        pv.vagas = 12; perfil_grava(&pv); Perfil pv2; perfil_carrega(&pv2);
        char a0[300], a3[300]; salva_arquivo(0, a0, sizeof a0); salva_arquivo(3, a3, sizeof a3);
        confere(v0 == 3 && pv2.vagas == 9 && strstr(a0, dir) && strstr(a0, "salva-0.bimp") && strstr(a3, "salva-3.bimp"),
                "vagas: padrão %d, pedido 12 → %d; autossalvamento em salva-0, manuais em salva-1..N", v0, pv2.vagas);
        snprintf(tmp, sizeof tmp, "%s/perfil", dir); unlink(tmp); rmdir(dir);
        unsetenv("IMPERIOS_PERFIL");
    }

    /* 7. carga: 100 unidades lutando */
    jogo_novo(&H, 7, CIV_ATENAS, CIV_ROMA);
    jogo_exercito(&H, 50);
    int nun = 0; for (int k = 0; k < H.nent; k++) if (H.e[k].vivo && ent_eh_unidade(&H.e[k])) nun++;
    for (int k = 0; k < H.nent; k++) if (H.e[k].vivo && ent_eh_unidade(&H.e[k]) && H.e[k].tipo != T_ALDEA) {
        int alvo2 = acha(&H, T_CENTRO, 1 - H.e[k].dono, 0);
        if (alvo2 != NADA) cmd(&H, C_AMOVER, H.e[k].dono, k, NADA, H.e[alvo2].x, H.e[alvo2].y, 0);
    }
    t0 = agora(); pior = 0;
    for (int n = 0; n < 1200; n++) { double a = agora(); jogo_passo(&H); double d = agora() - a; if (d > pior) pior = d; }
    tg = agora() - t0;
    confere(tg * 1000 / 1200 < 10.0 && pior < 0.080, "%d unidades lutando: %.2f ms/passo, pior %.1f ms (%d baixas)", nun, tg * 1000 / 1200, pior * 1000,
            H.jog[0].matou + H.jog[1].matou);
    /* 8. pontos e ranking local (arquivo numa pasta temporária) */
    {
        Jogo *P = &H;
        jogo_novo(P, 11, CIV_ATENAS, CIV_ROMA); P->ia_ligada[0] = P->ia_ligada[1] = 1;
        for (int n = 0; n < 3000; n++) jogo_passo(P);
        int p0 = jogo_pontos(P, 0);
        P->vencedor = 0;
        int pv = jogo_pontos(P, 0);
        /* vitória vazia: a mesma partida com o jogador sem ter feito nada, vencida aos 3 s (o --teste-vitoria) */
        static Jogo V; V = *P;
        memset(V.jog[0].coletado, 0, sizeof V.jog[0].coletado);
        V.jog[0].matou = V.jog[0].treinou = V.jog[0].construiu = 0; V.jog[0].era = 1; V.passo = 30; V.vencedor = 0;
        int pvazia = jogo_pontos(&V, 0);
        V.passo = 18000 + 10; int ptarde = jogo_pontos(&V, 0);
        confere(p0 > 0 && pv >= p0 + 200 && pv <= p0 + 500, "pontos: %d em 5 min de jogo; vencida %d (+200 da vitória, rapidez ≤ 300)", p0, pv);
        confere(pvazia <= 250 && pv >= 2 * pvazia && p0 > pvazia && ptarde == 200,
                "vitória vazia aos 3 s vale %d: menos que a partida real vencida (%d) e até que a perdida (%d); sem rapidez depois de 30 min", pvazia, pv, p0);
        char dir[] = "/tmp/imperios-teste-rankXXXXXX";
        if (!mkdtemp(dir)) snprintf(dir, sizeof dir, "/tmp");
        char arq[200]; snprintf(arq, sizeof arq, "%s/ranking", dir);
        static Partida v[RANK_MAX + 5]; int n = 0;
        for (int k = 0; k < RANK_MAX + 20; k++) {   /* 20 a mais que o arquivo guarda: ficam só as melhores */
            Partida q; memset(&q, 0, sizeof q);
            ranking_novo_id(q.id); snprintf(q.data, sizeof q.data, "2026-12-20T10:%02d", k % 60);
            ranking_nome_limpo(q.nome, k == 7 ? "  José da Conceição\tÁvila  " : k % 2 ? "Ana" : "Maria");
            q.civ = k % 2; q.dif = k % 3; q.vitoria = k % 3 != 0; q.tempo_s = 600 + 7 * k; q.pontos = 1000 + (k * 37) % 500;
            if (k == 7) q.pontos = 5000;
            snprintf(q.aparelho, sizeof q.aparelho, "0123456789abcdef");
            n = ranking_insere(v, n, RANK_MAX, &q);
        }
        int ordem_ok = 1;
        for (int k = 1; k < n; k++) if (v[k - 1].pontos < v[k].pontos || (v[k - 1].pontos == v[k].pontos && v[k - 1].vitoria < v[k].vitoria)) ordem_ok = 0;
        confere(n == RANK_MAX && ordem_ok && v[0].pontos == 5000, "ranking: %d partidas → guarda %d, ordenado (pontos, depois vitória), 1º com %d pontos", RANK_MAX + 20, n, v[0].pontos);
        confere(!strcmp(v[0].nome, "José da Conceição Ávila"), "nome com acentos limpo (sem tab nem espaços nas pontas): '%s'", v[0].nome);
        int gr = ranking_grava(arq, v, n);
        static Partida w[RANK_MAX + 5];
        int m = ranking_carrega(arq, w, RANK_MAX + 5);
        int igual = m == n;
        for (int k = 0; igual && k < n; k++) igual = !strcmp(v[k].id, w[k].id) && !strcmp(v[k].nome, w[k].nome) && v[k].pontos == w[k].pontos && v[k].civ == w[k].civ && v[k].vitoria == w[k].vitoria && v[k].tempo_s == w[k].tempo_s && v[k].dif == w[k].dif;
        char tmp[220]; snprintf(tmp, sizeof tmp, "%s.novo", arq);
        confere(gr == 0 && igual && access(tmp, F_OK) != 0, "ranking grava (atômico, sem sobra .novo) e relê igual, com a dificuldade: %d de %d", m, n);
        FILE *a = fopen(arq, "a");   /* linhas estragadas no fim do arquivo são ignoradas */
        if (a) { fputs("lixo sem tabs\n0123\tcurta\n", a); fclose(a); }
        m = ranking_carrega(arq, w, RANK_MAX + 5);
        int idx[10];
        int na = ranking_filtra(w, m, CIV_ATENAS, idx, 10), so_atenas = 1;
        for (int k = 0; k < na; k++) if (w[idx[k]].civ != CIV_ATENAS) so_atenas = 0;
        int nr = ranking_filtra(w, m, CIV_ROMA, idx, 10);
        confere(m == n && na == 10 && nr == 10 && so_atenas, "ranking: ignora linhas estragadas (%d), top 10 por civilização (Atenas %d, Roma %d)", m, na, nr);
        setenv("IMPERIOS_PERFIL", dir, 1);
        Perfil pf; int tinha = perfil_carrega(&pf);
        ranking_nome_limpo(pf.nome, "Conceição Ñandú"); pf.abertura = 0;
        int pg = perfil_grava(&pf);
        Perfil pf2; int tem = perfil_carrega(&pf2);
        confere(!tinha && pg == 0 && tem && !strcmp(pf2.nome, "Conceição Ñandú") && pf2.abertura == 0 && !strcmp(pf.aparelho, pf2.aparelho),
                "perfil: 1ª vez sem nome; grava e relê '%s', abertura %d, aparelho %s", pf2.nome, pf2.abertura, pf2.aparelho);
        unlink(arq); snprintf(tmp, sizeof tmp, "%s/perfil", dir); unlink(tmp); rmdir(dir);
    }
    /* 6e. cenários (F3.4): arquivos válidos, recusa de inválidos, vitória/derrota forçadas, roteiro da IA, salvar, ranking */
    {
        static const char *DIRS[] = {NULL, "dados", "../dados", "/usr/share/brisa-imperios/dados"};
        char dc[400] = ""; static CenarioDef cd[CEN_MAX];
        int ncd = 0;
        for (int q = 0; q < 4 && !ncd; q++) {
            const char *b = q ? DIRS[q] : getenv("IMPERIOS_DADOS");
            if (!b) continue;
            snprintf(dc, sizeof dc, "%s/cenarios", b);
            ncd = cenario_lista(dc, cd, CEN_MAX);
        }
        confere(ncd == 3 && !strcmp(cd[0].id, "defender") && !strcmp(cd[1].id, "acampamento") && !strcmp(cd[2].id, "era"),
                "cenários: %d válidos em %s, na ordem do menu (%s, %s, %s)", ncd, dc, ncd > 0 ? cd[0].id : "-", ncd > 1 ? cd[1].id : "-", ncd > 2 ? cd[2].id : "-");
        static const struct { const char *txt, *motivo; } RUINS[] = {
            {"nome A\nobjetivo B\ntipo voar\nprazo 60\n", "tipo"},
            {"nome A\nobjetivo B\ntipo era\nprazo 5\n", "prazo"},
            {"nome A\nobjetivo B\ntipo era\n", "prazo"},
            {"nome A\ntipo era\nprazo 60\n", "objetivo"},
            {"nome A\nobjetivo B\ntipo destruir\nprazo 60\n", "alvo"},
            {"nome A\nobjetivo B\ntipo era\nprazo 60\ncor azul\n", "desconhecida"},
            {"nome A\nobjetivo B\ntipo era\nprazo 60\npoe dragao 0 1 1\n", "poe"},
            {"nome A\nobjetivo B\ntipo era\nprazo 60\nrecursos 1 2 3\n", "recursos"},
            {"nome A\nobjetivo B\ntipo defender\nprazo 60\n", "onda"},
        };
        int recusou = 0; char erro[160], quais[400] = "";
        for (unsigned q = 0; q < sizeof RUINS / sizeof *RUINS; q++) {
            CenarioDef x;
            int r = cenario_le_texto(RUINS[q].txt, "ruim", &x, erro, sizeof erro);
            if (r && strstr(erro, RUINS[q].motivo)) recusou++;
            else snprintf(quais + strlen(quais), sizeof quais - strlen(quais), " [%u: %s]", q, r ? erro : "aceitou");
        }
        { CenarioDef x; if (cenario_le_texto("nome A\nobjetivo B\ntipo era\nprazo 60\n", "../x", &x, erro, sizeof erro)) recusou++; else strcat(quais, " [id]"); }
        confere(recusou == (int)(sizeof RUINS / sizeof *RUINS) + 1, "cenário inválido é recusado com o motivo (%d de %d)%s", recusou, (int)(sizeof RUINS / sizeof *RUINS) + 1, quais);
        static Jogo C, D;
        for (int q = 0; q < ncd; q++) {
            const CenarioDef *d = &cd[q];
            cenario_monta(&C, d);
            cenario_monta(&D, d);
            int det = jogo_hash(&C) == jogo_hash(&D);
            int centro_v = conta(&C, T_CENTRO, 1), torre_a = conta(&C, T_TORRE, 0);
            int ok_monta = det && C.cen.tipo == d->tipo && !strcmp(C.cen.id, d->id) && C.vencedor < 0 && C.jog[0].civ == d->civ;
            if (d->tipo == CEN_DESTRUIR) ok_monta = ok_monta && centro_v == 0 && C.cen.alvo >= 0 && C.e[C.cen.alvo].tipo == T_QUARTEL && C.e[C.cen.alvo].dono == 1 && !C.ia_ligada[1];
            if (d->tipo == CEN_DEFENDER) ok_monta = ok_monta && torre_a == 1 && C.ia_ligada[1];
            if (d->tipo == CEN_ERA) ok_monta = ok_monta && C.jog[0].recursos[R_MADEIRA] == 1000 && C.jog[0].recursos[R_PEDRA] == 0;
            confere(ok_monta, "cenário %s montado (determinístico %d, centro vermelho %d, torre azul %d, IA vermelha %d nível %d)", d->id, det, centro_v, torre_a, C.ia_ligada[1], C.ia_nivel[1]);
            /* vitória forçada */
            D = C;
            if (d->tipo == CEN_DEFENDER) D.passo = D.cen.prazo - 1;
            if (d->tipo == CEN_DESTRUIR) ent_tira(&D, &D.e[D.cen.alvo]);
            if (d->tipo == CEN_ERA) D.jog[0].era = 2;
            jogo_passo(&D);
            int vit = D.vencedor;
            /* derrota forçada: prazo (destruir/era) ou o centro azul cai (defender) */
            D = C;
            if (d->tipo == CEN_DEFENDER) { int k = acha(&D, T_CENTRO, 0, 0); if (k != NADA) ent_tira(&D, &D.e[k]); }
            else D.passo = D.cen.prazo - 1;
            jogo_passo(&D);
            confere(vit == JOG_AZUL && D.vencedor == JOG_VERMELHO, "cenário %s: vitória forçada (%d) e derrota forçada (%d)", d->id, vit, D.vencedor);
            if (d->tipo == CEN_DEFENDER) {   /* as ondas do roteiro nascem e marcham */
                D = C; int v0 = 0;
                for (int k = 0; k < D.nent; k++) if (D.e[k].vivo && D.e[k].dono == 1 && ent_eh_unidade(&D.e[k])) v0++;
                while (D.passo <= D.cen.onda_ini + 5 && D.vencedor < 0) jogo_passo(&D);
                int v1 = 0, amover = 0;
                for (int k = 0; k < D.nent; k++) if (D.e[k].vivo && D.e[k].dono == 1 && ent_eh_unidade(&D.e[k])) { v1++; if (D.e[k].ordem == O_AMOVER) amover++; }
                confere(D.cen.ondas == 1 && amover >= D.cen.onda_n, "cenário defender: 1ª onda aos %u s com %d soldados em ataque (unidades vermelhas %d → %d)", D.cen.onda_ini / 10, amover, v0, v1);
            }
            /* roteiro: a IA (difícil) jogando de azul cumpre o objetivo; parado, o azul não cumpre */
            D = C; D.ia_ligada[0] = 1; D.ia_nivel[0] = NIVEL_DIFICIL;
            uint32_t lim = (C.cen.prazo ? C.cen.prazo : 18000) + 20;
            while (D.vencedor < 0 && D.passo < lim) jogo_passo(&D);
            int ia_venceu = D.vencedor == JOG_AZUL; uint32_t t_ia = D.passo / 10;
            D = C;
            while (D.vencedor < 0 && D.passo < lim) jogo_passo(&D);
            confere(ia_venceu && D.vencedor == JOG_VERMELHO, "cenário %s: a IA de azul cumpre o objetivo em %u:%02u (%s); parado, o azul perde em %u:%02u",
                    d->id, t_ia / 60, t_ia % 60, ia_venceu ? "vitória" : "não venceu", D.passo / 600, D.passo / 10 % 60);
        }
        /* salvar e carregar com cenário (v3) e partida da versão anterior (v2, sem cenário) */
        if (ncd) {
            char dir[] = "/tmp/imperios-teste-cenXXXXXX";
            if (mkdtemp(dir)) {
                char a3[200], a2[200]; snprintf(a3, sizeof a3, "%s/v3.bimp", dir); snprintf(a2, sizeof a2, "%s/v2.bimp", dir);
                cenario_monta(&C, &cd[1]);
                for (int k = 0; k < 300; k++) jogo_passo(&C);
                SalvaInfo si; memset(&si, 0, sizeof si); snprintf(si.nome, sizeof si.nome, "Teste"); snprintf(si.cen, sizeof si.cen, "%s", C.cen.id);
                int g3 = salva_grava(a3, &C, &si);
                SalvaInfo li; int c3 = salva_carrega(a3, &D, &li);
                int ok3 = g3 == SALVA_OK && c3 == SALVA_OK && jogo_hash(&D) == jogo_hash(&C) && !memcmp(&D.cen, &C.cen, sizeof C.cen) && !strcmp(li.cen, C.cen.id);
                for (int k = 0; k < 100; k++) { jogo_passo(&C); jogo_passo(&D); }
                ok3 = ok3 && jogo_hash(&D) == jogo_hash(&C);
                jogo_novo(&C, 99, 0, 1); C.ia_ligada[1] = 1;
                for (int k = 0; k < 200; k++) jogo_passo(&C);
                memset(&si, 0, sizeof si); snprintf(si.nome, sizeof si.nome, "Antigo"); si.passo = C.passo;
                int g2 = salva_grava_v2(a2, &C, &si);
                memset(&D, 0x5a, sizeof D);
                int c2 = salva_carrega(a2, &D, &li), i2 = salva_info(a2, &li);
                int ok2 = g2 == SALVA_OK && c2 == SALVA_OK && i2 == SALVA_OK && D.cen.tipo == 0 && D.cen.id[0] == 0 && jogo_hash(&D) == jogo_hash(&C)
                          && !strcmp(li.nome, "Antigo") && li.passo == C.passo && !li.cen[0];
                confere(ok3 && ok2, "salvar: cenário (v3) volta igual e segue igual; partida da versão anterior (v2) carrega como partida livre (v3 %d/%d, v2 %d/%d/%d)",
                        g3, c3, g2, c2, i2);
                unlink(a3); unlink(a2); rmdir(dir);
            }
        }
        /* ranking: a coluna do cenário vai e volta; partidas livres e cenários separados */
        {
            char dir[] = "/tmp/imperios-teste-rkcXXXXXX";
            if (mkdtemp(dir)) {
                char arq[200]; snprintf(arq, sizeof arq, "%s/ranking", dir);
                static Partida v[12]; int n = 0;
                for (int k = 0; k < 9; k++) {
                    Partida q; memset(&q, 0, sizeof q);
                    ranking_novo_id(q.id); snprintf(q.data, sizeof q.data, "2026-12-21T10:%02d", k);
                    snprintf(q.nome, sizeof q.nome, "J%d", k); q.civ = k % 2; q.vitoria = 1; q.tempo_s = 300 + k; q.pontos = 500 + k;
                    snprintf(q.aparelho, sizeof q.aparelho, "0123456789abcdef");
                    if (k % 3 == 1) snprintf(q.cenario, sizeof q.cenario, "defender");
                    if (k % 3 == 2) snprintf(q.cenario, sizeof q.cenario, "era");
                    n = ranking_insere(v, n, 12, &q);
                }
                int gr = ranking_grava(arq, v, n);
                FILE *a = fopen(arq, "a");   /* linha antiga (9 colunas) e cenário com caractere proibido */
                if (a) { fputs("00112233445566aa\t2026-12-01T09:00\tVelho\tatenas\tnormal\tvitoria\t500\t400\tffffffffffffffff\n"
                              "00112233445566bb\t2026-12-01T09:00\tRuim\tatenas\tnormal\tvitoria\t500\t400\tffffffffffffffff\t../x\n", a); fclose(a); }
                static Partida w[16]; int m = ranking_carrega(arq, w, 16);
                int idx[16];
                int livres = ranking_filtra(w, m, -1, idx, 16), def = ranking_filtra_cen(w, m, "defender", idx, 16), era = ranking_filtra_cen(w, m, "era", idx, 16);
                confere(gr == 0 && m == 11 && livres == 5 && def == 3 && era == 3, "ranking por cenário: %d partidas lidas (com uma de 9 colunas), livres %d, defender %d, era %d", m, livres, def, era);
                unlink(arq); rmdir(dir);
            }
        }
    }
    fprintf(f, "== %d OK, %d falhas (%.1f%%)\n", oks, falhas, 100.0 * oks / (oks + falhas));
    return falhas ? 1 : 0;
}

#ifdef TESTE_SOZINHO
int main(void) { return teste_roda(stdout); }
#endif

/* sim.c — simulação determinística (Fase 2): 4 recursos, 2 eras, 6 unidades, 8 prédios, 2 civilizações.
 * Só inteiros; a ordem das entidades e o RNG do estado garantem o mesmo resultado em qualquer máquina.
 * Dano com resolução simultânea (acumula no passo e aplica no fim): quem é processado primeiro não leva vantagem. */
#include "jogo.h"
#include <string.h>
#include <stdlib.h>

#define MAD (1 << R_MADEIRA)
#define COM (1 << R_COMIDA)
#define PED (1 << R_PEDRA)
#define MET (1 << R_METAL)
#define TL  256                 /* um ladrilho em 1/256 */

/* nome hp tam vel | atq rec alcance dano | custo{mad,com,ped,met} tempo | pop casa | recurso rtipo | visão era produz depósito */
#define ALDEA_   {"aldea",          50, 0, 26,   3, 15,  300, DANO_CORTE,     {0, 50, 0, 0},     100, 1, 0,  0, 0,  6, 1, T_CENTRO, 0}
#define ESCAR_   {"escaramucador",  60, 0, 26,   7, 13, 5*TL, DANO_DISTANCIA, {50, 50, 0, 0},    100, 1, 0,  0, 0,  9, 1, T_QUARTEL, 0}
#define CAVAL_   {"cavaleiro",     120, 0, 40,   8, 12, 5*TL, DANO_DISTANCIA, {40, 100, 0, 40},  150, 1, 0,  0, 0, 10, 2, T_QUARTEL, 0}
#define ARIETE_  {"ariete",        300, 0, 14,  60, 25,  330, DANO_CERCO,     {200, 0, 0, 100},  250, 1, 0,  0, 0,  4, 2, T_QUARTEL, 0}
#define PREDIOS_ \
    [T_CENTRO]  = {"centro",  2000, 3, 0, 5, 20, 7*TL, DANO_DISTANCIA, {500, 0, 300, 200}, 600, 0, 10, 0, 0, 8, 1, 0, MAD | COM | PED | MET}, \
    [T_CASA]    = {"casa",     500, 2, 0, 0,  0,    0, 0,              {50, 0, 0, 0},      150, 0, 5,  0, 0, 3, 1, 0, 0}, \
    [T_ARMAZEM] = {"armazem",  800, 2, 0, 0,  0,    0, 0,              {100, 0, 0, 0},     150, 0, 0,  0, 0, 4, 1, 0, MAD | PED | MET}, \
    [T_CELEIRO] = {"celeiro",  800, 2, 0, 0,  0,    0, 0,              {100, 0, 0, 0},     150, 0, 0,  0, 0, 4, 1, 0, COM}, \
    [T_FAZENDA] = {"fazenda",  400, 3, 0, 0,  0,    0, 0,              {100, 0, 0, 0},     150, 0, 0,  30000, R_COMIDA, 2, 1, 0, 0}, \
    [T_QUARTEL] = {"quartel", 1500, 3, 0, 0,  0,    0, 0,              {200, 0, 100, 0},   300, 0, 0,  0, 0, 6, 1, 0, 0}, \
    [T_TORRE]   = {"torre",   1000, 1, 0, 6, 15, 7*TL, DANO_DISTANCIA, {100, 0, 100, 0},   200, 0, 0,  0, 0, 9, 1, 0, 0}, \
    [T_TEMPLO]  = {"templo",  1500, 3, 0, 0,  0,    0, 0,              {0, 0, 300, 100},   400, 0, 0,  0, 0, 6, 2, 0, 0}, \
    [T_ARVORE]  = {"arvore",     1, 1, 0, 0,  0,    0, 0,              {0, 0, 0, 0},         0, 0, 0,  1500, R_MADEIRA, 0, 1, 0, 0}, \
    [T_ARBUSTO] = {"arbusto",    1, 1, 0, 0,  0,    0, 0,              {0, 0, 0, 0},         0, 0, 0,  1000, R_COMIDA, 0, 1, 0, 0}, \
    [T_PEDRA]   = {"pedra",      1, 2, 0, 0,  0,    0, 0,              {0, 0, 0, 0},         0, 0, 0,  15000, R_PEDRA, 0, 1, 0, 0}, \
    [T_METAL]   = {"metal",      1, 2, 0, 0,  0,    0, 0,              {0, 0, 0, 0},         0, 0, 0,  15000, R_METAL, 0, 1, 0, 0},

const TipoInfo TIPOS_CIV[CIV_N][T_N] = {
    [CIV_ATENAS] = {
        [T_ALDEA] = ALDEA_,
        [T_INF]    = {"hoplita",   120, 0, 22, 9, 10,  320, DANO_LANCA,     {40, 50, 0, 0},   120, 1, 0, 0, 0,  8, 1, T_QUARTEL, 0},
        [T_ESCAR] = ESCAR_,
        [T_QUARTA] = {"arqueiro",   60, 0, 24, 6, 10, 7*TL, DANO_DISTANCIA, {60, 50, 0, 0},   120, 1, 0, 0, 0, 10, 2, T_QUARTEL, 0},
        [T_CAVAL] = CAVAL_,
        [T_ARIETE] = ARIETE_,
        PREDIOS_
    },
    [CIV_ROMA] = {
        [T_ALDEA] = ALDEA_,
        [T_INF]    = {"legionario", 120, 0, 22, 9, 10, 320, DANO_CORTE,     {30, 50, 0, 20},  120, 1, 0, 0, 0,  8, 1, T_QUARTEL, 0},
        [T_ESCAR] = ESCAR_,
        [T_QUARTA] = {"triario",    140, 0, 20, 9, 10,  340, DANO_LANCA,     {40, 60, 0, 40},  140, 1, 0, 0, 0,  8, 2, T_QUARTEL, 0},
        [T_CAVAL] = CAVAL_,
        [T_ARIETE] = ARIETE_,
        PREDIOS_
    },
};
const char *NOME_CIV[CIV_N] = {"atenas", "roma"};

static const int CUSTO_ERA[R_N] = {300, 500, 0, 100};
int custo_era(int r) { return CUSTO_ERA[r]; }

#define CARGA_MAX 100        /* 10 unidades, em décimos */
#define POP_TETO  75
#define ALC_TOQUE 260        /* alcance para construir e entregar (lado ou quina do ladrilho vizinho) */
#define ALC_COLETA 190       /* coletar só colada no recurso: centro do ladrilho vizinho está a 128 (lado) ou 181 (quina);
                                o ladrilho seguinte já começa a 256 (teste de uso, 21/12: coletavam longe) */

const TipoInfo *TJ(const Jogo *g, int jog, int tipo) { return &TIPOS_CIV[jog < MAX_JOG ? g->jog[jog].civ : 0][tipo]; }
const TipoInfo *TI(const Jogo *g, const Ent *e) { return TJ(g, e->dono, e->tipo); }
#define TB(t) (TIPOS_CIV[0][t])      /* atributos que não mudam entre civilizações (tamanho, recurso) */

int ent_eh_unidade(const Ent *e) { return e->tipo < T_UNID_N; }
int ent_eh_predio(int t) { return t >= T_PRED_0 && t <= T_PRED_N; }
int ent_eh_recurso(int t) { return t >= T_ARVORE; }
int ent_pronto(const Ent *e) { return !ent_eh_predio(e->tipo) || e->obra >= TB(e->tipo).tempo; }
static int coletavel(const Ent *t, int dono)
{
    return ent_eh_recurso(t->tipo) || (t->tipo == T_FAZENDA && t->dono == dono && ent_pronto(t));
}

int pode_pagar(const Jogo *g, int jog, int tipo)
{
    const TipoInfo *T = TJ(g, jog, tipo);
    if (T->era > g->jog[jog].era) return 0;
    for (int r = 0; r < R_N; r++) if (g->jog[jog].recursos[r] < T->custo[r] * 10) return 0;
    return 1;
}
static void paga(Jogo *g, int jog, const int *custo) { for (int r = 0; r < R_N; r++) g->jog[jog].recursos[r] -= custo[r] * 10; }

int dist2(const Ent *a, const Ent *b)
{
    int dx = (a->x - b->x) / 4, dy = (a->y - b->y) / 4;
    return dx * dx + dy * dy;
}

int ent_alcanca(const Jogo *g, const Ent *u, const Ent *t, int alcance)
{
    (void)g;
    int tam = TB(t->tipo).tam;
    if (!tam) {
        long long dx = u->x - t->x, dy = u->y - t->y;
        return dx * dx + dy * dy <= (long long)alcance * alcance;
    }
    int x0 = (t->x / SUB - tam / 2) * SUB, y0 = (t->y / SUB - tam / 2) * SUB;
    int x1 = x0 + tam * SUB, y1 = y0 + tam * SUB;
    int cx = u->x < x0 ? x0 : (u->x > x1 ? x1 : u->x);
    int cy = u->y < y0 ? y0 : (u->y > y1 ? y1 : u->y);
    long long dx = u->x - cx, dy = u->y - cy;
    return dx * dx + dy * dy <= (long long)alcance * alcance;
}

int ent_cria(Jogo *g, int tipo, int dono, int32_t x, int32_t y)
{
    int k;
    for (k = 0; k < g->nent && g->e[k].vivo; k++) ;
    if (k >= MAX_ENT) return NADA;
    if (k == g->nent) g->nent++;
    Ent *e = &g->e[k];
    memset(e, 0, sizeof *e);
    e->vivo = 1; e->tipo = tipo; e->dono = dono; e->x = x; e->y = y;
    e->civ = dono < MAX_JOG ? g->jog[dono].civ : 0;
    e->hp = TJ(g, dono, tipo)->hp; e->alvo = NADA; e->ultimo_rec = NADA; e->atacante = NADA;
    e->recurso = TB(tipo).recurso; e->dir = 2; e->t_estado = g->passo;
    e->obra = TB(tipo).tempo;
    int t = TB(tipo).tam;
    if (t) {
        int i0 = x / SUB - t / 2, j0 = y / SUB - t / 2;
        for (int j = j0; j < j0 + t; j++)
            for (int i = i0; i < i0 + t; i++)
                if (i >= 0 && j >= 0 && i < MAPA && j < MAPA) g->ocup[j * MAPA + i] = k;
    }
    return k;
}

void ent_tira(Jogo *g, Ent *e);
static void ent_remove(Jogo *g, Ent *e) { ent_tira(g, e); }
void ent_tira(Jogo *g, Ent *e)
{
    int t = TB(e->tipo).tam, k = ent_idx(g, e);
    if (t) {
        int i0 = e->x / SUB - t / 2, j0 = e->y / SUB - t / 2;
        for (int j = j0; j < j0 + t; j++)
            for (int i = i0; i < i0 + t; i++)
                if (i >= 0 && j >= 0 && i < MAPA && j < MAPA && g->ocup[j * MAPA + i] == k) g->ocup[j * MAPA + i] = NADA;
    }
    e->vivo = 0;
}

static void centro_predio(int t, int i, int j, int32_t *x, int32_t *y)
{
    *x = (i + t / 2) * SUB + (t % 2 ? SUB / 2 : 0);
    *y = (j + t / 2) * SUB + (t % 2 ? SUB / 2 : 0);
}

static int acha_livre_perto(const Jogo *g, int ci, int cj, int *oi, int *oj)
{
    for (int r = 0; r < 12; r++)
        for (int j = cj - r; j <= cj + r; j++)
            for (int i = ci - r; i <= ci + r; i++) {
                if (abs(i - ci) != r && abs(j - cj) != r) continue;
                if (mapa_livre(g, i, j)) { *oi = i; *oj = j; return 1; }
            }
    return 0;
}

static void muda_estado(Jogo *g, Ent *e, int est)
{
    if (e->estado != est) { e->estado = est; e->t_estado = g->passo; }
}

static int octante(int a, int b)
{
    int aa = abs(a), bb = abs(b);
    if (aa * 256 > bb * 618) return a >= 0 ? 0 : 4;
    if (bb * 256 > aa * 618) return b >= 0 ? 2 : 6;
    if (a > 0) return b > 0 ? 1 : 7;
    return b > 0 ? 3 : 5;
}
/* folha de sprites: d = 0 olha para cima-direita na tela e gira no sentido horário (renderiza.py: 180 − 45·d) */
static int direcao(int dx, int dy) { return (2 - octante(dx, -dy) + 8) % 8; }
static void vira_para(Ent *u, const Ent *t) { if (t->x != u->x || t->y != u->y) u->dir = direcao(t->x - u->x, t->y - u->y); }

static void ordena_mover(Jogo *g, Ent *u, int32_t x, int32_t y)
{
    if (x < 0) x = 0;
    if (y < 0) y = 0;
    if (x >= MAPA * SUB) x = MAPA * SUB - 1;
    if (y >= MAPA * SUB) y = MAPA * SUB - 1;
    u->tx = x; u->ty = y;
    caminho_acha(g, u, x / SUB, y / SUB, NADA);
    if (!mapa_livre(g, x / SUB, y / SUB) && u->ncam) {
        int k = u->cam[0];
        u->tx = (k % MAPA) * SUB + SUB / 2; u->ty = (k / MAPA) * SUB + SUB / 2;
    }
    u->repath = 5;
}

static void vai_ate(Jogo *g, Ent *u, Ent *t)
{
    caminho_acha(g, u, t->x / SUB, t->y / SUB, ent_idx(g, t));
    if (u->ncam) { int k = u->cam[0]; u->tx = (k % MAPA) * SUB + SUB / 2; u->ty = (k / MAPA) * SUB + SUB / 2; }
    else { u->tx = (u->x / SUB) * SUB + SUB / 2; u->ty = (u->y / SUB) * SUB + SUB / 2; }
    u->repath = 10;
}

static int raiz(long long r)
{
    if (r <= 0) return 0;
    int s = 0; while ((1LL << (2 * s)) < r) s++;
    long long d = 1LL << s;
    for (int it = 0; it < 6; it++) d = (d + r / d) / 2;
    return (int)d;
}

/* anda um passo; devolve 1 quando chegou ao destino */
static int anda(Jogo *g, Ent *u)
{
    int v = TI(g, u)->vel;
    int32_t wx, wy;
    if (!u->ncam && (u->x / SUB != u->tx / SUB || u->y / SUB != u->ty / SUB) && --u->repath <= 0) {   /* sem caminho (adiado) */
        caminho_acha(g, u, u->tx / SUB, u->ty / SUB, NADA);
        if (u->ncam || g->nos_passo < ORC_NOS) u->repath = 10;
    }
    if (u->ncam && g->ocup[u->cam[u->ncam - 1]] != NADA) {   /* prédio novo no caminho: recalcula */
        int alvo = u->alvo >= 0 && u->alvo < g->nent && g->e[u->alvo].vivo ? u->alvo : NADA;
        caminho_acha(g, u, (alvo != NADA ? g->e[alvo].x : u->tx) / SUB, (alvo != NADA ? g->e[alvo].y : u->ty) / SUB, alvo);
        if (u->ncam && g->ocup[u->cam[u->ncam - 1]] != NADA) u->ncam = 0;
        if (!u->ncam) return 1;
    }
    if (u->ncam) {
        int k = u->cam[u->ncam - 1]; wx = (k % MAPA) * SUB + SUB / 2; wy = (k / MAPA) * SUB + SUB / 2;
        if (u->ncam == 1 && u->tx / SUB == k % MAPA && u->ty / SUB == k / MAPA) { wx = u->tx; wy = u->ty; }
    } else { wx = u->tx; wy = u->ty; }
    int dx = wx - u->x, dy = wy - u->y;
    long long d2 = (long long)dx * dx + (long long)dy * dy;
    if (d2 <= (long long)v * v) {
        u->x = wx; u->y = wy;
        if (u->ncam) u->ncam--;
        if (!u->ncam && u->x == u->tx && u->y == u->ty) return 1;
        if (!u->ncam && (u->x != u->tx || u->y != u->ty)) {
            if (--u->repath <= 0) caminho_acha(g, u, u->tx / SUB, u->ty / SUB, NADA), u->repath = 5;
            if (!u->ncam && !mapa_livre(g, u->tx / SUB, u->ty / SUB)) return 1;
            if (!u->ncam) { u->tx = u->x; u->ty = u->y; return 1; }
        }
        return 0;
    }
    int d = raiz(d2);
    if (d <= 0) d = 1;
    int32_t nx = u->x + (int)((long long)dx * v / d), ny = u->y + (int)((long long)dy * v / d);
    u->dir = direcao(dx, dy);
    if ((nx / SUB != u->x / SUB || ny / SUB != u->y / SUB) && !mapa_livre(g, nx / SUB, ny / SUB)) {
        /* ia entrar num ladrilho ocupado (prédio novo, quina): fica e recalcula o caminho */
        u->ncam = 0; if (u->repath > 2) u->repath = 2;
        return 0;
    }
    u->x = nx; u->y = ny;
    return 0;
}

int deposito_mais_perto(Jogo *g, const Ent *u, int rtipo)
{
    int melhor = NADA, md = 0x7fffffff;
    for (int k = 0; k < g->nent; k++) {
        const Ent *e = &g->e[k];
        if (!e->vivo || e->dono != u->dono || !ent_eh_predio(e->tipo) || !ent_pronto(e)) continue;
        if (!(TB(e->tipo).deposito & (1 << rtipo))) continue;
        int d = dist2(u, e);
        if (d < md) { md = d; melhor = k; }
    }
    return melhor;
}

/* recurso com ao menos um ladrilho livre em volta (árvore no miolo da mata não serve: a aldeã nunca chegaria ao lado) */
static int acessivel(const Jogo *g, const Ent *t)
{
    int tam = TB(t->tipo).tam;
    if (!tam) return 1;
    int i0 = t->x / SUB - tam / 2, j0 = t->y / SUB - tam / 2;
    for (int j = j0 - 1; j <= j0 + tam; j++)
        for (int i = i0 - 1; i <= i0 + tam; i++)
            if ((i < i0 || i >= i0 + tam || j < j0 || j >= j0 + tam) && mapa_livre(g, i, j)) return 1;
    return 0;
}

static int recurso_perto_exceto(Jogo *g, const Ent *u, int rtipo, int raio, int exceto)
{
    int melhor = NADA, md = raio * raio * 64 * 64;
    for (int k = 0; k < g->nent; k++) {
        const Ent *e = &g->e[k];
        if (k == exceto || !e->vivo || !coletavel(e, u->dono) || TB(e->tipo).rtipo != rtipo || !acessivel(g, e)) continue;
        int d = dist2(u, e);
        if (d < md) { md = d; melhor = k; }
    }
    return melhor;
}
static int recurso_perto(Jogo *g, const Ent *u, int rtipo, int raio) { return recurso_perto_exceto(g, u, rtipo, raio, NADA); }

/* qualquer recurso perto (madeira/comida primeiro) — para "voltar ao trabalho" */
static int qualquer_recurso(Jogo *g, const Ent *u, int raio)
{
    int melhor = NADA, md = raio * raio * 64 * 64;
    for (int k = 0; k < g->nent; k++) {
        const Ent *e = &g->e[k];
        if (!e->vivo || !coletavel(e, u->dono) || !acessivel(g, e)) continue;
        int d = dist2(u, e);
        if (d < md) { md = d; melhor = k; }
    }
    return melhor;
}

static int pode_atacar(const Ent *u, const Ent *t)
{
    if (u->tipo == T_ARIETE) return ent_eh_predio(t->tipo);
    return 1;
}

static int inimigo_perto(Jogo *g, const Ent *u, int raio)
{
    int melhor = NADA, md = raio * raio * 64 * 64;
    for (int k = 0; k < g->nent; k++) {
        const Ent *e = &g->e[k];
        if (!e->vivo || e->estado == E_MORTO || e->dono == u->dono || e->dono == DONO_NATUREZA || !pode_atacar(u, e)) continue;
        int d = dist2(u, e) + (ent_eh_unidade(e) ? 0 : 64 * 64 * 9);   /* prefere unidades */
        if (d < md) { md = d; melhor = k; }
    }
    return melhor;
}

/* multiplicador de dano em 1/8 */
static int mult(int dano, const Ent *t)
{
    if (ent_eh_predio(t->tipo)) {
        switch (dano) { case DANO_CERCO: return 8; case DANO_DISTANCIA: return 1; default: return 3; }
    }
    if (t->tipo == T_ARIETE) { switch (dano) { case DANO_CORTE: return 12; case DANO_DISTANCIA: return 1; default: return 6; } }
    if (t->tipo == T_CAVAL) { if (dano == DANO_LANCA) return 24; if (dano == DANO_DISTANCIA) return 6; }
    return 8;
}

static void dano(Jogo *g, Ent *atk, Ent *t, int base, int tipo_dano)
{
    int d = base * mult(tipo_dano, t);
    d = d / 8 + ((d % 8) * 8 > (int)(g->passo % 8) * 8 ? 1 : 0);   /* resto distribuído sem float */
    if (d < 1) d = 1;
    t->dano_rec += d;
    t->atacante = ent_idx(g, atk);
    if (atk->dono < MAX_JOG) g->jog[atk->dono].eventos |= tipo_dano == DANO_DISTANCIA ? EV_FLECHA : EV_GOLPE;
    if (t->dono < MAX_JOG) g->jog[t->dono].eventos |= EV_SOB_ATAQUE;
    atk->ultimo_alvo_x = (int16_t)(t->x / 16); atk->ultimo_alvo_y = (int16_t)(t->y / 16);
}

static void aplica_danos(Jogo *g)
{
    for (int k = 0; k < g->nent; k++) {
        Ent *t = &g->e[k];
        if (!t->vivo || !t->dano_rec) continue;
        t->hp -= t->dano_rec; t->dano_rec = 0;
        if (t->hp > 0 || t->estado == E_MORTO) continue;
        int a = t->atacante;
        if (a >= 0 && a < g->nent && g->e[a].dono < MAX_JOG) g->jog[g->e[a].dono].matou++;
        if (t->dono < MAX_JOG) { g->jog[t->dono].mortes++; g->jog[t->dono].eventos |= EV_MORTE; }
        if (ent_eh_unidade(t)) { muda_estado(g, t, E_MORTO); t->t_morte = g->passo; t->hp = 0; t->ordem = O_NADA; t->ncam = 0; }
        else ent_remove(g, t);
    }
}

static void comeca_coleta(Jogo *g, Ent *u, int alvo)
{
    if (!acessivel(g, &g->e[alvo])) {   /* tocou numa árvore no miolo da mata: vai na acessível mais perto dela */
        int n = recurso_perto_exceto(g, &g->e[alvo], TB(g->e[alvo].tipo).rtipo, 6, alvo);
        if (n != NADA) alvo = n;
    }
    u->ordem = O_COLETAR; u->alvo = alvo; u->ultimo_rec = alvo; u->amover = 0;
    vai_ate(g, u, &g->e[alvo]);
}

/* aldeã sem o que fazer: volta ao último recurso ou ao mais perto (de "perto_de", se houver) */
static void volta_ao_trabalho(Jogo *g, Ent *u, const Ent *perto_de)
{
    if (u->ultimo_rec >= 0 && g->e[u->ultimo_rec].vivo && coletavel(&g->e[u->ultimo_rec], u->dono)) { comeca_coleta(g, u, u->ultimo_rec); return; }
    int n = qualquer_recurso(g, perto_de ? perto_de : u, 12);
    if (n != NADA) comeca_coleta(g, u, n);
    else { u->ordem = O_NADA; u->alvo = NADA; }
}

static void ordem_alvo(Jogo *g, Ent *u, int alvo)
{
    Ent *t = &g->e[alvo];
    u->alvo = alvo; u->ncam = 0; u->amover = 0;
    if (u->tipo == T_ALDEA && coletavel(t, u->dono)) { comeca_coleta(g, u, alvo); return; }
    if (t->dono != u->dono && t->dono != DONO_NATUREZA && pode_atacar(u, t)) u->ordem = O_ATACAR;
    else if (t->dono == u->dono && ent_eh_predio(t->tipo) && !ent_pronto(t) && u->tipo == T_ALDEA) u->ordem = O_CONSTRUIR;
    else if (t->dono == u->dono && u->tipo == T_ALDEA && u->carga && (TB(t->tipo).deposito & (1 << u->carga_tipo)) && ent_pronto(t)) u->ordem = O_LEVAR;
    else { u->ordem = O_MOVER; vai_ate(g, u, t); u->alvo = NADA; return; }
    vai_ate(g, u, t);
}

void jogo_comando(Jogo *g, const Cmd *c)
{
    if (g->ncmds < MAX_CMDS) g->cmds[g->ncmds++] = *c;
}

static void aplica(Jogo *g, const Cmd *c)
{
    Jogador *J = &g->jog[c->jog];
    if (c->tipo == C_TREINA || c->tipo == C_ERA) {
        if (c->alvo < 0 || c->alvo >= g->nent) return;
        Ent *b = &g->e[c->alvo];
        if (!b->vivo || b->dono != c->jog || !ent_pronto(b) || b->nfila >= MAX_FILA) return;
        if (c->tipo == C_ERA) {
            if (b->tipo != T_CENTRO || J->era >= ERA_MAX) return;
            for (int k = 0; k < g->nent; k++)    /* só um avanço de era na fila */
                if (g->e[k].vivo && g->e[k].dono == c->jog) for (int f = 0; f < g->e[k].nfila; f++) if (g->e[k].fila[f] == T_ERA_FILA) return;
            for (int r = 0; r < R_N; r++) if (J->recursos[r] < CUSTO_ERA[r] * 10) return;
            paga(g, c->jog, CUSTO_ERA);
            b->fila[b->nfila++] = T_ERA_FILA;
            return;
        }
        if (c->arg < 0 || c->arg >= T_UNID_N || TJ(g, c->jog, c->arg)->produz != b->tipo || !pode_pagar(g, c->jog, c->arg)) return;
        paga(g, c->jog, TJ(g, c->jog, c->arg)->custo);
        b->fila[b->nfila++] = c->arg;
        return;
    }
    if (c->tipo == C_FUNDA) {
        if (!ent_eh_predio(c->arg) || !pode_fundar(g, c->arg, c->x, c->y) || !pode_pagar(g, c->jog, c->arg)) return;
        paga(g, c->jog, TJ(g, c->jog, c->arg)->custo);
        int32_t x, y;
        centro_predio(TB(c->arg).tam, c->x, c->y, &x, &y);
        int k = ent_cria(g, c->arg, c->jog, x, y);
        if (k == NADA) return;
        g->e[k].obra = 0; g->e[k].hp = TJ(g, c->jog, c->arg)->hp / 10;
        if (c->alvo == 1) g->e[k].dir = 4;   /* prédio espelhado ("Girar" na construção, 21/12); padrão dir 2 */
        for (int n = 0; n < c->n; n++) {
            Ent *u = &g->e[c->ids[n]];
            if (u->vivo && u->dono == c->jog && u->tipo == T_ALDEA && u->estado != E_MORTO) ordem_alvo(g, u, k);
        }
        return;
    }
    for (int n = 0; n < c->n; n++) {
        int id = c->ids[n];
        if (id < 0 || id >= g->nent) continue;
        Ent *u = &g->e[id];
        if (!u->vivo || u->dono != c->jog || !ent_eh_unidade(u) || u->estado == E_MORTO) continue;
        static const int8_t ox[9] = {0, 1, 0, -1, 0, 1, -1, 1, -1}, oy[9] = {0, 0, 1, 0, -1, 1, 1, -1, -1};
        int k = n % 9, anel = 1 + n / 9;
        int32_t px = c->x + ox[k] * 180 * anel, py = c->y + oy[k] * 180 * anel;
        switch (c->tipo) {
        case C_PARA: u->ordem = O_NADA; u->ncam = 0; u->alvo = NADA; u->amover = 0; muda_estado(g, u, E_PARADO); break;
        case C_MOVER: u->ordem = O_MOVER; u->alvo = NADA; u->amover = 0; ordena_mover(g, u, px, py); muda_estado(g, u, E_ANDANDO); break;
        case C_AMOVER:
            u->ordem = O_AMOVER; u->alvo = NADA; u->dx_ = px; u->dy_ = py; u->amover = 1;
            ordena_mover(g, u, px, py); muda_estado(g, u, E_ANDANDO); break;
        case C_ALVO: if (c->alvo >= 0 && c->alvo < g->nent && g->e[c->alvo].vivo) ordem_alvo(g, u, c->alvo); break;
        case C_TRABALHO: if (u->tipo == T_ALDEA) volta_ao_trabalho(g, u, NULL); break;
        case C_RECUA: {
            int d = deposito_mais_perto(g, u, R_COMIDA);
            if (d == NADA) d = deposito_mais_perto(g, u, R_MADEIRA);
            if (d != NADA) { u->ordem = O_MOVER; u->alvo = NADA; u->amover = 0; vai_ate(g, u, &g->e[d]); muda_estado(g, u, E_ANDANDO); }
            break; }
        }
    }
}

static void segue_ou_ataca(Jogo *g, Ent *u, Ent *t, int alcance)
{
    if (ent_alcanca(g, u, t, alcance)) {
        u->ncam = 0;
        if (u->estado != E_ATACANDO) { muda_estado(g, u, E_ATACANDO); u->recarga = TI(g, u)->recarga / 2; }
        vira_para(u, t);
        if (u->recarga <= 0) {
            dano(g, u, t, TI(g, u)->ataque, TI(g, u)->dano);
            u->recarga = TI(g, u)->recarga;
            u->t_estado = g->passo;                         /* reinicia a animação do golpe */
        }
    } else {
        muda_estado(g, u, E_ANDANDO);
        if (--u->repath <= 0) vai_ate(g, u, t);
        if (anda(g, u)) vai_ate(g, u, t);
    }
}

static void passo_unidade(Jogo *g, Ent *u)
{
    if (u->estado == E_MORTO) { if (g->passo - u->t_morte > 60) u->vivo = 0; return; }
    if (u->recarga > 0) u->recarga--;
    Ent *t = (u->alvo >= 0 && u->alvo < g->nent && g->e[u->alvo].vivo && g->e[u->alvo].estado != E_MORTO) ? &g->e[u->alvo] : NULL;
    const TipoInfo *T = TI(g, u);
    switch (u->ordem) {
    case O_NADA:
        muda_estado(g, u, E_PARADO);
        if (u->tipo != T_ALDEA && (g->passo + ent_idx(g, u)) % 5 == 0) {
            int i = inimigo_perto(g, u, T->visao);
            if (i == NADA && u->atacante >= 0 && u->atacante < g->nent && g->e[u->atacante].vivo &&
                g->e[u->atacante].estado != E_MORTO && pode_atacar(u, &g->e[u->atacante])) i = u->atacante;
            if (i != NADA) ordem_alvo(g, u, i);
        }
        break;
    case O_MOVER:
        muda_estado(g, u, E_ANDANDO);
        if (anda(g, u)) { u->ordem = O_NADA; muda_estado(g, u, E_PARADO); }
        break;
    case O_AMOVER:
        muda_estado(g, u, E_ANDANDO);
        if ((g->passo + ent_idx(g, u)) % 5 == 0) {
            int i = inimigo_perto(g, u, T->visao);
            if (i != NADA) { ordem_alvo(g, u, i); u->amover = 1; break; }
        }
        if (anda(g, u)) { u->ordem = O_NADA; u->amover = 0; muda_estado(g, u, E_PARADO); }
        break;
    case O_COLETAR: {
        if (!t || !coletavel(t, u->dono)) {
            int rt = u->carga ? u->carga_tipo : (u->ultimo_rec >= 0 ? TB(g->e[u->ultimo_rec].tipo).rtipo : R_MADEIRA);
            int n = recurso_perto(g, u, rt, 10);
            if (n == NADA) { u->ordem = u->carga ? O_LEVAR : O_NADA; u->alvo = NADA; break; }
            u->alvo = n; u->ultimo_rec = n; t = &g->e[n]; vai_ate(g, u, t);
        }
        int rt = TB(t->tipo).rtipo;
        if (u->carga && u->carga_tipo != rt) { u->ordem = O_LEVAR; muda_estado(g, u, E_ANDANDO); break; }
        if (u->carga >= CARGA_MAX) { u->ordem = O_LEVAR; u->ultimo_rec = u->alvo; muda_estado(g, u, E_ANDANDO); break; }
        if (ent_alcanca(g, u, t, ALC_COLETA)) {
            muda_estado(g, u, E_COLETANDO); vira_para(u, t); u->ncam = 0;
            int ritmo = t->tipo == T_PEDRA || t->tipo == T_METAL ? 2 : 1;   /* 1 ou 0,5 unidade por segundo */
            if ((int)((g->passo - u->t_estado) % ritmo) == ritmo - 1) {
                u->carga_tipo = rt; u->carga++;
                if (t->tipo != T_FAZENDA) t->recurso--;
                if (t->recurso <= 0) { ent_remove(g, t); u->alvo = NADA; muda_estado(g, u, E_PARADO); }
            }
        } else {
            muda_estado(g, u, E_ANDANDO);
            if (!u->ncam && --u->repath <= 0) vai_ate(g, u, t);
            if (anda(g, u) && !ent_alcanca(g, u, t, ALC_COLETA)) {
                /* chegou ao fim do caminho e não ficou colada (sem ladrilho livre alcançável em volta): outro recurso */
                int n = recurso_perto_exceto(g, u, rt, 10, u->alvo);
                if (n != NADA && !u->ncam) { u->alvo = n; u->ultimo_rec = n; t = &g->e[n]; }
                vai_ate(g, u, t);
            }
        }
        break; }
    case O_LEVAR: {
        int c = deposito_mais_perto(g, u, u->carga_tipo);
        if (c == NADA) { u->ordem = O_NADA; break; }
        Ent *ct = &g->e[c];
        if (ent_alcanca(g, u, ct, ALC_TOQUE)) {
            g->jog[u->dono].recursos[u->carga_tipo] += u->carga;
            g->jog[u->dono].coletado[u->carga_tipo] += u->carga;
            int rt = u->carga_tipo;
            u->carga = 0; u->ncam = 0;
            if (u->ultimo_rec >= 0 && g->e[u->ultimo_rec].vivo && coletavel(&g->e[u->ultimo_rec], u->dono)) comeca_coleta(g, u, u->ultimo_rec);
            else {
                int n = recurso_perto(g, u, rt, 12);
                if (n != NADA) comeca_coleta(g, u, n); else u->ordem = O_NADA;
            }
        } else {
            muda_estado(g, u, E_ANDANDO);
            if (u->alvo != c) { u->alvo = c; vai_ate(g, u, ct); }
            if (!u->ncam && --u->repath <= 0) vai_ate(g, u, ct);
            if (anda(g, u) && !ent_alcanca(g, u, ct, ALC_TOQUE)) vai_ate(g, u, ct);
        }
        break; }
    case O_CONSTRUIR:
        if (!t || t->dono != u->dono) { u->ordem = O_NADA; u->alvo = NADA; break; }
        if (ent_pronto(t)) { volta_ao_trabalho(g, u, t); break; }
        if (ent_alcanca(g, u, t, ALC_TOQUE)) {
            muda_estado(g, u, E_CONSTRUINDO); vira_para(u, t); u->ncam = 0;
            int tp = TB(t->tipo).tempo, mx = TI(g, t)->hp;
            t->obra++;
            t->hp += (mx * 9 / 10) * t->obra / tp - (mx * 9 / 10) * (t->obra - 1) / tp;   /* 10% → 100% com a obra */
            if (t->hp > mx) t->hp = mx;
            if (t->obra >= tp) {
                t->obra = tp; g->jog[t->dono].construiu++; g->jog[t->dono].eventos |= EV_PRONTO;
                /* volta ao trabalho: na fazenda nova, ou no recurso de antes, ou no mais perto do prédio */
                if (t->tipo == T_FAZENDA) comeca_coleta(g, u, ent_idx(g, t));
                else volta_ao_trabalho(g, u, t);
            }
        } else {
            muda_estado(g, u, E_ANDANDO);
            if (!u->ncam && --u->repath <= 0) vai_ate(g, u, t);
            if (anda(g, u) && !ent_alcanca(g, u, t, ALC_TOQUE)) vai_ate(g, u, t);
        }
        break;
    case O_ATACAR:
        if (!t || !pode_atacar(u, t)) {
            int i = u->tipo != T_ALDEA ? inimigo_perto(g, u, T->visao) : NADA;
            if (i != NADA) { int am = u->amover; ordem_alvo(g, u, i); u->amover = am; break; }
            if (u->amover) { u->ordem = O_AMOVER; u->alvo = NADA; ordena_mover(g, u, u->dx_, u->dy_); break; }
            u->ordem = O_NADA; u->alvo = NADA; muda_estado(g, u, E_PARADO); break;
        }
        segue_ou_ataca(g, u, t, T->alcance);
        break;
    }
}

static void passo_predio(Jogo *g, Ent *b)
{
    if (!ent_pronto(b)) return;
    const TipoInfo *T = TI(g, b);
    /* torre e centro atiram */
    if (T->ataque) {
        if (b->recarga > 0) b->recarga--;
        else if ((g->passo + ent_idx(g, b)) % 3 == 0) {
            int melhor = NADA, md = 0x7fffffff;
            for (int k = 0; k < g->nent; k++) {
                Ent *e = &g->e[k];
                if (!e->vivo || !ent_eh_unidade(e) || e->estado == E_MORTO || e->dono == b->dono || e->dono >= MAX_JOG) continue;
                if (!ent_alcanca(g, e, b, T->alcance)) continue;
                int d = dist2(b, e);
                if (d < md) { md = d; melhor = k; }
            }
            if (melhor != NADA) {
                dano(g, b, &g->e[melhor], T->ataque, T->dano);
                b->recarga = T->recarga; b->t_estado = g->passo;
            }
        }
    }
    /* templo cura as unidades do dono por perto */
    if (b->tipo == T_TEMPLO && g->passo % 10 == 0)
        for (int k = 0; k < g->nent; k++) {
            Ent *e = &g->e[k];
            if (!e->vivo || !ent_eh_unidade(e) || e->dono != b->dono || e->estado == E_MORTO) continue;
            int mx = TI(g, e)->hp;
            if (e->hp < mx && ent_alcanca(g, e, b, 4 * TL)) { e->hp += 2; if (e->hp > mx) e->hp = mx; }
        }
    if (!b->nfila) return;
    Jogador *J = &g->jog[b->dono];
    int tipo = b->fila[0];
    int tempo = tipo == T_ERA_FILA ? TEMPO_ERA : TJ(g, b->dono, tipo)->tempo;
    if (b->prog < tempo) { b->prog++; return; }
    if (tipo == T_ERA_FILA) {
        if (J->era < ERA_MAX) J->era++;
        J->eventos |= EV_ERA;
    } else {
        if (J->pop + TJ(g, b->dono, tipo)->pop > J->pop_max) return;               /* espera casa */
        int i, j;
        if (!acha_livre_perto(g, b->x / SUB, b->y / SUB + TB(b->tipo).tam / 2 + 1, &i, &j)) return;
        int k = ent_cria(g, tipo, b->dono, i * SUB + SUB / 2, j * SUB + SUB / 2);
        if (k == NADA) return;
        J->pop += TJ(g, b->dono, tipo)->pop; J->treinou++; J->eventos |= EV_TREINOU;
        if (tipo == T_ALDEA) volta_ao_trabalho(g, &g->e[k], b);    /* aldeã nova já vai trabalhar */
    }
    memmove(b->fila, b->fila + 1, sizeof b->fila[0] * (MAX_FILA - 1));
    b->nfila--; b->prog = 0;
}

static void separa(Jogo *g)
{
    for (int a = 0; a < g->nent; a++) {
        Ent *u = &g->e[a];
        if (!u->vivo || !ent_eh_unidade(u) || (u->estado != E_PARADO && u->estado != E_COLETANDO && u->estado != E_CONSTRUINDO && u->estado != E_ATACANDO)) continue;
        const Ent *alvo = (u->estado != E_PARADO && u->alvo >= 0 && g->e[u->alvo].vivo) ? &g->e[u->alvo] : NULL;
        int alc = u->estado == E_ATACANDO ? TI(g, u)->alcance : u->estado == E_COLETANDO ? ALC_COLETA : ALC_TOQUE;
        for (int b = a + 1; b < g->nent; b++) {
            Ent *v = &g->e[b];
            if (!v->vivo || !ent_eh_unidade(v) || v->estado == E_MORTO) continue;
            int dx = v->x - u->x, dy = v->y - u->y;
            if (abs(dx) > 90 || abs(dy) > 90) continue;
            if (!dx && !dy) dx = (a * 7 + b) % 2 ? 1 : -1;
            int px = dx > 0 ? -8 : (dx < 0 ? 8 : 0), py = dy > 0 ? -8 : (dy < 0 ? 8 : 0);
            int nx = u->x + px, ny = u->y + py;
            if (!mapa_livre(g, nx / SUB, ny / SUB)) continue;
            int32_t ox = u->x, oy = u->y;
            u->x = nx; u->y = ny;
            if (alvo && !ent_alcanca(g, u, alvo, alc)) { u->x = ox; u->y = oy; }
        }
    }
}

void jogo_passo(Jogo *g)
{
    for (int j = 0; j < MAX_JOG; j++) g->jog[j].eventos = 0;
    g->nos_passo = 0;
    for (int n = 0; n < g->ncmds; n++) aplica(g, &g->cmds[n]);
    g->ncmds = 0;
    /* IA: alterna quem pensa primeiro a cada passo */
    for (int q = 0; q < MAX_JOG; q++) {
        int j = (q + g->passo) % MAX_JOG;
        if (g->ia_ligada[j] && g->passo >= g->ia_prox[j]) { ia_pensa(g, j); g->ia_prox[j] = g->passo + ia_intervalo(g, j); }
    }
    for (int n = 0; n < g->ncmds; n++) aplica(g, &g->cmds[n]);
    g->ncmds = 0;
    for (int k = 0; k < g->nent; k++) {
        Ent *e = &g->e[k];
        if (!e->vivo) continue;
        if (ent_eh_unidade(e)) passo_unidade(g, e);
        else if (ent_eh_predio(e->tipo)) passo_predio(g, e);
    }
    aplica_danos(g);
    separa(g);
    int vivos[MAX_JOG] = {0};
    for (int j = 0; j < MAX_JOG; j++) { g->jog[j].pop = 0; g->jog[j].pop_max = 0; }
    for (int k = 0; k < g->nent; k++) {
        Ent *e = &g->e[k];
        if (!e->vivo || e->dono >= MAX_JOG) continue;
        if (ent_eh_unidade(e) && e->estado != E_MORTO) { g->jog[e->dono].pop += TI(g, e)->pop; vivos[e->dono]++; }
        if (ent_eh_predio(e->tipo)) {
            if (e->tipo == T_CENTRO) vivos[e->dono]++;      /* conquista: sem centro e sem unidades, perdeu */
            else if (g->cen.tipo == CEN_DESTRUIR && k == g->cen.alvo) vivos[e->dono]++;   /* o acampamento conta como centro */
            if (ent_pronto(e)) g->jog[e->dono].pop_max += TB(e->tipo).casa_pop;
        }
    }
    for (int j = 0; j < MAX_JOG; j++) if (g->jog[j].pop_max > POP_TETO) g->jog[j].pop_max = POP_TETO;
    if (g->vencedor < 0) {
        if (!vivos[0] && vivos[1]) g->vencedor = 1;
        else if (!vivos[1] && vivos[0]) g->vencedor = 0;
        else if (!vivos[0] && !vivos[1]) g->vencedor = 2;     /* empate */
    }
    if (g->cen.tipo) cenario_passo(g);
    if (g->nevoa && !(g->passo & 1)) nevoa_atualiza(g);
    g->passo++;
}

static void poe_recurso(Jogo *g, int tipo, int i, int j)
{
    int t = TB(tipo).tam;
    for (int b = j; b < j + t; b++) for (int a = i; a < i + t; a++) {
        if (a < 0 || b < 0 || a >= MAPA || b >= MAPA) return;
        if (g->ocup[b * MAPA + a] != NADA) ent_remove(g, &g->e[g->ocup[b * MAPA + a]]);
        if (g->ter[b * MAPA + a] == TER_AGUA) g->ter[b * MAPA + a] = TER_GRAMA;
    }
    int32_t x, y;
    centro_predio(t, i, j, &x, &y);
    ent_cria(g, tipo, DONO_NATUREZA, x, y);
}

void jogo_base(int jog, int *i, int *j) { *i = jog ? 52 : 11; *j = jog ? 12 : 51; }

void jogo_novo(Jogo *g, uint32_t semente, int civ_azul, int civ_verm)
{
    memset(g, 0, sizeof *g);
    g->vencedor = -1;
    for (int j = 0; j < MAX_JOG; j++) g->ia_nivel[j] = NIVEL_NORMAL;
    g->semente = semente;
    g->jog[0].civ = civ_azul; g->jog[1].civ = civ_verm;
    g->jog[0].era = g->jog[1].era = 1;
    mapa_gera(g, semente);
    uint32_t s = g->rng;
    for (int j = 0; j < MAPA; j++)
        for (int i = 0; i < MAPA; i++) {
            if (j < i || g->ter[j * MAPA + i] != TER_FLORESTA) continue;
            if (rng_prox(&s) % 100 < 72) {
                ent_cria(g, T_ARVORE, DONO_NATUREZA, i * SUB + SUB / 2, j * SUB + SUB / 2);
                if (j != i) ent_cria(g, T_ARVORE, DONO_NATUREZA, (MAPA - 1 - i) * SUB + SUB / 2, (MAPA - 1 - j) * SUB + SUB / 2);
            }
        }
    for (int n = 0; n < 30; n++) {
        int i = rng_prox(&s) % MAPA, j = rng_prox(&s) % MAPA;
        if (j <= i || g->ter[j * MAPA + i] > TER_TERRA || g->ocup[j * MAPA + i] != NADA) continue;
        if ((i - 11) * (i - 11) + (j - 51) * (j - 51) < 30) continue;
        ent_cria(g, T_ARVORE, DONO_NATUREZA, i * SUB + SUB / 2, j * SUB + SUB / 2);
        ent_cria(g, T_ARVORE, DONO_NATUREZA, (MAPA - 1 - i) * SUB + SUB / 2, (MAPA - 1 - j) * SUB + SUB / 2);
    }
    g->rng = s;
    int bi[2], bj[2]; jogo_base(0, &bi[0], &bj[0]); jogo_base(1, &bi[1], &bj[1]);
    static const int8_t ai[6] = {5, 6, 5, 6, 7, 6}, aj[6] = {-2, -2, -1, -1, -2, -3};   /* arbustos */
    for (int p = 0; p < MAX_JOG; p++) {
        int sg = p ? -1 : 1;
        int i0 = bi[p] - 1, j0 = bj[p] - 1;
        for (int j = j0 - 1; j <= j0 + 3; j++) for (int i = i0 - 1; i <= i0 + 3; i++)
            if (i >= 0 && j >= 0 && i < MAPA && j < MAPA && g->ocup[j * MAPA + i] != NADA) ent_remove(g, &g->e[g->ocup[j * MAPA + i]]);
        int32_t x, y;
        centro_predio(3, i0, j0, &x, &y);
        ent_cria(g, T_CENTRO, p, x, y);
        for (int n = 0; n < 6; n++) poe_recurso(g, T_ARBUSTO, bi[p] + sg * ai[n], bj[p] + sg * aj[n]);
        /* pedra e metal perto de cada base (2×2), espelhados; o canto do 2×2 também espelha */
        poe_recurso(g, T_PEDRA, p ? 63 - (bi[0] - 6) - 1 : bi[0] - 6, p ? 63 - (bj[0] + 3) - 1 : bj[0] + 3);
        poe_recurso(g, T_METAL, p ? 63 - (bi[0] + 2) - 1 : bi[0] + 2, p ? 63 - (bj[0] + 7) - 1 : bj[0] + 7);
        for (int n = 0; n < 4; n++)
            ent_cria(g, T_ALDEA, p, (bi[p] - 1 + n) * SUB + SUB / 2, (bj[p] + sg * 3) * SUB + SUB / 2);
        ent_cria(g, T_INF, p, (bi[p] + sg * 3) * SUB + SUB / 2, (bj[p] + sg * 3) * SUB + SUB / 2);
        g->jog[p].recursos[R_MADEIRA] = 3000;
        g->jog[p].recursos[R_COMIDA] = 3000;
        g->jog[p].recursos[R_PEDRA] = 1000;
        g->jog[p].recursos[R_METAL] = 1000;
    }
    /* pedra e metal no meio (disputa) */
    poe_recurso(g, T_PEDRA, 24, 38); poe_recurso(g, T_PEDRA, 63 - 24 - 1, 63 - 38 - 1);
    poe_recurso(g, T_METAL, 38, 40); poe_recurso(g, T_METAL, 63 - 38 - 1, 63 - 40 - 1);
    g->nevoa = 1;
    g->passo = 0;
    jogo_passo(g);
    g->passo = 0;
}

/* bench/teste de carga: exércitos de N por lado frente a frente no meio do mapa */
void jogo_exercito(Jogo *g, int por_lado)
{
    static const int tipos[5] = {T_INF, T_ESCAR, T_INF, T_CAVAL, T_QUARTA};
    for (int p = 0; p < MAX_JOG; p++) {
        int ci = p ? 37 : 26, cj = p ? 26 : 37, n = 0;
        for (int r = 0; r < 10 && n < por_lado; r++)
            for (int a = -r; a <= r && n < por_lado; a++)
                for (int b = -r; b <= r && n < por_lado; b++) {
                    if (abs(a) != r && abs(b) != r) continue;
                    int i = ci + a, j = cj + b;
                    if (!mapa_livre(g, i, j)) continue;
                    ent_cria(g, tipos[n % 5], p, i * SUB + SUB / 2, j * SUB + SUB / 2);
                    n++;
                }
        g->jog[p].era = 2;
    }
    g->passo++; jogo_passo(g);
    if (g->nevoa) nevoa_atualiza(g);
}

/* ------------------------------------------------------------------ névoa de guerra (F3.6) */
/* Cada unidade e prédio pronto ou em obra revela um círculo de raio "visao" ladrilhos. Determinística (faz parte do
 * Jogo, vai no salvamento), mas fora do hash. Custo: ~200 ladrilhos por entidade a cada 2 passos. */
static uint8_t larg_circ[16][16];   /* larg_circ[r][dj] = meia-largura da linha dj do círculo de raio r */
static void circ_prepara(void)
{
    if (larg_circ[1][0]) return;
    for (int r = 1; r < 16; r++) for (int d = 0; d <= r; d++) { int w = 0; while ((w + 1) * (w + 1) + d * d <= r * r + r) w++; larg_circ[r][d] = (uint8_t)w; }
}

void nevoa_atualiza(Jogo *g)
{
    circ_prepara();
    for (int j = 0; j < MAX_JOG; j++) {
        uint8_t *v = g->vis[j];
        for (int t = 0; t < MAPA * MAPA; t++) v[t] &= (uint8_t)~VIS_AGORA;
    }
    for (int k = 0; k < g->nent; k++) {
        const Ent *e = &g->e[k];
        if (!e->vivo || e->dono >= MAX_JOG || e->estado == E_MORTO) continue;
        int r = TI(g, e)->visao; if (r < 1) r = 1; if (r > 15) r = 15;
        int ci = e->x / SUB, cj = e->y / SUB;
        uint8_t *v = g->vis[e->dono];
        for (int d = -r; d <= r; d++) {
            int j = cj + d; if (j < 0 || j >= MAPA) continue;
            int w = larg_circ[r][d < 0 ? -d : d], i0 = ci - w < 0 ? 0 : ci - w, i1 = ci + w >= MAPA ? MAPA - 1 : ci + w;
            uint8_t *l = v + j * MAPA;
            for (int i = i0; i <= i1; i++) l[i] = VIS_AGORA | VIS_EXPLORADO;
        }
    }
}

static int vis_de(const Jogo *g, int jog, const Ent *e)
{
    int i = e->x / SUB, j = e->y / SUB;
    i = i < 0 ? 0 : i >= MAPA ? MAPA - 1 : i;
    j = j < 0 ? 0 : j >= MAPA ? MAPA - 1 : j;
    return g->vis[jog][j * MAPA + i];
}
int jogo_ve(const Jogo *g, int jog, const Ent *e)
{
    if (!g->nevoa || jog < 0 || jog >= MAX_JOG || e->dono == jog) return 1;
    return vis_de(g, jog, e) & VIS_AGORA;
}
int jogo_conhece(const Jogo *g, int jog, const Ent *e)
{
    if (!g->nevoa || jog < 0 || jog >= MAX_JOG || e->dono == jog) return 1;
    int v = vis_de(g, jog, e);
    return (v & VIS_AGORA) || ((v & VIS_EXPLORADO) && !ent_eh_unidade(e));
}

uint32_t jogo_hash(const Jogo *g)
{
    uint32_t h = 2166136261u;
#define MIX(v) do { uint32_t _v = (uint32_t)(v); for (int _b = 0; _b < 4; _b++) { h ^= (_v >> (8 * _b)) & 255; h *= 16777619u; } } while (0)
    MIX(g->passo); MIX(g->nent);
    for (int k = 0; k < g->nent; k++) {
        const Ent *e = &g->e[k];
        MIX(e->vivo); if (!e->vivo) continue;
        MIX(e->tipo); MIX(e->dono); MIX(e->estado); MIX(e->x); MIX(e->y); MIX(e->hp); MIX(e->carga); MIX(e->obra); MIX(e->recurso);
    }
    for (int j = 0; j < MAX_JOG; j++) { for (int r = 0; r < R_N; r++) MIX(g->jog[j].recursos[r]); MIX(g->jog[j].pop); MIX(g->jog[j].era); }
    return h;
}

/* Pontos da partida (ranking local), revistos em 20/12: o que foi FEITO é a base, e a vitória multiplica o feito em vez de
 * valer sozinha (antes uma vitória vazia em 3 s dava 1099 e 1º lugar).
 *   feito  = 1 por 10 recursos coletados + 10 por inimigo abatido + 5 por unidade treinada + 15 por prédio + 100 pela era II
 *   vitória: +200 fixos + bônus de rapidez = min(feito/2, 300) × (30 min − tempo)/30 min (0 depois de 30 min)
 * Vitória vazia ≈ 200; partida de 5 min (~540 de feito) vencida ≈ 960; uma derrota trabalhada vale mais que a vitória vazia. */
int jogo_pontos_feito(const Jogo *g, int jog)
{
    const Jogador *J = &g->jog[jog];
    int col = 0;
    for (int r = 0; r < R_N; r++) col += J->coletado[r];
    return col / 100 + J->matou * 10 + J->treinou * 5 + J->construiu * 15 + (J->era - 1) * 100;
}
int jogo_pontos(const Jogo *g, int jog)
{
    int feito = jogo_pontos_feito(g, jog), p = feito;
    if (g->vencedor == jog) {
        int t = (int)(g->passo / 10), teto = feito / 2 < 300 ? feito / 2 : 300;
        p += 200 + (t < 1800 ? teto * (1800 - t) / 1800 : 0);
    }
    return p;
}

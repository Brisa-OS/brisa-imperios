/* caminho.c — A* em 8 direções no grid de ladrilhos (sem cortar quina), com alvo "chegar ao lado de" um prédio
 * ou recurso. Sem achar, devolve o caminho até o ladrilho mais perto do alvo (caminho parcial). */
#include "jogo.h"
#include <string.h>

#define N (MAPA * MAPA)
static int32_t custo[N];
static int16_t pai[N];
static uint32_t marca[N], fechado[N], rodada;
static int heap[N * 2], nheap;
static int32_t fval[N];

static void sobe(int k)
{
    while (k > 0) {
        int p = (k - 1) / 2;
        if (fval[heap[p]] < fval[heap[k]] || (fval[heap[p]] == fval[heap[k]] && heap[p] <= heap[k])) break;
        int t = heap[p]; heap[p] = heap[k]; heap[k] = t; k = p;
    }
}
static void desce(int k)
{
    for (;;) {
        int l = 2 * k + 1, r = l + 1, m = k;
        if (l < nheap && (fval[heap[l]] < fval[heap[m]] || (fval[heap[l]] == fval[heap[m]] && heap[l] < heap[m]))) m = l;
        if (r < nheap && (fval[heap[r]] < fval[heap[m]] || (fval[heap[r]] == fval[heap[m]] && heap[r] < heap[m]))) m = r;
        if (m == k) return;
        int t = heap[m]; heap[m] = heap[k]; heap[k] = t; k = m;
    }
}

static int octil(int ai, int aj, int bi, int bj)
{
    int dx = ai > bi ? ai - bi : bi - ai, dy = aj > bj ? aj - bj : bj - aj;
    return dx > dy ? 10 * dx + 4 * dy : 10 * dy + 4 * dx;
}

/* distância (octil) de um ladrilho ao retângulo do alvo; 0 = dentro */
static int dist_ret(int i, int j, int ri, int rj, int t)
{
    int ci = i < ri ? ri : (i >= ri + t ? ri + t - 1 : i);
    int cj = j < rj ? rj : (j >= rj + t ? rj + t - 1 : j);
    return octil(i, j, ci, cj);
}

int caminho_acha(Jogo *g, Ent *u, int gi, int gj, int alvo_ent)
{
    static const int di[8] = {1, -1, 0, 0, 1, 1, -1, -1}, dj[8] = {0, 0, 1, -1, 1, -1, 1, -1};
    if (g->nos_passo >= ORC_NOS) {   /* orçamento do passo esgotado: tenta de novo daqui a 1–3 passos */
        u->ncam = 0; u->repath = 1 + ent_idx(g, u) % 3; g->adiados++;
        return 0;
    }
    int si = u->x / SUB, sj = u->y / SUB;
    int ri = gi, rj = gj, t = 1, adjacente = 0;
    if (alvo_ent >= 0) {
        const Ent *a = &g->e[alvo_ent];
        t = TIPOS_CIV[0][a->tipo].tam;
        if (t) { ri = a->x / SUB - t / 2; rj = a->y / SUB - t / 2; adjacente = 1; }
        else { ri = a->x / SUB; rj = a->y / SUB; t = 1; }
    } else if (!mapa_livre(g, gi, gj)) adjacente = 1;
    g->caminhos++;
    if (++rodada == 0) { memset(marca, 0, sizeof marca); memset(fechado, 0, sizeof fechado); rodada = 1; }
    int ini = sj * MAPA + si;
    nheap = 0;
    custo[ini] = 0; pai[ini] = -1; marca[ini] = rodada;
    fval[ini] = dist_ret(si, sj, ri, rj, t);
    heap[nheap++] = ini;
    int melhor = ini, melhor_h = fval[ini], fim = -1, nos = 0;
    while (nheap) {
        int k = heap[0];
        heap[0] = heap[--nheap]; desce(0);
        if (fechado[k] == rodada) continue;
        fechado[k] = rodada;
        int i = k % MAPA, j = k / MAPA;
        int h = dist_ret(i, j, ri, rj, t);
        if (adjacente ? (h > 0 && h <= 14) : h == 0) { fim = k; break; }
        if (adjacente && h == 0 && k == ini) { /* começou dentro: sai para fora */ }
        if (h < melhor_h) { melhor_h = h; melhor = k; }
        if (++nos > 3000) break;
        for (int d = 0; d < 8; d++) {
            int a = i + di[d], b = j + dj[d];
            if (!mapa_livre(g, a, b)) continue;
            if (d >= 4 && (!mapa_livre(g, a, j) || !mapa_livre(g, i, b))) continue;   /* sem cortar quina */
            int nk = b * MAPA + a, c = custo[k] + (d >= 4 ? 14 : 10);
            if (marca[nk] == rodada && c >= custo[nk]) continue;
            marca[nk] = rodada; custo[nk] = c; pai[nk] = (int16_t)k;
            fval[nk] = c + dist_ret(a, b, ri, rj, t);
            if (nheap < N * 2) { heap[nheap++] = nk; sobe(nheap - 1); }
        }
    }
    g->caminhos_nos += nos; g->nos_passo += nos + 20;
    if (fim < 0) fim = melhor;
    /* monta do fim para o começo; guarda os MAX_CAM primeiros passos a partir da unidade */
    static uint16_t tmp[N];
    int n = 0;
    for (int k = fim; k != ini && k >= 0 && n < N; k = pai[k]) tmp[n++] = (uint16_t)k;
    int ini_copia = n > MAX_CAM ? n - MAX_CAM : 0;
    u->ncam = 0;
    for (int q = ini_copia; q < n; q++) u->cam[u->ncam++] = tmp[q];
    return fim != ini || n > 0 || (adjacente ? 0 : 1);
}

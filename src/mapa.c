/* mapa.c — gera o mapa do protótipo (simétrico por ponto: as duas bases são iguais) e responde o que é livre. */
#include "jogo.h"
#include <string.h>

uint32_t rng_prox(uint32_t *s)
{
    uint32_t x = *s ? *s : 0x9E3779B9u;
    x ^= x << 13; x ^= x >> 17; x ^= x << 5;
    return *s = x;
}

static int rint_(uint32_t *s, int n) { return (int)(rng_prox(s) % (uint32_t)n); }

int mapa_livre(const Jogo *g, int i, int j)
{
    if (i < 0 || j < 0 || i >= MAPA || j >= MAPA) return 0;
    int k = j * MAPA + i;
    return g->ter[k] != TER_AGUA && g->ocup[k] == NADA;
}

int pode_fundar(const Jogo *g, int tipo, int i, int j)
{
    int t = TIPOS_CIV[0][tipo].tam;
    for (int b = j; b < j + t; b++)
        for (int a = i; a < i + t; a++)
            if (!mapa_livre(g, a, b)) return 0;
    /* nenhuma unidade em cima */
    for (int n = 0; n < g->nent; n++) {
        const Ent *e = &g->e[n];
        if (!e->vivo || TIPOS_CIV[0][e->tipo].tam || e->estado == E_MORTO) continue;
        int ui = e->x / SUB, uj = e->y / SUB;
        if (ui >= i && ui < i + t && uj >= j && uj < j + t) return 0;
    }
    return 1;
}

/* pinta um círculo de terreno (só na metade de cima; o espelho completa) */
static void circulo(uint8_t *ter, int ci, int cj, int r, int t, int so_grama)
{
    for (int j = cj - r; j <= cj + r; j++)
        for (int i = ci - r; i <= ci + r; i++) {
            if (i < 0 || j < 0 || i >= MAPA || j >= MAPA) continue;
            if ((i - ci) * (i - ci) + (j - cj) * (j - cj) > r * r + r) continue;
            if (so_grama && ter[j * MAPA + i] > TER_GRAMA2) continue;
            ter[j * MAPA + i] = t;
        }
}

static int perto_base(int i, int j, int r)
{
    static const int bi[2] = {11, 52}, bj[2] = {51, 12};
    for (int b = 0; b < 2; b++)
        if ((i - bi[b]) * (i - bi[b]) + (j - bj[b]) * (j - bj[b]) < r * r) return 1;
    return 0;
}

void mapa_gera(Jogo *g, uint32_t semente)
{
    uint32_t s = semente * 2654435761u + 12345;
    uint8_t *ter = g->ter;
    memset(ter, TER_GRAMA, sizeof g->ter);
    for (int k = 0; k < MAPA * MAPA; k++) g->ocup[k] = NADA;
    /* manchas de grama 2 */
    for (int n = 0; n < 40; n++) circulo(ter, rint_(&s, MAPA), rint_(&s, MAPA), 1 + rint_(&s, 3), TER_GRAMA2, 1);
    /* lago no meio (vários círculos) com praia */
    int li = 30 + rint_(&s, 5), lj = 30 + rint_(&s, 5);
    for (int n = 0; n < 5; n++) {
        int ci = li + rint_(&s, 9) - 4, cj = lj + rint_(&s, 9) - 4, r = 2 + rint_(&s, 3);
        circulo(ter, ci, cj, r + 1, TER_AREIA, 0);
    }
    for (int k = 0; k < MAPA * MAPA; k++)
        if (ter[k] == TER_AREIA) {
            int i = k % MAPA, j = k / MAPA, viz = 0;
            for (int b = -1; b <= 1; b++) for (int a = -1; a <= 1; a++) {
                int x = i + a, y = j + b;
                if (x >= 0 && y >= 0 && x < MAPA && y < MAPA && ter[y * MAPA + x] == TER_AREIA) viz++;
            }
            if (viz == 9) ter[k] = TER_AGUA;
        }
    /* terra em volta das bases */
    circulo(ter, 11, 51, 4, TER_TERRA, 0);
    /* florestas na metade "de baixo" (j > i); o espelho põe a outra metade */
    for (int n = 0; n < 6; n++) {
        int ci, cj, tent = 0;
        do { ci = 2 + rint_(&s, MAPA - 4); cj = 2 + rint_(&s, MAPA - 4); tent++; }
        while ((cj <= ci + 4 || perto_base(ci, cj, 8) || ter[cj * MAPA + ci] == TER_AGUA ||
                ter[cj * MAPA + ci] == TER_AREIA) && tent < 200);
        circulo(ter, ci, cj, 2 + rint_(&s, 2), TER_FLORESTA, 1);
    }
    /* uma floresta garantida perto de cada base (a 7–9 ladrilhos) */
    circulo(ter, 4, 42, 2, TER_FLORESTA, 1);
    circulo(ter, 19, 58, 2, TER_FLORESTA, 1);
    /* espelho por ponto: (i,j) -> (63-i, 63-j), a metade j >= i manda */
    for (int j = 0; j < MAPA; j++)
        for (int i = 0; i < MAPA; i++)
            if (j > i) ter[(MAPA - 1 - j) * MAPA + (MAPA - 1 - i)] = ter[j * MAPA + i];
    /* bordas do lago sempre areia (depois do espelho) */
    for (int k = 0; k < MAPA * MAPA; k++)
        if (ter[k] == TER_AGUA) {
            int i = k % MAPA, j = k / MAPA;
            for (int b = -1; b <= 1; b++) for (int a = -1; a <= 1; a++) {
                int x = i + a, y = j + b;
                if (x >= 0 && y >= 0 && x < MAPA && y < MAPA && ter[y * MAPA + x] != TER_AGUA &&
                    ter[y * MAPA + x] != TER_AREIA) ter[y * MAPA + x] = TER_AREIA;
            }
        }
    g->rng = s;
}

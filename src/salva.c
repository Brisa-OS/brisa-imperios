/* salva.c — ver salva.h. Formato (todos os inteiros em little-endian, como no ARM e no x86):
 *   "BIMPSAVE" | versão u32 | sizeof(Jogo) u32 | tamanho comprimido u32 | FNV-1a do Jogo u32 | SalvaInfo | dados
 * Compressão: pares (contagem 1–255, byte); o Jogo tem ~300 KB, quase tudo zeros (entidades livres). */
#include "salva.h"
#include "ranking.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char MAGICO[8] = {'B', 'I', 'M', 'P', 'S', 'A', 'V', 'E'};
#include <stddef.h>
typedef struct { char magico[8]; uint32_t versao, tam, comp, soma; SalvaInfo info; } Cabeca;
/* v2 (20/12): o mesmo cabeçalho sem SalvaInfo.cen, e o Jogo sem o campo cen no fim */
typedef struct { char nome[48]; char data[17]; int civ, dif; uint32_t passo; int era, pop; } SalvaInfo2;
typedef struct { char magico[8]; uint32_t versao, tam, comp, soma; SalvaInfo2 info; } Cabeca2;
#define JOGO_V2 offsetof(Jogo, cen)

static uint32_t fnv(const unsigned char *p, size_t n)
{
    uint32_t h = 2166136261u;
    for (size_t k = 0; k < n; k++) { h ^= p[k]; h *= 16777619u; }
    return h;
}

const char *salva_erro(int c)
{
    switch (c) {
    case SALVA_OK: return "ok";
    case SALVA_SEM_ARQUIVO: return "sem arquivo";
    case SALVA_ESTRAGADO: return "arquivo estragado";
    case SALVA_OUTRA_VERSAO: return "de outra versão do jogo";
    default: return "erro ao gravar";
    }
}

void salva_arquivo(int vaga, char *buf, int cap) { snprintf(buf, cap, "%s/salva-%d.bimp", ranking_dir(), vaga); }

static int grava(const char *arq, const Jogo *g, const SalvaInfo *info, int v2)
{
    const unsigned char *p = (const unsigned char *)g;
    size_t n = v2 ? JOGO_V2 : sizeof *g, cab = v2 ? sizeof(Cabeca2) : sizeof(Cabeca), cap = cab + n * 2 + 16;
    unsigned char *b = malloc(cap);
    if (!b) return SALVA_ERRO_GRAVAR;
    memset(b, 0, cab);
    if (v2) {
        Cabeca2 *c = (Cabeca2 *)b;
        memcpy(c->magico, MAGICO, 8); c->versao = 2; c->tam = (uint32_t)n; c->soma = fnv(p, n);
        if (info) { memcpy(c->info.nome, info->nome, 48); memcpy(c->info.data, info->data, 17); c->info.civ = info->civ; c->info.dif = info->dif;
                    c->info.passo = info->passo; c->info.era = info->era; c->info.pop = info->pop; }
    } else {
        Cabeca *c = (Cabeca *)b;
        memcpy(c->magico, MAGICO, 8); c->versao = SALVA_VERSAO; c->tam = (uint32_t)n; c->soma = fnv(p, n);
        if (info) c->info = *info;
    }
    size_t o = cab;
    for (size_t k = 0; k < n;) {
        unsigned char v = p[k]; size_t r = 1;
        while (k + r < n && p[k + r] == v && r < 255) r++;
        b[o++] = (unsigned char)r; b[o++] = v; k += r;
    }
    uint32_t comp = (uint32_t)(o - cab);
    if (v2) ((Cabeca2 *)b)->comp = comp; else ((Cabeca *)b)->comp = comp;
    int r = grava_atomico(arq, (const char *)b, o);
    free(b);
    return r == 0 ? SALVA_OK : SALVA_ERRO_GRAVAR;
}
int salva_grava(const char *arq, const Jogo *g, const SalvaInfo *info) { return grava(arq, g, info, 0); }
int salva_grava_v2(const char *arq, const Jogo *g, const SalvaInfo *info) { return grava(arq, g, info, 1); }

static int le_tudo(const char *arq, unsigned char **dados, size_t *n)
{
    FILE *f = fopen(arq, "rb");
    if (!f) return SALVA_SEM_ARQUIVO;
    fseek(f, 0, SEEK_END); long t = ftell(f); fseek(f, 0, SEEK_SET);
    if (t < (long)sizeof(Cabeca) || t > 4 * 1024 * 1024) { fclose(f); return SALVA_ESTRAGADO; }
    unsigned char *b = malloc((size_t)t);
    if (!b) { fclose(f); return SALVA_ESTRAGADO; }
    size_t lido = fread(b, 1, (size_t)t, f); fclose(f);
    if (lido != (size_t)t) { free(b); return SALVA_ESTRAGADO; }
    *dados = b; *n = lido;
    return SALVA_OK;
}

/* lê o cabeçalho (v3 ou v2) e normaliza: info no formato atual, tam do Jogo no arquivo, onde começam os dados */
static int confere_cabeca(const unsigned char *b, size_t n, Cabeca *c, size_t *ini)
{
    if (n < sizeof(Cabeca2) || memcmp(b, MAGICO, 8)) return SALVA_ESTRAGADO;
    uint32_t v; memcpy(&v, b + 8, 4);
    if (v == 2) {
        Cabeca2 c2; memcpy(&c2, b, sizeof c2);
        memset(c, 0, sizeof *c); memcpy(c->magico, c2.magico, 8);
        c->versao = 2; c->tam = c2.tam; c->comp = c2.comp; c->soma = c2.soma;
        memcpy(c->info.nome, c2.info.nome, 48); memcpy(c->info.data, c2.info.data, 17);
        c->info.civ = c2.info.civ; c->info.dif = c2.info.dif; c->info.passo = c2.info.passo; c->info.era = c2.info.era; c->info.pop = c2.info.pop;
        *ini = sizeof c2;
        if (c->tam != JOGO_V2) return SALVA_OUTRA_VERSAO;
    } else {
        if (n < sizeof(Cabeca)) return SALVA_ESTRAGADO;
        memcpy(c, b, sizeof *c); *ini = sizeof *c;
        if (c->versao != SALVA_VERSAO || c->tam != sizeof(Jogo)) return SALVA_OUTRA_VERSAO;
    }
    if (c->comp != n - *ini || (c->comp & 1)) return SALVA_ESTRAGADO;
    c->info.nome[sizeof c->info.nome - 1] = 0; c->info.data[sizeof c->info.data - 1] = 0; c->info.cen[sizeof c->info.cen - 1] = 0;
    return SALVA_OK;
}

int salva_info(const char *arq, SalvaInfo *info)
{
    unsigned char *b; size_t n;
    int r = le_tudo(arq, &b, &n);
    if (r) return r;
    Cabeca c; size_t ini;
    r = confere_cabeca(b, n, &c, &ini);
    if (!r && info) *info = c.info;
    free(b);
    return r;
}

int salva_carrega(const char *arq, Jogo *g, SalvaInfo *info)
{
    unsigned char *b; size_t n;
    int r = le_tudo(arq, &b, &n);
    if (r) return r;
    Cabeca c; size_t ini;
    r = confere_cabeca(b, n, &c, &ini);
    unsigned char *j = r ? NULL : calloc(1, sizeof(Jogo));   /* v2: o que falta (cen) fica zerado = partida livre */
    if (!r && !j) r = SALVA_ESTRAGADO;
    if (!r) {
        size_t o = 0;
        for (size_t k = ini; k + 1 < n; k += 2) {
            unsigned cont = b[k];
            if (!cont || o + cont > c.tam) { r = SALVA_ESTRAGADO; break; }
            memset(j + o, b[k + 1], cont); o += cont;
        }
        if (!r && (o != c.tam || fnv(j, o) != c.soma)) r = SALVA_ESTRAGADO;
    }
    if (!r) {
        memcpy(g, j, sizeof(Jogo));
        if (info) *info = c.info;
    }
    free(j); free(b);
    return r;
}

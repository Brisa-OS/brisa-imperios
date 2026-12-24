/* cenario.c — cenários (F3.4): leitura/validação do .cen, montagem da partida e regras (ver cenario.h). Sem SDL. */
#include "cenario.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <dirent.h>

static const char *TIPO_ID[T_N] = {"aldea", "infantaria", "escaramucador", "quarta", "cavaleiro", "ariete",
                                   "centro", "casa", "armazem", "celeiro", "fazenda", "quartel", "torre", "templo",
                                   NULL, NULL, NULL, NULL};
static const char *CEN_ID[CEN_N] = {"livre", "defender", "destruir", "era"};

const char *cenario_tipo_nome(int tipo) { return tipo >= 0 && tipo < CEN_N ? CEN_ID[tipo] : "?"; }

static int tipo_de(const char *s)
{
    for (int t = 0; t < T_N; t++) if (TIPO_ID[t] && !strcmp(TIPO_ID[t], s)) return t;
    return -1;
}

/* inteiro em [a, b]; 0 = ok */
static int inteiro(const char *s, int a, int b, int *v)
{
    char *f; long x = strtol(s, &f, 10);
    if (f == s || (*f && !isspace((unsigned char)*f)) || x < a || x > b) return -1;
    *v = (int)x; return 0;
}

/* n inteiros separados por espaço, cada um em [a, b] */
static int inteiros(const char *s, int n, int a, int b, int *v)
{
    for (int k = 0; k < n; k++) {
        while (*s == ' ' || *s == '\t') s++;
        char *f; long x = strtol(s, &f, 10);
        if (f == s || x < a || x > b) return -1;
        v[k] = (int)x; s = f;
    }
    while (*s == ' ' || *s == '\t') s++;
    return *s ? -1 : 0;
}

/* "tipo dono di dj" */
static int le_poe(const char *s, CenPoe *p)
{
    char t[24]; int n = 0;
    if (sscanf(s, "%23s%n", t, &n) != 1) return -1;
    p->tipo = tipo_de(t);
    int v[3];
    if (p->tipo < 0 || inteiros(s + n, 3, -12, 12, v) || v[0] < 0 || v[0] >= MAX_JOG) return -1;
    p->dono = v[0]; p->di = v[1]; p->dj = v[2];
    return 0;
}

#define ERRO(...) do { snprintf(erro, cap, __VA_ARGS__); return -1; } while (0)

int cenario_le_texto(const char *texto, const char *id, CenarioDef *d, char *erro, int cap)
{
    memset(d, 0, sizeof *d);
    d->nivel = NIVEL_NORMAL; d->ia = 1; d->semente = 1; d->ordem = 99;
    for (int j = 0; j < 2; j++) for (int r = 0; r < R_N; r++) d->rec[j][r] = -1;
    if (!id || !*id || strlen(id) >= sizeof d->id) ERRO("nome de arquivo inválido");
    for (const char *c = id; *c; c++) if (!islower((unsigned char)*c) && !isdigit((unsigned char)*c) && *c != '-') ERRO("nome de arquivo inválido (use a-z, 0-9 e -)");
    snprintf(d->id, sizeof d->id, "%s", id);
    const char *p = texto;
    int lin = 0, viu_tipo = 0, viu_prazo = 0;
    while (*p) {
        lin++;
        const char *fim = strchr(p, '\n'); size_t n = fim ? (size_t)(fim - p) : strlen(p);
        char l[400];
        if (n >= sizeof l) ERRO("linha %d: longa demais", lin);
        memcpy(l, p, n); l[n] = 0; p += n + (fim ? 1 : 0);
        char *h = strchr(l, '#'); if (h) *h = 0;
        size_t m = strlen(l); while (m && isspace((unsigned char)l[m - 1])) l[--m] = 0;
        char *c = l; while (*c == ' ' || *c == '\t') c++;
        if (!*c) continue;
        char chave[24]; int k = 0;
        while (*c && !isspace((unsigned char)*c) && k < 23) chave[k++] = *c++;
        chave[k] = 0;
        if (*c && !isspace((unsigned char)*c)) ERRO("linha %d: chave longa demais", lin);
        while (*c == ' ' || *c == '\t') c++;
        const char *v = c;
        if (!*v) ERRO("linha %d: '%s' sem valor", lin, chave);
        int x;
        if (!strcmp(chave, "nome") || !strcmp(chave, "nome.en")) {
            int i = chave[4] == '.';
            if (strlen(v) >= sizeof d->nome[i]) ERRO("linha %d: nome longo demais", lin);
            snprintf(d->nome[i], sizeof d->nome[i], "%s", v);
        } else if (!strcmp(chave, "objetivo") || !strcmp(chave, "objetivo.en")) {
            int i = chave[8] == '.';
            if (strlen(v) >= sizeof d->objetivo[i]) ERRO("linha %d: objetivo longo demais", lin);
            snprintf(d->objetivo[i], sizeof d->objetivo[i], "%s", v);
        } else if (!strcmp(chave, "tipo")) {
            d->tipo = 0;
            for (int t = 1; t < CEN_N; t++) if (!strcmp(v, CEN_ID[t])) d->tipo = t;
            if (!d->tipo) ERRO("linha %d: tipo '%s' desconhecido (defender, destruir, era)", lin, v);
            viu_tipo = 1;
        } else if (!strcmp(chave, "ordem")) { if (inteiro(v, 0, 99, &d->ordem)) ERRO("linha %d: ordem fora de 0–99", lin); }
        else if (!strcmp(chave, "prazo")) { if (inteiro(v, 30, 3600, &d->prazo_s)) ERRO("linha %d: prazo fora de 30–3600 s", lin); viu_prazo = 1; }
        else if (!strcmp(chave, "civ")) { if (inteiro(v, 0, CIV_N - 1, &d->civ)) ERRO("linha %d: civ deve ser 0 ou 1", lin); }
        else if (!strcmp(chave, "nivel")) { if (inteiro(v, 0, NIVEL_N - 1, &d->nivel)) ERRO("linha %d: nivel deve ser 0, 1 ou 2", lin); }
        else if (!strcmp(chave, "ia")) { if (inteiro(v, 0, 1, &d->ia)) ERRO("linha %d: ia deve ser 0 ou 1", lin); }
        else if (!strcmp(chave, "sem_centro")) { if (inteiro(v, 0, 1, &d->sem_centro)) ERRO("linha %d: sem_centro deve ser 0 ou 1", lin); }
        else if (!strcmp(chave, "semente")) { if (inteiro(v, 1, 999999, &x)) ERRO("linha %d: semente fora de 1–999999", lin); d->semente = (uint32_t)x; }
        else if (!strcmp(chave, "recursos") || !strcmp(chave, "recursos_ia")) {
            if (inteiros(v, R_N, 0, 20000, d->rec[chave[8] == '_'])) ERRO("linha %d: %s pede 4 números de 0 a 20000", lin, chave);
        } else if (!strcmp(chave, "alvo")) {
            if (le_poe(v, &d->alvo) || !ent_eh_predio(d->alvo.tipo)) ERRO("linha %d: alvo pede 'prédio dono di dj'", lin);
            d->tem_alvo = 1;
        } else if (!strcmp(chave, "onda")) {
            if (inteiros(v, 4, 0, 3600, d->onda) || d->onda[0] < 10 || d->onda[1] < 20 || d->onda[2] < 1 || d->onda[2] > 30 || d->onda[3] > 10)
                ERRO("linha %d: onda pede 'início(≥10 s) intervalo(≥20 s) soldados(1–30) aumento(0–10)'", lin);
            d->tem_onda = 1;
        } else if (!strcmp(chave, "poe")) {
            if (d->npoe >= CEN_MAX_POE) ERRO("linha %d: mais de %d 'poe'", lin, CEN_MAX_POE);
            if (le_poe(v, &d->poe[d->npoe])) ERRO("linha %d: poe pede 'tipo dono di dj' (di, dj de -12 a 12)", lin);
            d->npoe++;
        } else ERRO("linha %d: chave '%s' desconhecida", lin, chave);
    }
    if (!d->nome[0][0]) ERRO("falta 'nome'");
    if (!d->objetivo[0][0]) ERRO("falta 'objetivo'");
    if (!viu_tipo) ERRO("falta 'tipo'");
    if (d->tipo == CEN_DESTRUIR && !d->tem_alvo) ERRO("tipo destruir pede 'alvo'");
    if ((d->tipo == CEN_DEFENDER || d->tipo == CEN_ERA) && !viu_prazo) ERRO("tipo %s pede 'prazo'", CEN_ID[d->tipo]);
    if (d->tipo == CEN_DEFENDER && !d->tem_onda) ERRO("tipo defender pede 'onda'");
    return 0;
}

int cenario_le(const char *arq, CenarioDef *d, char *erro, int cap)
{
    FILE *f = fopen(arq, "r");
    if (!f) { snprintf(erro, cap, "não abre"); return -1; }
    char b[8192]; size_t n = fread(b, 1, sizeof b - 1, f); int maior = !feof(f) && fgetc(f) != EOF; fclose(f);
    if (maior) { snprintf(erro, cap, "arquivo grande demais"); return -1; }
    b[n] = 0;
    if (memchr(b, 0, n)) { snprintf(erro, cap, "arquivo binário"); return -1; }
    const char *base = strrchr(arq, '/'); base = base ? base + 1 : arq;
    char id[32]; snprintf(id, sizeof id, "%s", base);
    char *ext = strstr(id, ".cen"); if (!ext || ext[4]) { snprintf(erro, cap, "extensão não é .cen"); return -1; }
    *ext = 0;
    return cenario_le_texto(b, id, d, erro, cap);
}

static int cmp_def(const void *a, const void *b)
{
    const CenarioDef *x = a, *y = b;
    return x->ordem != y->ordem ? x->ordem - y->ordem : strcmp(x->id, y->id);
}

int cenario_lista(const char *dir, CenarioDef *v, int max)
{
    DIR *d = opendir(dir);
    if (!d) return 0;
    int n = 0; struct dirent *e;
    while ((e = readdir(d)) && n < max) {
        size_t l = strlen(e->d_name);
        if (l < 5 || strcmp(e->d_name + l - 4, ".cen")) continue;
        char arq[600], erro[160]; snprintf(arq, sizeof arq, "%s/%s", dir, e->d_name);
        if (cenario_le(arq, &v[n], erro, sizeof erro)) { fprintf(stderr, "imperios: cenário %s recusado: %s\n", e->d_name, erro); continue; }
        n++;
    }
    closedir(d);
    qsort(v, n, sizeof *v, cmp_def);
    return n;
}

/* ladrilho livre mais perto de (i, j) para uma unidade, ou o canto livre de um prédio t × t */
static int acha_lugar(const Jogo *g, int t, int *i, int *j)
{
    for (int r = 0; r < 10; r++)
        for (int b = -r; b <= r; b++) for (int a = -r; a <= r; a++) {
            if (abs(a) != r && abs(b) != r) continue;
            int i0 = *i + a, j0 = *j + b, ok = 1;
            if (!t) { if (mapa_livre(g, i0, j0)) { *i = i0; *j = j0; return 1; } continue; }
            if (i0 < 1 || j0 < 1 || i0 + t >= MAPA - 1 || j0 + t >= MAPA - 1) continue;
            for (int y = j0; y < j0 + t && ok; y++) for (int x = i0; x < i0 + t && ok; x++)
                if (g->ocup[y * MAPA + x] != NADA || g->ter[y * MAPA + x] == TER_AGUA) ok = 0;
            if (ok) { *i = i0; *j = j0; return 1; }
        }
    return 0;
}

static int poe(Jogo *g, const CenPoe *p)
{
    int bi, bj; jogo_base(p->dono, &bi, &bj);
    int sg = p->dono ? -1 : 1;                       /* deslocamento espelhado: "à frente" vale para os dois lados */
    int i = bi + sg * p->di, j = bj - sg * p->dj, t = TJ(g, p->dono, p->tipo)->tam;
    if (t) {   /* tira árvores no caminho (prédios do cenário vêm prontos) */
        int i0 = i - t / 2, j0 = j - t / 2;
        for (int y = j0; y < j0 + t; y++) for (int x = i0; x < i0 + t; x++)
            if (x >= 0 && y >= 0 && x < MAPA && y < MAPA && g->ocup[y * MAPA + x] != NADA) {
                Ent *e = &g->e[g->ocup[y * MAPA + x]];
                if (e->dono == DONO_NATUREZA) ent_tira(g, e);
            }
        i = i0; j = j0;
        if (!acha_lugar(g, t, &i, &j)) return NADA;
        return ent_cria(g, p->tipo, p->dono, i * SUB + t * SUB / 2, j * SUB + t * SUB / 2);
    }
    if (!acha_lugar(g, 0, &i, &j)) return NADA;
    return ent_cria(g, p->tipo, p->dono, i * SUB + SUB / 2, j * SUB + SUB / 2);
}

void cenario_monta(Jogo *g, const CenarioDef *d)
{
    jogo_novo(g, d->semente, d->civ, 1 - d->civ);
    for (int j = 0; j < MAX_JOG; j++) for (int r = 0; r < R_N; r++) if (d->rec[j][r] >= 0) g->jog[j].recursos[r] = d->rec[j][r] * 10;
    if (d->sem_centro)
        for (int k = 0; k < g->nent; k++) if (g->e[k].vivo && g->e[k].dono == JOG_VERMELHO) ent_tira(g, &g->e[k]);
    Cenario *c = &g->cen;
    memset(c, 0, sizeof *c);
    c->tipo = d->tipo; snprintf(c->id, sizeof c->id, "%s", d->id);
    c->prazo = (uint32_t)d->prazo_s * 10; c->alvo = NADA;
    if (d->tem_alvo) { c->alvo = poe(g, &d->alvo); c->alvo_tipo = d->alvo.tipo; }
    if (d->tem_onda) { c->onda_ini = d->onda[0] * 10; c->onda_cada = d->onda[1] * 10; c->onda_n = d->onda[2]; c->onda_cresce = d->onda[3]; }
    for (int n = 0; n < d->npoe; n++) poe(g, &d->poe[n]);
    g->ia_ligada[JOG_VERMELHO] = d->ia;
    g->ia_nivel[JOG_VERMELHO] = d->nivel;
    g->passo = 0;
    jogo_passo(g);          /* ocupação, população e névoa como numa partida nova */
    g->passo = 0;
}

int cenario_restante_s(const Jogo *g)
{
    if (!g->cen.tipo || !g->cen.prazo) return 0;
    return g->passo >= g->cen.prazo ? 0 : (int)((g->cen.prazo - g->passo + 9) / 10);
}

/* onda do roteiro (defender): soldados nascem perto da base vermelha e atacam em movimento o centro azul */
static void onda(Jogo *g)
{
    Cenario *c = &g->cen;
    int alvo = NADA;
    for (int k = 0; k < g->nent; k++) if (g->e[k].vivo && g->e[k].tipo == T_CENTRO && g->e[k].dono == JOG_AZUL) { alvo = k; break; }
    if (alvo == NADA) return;
    int bi, bj; jogo_base(JOG_VERMELHO, &bi, &bj);
    Cmd cmd; memset(&cmd, 0, sizeof cmd);
    cmd.tipo = C_AMOVER; cmd.jog = JOG_VERMELHO; cmd.x = g->e[alvo].x; cmd.y = g->e[alvo].y; cmd.alvo = NADA;
    int n = c->onda_n + c->ondas * c->onda_cresce;
    for (int q = 0; q < n && cmd.n < 64; q++) {
        int i = bi - 5, j = bj + 5;                      /* à frente da base vermelha, do lado da azul */
        if (!acha_lugar(g, 0, &i, &j)) break;
        int k = ent_cria(g, q % 3 == 2 ? T_ESCAR : T_INF, JOG_VERMELHO, i * SUB + SUB / 2, j * SUB + SUB / 2);
        if (k == NADA) break;
        cmd.ids[cmd.n++] = (int16_t)k;
    }
    if (cmd.n && g->ncmds < MAX_CMDS) g->cmds[g->ncmds++] = cmd;
    c->ondas++;
}

void cenario_passo(Jogo *g)
{
    Cenario *c = &g->cen;
    if (c->onda_cada && g->vencedor < 0 && g->passo >= c->onda_ini && (g->passo - c->onda_ini) % c->onda_cada == 0) onda(g);
    if (g->vencedor >= 0) return;
    int centro_azul = 0;
    for (int k = 0; k < g->nent; k++) if (g->e[k].vivo && g->e[k].tipo == T_CENTRO && g->e[k].dono == JOG_AZUL && g->e[k].estado != E_MORTO) centro_azul = 1;
    switch (c->tipo) {
    case CEN_DEFENDER:
        if (!centro_azul) g->vencedor = JOG_VERMELHO;
        else if (g->passo + 1 >= c->prazo) g->vencedor = JOG_AZUL;
        break;
    case CEN_DESTRUIR: {
        const Ent *a = c->alvo >= 0 && c->alvo < g->nent ? &g->e[c->alvo] : NULL;
        if (!a || !a->vivo || a->tipo != c->alvo_tipo || a->dono != JOG_VERMELHO || a->estado == E_MORTO) g->vencedor = JOG_AZUL;
        else if (!centro_azul || (c->prazo && g->passo + 1 >= c->prazo)) g->vencedor = JOG_VERMELHO;
        break; }
    case CEN_ERA:
        if (g->jog[JOG_AZUL].era >= 2) g->vencedor = JOG_AZUL;
        else if (!centro_azul || g->passo + 1 >= c->prazo) g->vencedor = JOG_VERMELHO;
        break;
    }
}

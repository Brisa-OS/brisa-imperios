/* ranking.c — ranking local e perfil do jogador (ver ranking.h). Sem SDL: testado no imperios --teste. */
#include "ranking.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/stat.h>

static const char *CIV_ID[2] = {"atenas", "roma"};

void ranking_nome_limpo(char *dst, const char *src)
{
    size_t n = 0;
    for (const unsigned char *s = (const unsigned char *)src; *s && n < RANK_NOME - 1; ) {
        int len = *s < 0x80 ? 1 : (*s & 0xE0) == 0xC0 ? 2 : (*s & 0xF0) == 0xE0 ? 3 : (*s & 0xF8) == 0xF0 ? 4 : 0;
        if (!len) { s++; continue; }                                   /* byte de continuação solto */
        int ok = 1;
        for (int k = 1; k < len; k++) if ((s[k] & 0xC0) != 0x80) ok = 0;
        if (!ok) { s++; continue; }
        if (len == 1 && (*s < 0x20 || *s == 0x7F)) {                  /* tab, \n e controle viram um espaço */
            if (n && dst[n - 1] != ' ') dst[n++] = ' ';
            s++; continue;
        }
        if (n + len > RANK_NOME - 1) break;                            /* não corta letra no meio */
        memcpy(dst + n, s, len); n += len; s += len;
    }
    while (n && dst[n - 1] == ' ') n--;
    size_t i = 0; while (i < n && dst[i] == ' ') i++;
    memmove(dst, dst + i, n - i); dst[n - i] = 0;
}

void ranking_novo_id(char *id)
{
    unsigned char b[8] = {0};
    int fd = open("/dev/urandom", O_RDONLY);
    if (fd < 0 || read(fd, b, 8) != 8) { unsigned x = (unsigned)time(NULL) ^ (unsigned)getpid(); for (int k = 0; k < 8; k++) { x = x * 1103515245u + 12345u; b[k] = x >> 16; } }
    if (fd >= 0) close(fd);
    for (int k = 0; k < 8; k++) sprintf(id + 2 * k, "%02x", b[k]);
}

void ranking_data(char *d, time_t t)
{
    struct tm tm; localtime_r(&t, &tm);
    strftime(d, 17, "%Y-%m-%dT%H:%M", &tm);
}

static int cmp_partida(const void *a, const void *b)
{
    const Partida *x = a, *y = b;
    /* pontos primeiro (20/12): a vitória já entra nos pontos; uma derrota trabalhada fica acima de uma vitória vazia */
    if (x->pontos != y->pontos) return y->pontos - x->pontos;
    if (x->vitoria != y->vitoria) return y->vitoria - x->vitoria;
    if (x->tempo_s != y->tempo_s) return x->vitoria ? x->tempo_s - y->tempo_s : y->tempo_s - x->tempo_s;
    return strcmp(x->data, y->data);
}

void ranking_ordena(Partida *v, int n) { qsort(v, n, sizeof *v, cmp_partida); }

int ranking_insere(Partida *v, int n, int max, const Partida *p)
{
    if (n < max) v[n++] = *p;
    else {   /* cheio: entra no lugar do último se for melhor */
        ranking_ordena(v, n);
        if (cmp_partida(p, &v[n - 1]) < 0) v[n - 1] = *p;
    }
    ranking_ordena(v, n);
    return n;
}

int ranking_filtra(const Partida *v, int n, int civ, int *idx, int max)
{
    int m = 0;
    for (int k = 0; k < n && m < max; k++) if (!v[k].cenario[0] && (civ < 0 || v[k].civ == civ)) idx[m++] = k;
    return m;
}
int ranking_filtra_cen(const Partida *v, int n, const char *cen, int *idx, int max)
{
    int m = 0;
    for (int k = 0; k < n && m < max; k++) if (cen && *cen && !strcmp(v[k].cenario, cen)) idx[m++] = k;
    return m;
}

static char *campo(char **s)
{
    char *c = *s; if (!c) return NULL;
    char *t = strchr(c, '\t');
    if (t) { *t = 0; *s = t + 1; } else *s = NULL;
    return c;
}

int ranking_carrega(const char *arq, Partida *v, int max)
{
    FILE *f = fopen(arq, "r");
    if (!f) return 0;
    char l[512]; int n = 0;
    while (n < max && fgets(l, sizeof l, f)) {
        l[strcspn(l, "\r\n")] = 0;
        if (!l[0] || l[0] == '#') continue;
        char *s = l, *c[10];
        int k = 0;
        for (; k < 10; k++) if (!(c[k] = campo(&s))) break;
        if (k < 8) continue;                                           /* linha estragada: ignora */
        Partida p; memset(&p, 0, sizeof p);
        snprintf(p.id, sizeof p.id, "%s", c[0]); snprintf(p.data, sizeof p.data, "%s", c[1]);
        ranking_nome_limpo(p.nome, c[2]);
        p.civ = !strcmp(c[3], "roma"); p.dif = !strcmp(c[4], "dificil") ? 2 : !strcmp(c[4], "normal") ? 1 : 0;
        p.vitoria = !strcmp(c[5], "vitoria");
        p.tempo_s = atoi(c[6]); p.pontos = atoi(c[7]);
        if (k > 8) snprintf(p.aparelho, sizeof p.aparelho, "%s", c[8]);
        if (k > 9) for (int q = 0; c[9][q] && q < (int)sizeof p.cenario - 1; q++) {   /* só a-z 0-9 - */
            char ch = c[9][q];
            if (!((ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9') || ch == '-')) { p.cenario[0] = 0; break; }
            p.cenario[q] = ch; p.cenario[q + 1] = 0;
        }
        if (strlen(p.id) != 16 || p.tempo_s < 0) continue;
        v[n++] = p;
    }
    fclose(f);
    ranking_ordena(v, n);
    return n;
}

int grava_atomico(const char *arq, const char *conteudo, size_t len)
{
    char tmp[600]; snprintf(tmp, sizeof tmp, "%s.novo", arq);
    int fd = open(tmp, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd < 0) return -1;
    size_t feito = 0;
    while (feito < len) { ssize_t w = write(fd, conteudo + feito, len - feito); if (w <= 0) { close(fd); unlink(tmp); return -1; } feito += w; }
    if (fsync(fd) || close(fd)) { unlink(tmp); return -1; }
    return rename(tmp, arq);
}

static const char *DIF_ID[3] = {"facil", "normal", "dificil"};

int ranking_grava(const char *arq, const Partida *v, int n)
{
    size_t cap = 160 + (size_t)n * 180, len = 0;
    char *b = malloc(cap);
    if (!b) return -1;
    len += snprintf(b + len, cap - len, "# brisa-imperios ranking v1\n# id\tdata\tnome\tciv\tdificuldade\tresultado\ttempo_s\tpontos\taparelho\tcenario\n");
    for (int k = 0; k < n; k++)
        len += snprintf(b + len, cap - len, "%s\t%s\t%s\t%s\t%s\t%s\t%d\t%d\t%s%s%s\n", v[k].id, v[k].data, v[k].nome,
                        CIV_ID[v[k].civ & 1], DIF_ID[v[k].dif >= 0 && v[k].dif < 3 ? v[k].dif : 0], v[k].vitoria ? "vitoria" : "derrota", v[k].tempo_s, v[k].pontos, v[k].aparelho,
                        v[k].cenario[0] ? "\t" : "", v[k].cenario);
    int r = grava_atomico(arq, b, len);
    free(b);
    return r;
}

const char *ranking_dir(void)
{
    static char d[400];   /* sem cache (20/12): o --teste troca o IMPERIOS_PERFIL no meio e o diretório antigo já foi apagado */
    const char *e = getenv("IMPERIOS_PERFIL");
    if (e && *e) snprintf(d, sizeof d, "%s", e);
    else snprintf(d, sizeof d, "%s/.local/share/brisa-imperios", getenv("HOME") ? getenv("HOME") : "/root");
    char p[400];   /* mkdir -p */
    for (char *s = d + 1; ; s++) {
        if (*s == '/' || !*s) { snprintf(p, sizeof p, "%.*s", (int)(s - d), d); mkdir(p, 0755); }
        if (!*s) break;
    }
    return d;
}

int perfil_carrega(Perfil *p)
{
    memset(p, 0, sizeof *p); p->abertura = 1; p->vagas = 3;
    char arq[450]; snprintf(arq, sizeof arq, "%s/perfil", ranking_dir());
    FILE *f = fopen(arq, "r");
    if (f) {
        char l[256];
        while (fgets(l, sizeof l, f)) {
            l[strcspn(l, "\r\n")] = 0;
            if (!strncmp(l, "nome=", 5)) ranking_nome_limpo(p->nome, l + 5);
            else if (!strncmp(l, "abertura=", 9)) p->abertura = atoi(l + 9) != 0;
            else if (!strncmp(l, "tutorial=", 9)) p->tutorial = atoi(l + 9) != 0;
            else if (!strncmp(l, "idioma=", 7)) snprintf(p->idioma, sizeof p->idioma, "%.2s", l + 7);
            else if (!strncmp(l, "vagas=", 6)) { int v = atoi(l + 6); p->vagas = v < 1 ? 1 : v > 9 ? 9 : v; }
            else if (!strncmp(l, "aparelho=", 9) && strlen(l + 9) == 16) snprintf(p->aparelho, sizeof p->aparelho, "%s", l + 9);
        }
        fclose(f);
    }
    if (!p->aparelho[0]) ranking_novo_id(p->aparelho);
    return p->nome[0] != 0;
}

int perfil_grava(const Perfil *p)
{
    char arq[450], b[256];
    snprintf(arq, sizeof arq, "%s/perfil", ranking_dir());
    int len = snprintf(b, sizeof b, "nome=%s\nabertura=%d\naparelho=%s\nvagas=%d\ntutorial=%d\n%s%s%s", p->nome, p->abertura, p->aparelho,
                       p->vagas < 1 ? 1 : p->vagas > 9 ? 9 : p->vagas, p->tutorial, p->idioma[0] ? "idioma=" : "", p->idioma, p->idioma[0] ? "\n" : "");
    return grava_atomico(arq, b, len);
}

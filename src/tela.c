/* tela.c — desenho (SDL2 + renderizador GLES2), interface de toque, som e o laço do jogo. GPL-3.0-ou-posterior.
 * Fase 2 (jogo mínimo): 2 civilizações, 6 unidades, 8 prédios, 4 recursos, 2 eras.
 * Arte: atlas paletizados da linha de arte (0 A.D., CC BY-SA 3.0), quadros recortados, tingidos com a cor do jogador
 * ao carregar; zoom 2× carregado só quando é usado. Terreno com bordas suaves numa textura-cache.
 * Toque (docs/29 §5; revisto em 21/12 após teste de uso): toque curto = selecionar / ordem contextual; arrastar 1 dedo = mover a
 * câmera (sempre, com ou sem seleção); segurar 0,5 s e arrastar = caixa; segurar 0,5 s e soltar = menu de ordens; toque
 * duplo = todas do mesmo tipo na tela; 2 dedos = rolar; pinça = zoom contínuo; botão Desmarcar; minimapa = pular/rolar.
 * Ritmo: 30 q/s com toque, 20 q/s depois de 8 s sem toque, e só por evento em pausa (CPU em repouso). */
#include "jogo.h"
#include <SDL2/SDL.h>
#include <SDL2/SDL_image.h>
#include <SDL2/SDL_ttf.h>
#include <SDL2/SDL_mixer.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <unistd.h>
#include <signal.h>
#include <time.h>
/* SIGTERM/SIGINT/SIGHUP (20/12): pedido de saída por flag própria, conferida a cada volta do laço E durante a carga da arte
 * e dos sons. No tablet, o SIGTERM logo depois de abrir levou ~7 s: o jogo ainda carregava a arte do UBI (vários segundos)
 * e só via o pedido no laço; a desmontagem em si leva ~0,6 s. */
static volatile sig_atomic_t sair_sinal;
static struct timespec t_sinal;   /* quando chegou (clock_gettime é seguro em tratador de sinal) */
static void pede_saida(int s) { (void)s; if (!sair_sinal) clock_gettime(CLOCK_MONOTONIC, &t_sinal); sair_sinal = 1; }
static long ms_desde(const struct timespec *t) { struct timespec a; clock_gettime(CLOCK_MONOTONIC, &a); return (a.tv_sec - t->tv_sec) * 1000 + (a.tv_nsec - t->tv_nsec) / 1000000; }
static struct timespec t_inicio;

int teste_roda(FILE *f);
void idioma_inicia(const char *forcado);
const char *idioma_atual(void);
void idioma_define(const char *cod);
const char *TR(const char *pt);

/* ------------------------------------------------------------------ arte */
typedef struct { char nome[24]; int dirs, quadros, ms, ax, ay; int *fr; SDL_Texture *tex; } Anim;   /* fr: x y w h dx dy */
typedef struct { char grupo[32]; int z, cor, estado, n; float passada; Anim an[12]; } Atlas;       /* estado 1 ok, -1 falhou */
/* passada: ladrilhos que o ciclo do "walk" cobre (arte/passada.py); > 0 = quadro do andar pela distância, não pelo relógio */
#define MAX_ATLAS 128
static Atlas atlas[MAX_ATLAS];
static int natlas;
static SDL_Texture *ter_tex[2];
static int ter_cw[2], ter_ch[2], ter_tw[2], ter_th[2], ter_bloco = 4;
static SDL_Texture *sombra_tex;
static const SDL_Color COR_JOG[3] = {{46, 104, 222, 255}, {214, 48, 38, 255}, {200, 200, 200, 255}};
static const SDL_Color COR_REC[R_N] = {{170, 115, 60, 255}, {210, 90, 70, 255}, {200, 200, 195, 255}, {240, 196, 50, 255}};   /* ouro dourado (22/12) */
#ifndef DADOS_PADRAO
#define DADOS_PADRAO "dados"   /* pacote da loja: -DDADOS_PADRAO=\"/usr/share/brisa-imperios/dados\" */
#endif
static char dir_dados[512] = DADOS_PADRAO;
static long bytes_tex;
static int z2_carregado;

static SDL_Window *win;
static SDL_Renderer *ren;
/* GL cuidadoso (20/12, investigação dos travamentos da GPU lima): textura nunca é destruída no meio do quadro, vai para o
 * lixo e sai depois do SDL_RenderPresent; antes de sair do processo, glFinish (nada de job da GPU no ar quando o kernel
 * desmonta o espaço de endereços). IMPERIOS_GL_ANTIGO=1 volta ao comportamento antigo (para reproduzir). */
static int gl_antigo;
static void (*gl_finish)(void);
static SDL_Texture *tex_lixo_v[64]; static int ntex_lixo;
static void tex_lixo_esvazia(void)
{
    if (!ntex_lixo) return;
    for (int k = 0; k < ntex_lixo; k++) SDL_DestroyTexture(tex_lixo_v[k]);
    ntex_lixo = 0;
}
static void tex_destroi(SDL_Texture *t)
{
    if (!t) return;
    if (gl_antigo) { SDL_DestroyTexture(t); return; }
    if (ntex_lixo == 64) { SDL_RenderFlush(ren); if (gl_finish) gl_finish(); tex_lixo_esvazia(); }
    tex_lixo_v[ntex_lixo++] = t;
}
static void apresenta_quadro(void)
{
    SDL_RenderPresent(ren);
    tex_lixo_esvazia();
}
static TTF_Font *fonte, *fonte_g;
static int W = 800, H = 480;

static void tinge(SDL_Surface *s, SDL_Surface *m, SDL_Color c)
{
    Uint32 *p = s->pixels, *q = m->pixels;
    int n = s->w * s->h;
    for (int k = 0; k < n; k++) {
        Uint8 mr, mg, mb, ma, r, g, b, a;
        SDL_GetRGBA(q[k], m->format, &mr, &mg, &mb, &ma);
        if (mr < 128) continue;
        SDL_GetRGBA(p[k], s->format, &r, &g, &b, &a);
        int l = (r * 77 + g * 150 + b * 29) >> 8;
        int R = c.r * l / 120, G = c.g * l / 120, B = c.b * l / 120;
        p[k] = SDL_MapRGBA(s->format, R > 255 ? 255 : R, G > 255 ? 255 : G, B > 255 ? 255 : B, a);
    }
}

/* carrega um grupo (ex.: "hoplita_atenas") num zoom e numa cor (2 = sem tingir); uma textura por animação */
static Atlas *atlas_de(const char *grupo, int z, int cor)
{
    for (int k = 0; k < natlas; k++)
        if (atlas[k].z == z && atlas[k].cor == cor && !strcmp(atlas[k].grupo, grupo)) return atlas[k].estado > 0 ? &atlas[k] : NULL;
    if (sair_sinal) return NULL;   /* pedido de saída durante a carga: não carrega mais nada (o que já carregou continua valendo) */
    if (natlas >= MAX_ATLAS) return NULL;
    Atlas *A = &atlas[natlas++];
    memset(A, 0, sizeof *A);
    snprintf(A->grupo, sizeof A->grupo, "%s", grupo); A->z = z; A->cor = cor; A->estado = -1;
    char p[700], arq[128] = "", masc[128] = "";
    static char linha[65536];
    snprintf(p, sizeof p, "%s/%s_%dx.txt", dir_dados, grupo, z);
    FILE *f = fopen(p, "r");
    if (!f) { fprintf(stderr, "imperios: falta %s\n", p); return NULL; }
    while (fgets(linha, sizeof linha, f)) {
        if (!strncmp(linha, "arquivo ", 8)) sscanf(linha + 8, "%127s", arq);
        else if (!strncmp(linha, "passada walk ", 13)) A->passada = strtof(linha + 13, NULL);
        else if (!strncmp(linha, "mascara ", 8)) sscanf(linha + 8, "%127s", masc);
        else if (!strncmp(linha, "anim ", 5) && A->n < 12) {
            Anim *an = &A->an[A->n];
            sscanf(linha + 5, "%23s %d %d %d %d %d", an->nome, &an->dirs, &an->quadros, &an->ms, &an->ax, &an->ay);
        } else if (!strncmp(linha, "fr ", 3) && A->n < 12) {
            Anim *an = &A->an[A->n];
            int n = an->dirs * an->quadros;
            an->fr = calloc(6 * n, sizeof(int));
            char *s = linha + 3;
            for (int k = 0; k < 6 * n; k++) an->fr[k] = (int)strtol(s, &s, 10);
            A->n++;
        }
    }
    fclose(f);
    snprintf(p, sizeof p, "%s/%s", dir_dados, arq);
    SDL_Surface *s0 = IMG_Load(p);
    if (!s0) { fprintf(stderr, "imperios: %s: %s\n", p, IMG_GetError()); return NULL; }
    SDL_Surface *s = SDL_ConvertSurfaceFormat(s0, SDL_PIXELFORMAT_RGBA32, 0);
    SDL_FreeSurface(s0);
    SDL_Surface *m = NULL;
    if (cor < 2 && masc[0]) {
        snprintf(p, sizeof p, "%s/%s", dir_dados, masc);
        SDL_Surface *m0 = IMG_Load(p);
        if (m0) { m = SDL_ConvertSurfaceFormat(m0, SDL_PIXELFORMAT_RGBA32, 0); SDL_FreeSurface(m0); }
    }
    for (int k = 0; k < A->n; k++) {
        Anim *an = &A->an[k];
        int n = an->dirs * an->quadros, x0 = 1 << 30, y0 = 1 << 30, x1 = 0, y1 = 0;
        for (int q = 0; q < n; q++) {
            int *r = &an->fr[6 * q];
            if (r[0] < x0) x0 = r[0];
            if (r[1] < y0) y0 = r[1];
            if (r[0] + r[2] > x1) x1 = r[0] + r[2];
            if (r[1] + r[3] > y1) y1 = r[1] + r[3];
        }
        for (int q = 0; q < n; q++) { an->fr[6 * q] -= x0; an->fr[6 * q + 1] -= y0; }
        SDL_Rect r = {x0, y0, x1 - x0, y1 - y0};
        SDL_Surface *b = SDL_CreateRGBSurfaceWithFormat(0, r.w, r.h, 32, SDL_PIXELFORMAT_RGBA32);
        SDL_SetSurfaceBlendMode(s, SDL_BLENDMODE_NONE);
        SDL_BlitSurface(s, &r, b, NULL);
        if (m) {
            SDL_Surface *bm = SDL_CreateRGBSurfaceWithFormat(0, r.w, r.h, 32, SDL_PIXELFORMAT_RGBA32);
            SDL_SetSurfaceBlendMode(m, SDL_BLENDMODE_NONE);
            SDL_BlitSurface(m, &r, bm, NULL);
            tinge(b, bm, COR_JOG[cor]);
            SDL_FreeSurface(bm);
        }
        an->tex = SDL_CreateTextureFromSurface(ren, b);
        if (an->tex) SDL_SetTextureScaleMode(an->tex, SDL_ScaleModeLinear);   /* zoom contínuo: escala fracionária */
        bytes_tex += (long)r.w * r.h * 4;
        SDL_FreeSurface(b);
    }
    SDL_FreeSurface(s);
    if (m) SDL_FreeSurface(m);
    A->estado = 1;
    return A;
}

static Anim *anim_em(Atlas *A, const char *nome)
{
    if (!A) return NULL;
    for (int k = 0; k < A->n; k++) if (!strcmp(A->an[k].nome, nome)) return &A->an[k];
    return NULL;
}

static int carrega_terreno(int z)
{
    if (sair_sinal) return 1;
    char p[700];
    snprintf(p, sizeof p, "%s/terreno_%dx.png", dir_dados, z);
    SDL_Surface *s = IMG_Load(p);
    if (!s) { fprintf(stderr, "imperios: %s: %s\n", p, IMG_GetError()); return 0; }
    ter_tex[z - 1] = SDL_CreateTextureFromSurface(ren, s);
    ter_tw[z - 1] = s->w; ter_th[z - 1] = s->h;
    bytes_tex += (long)s->w * s->h * 4;
    ter_cw[z - 1] = 64 * z + 2; ter_ch[z - 1] = 32 * z + 2;
    SDL_FreeSurface(s);
    return ter_tex[z - 1] != NULL;
}

static void cria_sombra(void)
{
    SDL_Surface *s = SDL_CreateRGBSurfaceWithFormat(0, 32, 16, 32, SDL_PIXELFORMAT_RGBA32);
    Uint32 *p = s->pixels;
    for (int y = 0; y < 16; y++)
        for (int x = 0; x < 32; x++) {
            float dx = (x - 15.5f) / 16, dy = (y - 7.5f) / 8, d = dx * dx + dy * dy;
            int a = d < 1 ? (int)(110 * (1 - d)) : 0;
            p[y * 32 + x] = SDL_MapRGBA(s->format, 0, 0, 0, a);
        }
    sombra_tex = SDL_CreateTextureFromSurface(ren, s);
    SDL_SetTextureBlendMode(sombra_tex, SDL_BLENDMODE_BLEND);
    SDL_FreeSurface(s);
}

/* ------------------------------------------------------------------ texto (cache) */
typedef struct { char s[160]; int g; SDL_Color c; SDL_Texture *t; int w, h; unsigned uso; } TxtCache;   /* 160: frases do menu e do tutorial (com 64 eram recriadas a cada quadro) */
static TxtCache txc[128];
static unsigned txuso;
static int texto(const char *s, int x, int y, int grande, SDL_Color c, int centro);
/* parágrafo com quebra de linha pela largura (fonte normal); devolve o y da linha seguinte */
static int paragrafo(const char *s, int x, int y, int larg, SDL_Color c)
{
    char l[400] = ""; const char *p = s;
    while (p && *p) {
        const char *esp = strchr(p, ' '); size_t n = esp ? (size_t)(esp - p) : strlen(p);
        char t[400]; snprintf(t, sizeof t, "%s%s%.*s", l, l[0] ? " " : "", (int)n, p);
        int w = 0, h = 0; if (fonte) TTF_SizeUTF8(fonte, t, &w, &h);
        if (w > larg && l[0]) { texto(l, x, y, 0, c, 0); y += 24; snprintf(l, sizeof l, "%.*s", (int)n, p); }
        else snprintf(l, sizeof l, "%s", t);
        p = esp ? esp + 1 : NULL;
    }
    if (l[0]) { texto(l, x, y, 0, c, 0); y += 24; }
    return y;
}
static int texto(const char *s, int x, int y, int grande, SDL_Color c, int centro)
{
    if (!fonte || !s || !*s) return 0;
    TxtCache *e = NULL, *velho = &txc[0];
    for (int k = 0; k < 128; k++) {
        if (txc[k].t && txc[k].g == grande && !memcmp(&txc[k].c, &c, sizeof c) && !strcmp(txc[k].s, s)) { e = &txc[k]; break; }
        if (txc[k].uso < velho->uso) velho = &txc[k];
    }
    if (!e) {
        e = velho;
        if (e->t) tex_destroi(e->t);
        e->t = NULL;
        SDL_Surface *sf = TTF_RenderUTF8_Blended(grande ? fonte_g : fonte, s, c);
        if (!sf) return 0;
        e->t = SDL_CreateTextureFromSurface(ren, sf);
        e->w = sf->w; e->h = sf->h;
        SDL_FreeSurface(sf);
        snprintf(e->s, sizeof e->s, "%s", s); e->g = grande; e->c = c;
    }
    e->uso = ++txuso;
    SDL_Rect r = {centro ? x - e->w / 2 : x, centro ? y - e->h / 2 : y, e->w, e->h};
    SDL_RenderCopy(ren, e->t, NULL, &r);
    return e->w;
}

/* ------------------------------------------------------------------ som (SDL2_mixer; sons do 0 A.D., CC BY-SA 3.0) */
enum { S_CLIQUE, S_ORDEM, S_GOLPE, S_FLECHA, S_MORTE, S_PRONTO, S_TREINOU, S_ERA, S_ALERTA, S_N };
static const char *SOM_NOME[S_N] = {"clique", "ordem", "golpe", "flecha", "morte", "pronto", "treinou", "era", "alerta"};
static Mix_Chunk *som[S_N];
static Uint32 som_ult[S_N];
static int som_ligado = 1, sons_carregados;
static SDL_atomic_t som_pronto;   /* 1 quando o fio do áudio terminou (som_ok = SDL_AtomicGet) */
#define som_ok SDL_AtomicGet(&som_pronto)
/* O áudio abre num fio à parte (20/12): o Mix_OpenAudio (ALSA) leva de 0,1 a 0,9 s no tablet e não dá para
 * interromper; no fio, a abertura e um SIGTERM nessa hora não esperam por ele (a saída não fecha o áudio). */
static int som_fio(void *u)
{
    (void)u;
    Mix_Init(MIX_INIT_OGG);
    if (Mix_OpenAudio(22050, AUDIO_S16SYS, 1, 2048) < 0) { fprintf(stderr, "imperios: Mix_OpenAudio: %s\n", Mix_GetError()); return 0; }
    Mix_AllocateChannels(8);
    { int fq = 0, ch = 0; Uint16 fm = 0; Mix_QuerySpec(&fq, &fm, &ch);
      fprintf(stderr, "imperios: áudio aberto %ld ms (%d Hz, %d canais, formato 0x%x)\n", ms_desde(&t_inicio), fq, ch, fm); }
    for (int k = 0; k < S_N && !sair_sinal; k++) {
        char p[700];
        /* OGG decodificado no fio do áudio (não atrasa a abertura). 20/12: as cópias em WAV PCM deixavam o fio
         * SDLAudioP2 em ~11% de CPU depois de tocar (OGG: 0%); voltamos ao OGG original */
        snprintf(p, sizeof p, "%s/som/%s.ogg", dir_dados, SOM_NOME[k]);
        som[k] = Mix_LoadWAV(p);
        if (som[k]) { sons_carregados++; Mix_VolumeChunk(som[k], k == S_GOLPE || k == S_FLECHA ? 48 : 80); }
    }
    SDL_AtomicSet(&som_pronto, 1);
    return 0;
}
static void som_inicia(int mudo)
{
    if (mudo) return;
    if (SDL_InitSubSystem(SDL_INIT_AUDIO) < 0) { fprintf(stderr, "imperios: sem áudio: %s\n", SDL_GetError()); return; }
    SDL_Thread *f = getenv("IMPERIOS_SOM_SINCRONO") ? NULL : SDL_CreateThread(som_fio, "som", NULL);
    if (f) SDL_DetachThread(f); else som_fio(NULL);
}
static void toca(int k, Uint32 intervalo)
{
    if (!som_ok || !som_ligado || !som[k]) return;
    Uint32 a = SDL_GetTicks();
    if (som_ult[k] && a - som_ult[k] < intervalo) return;
    som_ult[k] = a;
    Mix_PlayChannel(-1, som[k], 0);
}

/* ------------------------------------------------------------------ estado da interface */
static Jogo G;
/* Zoom contínuo (teste de uso, 21/12): "escala" = px de tela por px do mundo (0,75×–2,5×), seguindo a pinça. "zoom" é o
 * nível da arte (atlas 1× ou 2×: 2× a partir de 1,45×, volta abaixo de 1,3×). O mundo é desenhado em coordenadas "virtuais"
 * (px da arte do nível zoom) com SDL_RenderSetScale(escala/zoom); a interface, em px de tela. */
#define ESC_MIN 0.75f
#define ESC_MAX 2.5f
static int zoom = 1;
static float escala = 1;
static float VW = 800, VH = 480;         /* tamanho da tela em coordenadas virtuais */
static float cam_x, cam_y;               /* mundo em px do zoom 1, canto sup. esq. da tela */
static float fz(void) { return escala / zoom; }
static float esc_arg;                    /* --escala S: começa a partida nessa escala (bench e testes) */
static int32_t ant_x[MAX_ENT], ant_y[MAX_ENT];   /* posição no passo anterior (interpolação) */
static float odo[MAX_ENT];                          /* ladrilhos andados até o passo atual (ciclo de passos sem escorregar) */
static int sel[MAX_ENT], nsel;
static int modo_fundar = -1, fund_i = -1, fund_j = -1, fund_esp, pag_construir;   /* fund_esp: prédio espelhado (Girar) */
static int menu_ordem = 0, menu_x, menu_y;
static int pausa = 0, sair = 0, civ_jogador = CIV_ATENAS;

static int marc_x, marc_y; static Uint32 marc_t;
static float fps_med;
static Uint32 t_ms_passo, t_ult_toque;   /* SDL_GetTicks do último passo e do último toque */
static int BAR_ALT = 64, TOPO = 28;
static SDL_Rect mini;                    /* minimapa na tela */
static SDL_Texture *mini_tex;
static char msg[96]; static Uint32 msg_t;
static int q_alvo = 30;                  /* q/s alvo do momento (estado) */

typedef struct { SDL_Rect r; char rot[96], sub[48]; int acao, arg, alvo, ativo; int custo[R_N]; int ico; } Botao;   /* ico: tipo+1 (cartão com figura) */
static SDL_Texture *ico_tex;              /* dados/icones.png: madeira, comida, pedra, ouro (48×48) */
#define PAINEL_ALT 96
static SDL_Rect painel_r; static int painel_k = -1;   /* painel do prédio selecionado (22/12) */
static Botao bot[16]; static int nbot;
static int est_pedido;   /* um botão (ou passo do tutorial) mudou a tela: publicar o estado logo (testes) */
enum { B_FUNDA, B_TREINA, B_ERA, B_PARA, B_OCIOSA, B_MENU, B_CONSTRUIR, B_VOLTA, B_CONTINUA, B_NOVO, B_SAIR, B_SOM, B_CIV,
       B_AMOVER, B_TRABALHO, B_RECUA, B_DESMARCA = 44, B_FUND_OK, B_FUND_GIRA, B_FUND_CANCELA };   /* 44+: telas.inc vai de 16 a 43 */

static void aviso(const char *s) { snprintf(msg, sizeof msg, "%s", s); msg_t = SDL_GetTicks(); }

static void mundo_de(float ti, float tj, float *wx, float *wy) { *wx = (ti - tj) * 32; *wy = (ti + tj) * 16; }
static void tela_de(float ti, float tj, float *sx, float *sy)
{
    float wx, wy; mundo_de(ti, tj, &wx, &wy);
    *sx = (wx - cam_x) * zoom; *sy = (wy - cam_y) * zoom;
}
static void ladrilho_de(float sx, float sy, float *ti, float *tj)   /* sx, sy virtuais */
{
    float wx = sx / zoom + cam_x, wy = sy / zoom + cam_y;
    float a = wx / 32, b = wy / 16;
    *ti = (a + b) / 2; *tj = (b - a) / 2;
}
/* px de tela (toque, minimapa, setas do tutorial) */
static void tela_px(float ti, float tj, float *sx, float *sy) { tela_de(ti, tj, sx, sy); *sx *= fz(); *sy *= fz(); }
static void ladrilho_tela(float sx, float sy, float *ti, float *tj) { ladrilho_de(sx / fz(), sy / fz(), ti, tj); }
static void limita_camera(void)
{
    VW = W / fz(); VH = H / fz();
    float vw = W / escala, vh = (H - BAR_ALT) / escala;
    float minx = -MAPA * 32 - vw / 2, maxx = MAPA * 32 - vw / 2, miny = -vh / 2 + TOPO, maxy = MAPA * 32 - vh / 2;
    if (cam_x < minx) cam_x = minx;
    if (cam_x > maxx) cam_x = maxx;
    if (cam_y < miny) cam_y = miny;
    if (cam_y > maxy) cam_y = maxy;
}
static void centra_em(float ti, float tj)
{
    float wx, wy; mundo_de(ti, tj, &wx, &wy);
    cam_x = wx - W / 2.0f / escala; cam_y = wy - (H - BAR_ALT) / 2.0f / escala;
    limita_camera();
}

/* grupos de arte que a partida usa (unidades e prédios das duas civilizações na cor de cada jogador) */
static void carrega_partida(int z)
{
    static const int tipos[] = {T_ALDEA, T_INF, T_ESCAR, T_QUARTA, T_CAVAL, T_ARIETE, T_CENTRO, T_CASA, T_ARMAZEM, T_CELEIRO,
                                T_QUARTEL, T_TORRE, T_TEMPLO};
    char g[48];
    for (int p = 0; p < MAX_JOG; p++) {
        int c = G.jog[p].civ;
        for (unsigned k = 0; k < sizeof tipos / sizeof tipos[0]; k++) {
            snprintf(g, sizeof g, "%s_%s", TIPOS_CIV[c][tipos[k]].nome, NOME_CIV[c]);
            atlas_de(g, z, p);
        }
        atlas_de("fazenda", z, p);
    }
    atlas_de("arvores", z, 2);
}

static void desenha(void);
static void troca_arte(int z)
{
    if (z == zoom) return;
    if (z == 2 && !z2_carregado) {     /* a arte 2× só entra na memória quando o zoom é usado */
        SDL_SetRenderDrawColor(ren, 0, 0, 0, 255); SDL_RenderClear(ren);
        texto(TR("Carregando…"), W / 2, H / 2, 1, (SDL_Color){250, 240, 220, 255}, 1);
        apresenta_quadro();
        if (!gl_antigo && gl_finish) gl_finish();   /* nada da GPU no ar enquanto a arte 2× sobe */
        Uint32 t = SDL_GetTicks();
        carrega_partida(2);
        if (!ter_tex[1]) carrega_terreno(2);
        z2_carregado = 1;
        fprintf(stderr, "imperios: arte 2× em %u ms (%.1f MB de texturas)\n", SDL_GetTicks() - t, bytes_tex / 1e6);
        t_ms_passo = SDL_GetTicks();
    }
    zoom = z;
}
/* escala s com o ponto do mundo (wx, wy) (px do zoom 1) parado no ponto (fx, fy) da tela */
static void escala_ancorada(float s, float wx, float wy, float fx, float fy)
{
    if (s < ESC_MIN) s = ESC_MIN;
    if (s > ESC_MAX) s = ESC_MAX;
    escala = s;
    if (zoom == 1 && s >= 1.45f) troca_arte(2);
    else if (zoom == 2 && s < 1.3f) troca_arte(1);
    cam_x = wx - fx / escala; cam_y = wy - fy / escala;
    limita_camera();
}
static void muda_zoom(float s, float fx, float fy)   /* escala s mantendo parado o que está em (fx, fy) */
{
    escala_ancorada(s, fx / escala + cam_x, fy / escala + cam_y, fx, fy);
}

/* odômetro das unidades: soma o deslocamento de cada passo (saltos ≥ 1 ladrilho = entidade nova/teleporte, não contam) */
static float desloc_passo(int k)
{
    if (ant_x[k] < 0) return 0;
    float dx = (G.e[k].x - ant_x[k]) / (float)SUB, dy = (G.e[k].y - ant_y[k]) / (float)SUB;
    float d = sqrtf(dx * dx + dy * dy);
    return d < 1 ? d : 0;
}
static void anda_odometro(void)
{
    for (int k = 0; k < G.nent; k++) if (G.e[k].estado == E_ANDANDO) odo[k] += desloc_passo(k);
}

/* posição interpolada da entidade (em ladrilhos) */
static float alfa_passo;
static void pos_ent(int k, float *ti, float *tj)
{
    const Ent *e = &G.e[k];
    float x = e->x, y = e->y;
    if (ent_eh_unidade(e) && ant_x[k] >= 0) {
        int dx = e->x - ant_x[k], dy = e->y - ant_y[k];
        if (abs(dx) < SUB && abs(dy) < SUB) { x = ant_x[k] + dx * alfa_passo; y = ant_y[k] + dy * alfa_passo; }
    }
    *ti = x / SUB; *tj = y / SUB;
}

static int tam_de(int tipo) { return TIPOS_CIV[0][tipo].tam; }
static int ataque_distancia(const Ent *e) { return TIPOS_CIV[e->civ][e->tipo].dano == DANO_DISTANCIA; }

/* atlas de uma entidade (zoom atual) */
static Atlas *atlas_ent(const Ent *e, int z)
{
    static Atlas *cache[2][CIV_N][T_N][3];
    int cor = e->dono < MAX_JOG ? e->dono : 2;
    Atlas **c = &cache[z - 1][e->civ][e->tipo][cor];
    if (*c) return *c;
    char g[48];
    if (ent_eh_recurso(e->tipo)) snprintf(g, sizeof g, "arvores");
    else if (e->tipo == T_FAZENDA) snprintf(g, sizeof g, "fazenda");
    else snprintf(g, sizeof g, "%s_%s", TIPOS_CIV[e->civ][e->tipo].nome, NOME_CIV[e->civ]);
    *c = atlas_de(g, z, ent_eh_recurso(e->tipo) ? 2 : cor);
    return *c;
}

/* animação atual de uma entidade: anim, quadro, direção, alfa */
typedef struct { Anim *an; int q, d, alfa, espelho; } Quadro;
static Quadro quadro_de(int k, int z)
{
    const Ent *e = &G.e[k];
    Quadro Q = {NULL, 0, 0, 255, 0};
    Atlas *A = atlas_ent(e, z);
    if (!A) return Q;
    const char *nome = "idle";
    if (ent_eh_unidade(e)) {
        switch (e->estado) {
        case E_ANDANDO: nome = "walk"; break;
        case E_COLETANDO: {
            int t = e->alvo >= 0 && G.e[e->alvo].vivo ? G.e[e->alvo].tipo : T_ARVORE;
            nome = t == T_ARBUSTO ? "gather_fruit" : t == T_FAZENDA ? "gather_grain" : t == T_PEDRA ? "gather_rock" :
                   t == T_METAL ? "gather_ore" : "gather_tree";
            break; }
        case E_CONSTRUINDO: nome = "build"; break;
        case E_ATACANDO: nome = ataque_distancia(e) ? "attack_ranged" : "attack_melee"; break;
        case E_MORTO: nome = "death"; break;
        }
    } else if (ent_eh_predio(e->tipo)) {
        nome = e->obra == 0 ? "fundacao" : (!ent_pronto(e) ? "obra" : "pronta");
    } else {
        nome = e->tipo == T_ARVORE ? ((k * 7 % 3) ? "oliveira" : "pinheiro") : e->tipo == T_ARBUSTO ? "arbusto" : e->tipo == T_PEDRA ? "pedra" : "metal";
    }
    Q.an = anim_em(A, nome);
    if (!Q.an && e->estado == E_ATACANDO) Q.an = anim_em(A, "attack_melee");
    if (!Q.an && e->estado == E_COLETANDO) Q.an = anim_em(A, "gather_tree");
    if (!Q.an && ent_eh_predio(e->tipo)) Q.an = anim_em(A, e->obra ? "pronta" : "fundacao");
    if (!Q.an && e->estado == E_MORTO) {   /* sem animação de morte (aríete): some aos poucos */
        Q.an = anim_em(A, "idle");
        long dt = (long)(G.passo - e->t_morte);
        Q.alfa = dt >= 20 ? 0 : 255 - (int)(dt * 12);
    }
    if (!Q.an) Q.an = anim_em(A, "idle");
    if (!Q.an) return Q;
    Q.d = Q.an->dirs > 1 ? e->dir % Q.an->dirs : 0;
    Q.espelho = ent_eh_predio(e->tipo) && e->dir == 4;   /* a arte dos prédios tem uma vista só: "girar" = espelhar */
    if (Q.an->quadros > 1 && Q.an->ms > 0) {
        uint32_t t0 = ent_eh_unidade(e) ? (e->estado == E_MORTO ? e->t_morte : e->t_estado) : 0;
        long dt = (long)(G.passo - t0) * PASSO_MS + (long)(alfa_passo * PASSO_MS);
        int q = (int)(dt / Q.an->ms);
        if (e->estado == E_MORTO || e->estado == E_ATACANDO) Q.q = q >= Q.an->quadros ? Q.an->quadros - 1 : q;
        else if (e->estado == E_ANDANDO && A->passada > 0 && !strcmp(Q.an->nome, "walk")) {
            /* andar: o quadro segue a distância percorrida (pés não escorregam em velocidade nenhuma) */
            float od = odo[k] + desloc_passo(k) * alfa_passo;
            Q.q = (int)(od / A->passada * Q.an->quadros + k) % Q.an->quadros;
        } else Q.q = (q + k) % Q.an->quadros;
    }
    return Q;
}

static void desenha_quadro(Quadro *Q, float sx, float sy, int alfa)
{
    if (!Q->an || !Q->an->tex) return;
    int *r = &Q->an->fr[6 * (Q->d * Q->an->quadros + Q->q)];
    SDL_Rect src = {r[0], r[1], r[2], r[3]};
    SDL_Rect dst = {(int)lroundf(sx) - Q->an->ax + r[4], (int)lroundf(sy) - Q->an->ay + r[5], r[2], r[3]};
    if (Q->espelho) dst.x = (int)lroundf(sx) + Q->an->ax - r[4] - r[2];   /* reflete em torno da âncora */
    SDL_Texture *t = Q->an->tex;
    if (alfa < 255) SDL_SetTextureAlphaMod(t, alfa);
    if (Q->espelho) SDL_RenderCopyEx(ren, t, &src, &dst, 0, NULL, SDL_FLIP_HORIZONTAL);
    else SDL_RenderCopy(ren, t, &src, &dst);
    if (alfa < 255) SDL_SetTextureAlphaMod(t, 255);
}

static int eh_sel(int k) { for (int n = 0; n < nsel; n++) if (sel[n] == k) return 1; return 0; }

static void anel(float sx, float sy, float rx, float ry, SDL_Color c)
{
    SDL_Point p[25];
    for (int n = 0; n <= 24; n++) { float a = n * 6.2831853f / 24; p[n].x = (int)(sx + rx * cosf(a)); p[n].y = (int)(sy + ry * sinf(a)); }
    SDL_SetRenderDrawColor(ren, c.r, c.g, c.b, 255);
    SDL_RenderDrawLines(ren, p, 25);
    for (int n = 0; n <= 24; n++) p[n].y++;
    SDL_RenderDrawLines(ren, p, 25);
}

static void losango(float ti, float tj, int t, SDL_Color c)
{
    float x[4], y[4];
    tela_de(ti, tj, &x[0], &y[0]); tela_de(ti + t, tj, &x[1], &y[1]);
    tela_de(ti + t, tj + t, &x[2], &y[2]); tela_de(ti, tj + t, &x[3], &y[3]);
    SDL_Vertex v[4];
    for (int n = 0; n < 4; n++) { v[n].position.x = x[n]; v[n].position.y = y[n]; v[n].color = c; v[n].tex_coord.x = v[n].tex_coord.y = 0; }
    int idx[6] = {0, 1, 2, 0, 2, 3};
    SDL_RenderGeometry(ren, NULL, v, 4, idx, 6);
}

static void barra_vida(float sx, float sy, int hp, int mx, int larg)
{
    SDL_Rect r = {(int)sx - larg / 2, (int)sy, larg, 4};
    SDL_SetRenderDrawColor(ren, 20, 20, 20, 255); SDL_RenderFillRect(ren, &r);
    r.w = larg * hp / (mx ? mx : 1);
    SDL_SetRenderDrawColor(ren, hp * 3 > mx ? 60 : 220, hp * 3 > mx ? 200 : 60, 60, 255);
    SDL_RenderFillRect(ren, &r);
}

static void bandeira(float sx, float sy, SDL_Color c)
{
    SDL_Rect pau = {(int)sx, (int)sy - 22 * zoom, 2 * zoom, 22 * zoom};
    SDL_SetRenderDrawColor(ren, 60, 45, 30, 255); SDL_RenderFillRect(ren, &pau);
    SDL_Vertex v[3] = {{{sx + 2 * zoom, sy - 22 * zoom}, c, {0, 0}}, {{sx + 14 * zoom, sy - 18 * zoom}, c, {0, 0}},
                       {{sx + 2 * zoom, sy - 13 * zoom}, c, {0, 0}}};
    SDL_RenderGeometry(ren, NULL, v, 3, NULL, 0);
}

/* lista de desenho ordenada por profundidade */
typedef struct { float prof, sx, sy; int k; } Item;
static Item itens[MAX_ENT];
static Uint32 t_cpu_acum, t_pres_acum, q_acum, t_fps0; static float ms_cpu, ms_pres;
static unsigned ev_pausa, ev_tipo[32], q_pausa;   /* diagnóstico: eventos e quadros com o jogo pausado (estado: evpausa) */
static int nitens;
static int cmp_item(const void *a, const void *b)
{
    const Item *x = a, *y = b;
    return x->prof < y->prof ? -1 : (x->prof > y->prof ? 1 : x->k - y->k);
}

static const SDL_Color COR_TER[TER_N] = {{92, 120, 60, 255}, {110, 120, 70, 255}, {130, 104, 70, 255}, {196, 178, 128, 255},
                                         {44, 92, 140, 255}, {60, 84, 44, 255}};

static void cria_minimapa(void)
{
    int mw = 160, mh = 80;
    SDL_Surface *s = SDL_CreateRGBSurfaceWithFormat(0, mw, mh, 32, SDL_PIXELFORMAT_RGBA32);
    Uint32 *p = s->pixels;
    for (int y = 0; y < mh; y++)
        for (int x = 0; x < mw; x++) {
            float a = (x - mw / 2.0f) / (mw / 2.0f) * MAPA, b = y / (float)mh * 2 * MAPA;
            int i = (int)((a + b) / 2), j = (int)((b - a) / 2);
            if (i < 0 || j < 0 || i >= MAPA || j >= MAPA) { p[y * mw + x] = 0; continue; }
            SDL_Color c = COR_TER[G.ter[j * MAPA + i]];
            p[y * mw + x] = SDL_MapRGBA(s->format, c.r, c.g, c.b, 230);
        }
    if (mini_tex) tex_destroi(mini_tex);
    mini_tex = SDL_CreateTextureFromSurface(ren, s);
    SDL_SetTextureBlendMode(mini_tex, SDL_BLENDMODE_BLEND);
    SDL_FreeSurface(s);
}
static void mini_de(float ti, float tj, int *x, int *y)
{
    *x = mini.x + (int)((ti - tj) / MAPA * (mini.w / 2.0f) + mini.w / 2.0f);
    *y = mini.y + (int)((ti + tj) / (2.0f * MAPA) * mini.h);
}

/* ------------------------------------------------------------------ nomes */
static const char *nome_tipo(int civ, int tipo)
{
    switch (tipo) {
    case T_ALDEA: return TR("Aldeã");
    case T_INF: return TR(civ == CIV_ROMA ? "Legionário" : "Hoplita");
    case T_ESCAR: return TR("Escaramuçador");
    case T_QUARTA: return TR(civ == CIV_ROMA ? "Triário" : "Arqueiro");
    case T_CAVAL: return TR("Cavaleiro");
    case T_ARIETE: return TR("Aríete");
    case T_CENTRO: return TR("Centro da cidade");
    case T_CASA: return TR("Casa");
    case T_ARMAZEM: return TR("Armazém");
    case T_CELEIRO: return TR("Celeiro");
    case T_FAZENDA: return TR("Fazenda");
    case T_QUARTEL: return TR("Quartel");
    case T_TORRE: return TR("Torre");
    case T_TEMPLO: return TR("Templo");
    case T_ARVORE: return TR("Árvore");
    case T_ARBUSTO: return TR("Arbusto de frutas");
    case T_PEDRA: return TR("Pedra");
    default: return TR("Ouro");
    }
}
static const char *nome_curto(int civ, int tipo) { return tipo == T_CENTRO ? TR("Centro") : nome_tipo(civ, tipo); }
static const char *NOME_REC[R_N] = {"Madeira", "Comida", "Pedra", "Ouro"};
/* ícone de um recurso (lado em px); sem a textura, o quadradinho colorido de antes */
static void icone_rec(int r, float x, float y, float lado)
{
    if (ico_tex) { SDL_Rect s = {r * 48, 0, 48, 48}; SDL_FRect d = {x, y, lado, lado}; SDL_RenderCopyF(ren, ico_tex, &s, &d); return; }
    SDL_Rect q = {(int)(x + lado / 4), (int)(y + lado / 4), (int)(lado / 2), (int)(lado / 2)};
    SDL_SetRenderDrawColor(ren, COR_REC[r].r, COR_REC[r].g, COR_REC[r].b, 255); SDL_RenderFillRect(ren, &q);
}
/* figura de uma unidade/prédio (1º quadro, de frente) dentro da caixa, proporcional e centrada embaixo */
static void figura(int tipo, int em_obra, SDL_Rect cx, float esc_max)
{
    Ent f; memset(&f, 0, sizeof f);
    f.tipo = tipo; f.dono = JOG_AZUL; f.civ = G.jog[JOG_AZUL].civ; f.dir = 2;
    Atlas *A = atlas_ent(&f, zoom);
    if (!A) return;
    Anim *an = ent_eh_predio(tipo) ? anim_em(A, em_obra ? "obra" : "pronta") : anim_em(A, "idle");
    if (!an) an = A->n ? &A->an[0] : NULL;
    if (!an || !an->tex || !an->fr) return;
    int d = an->dirs > 1 ? 2 % an->dirs : 0, *r = &an->fr[6 * (d * an->quadros)];
    float e = fminf(cx.w / (float)r[2], cx.h / (float)r[3]);
    if (e > esc_max) e = esc_max;
    SDL_Rect s = {r[0], r[1], r[2], r[3]};
    SDL_FRect o = {cx.x + (cx.w - r[2] * e) / 2, cx.y + cx.h - r[3] * e, r[2] * e, r[3] * e};
    SDL_RenderCopyF(ren, an->tex, &s, &o);
}

/* ------------------------------------------------------------------ botões */
static int tem_recursos(const int *custo)
{
    for (int r = 0; r < R_N; r++) if (G.jog[JOG_AZUL].recursos[r] < custo[r] * 10) return 0;
    return 1;
}

static int menu_r(int n, SDL_Rect *r)     /* botões do menu de segurar (2 × 2 em volta do dedo) */
{
    int bw = 120, bh = 52, x0 = menu_x - bw - 4, y0 = menu_y - bh - 30;
    if (x0 < 4) x0 = 4;
    if (x0 + 2 * bw + 8 > W - 4) x0 = W - 2 * bw - 12;
    if (y0 < TOPO + 4) y0 = TOPO + 4;
    if (y0 + 2 * bh + 8 > H - BAR_ALT - 4) y0 = H - BAR_ALT - 2 * bh - 12;
    *r = (SDL_Rect){x0 + (n % 2) * (bw + 8), y0 + (n / 2) * (bh + 8), bw, bh};
    return 1;
}
static int sel_tem_tipo(int tipo)
{
    for (int n = 0; n < nsel; n++) { Ent *e = &G.e[sel[n]]; if (e->dono == JOG_AZUL && e->tipo == tipo && e->estado != E_MORTO) return 1; }
    return 0;
}
static int sel_tem_unidades(void)
{
    for (int n = 0; n < nsel; n++) { Ent *e = &G.e[sel[n]]; if (e->dono == JOG_AZUL && ent_eh_unidade(e) && e->estado != E_MORTO) return 1; }
    return 0;
}
static int nmenu;
static Botao menu_b[4];
static void monta_menu_ordem(void)
{
    nmenu = 0;
    static const int ac[4] = {B_PARA, B_AMOVER, B_TRABALHO, B_RECUA};
    static const char *rot[4] = {"Parar", "Atacar aqui", "Trabalhar", "Recuar"};
    for (int k = 0; k < 4; k++) {
        if (ac[k] == B_TRABALHO && !sel_tem_tipo(T_ALDEA)) continue;
        Botao *b = &menu_b[nmenu]; memset(b, 0, sizeof *b);
        b->acao = ac[k]; b->ativo = 1; snprintf(b->rot, sizeof b->rot, "%s", TR(rot[k]));
        menu_r(nmenu, &b->r);
        nmenu++;
    }
}

#define BOT(A, ROT, ARG) do { b = &bot[nbot++]; memset(b, 0, sizeof *b); b->acao = A; b->arg = ARG; b->ativo = 1; b->alvo = NADA; \
        snprintf(b->rot, sizeof b->rot, "%s", ROT); } while (0)
#include "telas.inc"

static void monta_botoes(void)
{
    nbot = 0;
    Botao *b;
    if (tela_modo != TM_JOGO) { monta_botoes_tela(); return; }
    if (pausa || G.vencedor >= 0) {
        BOT(B_CONTINUA, TR(G.vencedor >= 0 ? "Ver mapa" : "Continuar"), 0);
        if (menu_ativo) {   /* Fase 3: salvar, opções e menu principal; nova partida pelo menu (escolhe civilização e nível) */
            if (G.vencedor == -1) BOT(B_SALVAR, TR("Salvar"), 0);
            BOT(B_RANKING, TR("Ranking"), 0);
            BOT(B_INI_AJUDA, TR("Como jogar"), 0);
            BOT(B_INI_OPCOES, TR("Opções"), 0);
            BOT(B_MENU_PRINC, TR("Menu principal"), 0);
        } else {            /* sem menu (--direto, testes antigos): como na Fase 2b */
            BOT(B_NOVO, TR("Novo jogo"), 0);
            BOT(B_CIV, TR(civ_jogador == CIV_ROMA ? "Jogar com: Romanos" : "Jogar com: Atenienses"), 0);
            if (som_ok) BOT(B_SOM, TR(som_ligado ? "Som: ligado" : "Som: desligado"), 0);
            BOT(B_RANKING, TR("Ranking"), 0);
            BOT(B_ABERTURA, TR(perfil.abertura ? "Abertura: ligada" : "Abertura: desligada"), 0);
            if (!sem_extras) { char r[48]; snprintf(r, sizeof r, "%.10s: %.30s", TR("Nome"), perfil.nome[0] ? perfil.nome : "—"); BOT(B_NOME, r, 0); }
        }
        BOT(B_SAIR, TR("Sair"), 0);
        int col = nbot > 5 ? 2 : 1, por = (nbot + col - 1) / col, alt = por * 60, y0 = H / 2 - alt / 2 + 20;
        for (int n = 0; n < nbot; n++) {
            int c = n / por, l = n % por;
            bot[n].r = col == 1 ? (SDL_Rect){W / 2 - 130, y0 + l * 60, 260, 52} : (SDL_Rect){W / 2 - 270 + c * 280, y0 + l * 60, 260, 52};
        }
        return;
    }
    Jogador *J = &G.jog[JOG_AZUL];
    int civ = J->civ;
    int ald = 0, mil = 0, pred = NADA;
    for (int n = 0; n < nsel; n++) {
        Ent *e = &G.e[sel[n]];
        if (e->dono != JOG_AZUL) continue;
        if (e->tipo == T_ALDEA) ald++;
        else if (ent_eh_unidade(e)) mil++;
        else if (ent_eh_predio(e->tipo) && nsel == 1) pred = sel[n];
    }
    painel_k = pred != NADA && !pag_construir && modo_fundar < 0 ? pred : -1;
    if (!ald) pag_construir = 0;
    if (modo_fundar >= 0) {  /* prédio escolhido: fantasma no mapa; confirmar, girar ou cancelar (21/12) */
        int ok = fund_i >= 0 && pode_fundar(&G, modo_fundar, fund_i, fund_j) && tem_recursos(TJ(&G, JOG_AZUL, modo_fundar)->custo);
        BOT(B_FUND_OK, TR("✓ Confirmar"), 0); b->ativo = ok;
        if (fund_i >= 0 && !ok) snprintf(b->sub, sizeof b->sub, "%s", TR("lugar ocupado"));
        BOT(B_FUND_GIRA, TR("↻ Girar"), 0);
        BOT(B_FUND_CANCELA, TR("✕ Cancelar"), 0);
        int n = nbot, bw = 150, x = W - 4 - bw;
        for (int k = n - 1; k >= 0; k--) { bot[k].r = (SDL_Rect){x, H - BAR_ALT + 4, bw, BAR_ALT - 8}; x -= bw + 6; }
        return;
    }
    if (pag_construir) {     /* página de construção: a barra toda com os prédios */
        static const int P[8] = {T_CASA, T_FAZENDA, T_CELEIRO, T_ARMAZEM, T_QUARTEL, T_TORRE, T_TEMPLO, T_CENTRO};
        for (int k = 0; k < 8; k++) {
            const TipoInfo *T = TJ(&G, JOG_AZUL, P[k]);
            BOT(B_FUNDA, nome_curto(civ, P[k]), P[k]);
            memcpy(b->custo, T->custo, sizeof b->custo);
            b->ativo = T->era <= J->era && tem_recursos(T->custo);
            if (T->era > J->era) snprintf(b->sub, sizeof b->sub, "%s", TR("Era II"));
            if (modo_fundar == P[k]) b->ativo = 2;
        }
        BOT(B_VOLTA, TR("Voltar"), 0);
        int n = nbot, bw = (W - 8) / n - 4; if (bw > 96) bw = 96;
        int x = W - 4 - bw;
        for (int k = n - 1; k >= 0; k--) { bot[k].r = (SDL_Rect){x, H - BAR_ALT + 4, bw, BAR_ALT - 8}; x -= bw + 4; }
        return;
    }
    BOT(B_MENU, TR("Menu"), 0);
    BOT(B_OCIOSA, TR("Ociosa"), 0);
    if (nsel) BOT(B_DESMARCA, TR("Desmarcar"), 0);   /* tirar a seleção sem precisar achar chão vazio (21/12) */
    if (ald) BOT(B_CONSTRUIR, TR("Construir"), 0);
    if (ald || mil) BOT(B_PARA, TR("Parar"), 0);
    /* da direita para a esquerda: Menu, Ociosa, depois as ações; largura cabe na tela */
    int nbarra = nbot;
    int bw = 96, livre = W - 170;
    if (nbot * (bw + 4) > livre) bw = livre / nbot - 4;
    if (bw < 52) bw = 52;
    int x = W - bw - 4;
    for (int n = 0; n < nbot; n++) { bot[n].r = (SDL_Rect){x, H - BAR_ALT + 4, bw, BAR_ALT - 8}; x -= bw + 4; }
    /* painel do prédio (22/12): faixa acima da barra com retrato, vida, obra, fila e cartões grandes do que ele produz */
    if (painel_k >= 0) {
        Ent *p = &G.e[painel_k];
        painel_r = (SDL_Rect){0, H - BAR_ALT - PAINEL_ALT, W, PAINEL_ALT};
        if (ent_pronto(p)) {
            for (int t = 0; t < T_UNID_N; t++) {
                const TipoInfo *T = TJ(&G, JOG_AZUL, t);
                if (T->produz != p->tipo) continue;
                BOT(B_TREINA, nome_curto(civ, t), t);
                b->alvo = painel_k; memcpy(b->custo, T->custo, sizeof b->custo); b->ico = t + 1;
                b->ativo = T->era <= J->era && tem_recursos(T->custo) && p->nfila < MAX_FILA;
                if (T->era > J->era) snprintf(b->sub, sizeof b->sub, "%s", TR("Era II"));
            }
            if (p->tipo == T_CENTRO && J->era < ERA_MAX) {
                BOT(B_ERA, TR("Era II"), 0);
                b->alvo = painel_k; b->ico = T_ERA_FILA + 1;
                for (int r = 0; r < R_N; r++) b->custo[r] = custo_era(r);
                int na_fila = 0;
                for (int f = 0; f < p->nfila; f++) if (p->fila[f] == T_ERA_FILA) na_fila = 1;
                b->ativo = !na_fila && tem_recursos(b->custo) && p->nfila < MAX_FILA;
            }
        }
        int cw = 104, cx = W - 6 - cw;
        for (int n = nbarra; n < nbot; n++) { bot[n].r = (SDL_Rect){cx, painel_r.y + 6, cw, PAINEL_ALT - 12}; cx -= cw + 6; }
    }
}

static void desenha_custo(const int *custo, int cx, int y);
static void desenha_botao(Botao *b);
/* painel do prédio selecionado (22/12): retrato, nome, vida, obra (%) ou fila com figuras e progresso */
static void desenha_painel(Uint32 agora)
{
    Ent *p = &G.e[painel_k];
    if (!p->vivo || p->estado == E_MORTO) return;
    SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(ren, 34, 30, 24, 228); SDL_RenderFillRect(ren, &painel_r);
    SDL_SetRenderDrawColor(ren, 190, 160, 100, 255); SDL_RenderDrawLine(ren, 0, painel_r.y, W, painel_r.y);
    SDL_Rect ret = {6, painel_r.y + 6, 94, PAINEL_ALT - 12};
    retangulo(ret.x, ret.y, ret.w, ret.h, (SDL_Color){56, 50, 40, 255});
    figura(p->tipo, !ent_pronto(p), (SDL_Rect){ret.x + 3, ret.y + 3, ret.w - 6, ret.h - 6}, 1.0f);
    int x = 110, y = painel_r.y + 6; char s[128];
    SDL_Color cl = {250, 240, 220, 255}, cl2 = {210, 200, 170, 255};
    texto(nome_tipo(p->civ, p->tipo), x, y, 1, cl, 0);
    int mx = TI(&G, p)->hp; float f = mx ? p->hp / (float)mx : 0;
    if (f < 0) f = 0;
    if (f > 1) f = 1;
    retangulo(x, y + 28, 150, 10, (SDL_Color){60, 30, 26, 255});
    retangulo(x, y + 28, (int)(150 * f), 10, f > 0.5f ? (SDL_Color){90, 190, 80, 255} : f > 0.25f ? (SDL_Color){220, 180, 60, 255} : (SDL_Color){220, 70, 50, 255});
    snprintf(s, sizeof s, TR("Vida %d/%d"), p->hp, mx); texto(s, x + 158, y + 24, 0, cl2, 0);
    int yb = y + 46;
    if (!ent_pronto(p)) {
        int tp = TIPOS_CIV[0][p->tipo].tempo, pct = tp ? p->obra * 100 / tp : 0;
        retangulo(x, yb + 4, 150, 8, (SDL_Color){50, 44, 34, 255});
        retangulo(x, yb + 4, 150 * pct / 100, 8, (SDL_Color){230, 190, 90, 255});
        snprintf(s, sizeof s, TR("Em obra: %d%%"), pct); texto(s, x + 158, yb, 0, (SDL_Color){255, 210, 120, 255}, 0);
        texto(TR("Selecione aldeãs e toque no prédio para construir"), x, yb + 18, 0, cl2, 0);
    } else if (p->nfila) {
        for (int k = 0; k < p->nfila; k++) {
            SDL_Rect q = {x + k * 40, yb, 36, 36};
            retangulo(q.x, q.y, q.w, q.h, (SDL_Color){56, 50, 40, 255});
            if (p->fila[k] == T_ERA_FILA) texto("II", q.x + 18, q.y + 8, 1, (SDL_Color){246, 214, 140, 255}, 1);
            else figura(p->fila[k], 0, (SDL_Rect){q.x + 2, q.y + 2, 32, 32}, 1.2f);
            if (k == 0) {
                int tp = p->fila[0] == T_ERA_FILA ? TEMPO_ERA : TJ(&G, JOG_AZUL, p->fila[0])->tempo;
                float pr = tp ? p->prog / (float)tp : 0;
                retangulo(q.x, q.y + 32, (int)(36 * (pr > 1 ? 1 : pr)), 4, (SDL_Color){120, 210, 255, 255});
            }
        }
        snprintf(s, sizeof s, TR("fila %d"), p->nfila); texto(s, x + p->nfila * 40 + 4, yb + 10, 0, cl2, 0);
    } else if (p->tipo == T_CASA) texto(TR("+5 de população"), x, yb + 8, 0, cl2, 0);
    else if (p->tipo == T_FAZENDA) texto(TR("Comida sem fim: uma aldeã trabalha aqui"), x, yb + 8, 0, cl2, 0);
    else if (TIPOS_CIV[0][p->tipo].deposito) {
        int dx = x; texto(TR("Recebe:"), dx, yb + 8, 0, cl2, 0); dx += 70;
        for (int r = 0; r < R_N; r++) if (TIPOS_CIV[0][p->tipo].deposito & (1 << r)) { icone_rec(r, dx, yb + 4, 24); dx += 28; }
    }
    (void)agora;
}

static void desenha_custo(const int *custo, int cx, int y)
{
    char s[16]; int n = 0, larg = 0;
    for (int r = 0; r < R_N; r++) if (custo[r]) { n++; larg += 14 + 8 * (custo[r] >= 100 ? 3 : 2) + 5; }
    if (!n) return;
    int x = cx - larg / 2;
    for (int r = 0; r < R_N; r++) {
        if (!custo[r]) continue;
        icone_rec(r, x, y, 13);
        snprintf(s, sizeof s, "%d", custo[r]);
        x += 14 + texto(s, x + 14, y - 2, 0, (SDL_Color){215, 205, 170, 255}, 0) + 5;
    }
}

static void desenha_botao(Botao *b)
{
    SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_BLEND);
    if (b->ativo == 2) SDL_SetRenderDrawColor(ren, 90, 110, 60, 240);
    else SDL_SetRenderDrawColor(ren, b->ativo ? 70 : 45, b->ativo ? 62 : 42, b->ativo ? 48 : 40, 235);
    SDL_RenderFillRect(ren, &b->r);
    SDL_SetRenderDrawColor(ren, 190, 160, 100, 255);
    SDL_RenderDrawRect(ren, &b->r);
    SDL_Color c = b->ativo ? (SDL_Color){250, 240, 220, 255} : (SDL_Color){140, 130, 120, 255};
    if (b->ico) {   /* cartão do painel do prédio: figura em cima, nome e custo embaixo */
        SDL_Rect fx = {b->r.x + 4, b->r.y + 3, b->r.w - 8, b->r.h - 36};
        if (b->ico - 1 == T_ERA_FILA) texto("II", b->r.x + b->r.w / 2, b->r.y + 8, 1, (SDL_Color){246, 214, 140, 255}, 1);
        else figura(b->ico - 1, 0, fx, 1.6f);
        if (!b->ativo) { SDL_SetRenderDrawColor(ren, 30, 28, 24, 130); SDL_RenderFillRect(ren, &fx); }
        texto(b->rot, b->r.x + b->r.w / 2, b->r.y + b->r.h - 32, 0, c, 1);
        if (b->sub[0]) texto(b->sub, b->r.x + b->r.w / 2, b->r.y + b->r.h - 16, 0, (SDL_Color){230, 150, 110, 255}, 1);
        else desenha_custo(b->custo, b->r.x + b->r.w / 2, b->r.y + b->r.h - 15);
        return;
    }
    int cy = b->r.y + b->r.h / 2, tem_custo = 0;
    for (int r = 0; r < R_N; r++) tem_custo |= b->custo[r];
    int sub = b->sub[0] || tem_custo;
    texto(b->rot, b->r.x + b->r.w / 2, sub ? cy - 9 : cy, 0, c, 1);
    if (b->sub[0]) texto(b->sub, b->r.x + b->r.w / 2, cy + 11, 0, (SDL_Color){230, 150, 110, 255}, 1);
    else if (tem_custo) desenha_custo(b->custo, b->r.x + b->r.w / 2, cy + 5);
}

/* ------------------------------------------------------------------ terreno com bordas suaves */
static const int RANK_TER[TER_N] = {4, 3, 2, 1, 0, 5};   /* grama > grama2 > terra > areia > água; floresta por cima */
#define MAX_V 12000
static SDL_Vertex tv[MAX_V];
static int tidx[MAX_V * 3 / 2], ntv, ntidx;
static void borda(int z, int t2, int bi, int bj, float sx, float sy, const float *px, const float *py)
{
    /* quadrilátero da borda: px/py[0..1] na aresta (opaco), [2..3] no meio do ladrilho (transparente) */
    if (ntv + 4 > MAX_V) return;
    int cw = ter_cw[z - 1], ch = ter_ch[z - 1], tw = 64 * z;
    float ox = sx - tw / 2.0f - 1, oy = sy - 1;
    float u0 = (bi * ter_bloco + bj) * cw, v0 = t2 * ch;
    for (int n = 0; n < 4; n++) {
        SDL_Vertex *v = &tv[ntv + n];
        v->position.x = px[n]; v->position.y = py[n];
        v->color = (SDL_Color){255, 255, 255, n < 2 ? 190 : 0};
        v->tex_coord.x = (u0 + px[n] - ox) / ter_tw[z - 1];
        v->tex_coord.y = (v0 + py[n] - oy) / ter_th[z - 1];
    }
    int i0 = ntv;
    tidx[ntidx++] = i0; tidx[ntidx++] = i0 + 1; tidx[ntidx++] = i0 + 2;
    tidx[ntidx++] = i0; tidx[ntidx++] = i0 + 2; tidx[ntidx++] = i0 + 3;
    ntv += 4;
}

/* desenha os ladrilhos que tocam o retângulo (x0, y0)–(x1, y1), em coordenadas virtuais relativas à câmera atual */
static void terreno_regiao(int z, int fase_agua, float x0, float y0, float x1, float y1, int *tem_agua)
{
    int cw = ter_cw[z - 1], ch = ter_ch[z - 1], tw = 64 * z, th = 32 * z;
    float ci[4], cj[4];
    ladrilho_de(x0, y0, &ci[0], &cj[0]); ladrilho_de(x1, y0, &ci[1], &cj[1]);
    ladrilho_de(x0, y1, &ci[2], &cj[2]); ladrilho_de(x1, y1, &ci[3], &cj[3]);
    int i0 = MAPA, i1 = 0, j0 = MAPA, j1 = 0;
    for (int n = 0; n < 4; n++) {
        if (ci[n] < i0) i0 = (int)ci[n];
        if (ci[n] + 1 > i1) i1 = (int)ci[n] + 1;
        if (cj[n] < j0) j0 = (int)cj[n];
        if (cj[n] + 1 > j1) j1 = (int)cj[n] + 1;
    }
    i0 = i0 < 1 ? 0 : i0 - 1; j0 = j0 < 1 ? 0 : j0 - 1;
    i1 = i1 >= MAPA ? MAPA - 1 : i1; j1 = j1 >= MAPA ? MAPA - 1 : j1;
    ntv = ntidx = 0;
    static const int di[4] = {1, -1, 0, 0}, dj[4] = {0, 0, 1, -1};
    for (int j = j0; j <= j1; j++)
        for (int i = i0; i <= i1; i++) {
            float sx, sy; tela_de(i, j, &sx, &sy);
            if (sx < x0 - tw || sx > x1 + tw || sy < y0 - th || sy > y1) continue;
            int t = G.ter[j * MAPA + i];
            int bi = i % ter_bloco, bj = j % ter_bloco;
            if (t == TER_AGUA) bi = (bi + fase_agua) % ter_bloco;
            SDL_Rect src = {(bi * ter_bloco + bj) * cw, t * ch, cw, ch};
            SDL_Rect dst = {(int)sx - tw / 2 - 1, (int)sy - 1, cw, ch};
            SDL_RenderCopy(ren, ter_tex[z - 1], &src, &dst);
            if (t == TER_AGUA) *tem_agua = 1;
            /* bordas: vizinho de terreno "mais alto" invade metade deste ladrilho em degradê */
            float Tx = sx, Ty = sy, Rx = sx + tw / 2.0f, Ry = sy + th / 2.0f, Bx = sx, By = sy + th, Lx = sx - tw / 2.0f, Ly = sy + th / 2.0f;
            for (int d = 0; d < 4; d++) {
                int a = i + di[d], b = j + dj[d];
                if (a < 0 || b < 0 || a >= MAPA || b >= MAPA) continue;
                int t2 = G.ter[b * MAPA + a];
                if (t2 == t || RANK_TER[t2] <= RANK_TER[t]) continue;
                float px[4], py[4];
                /* aresta compartilhada (P,Q) e os pontos do meio do caminho até a aresta oposta */
                float P[2], Q[2], Po[2], Qo[2];
                if (d == 0) { P[0] = Rx; P[1] = Ry; Q[0] = Bx; Q[1] = By; Po[0] = Tx; Po[1] = Ty; Qo[0] = Lx; Qo[1] = Ly; }
                else if (d == 1) { P[0] = Tx; P[1] = Ty; Q[0] = Lx; Q[1] = Ly; Po[0] = Rx; Po[1] = Ry; Qo[0] = Bx; Qo[1] = By; }
                else if (d == 2) { P[0] = Lx; P[1] = Ly; Q[0] = Bx; Q[1] = By; Po[0] = Tx; Po[1] = Ty; Qo[0] = Rx; Qo[1] = Ry; }
                else { P[0] = Tx; P[1] = Ty; Q[0] = Rx; Q[1] = Ry; Po[0] = Lx; Po[1] = Ly; Qo[0] = Bx; Qo[1] = By; }
                px[0] = P[0]; py[0] = P[1]; px[1] = Q[0]; py[1] = Q[1];
                px[2] = (Q[0] + Qo[0]) / 2; py[2] = (Q[1] + Qo[1]) / 2;
                px[3] = (P[0] + Po[0]) / 2; py[3] = (P[1] + Po[1]) / 2;
                borda(z, t2, i % ter_bloco, j % ter_bloco, sx, sy, px, py);
            }
        }
    if (ntidx) {
        SDL_SetTextureBlendMode(ter_tex[z - 1], SDL_BLENDMODE_BLEND);
        SDL_RenderGeometry(ren, ter_tex[z - 1], tv, ntv, tidx, ntidx);
    }
}

static int desenha_terreno(Uint32 agora)
{
    int z = zoom;
    int fase_agua = (agora / 700) % 4;
    /* Cache do terreno em coordenadas virtuais (21/12, zoom contínuo): duas texturas fixas (pingue-pongue) do tamanho da maior
     * tela virtual; a origem fica presa ao px virtual inteiro (o resto fracionário entra no deslocamento da cópia para a
     * tela). Ao rolar ou mudar a escala dentro do mesmo nível de arte, o que já estava desenhado é copiado e só as faixas
     * novas são desenhadas (rodada 12: refazer tudo a cada quadro rolando dava 15 q/s em 0,75×). */
    static SDL_Texture *cache[2]; static int cur, cache_w, cache_h, cache_z, cache_agua = -1, cache_tem_agua, cache_ok;
    static int cox, coy, crw, crh;           /* região guardada: origem (px virtuais do nível z) e tamanho */
    int cw_max = (int)(W / 0.64f) + 4, ch_max = (int)(H / 0.64f) + 4;
    if (!cache[0] || cache_w != cw_max || cache_h != ch_max) {
        for (int k = 0; k < 2; k++) {
            if (cache[k]) tex_destroi(cache[k]);
            cache[k] = SDL_CreateTexture(ren, SDL_PIXELFORMAT_RGB565, SDL_TEXTUREACCESS_TARGET, cw_max, ch_max);
            if (cache[k]) SDL_SetTextureScaleMode(cache[k], SDL_ScaleModeLinear);
        }
        cache_w = cw_max; cache_h = ch_max; cache_ok = 0;
    }
    float vx = cam_x * z, vy = cam_y * z;
    int ox = (int)floorf(vx), oy = (int)floorf(vy);
    int rw = (int)ceilf(VW) + 2, rh = (int)ceilf(VH) + 2;
    if (rw > cache_w) rw = cache_w;
    if (rh > cache_h) rh = cache_h;
    float f = fz();
    SDL_Rect csrc = {0, 0, rw, rh}; SDL_FRect cdst = {-(vx - ox) * f, -(vy - oy) * f, rw * f, rh * f};
    if (!cache[0] || !cache[1]) {   /* sem textura-alvo: desenha direto, todo quadro */
        float cx = cam_x, cy = cam_y; int ta = 0;
        SDL_RenderSetScale(ren, f, f);
        terreno_regiao(z, fase_agua, 0, 0, VW, VH, &ta);
        SDL_RenderSetScale(ren, 1, 1); cam_x = cx; cam_y = cy;
        return 1;
    }
    int igual = cache_ok && cache_z == z && !(cache_tem_agua && cache_agua != fase_agua);
    if (igual && ox == cox && oy == coy && rw <= crw && rh <= crh) { SDL_RenderCopyF(ren, cache[cur], &csrc, &cdst); return 0; }
    /* faixas a desenhar: a região nova menos a parte que já está na cache (copiada) */
    SDL_Rect faixas[4]; int nf = 0;
    int nx0 = 0, ny0 = 0, nx1 = rw, ny1 = rh;                       /* região nova, coordenadas da nova origem */
    int px0 = cox - ox, py0 = coy - oy, px1 = px0 + crw, py1 = py0 + crh;   /* região antiga nas mesmas coordenadas */
    int ix0 = px0 > nx0 ? px0 : nx0, iy0 = py0 > ny0 ? py0 : ny0, ix1 = px1 < nx1 ? px1 : nx1, iy1 = py1 < ny1 ? py1 : ny1;
    int nova = cur ^ 1;
    SDL_SetRenderTarget(ren, cache[nova]);
    SDL_RenderSetScale(ren, 1, 1);
    if (igual && ix1 - ix0 > 32 && iy1 - iy0 > 32) {
        SDL_Rect de = {ix0 - px0, iy0 - py0, ix1 - ix0, iy1 - iy0}, para = {ix0, iy0, ix1 - ix0, iy1 - iy0};
        SDL_RenderCopy(ren, cache[cur], &de, &para);
        if (iy0 > ny0) faixas[nf++] = (SDL_Rect){nx0, ny0, nx1 - nx0, iy0 - ny0};          /* em cima */
        if (iy1 < ny1) faixas[nf++] = (SDL_Rect){nx0, iy1, nx1 - nx0, ny1 - iy1};          /* embaixo */
        if (ix0 > nx0) faixas[nf++] = (SDL_Rect){nx0, iy0, ix0 - nx0, iy1 - iy0};          /* esquerda */
        if (ix1 < nx1) faixas[nf++] = (SDL_Rect){ix1, iy0, nx1 - ix1, iy1 - iy0};          /* direita */
    } else {
        faixas[nf++] = (SDL_Rect){0, 0, rw, rh};
        cache_tem_agua = 0;
    }
    float cx = cam_x, cy = cam_y;
    cam_x = ox / (float)z; cam_y = oy / (float)z;   /* a cache começa na origem inteira */
    SDL_SetRenderDrawColor(ren, 18, 22, 16, 255);
    for (int k = 0; k < nf; k++) {
        SDL_RenderSetClipRect(ren, &faixas[k]);
        SDL_RenderFillRect(ren, &faixas[k]);
        terreno_regiao(z, fase_agua, faixas[k].x, faixas[k].y, faixas[k].x + faixas[k].w, faixas[k].y + faixas[k].h, &cache_tem_agua);
    }
    SDL_RenderSetClipRect(ren, NULL);
    cam_x = cx; cam_y = cy;
    cur = nova; cache_ok = 1; cache_z = z; cache_agua = fase_agua; cox = ox; coy = oy; crw = rw; crh = rh;
    SDL_SetRenderTarget(ren, NULL);
    SDL_RenderCopyF(ren, cache[cur], &csrc, &cdst);
    return 1;
}


/* ------------------------------------------------------------------ névoa de guerra (F3.6) */
/* Uma só chamada de desenho: losangos pretos sobre os ladrilhos, com a escuridão nos cantos (média dos 4 ladrilhos em
 * volta) para a borda sair em degradê. Inexplorado = preto; explorado fora da vista = 50%; à vista = nada. */
static SDL_Vertex nv_v[4 * 48 * 48]; static int nv_idx[6 * 48 * 48];
static uint8_t nv_canto[(MAPA + 1) * (MAPA + 1)];
static int sem_nevoa_tela;   /* --ve-tudo: desenha sem névoa (depuração) */
static int escuro_de(int i, int j)
{
    if (i < 0 || j < 0 || i >= MAPA || j >= MAPA) return 255;
    int v = G.vis[JOG_AZUL][j * MAPA + i];
    return v & VIS_AGORA ? 0 : v & VIS_EXPLORADO ? 120 : 255;
}
static void desenha_nevoa(void)
{
    if (!G.nevoa || sem_nevoa_tela) return;
    for (int b = 0; b <= MAPA; b++) for (int a = 0; a <= MAPA; a++)
        nv_canto[b * (MAPA + 1) + a] = (uint8_t)((escuro_de(a - 1, b - 1) + escuro_de(a, b - 1) + escuro_de(a - 1, b) + escuro_de(a, b) + 2) / 4);
    float ci[4], cj[4];
    ladrilho_de(0, 0, &ci[0], &cj[0]); ladrilho_de(VW, 0, &ci[1], &cj[1]); ladrilho_de(0, VH, &ci[2], &cj[2]); ladrilho_de(VW, VH, &ci[3], &cj[3]);
    int i0 = MAPA, i1 = 0, j0 = MAPA, j1 = 0;
    for (int n = 0; n < 4; n++) {
        if (ci[n] < i0) i0 = (int)ci[n];
        if (ci[n] + 1 > i1) i1 = (int)ci[n] + 1;
        if (cj[n] < j0) j0 = (int)cj[n];
        if (cj[n] + 1 > j1) j1 = (int)cj[n] + 1;
    }
    i0 = i0 < 1 ? 0 : i0 - 1; j0 = j0 < 1 ? 0 : j0 - 1; i1 = i1 >= MAPA ? MAPA - 1 : i1; j1 = j1 >= MAPA ? MAPA - 1 : j1;
    int nv = 0, ni = 0;
    float tw = 32 * zoom, th = 32 * zoom;
    for (int j = j0; j <= j1; j++)
        for (int i = i0; i <= i1; i++) {
            int a0 = nv_canto[j * (MAPA + 1) + i], a1 = nv_canto[j * (MAPA + 1) + i + 1], a2 = nv_canto[(j + 1) * (MAPA + 1) + i + 1], a3 = nv_canto[(j + 1) * (MAPA + 1) + i];
            if (!(a0 | a1 | a2 | a3)) continue;
            float sx, sy; tela_de(i, j, &sx, &sy);
            if (sx < -2 * tw || sx > VW + 2 * tw || sy < -2 * th || sy > VH + th) continue;
            if (nv + 4 > (int)(sizeof nv_v / sizeof nv_v[0])) break;
            float px[4], py[4]; int al[4] = {a0, a1, a2, a3};
            tela_de(i, j, &px[0], &py[0]); tela_de(i + 1, j, &px[1], &py[1]); tela_de(i + 1, j + 1, &px[2], &py[2]); tela_de(i, j + 1, &px[3], &py[3]);
            for (int q = 0; q < 4; q++) nv_v[nv + q] = (SDL_Vertex){{px[q], py[q]}, {6, 8, 6, (Uint8)al[q]}, {0, 0}};
            int *x = nv_idx + ni; x[0] = nv; x[1] = nv + 1; x[2] = nv + 2; x[3] = nv; x[4] = nv + 2; x[5] = nv + 3;
            nv += 4; ni += 6;
        }
    if (ni) { SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_BLEND); SDL_RenderGeometry(ren, NULL, nv_v, nv, nv_idx, ni); }
}

/* névoa do minimapa: textura 160×80 refeita quando a visão muda (a cada 2 passos) */
static SDL_Texture *mini_nv_tex; static uint32_t mini_nv_passo = 0xffffffff;
static void desenha_nevoa_mini(void)
{
    if (!G.nevoa || sem_nevoa_tela) return;
    int mw = 160, mh = 80;
    if (!mini_nv_tex) {
        mini_nv_tex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STREAMING, mw, mh);
        if (!mini_nv_tex) return;
        SDL_SetTextureBlendMode(mini_nv_tex, SDL_BLENDMODE_BLEND); mini_nv_passo = 0xffffffff;
    }
    if (mini_nv_passo != G.passo / 2) {
        mini_nv_passo = G.passo / 2;
        void *px; int pitch;
        if (SDL_LockTexture(mini_nv_tex, NULL, &px, &pitch) == 0) {
            for (int y = 0; y < mh; y++) {
                Uint32 *l = (Uint32 *)((char *)px + y * pitch);
                for (int x = 0; x < mw; x++) {
                    float a = (x - mw / 2.0f) / (mw / 2.0f) * MAPA, b = y / (float)mh * 2 * MAPA;
                    int i = (int)((a + b) / 2), j = (int)((b - a) / 2);
                    int e = (i < 0 || j < 0 || i >= MAPA || j >= MAPA) ? 0 : escuro_de(i, j);
                    l[x] = (Uint32)e << 24 | 0x00060806;
                }
            }
            SDL_UnlockTexture(mini_nv_tex);
        }
    }
    SDL_RenderCopy(ren, mini_nv_tex, NULL, &mini);
    SDL_Point p[5];   /* contorno do mapa: com quase tudo inexplorado, o minimapa ainda aparece */
    mini_de(0, 0, &p[0].x, &p[0].y); mini_de(MAPA, 0, &p[1].x, &p[1].y); mini_de(MAPA, MAPA, &p[2].x, &p[2].y); mini_de(0, MAPA, &p[3].x, &p[3].y); p[4] = p[0];
    SDL_SetRenderDrawColor(ren, 150, 130, 90, 200); SDL_RenderDrawLines(ren, p, 5);
}

/* ------------------------------------------------------------------ desenho */
typedef struct { SDL_FingerID id; float x, y, x0, y0; Uint32 t0; int ativo; } Dedo;
static Dedo dedos[4];
static int ndedos, gesto;          /* 0 nada, 1 toque de 1 dedo, 2 dois dedos, 3 caixa, 4 minimapa, 5 fundar, 6 câmera */
#define SEGURA_MS 500              /* segurar parado: soltar = menu de ordens; arrastar depois = caixa de seleção */
static float pin_d0, pin_esc0, pin_wx, pin_wy;   /* pinça: distância, escala e ponto do mundo no começo */
static Uint32 ult_toque_t; static int ult_toque_tipo = -1, ult_toque_x, ult_toque_y;
static Uint32 t_ev;   /* hora do evento de toque em tratamento (SDL, ms): o duplo mede pelo dedo, não pelo quadro */
static int caixa_x0, caixa_y0, caixa_x1, caixa_y1;
static int ter_refeito;

static void projeteis(void)
{
    /* flechas e dardos: do atirador ao alvo nos 3 passos depois do disparo (só desenho; o dano é imediato) */
    for (int n = 0; n < nitens; n++) {
        Ent *e = &G.e[itens[n].k];
        const TipoInfo *T = TI(&G, e);
        if (T->dano != DANO_DISTANCIA || !e->ultimo_alvo_x) continue;
        int desde;
        if (ent_eh_unidade(e)) { if (e->estado != E_ATACANDO) continue; desde = T->recarga - e->recarga; }
        else { if (!ent_pronto(e)) continue; desde = (int)(G.passo - e->t_estado); }
        float p = (desde + alfa_passo) / 3.0f;
        if (p < 0 || p >= 1) continue;
        float ti = e->ultimo_alvo_x * 16 / (float)SUB, tj = e->ultimo_alvo_y * 16 / (float)SUB, tx, ty;
        tela_de(ti, tj, &tx, &ty);
        float ox = itens[n].sx, oy = itens[n].sy - (ent_eh_unidade(e) ? 18 : 50 + 20 * tam_de(e->tipo)) * zoom;
        ty -= 12 * zoom;
        float x = ox + (tx - ox) * p, y = oy + (ty - oy) * p - sinf(p * 3.14159f) * 18 * zoom;
        float x2 = ox + (tx - ox) * (p + 0.08f), y2 = oy + (ty - oy) * (p + 0.08f) - sinf((p + 0.08f) * 3.14159f) * 18 * zoom;
        SDL_SetRenderDrawColor(ren, 70, 50, 30, 255);
        SDL_RenderDrawLine(ren, (int)x, (int)y, (int)x2, (int)y2);
        SDL_RenderDrawLine(ren, (int)x, (int)y + 1, (int)x2, (int)y2 + 1);
    }
}

static void desenha(void)
{
    Uint32 agora = SDL_GetTicks();
    alfa_passo = (agora - t_ms_passo) / (float)PASSO_MS;
    if (alfa_passo > 1) alfa_passo = 1;
    if (pausa || G.vencedor >= 0) alfa_passo = 1;
    int z = zoom;
    VW = W / fz(); VH = H / fz();
    SDL_RenderSetScale(ren, 1, 1);
    ter_refeito = desenha_terreno(agora);
    SDL_RenderSetScale(ren, fz(), fz());   /* mundo em coordenadas virtuais até as barras de vida */
    /* lista de entidades visíveis */
    nitens = 0;
    for (int k = 0; k < G.nent; k++) {
        if (!G.e[k].vivo) continue;
        if (!sem_nevoa_tela && !jogo_conhece(&G, JOG_AZUL, &G.e[k])) continue;   /* névoa: inimigo fora da vista, coisa inexplorada */
        float ti, tj, sx, sy; pos_ent(k, &ti, &tj); tela_de(ti, tj, &sx, &sy);
        if (sx < -130 * z || sx > VW + 130 * z || sy < -40 * z || sy > VH + 160 * z) continue;
        itens[nitens++] = (Item){ti + tj, sx, sy, k};
    }
    qsort(itens, nitens, sizeof itens[0], cmp_item);
    /* sombras, anéis de seleção e fundação fantasma (no chão) */
    SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_BLEND);
    for (int n = 0; n < nitens; n++) {
        Ent *e = &G.e[itens[n].k];
        if (ent_eh_unidade(e) && e->estado != E_MORTO) {
            int l = e->tipo == T_ARIETE ? 40 : e->tipo == T_CAVAL ? 28 : 20;
            SDL_Rect r = {(int)itens[n].sx - l / 2 * z, (int)itens[n].sy - 4 * z, l * z, 8 * z};
            SDL_RenderCopy(ren, sombra_tex, NULL, &r);
        }
        if (eh_sel(itens[n].k)) {
            SDL_Color c = e->dono == JOG_AZUL ? (SDL_Color){120, 240, 120, 255} : (e->dono == DONO_NATUREZA ? (SDL_Color){240, 240, 160, 255} : (SDL_Color){250, 90, 80, 255});
            int t = tam_de(e->tipo);
            if (t) anel(itens[n].sx, itens[n].sy, t * 26 * z, t * 13 * z, c);
            else anel(itens[n].sx, itens[n].sy, (e->tipo == T_ARIETE ? 20 : 11) * z, (e->tipo == T_ARIETE ? 10 : 5.5f) * z, c);
        }
    }
    if (modo_fundar >= 0 && fund_i >= 0) {
        int ok = pode_fundar(&G, modo_fundar, fund_i, fund_j);
        losango(fund_i, fund_j, tam_de(modo_fundar), ok ? (SDL_Color){80, 220, 80, 110} : (SDL_Color){230, 60, 50, 120});
    }
    /* entidades */
    for (int n = 0; n < nitens; n++) {
        Quadro Q = quadro_de(itens[n].k, z);
        Ent *e = &G.e[itens[n].k];
        desenha_quadro(&Q, itens[n].sx, itens[n].sy - fim_pulo(e, itens[n].k, agora), Q.alfa);
        if (ent_eh_predio(e->tipo) && e->tipo != T_FAZENDA && e->tipo != T_TORRE && Q.an) {
            int t = tam_de(e->tipo);
            bandeira(itens[n].sx + (Q.espelho ? 1 : -1) * t * 20 * z - (Q.espelho ? 14 * z : 0), itens[n].sy - t * 12 * z,
                     COR_JOG[e->dono < MAX_JOG ? e->dono : 2]);
        }
    }
    projeteis();
    desenha_nevoa();
    /* fantasma do prédio */
    if (modo_fundar >= 0 && fund_i >= 0) {
        Ent f; memset(&f, 0, sizeof f);
        f.tipo = modo_fundar; f.dono = JOG_AZUL; f.civ = G.jog[JOG_AZUL].civ;
        Anim *an = anim_em(atlas_ent(&f, z), "pronta");
        if (an) {
            int t = tam_de(modo_fundar);
            float sx, sy; tela_de(fund_i + t / 2.0f, fund_j + t / 2.0f, &sx, &sy);
            int ok = pode_fundar(&G, modo_fundar, fund_i, fund_j);
            Quadro Q = {an, 0, 0, 160, fund_esp};
            if (!ok) SDL_SetTextureColorMod(an->tex, 255, 110, 100);   /* vermelho = lugar inválido; verde no losango */
            else SDL_SetTextureColorMod(an->tex, 190, 255, 190);
            desenha_quadro(&Q, sx, sy, 160);
            SDL_SetTextureColorMod(an->tex, 255, 255, 255);
            SDL_SetTextureAlphaMod(an->tex, 255);
        }
    }
    /* barras de vida, obra e fila (selecionados e feridos) */
    for (int n = 0; n < nitens; n++) {
        Ent *e = &G.e[itens[n].k];
        if (e->dono == DONO_NATUREZA || e->estado == E_MORTO) continue;
        int t = tam_de(e->tipo), mx = TI(&G, e)->hp;
        if (!eh_sel(itens[n].k) && e->hp >= mx && ent_pronto(e) && !e->nfila) continue;
        float y = itens[n].sy - (t ? t * 30 + 20 : (e->tipo == T_ARIETE ? 50 : 40)) * z;
        if (e->tipo == T_TORRE) y -= 70 * z;
        barra_vida(itens[n].sx, y, e->hp, mx, t ? 60 : 24);
        if (t && !ent_pronto(e)) {
            SDL_Rect r = {(int)itens[n].sx - 30, (int)y + 6, 60 * e->obra / TIPOS_CIV[0][e->tipo].tempo, 3};
            SDL_SetRenderDrawColor(ren, 230, 200, 80, 255); SDL_RenderFillRect(ren, &r);
        }
        if (t && e->nfila) {
            int tempo = e->fila[0] == T_ERA_FILA ? 400 : TJ(&G, e->dono, e->fila[0])->tempo;
            SDL_Rect r = {(int)itens[n].sx - 30, (int)y + 6, 60 * e->prog / tempo, 3};
            SDL_SetRenderDrawColor(ren, 120, 200, 250, 255); SDL_RenderFillRect(ren, &r);
        }
    }
    SDL_RenderSetScale(ren, 1, 1);        /* daqui em diante: px de tela */
    /* dedo segurado parado: anel avisa que soltar abre o menu (com seleção) e arrastar faz a caixa */
    if (gesto == 1 && ndedos == 1 && modo_fundar < 0 && !menu_ordem && agora - dedos[0].t0 >= SEGURA_MS &&
        dedos[0].y0 >= TOPO && dedos[0].y0 < H - BAR_ALT && hypotf(dedos[0].x - dedos[0].x0, dedos[0].y - dedos[0].y0) <= 14) {
        float r = 26 + ((agora - dedos[0].t0 - SEGURA_MS) / 60) % 8;
        anel(dedos[0].x, dedos[0].y, r, r, (SDL_Color){120, 240, 120, 255});
    }
    /* caixa de seleção */
    if (gesto == 3) {
        SDL_Rect r = {caixa_x0 < caixa_x1 ? caixa_x0 : caixa_x1, caixa_y0 < caixa_y1 ? caixa_y0 : caixa_y1, abs(caixa_x1 - caixa_x0), abs(caixa_y1 - caixa_y0)};
        SDL_SetRenderDrawColor(ren, 120, 240, 120, 60); SDL_RenderFillRect(ren, &r);
        SDL_SetRenderDrawColor(ren, 120, 240, 120, 255); SDL_RenderDrawRect(ren, &r);
    }
    /* marcador do destino */
    if (agora - marc_t < 600) {
        float r = 4 + (agora - marc_t) / 40.0f;
        anel(marc_x, marc_y, r * escala, r * escala / 2, (SDL_Color){250, 250, 120, 255});
    }
    if (tela_modo != TM_JOGO) {   /* abertura, nome, ranking, fim: sem a interface da partida */
        monta_botoes();
        if (tela_modo == TM_ABERTURA) desenha_abertura(agora);
        else if (tela_modo == TM_FIM) desenha_fim(agora);
        else if (tela_modo == TM_RANKING) desenha_ranking();
        else if (tela_modo == TM_NOME) desenha_nome(agora);
        else desenha_menu(agora);
        goto apresenta;
    }
    /* barra de cima: 4 recursos, população, era, tempo */
    SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_BLEND);
    SDL_Rect topo = {0, 0, W, TOPO};
    SDL_SetRenderDrawColor(ren, 30, 26, 20, 210); SDL_RenderFillRect(ren, &topo);
    char s[96];
    Jogador *J = &G.jog[JOG_AZUL];
    SDL_Color cl = {250, 240, 220, 255};
    int x = 6, passo_x = W >= 760 ? 92 : 78;
    for (int r = 0; r < R_N; r++) {   /* ícones dos recursos (22/12): madeira, comida, pedra, ouro */
        icone_rec(r, x, 3, 22);
        snprintf(s, sizeof s, "%d", J->recursos[r] / 10); texto(s, x + 25, 5, 0, cl, 0);
        x += passo_x - 20;
    }
    snprintf(s, sizeof s, TR("Pop %d/%d"), J->pop, J->pop_max);
    texto(s, x + 6, 5, 0, J->pop >= J->pop_max ? (SDL_Color){250, 150, 120, 255} : cl, 0);
    snprintf(s, sizeof s, TR("Era %s"), J->era >= 2 ? "II" : "I"); texto(s, x + 106, 5, 0, cl, 0);
    snprintf(s, sizeof s, "%02u:%02u", G.passo / 600, G.passo / 10 % 60); texto(s, x + 166, 5, 0, cl, 0);
    if (G.cen.tipo) {   /* F3.4: objetivo do cenário e o tempo que falta, logo abaixo da barra */
        static const char *OBJ[CEN_N] = {"", "Resista", "Destrua o quartel", "Chegue à Era II"};
        int r = cenario_restante_s(&G);
        if (G.cen.tipo == CEN_DEFENDER) snprintf(s, sizeof s, "%s: %s %02d:%02d", cen_nome(G.cen.id), TR("faltam"), r / 60, r % 60);
        else snprintf(s, sizeof s, "%s — %s %02d:%02d", TR(OBJ[G.cen.tipo]), TR("prazo"), r / 60, r % 60);
        SDL_Rect fx = {0, TOPO, W - 176, 24};
        SDL_SetRenderDrawColor(ren, 30, 26, 20, 160); SDL_RenderFillRect(ren, &fx);
        texto(s, 8, TOPO + 3, 0, r <= 60 && G.cen.tipo != CEN_DEFENDER ? (SDL_Color){255, 160, 120, 255} : (SDL_Color){255, 226, 150, 255}, 0);
    }
    /* minimapa */
    mini = (SDL_Rect){W - 168, TOPO + 4, 160, 80};
    SDL_RenderCopy(ren, mini_tex, NULL, &mini);
    desenha_nevoa_mini();
    for (int k = 0; k < G.nent; k++) {
        Ent *e = &G.e[k];
        if (!e->vivo || e->estado == E_MORTO) continue;
        if (!sem_nevoa_tela && !jogo_conhece(&G, JOG_AZUL, e)) continue;
        if (e->dono == DONO_NATUREZA && (e->tipo == T_ARVORE || e->tipo == T_ARBUSTO)) continue;
        int mx, my; mini_de(e->x / (float)SUB, e->y / (float)SUB, &mx, &my);
        int t = tam_de(e->tipo) ? 4 : 2;
        SDL_Rect r = {mx - t / 2, my - t / 2, t, t};
        SDL_Color c = e->dono < MAX_JOG ? COR_JOG[e->dono] : COR_REC[e->tipo == T_PEDRA ? R_PEDRA : R_METAL];
        SDL_SetRenderDrawColor(ren, c.r, c.g, c.b, 255);
        SDL_RenderFillRect(ren, &r);
    }
    {   /* contorno da vista */
        float c[4][2] = {{0, TOPO}, {W, TOPO}, {W, H - BAR_ALT}, {0, H - BAR_ALT}};
        SDL_Point p[5];
        for (int n = 0; n < 4; n++) { float ti, tj; ladrilho_tela(c[n][0], c[n][1], &ti, &tj); mini_de(ti, tj, &p[n].x, &p[n].y); }
        p[4] = p[0];
        SDL_SetRenderDrawColor(ren, 255, 255, 255, 255);
        SDL_RenderDrawLines(ren, p, 5);
    }
    /* barra de baixo */
    SDL_Rect baixo = {0, H - BAR_ALT, W, BAR_ALT};
    SDL_SetRenderDrawColor(ren, 34, 30, 24, 235); SDL_RenderFillRect(ren, &baixo);
    monta_botoes();
    int esq = W;
    for (int n = 0; n < nbot; n++) if (bot[n].r.y >= H - BAR_ALT && bot[n].r.x - 8 < esq) esq = bot[n].r.x - 8;
    if (painel_k >= 0 && !pausa && G.vencedor < 0) desenha_painel(agora);
    else if (!pag_construir && !pausa && G.vencedor < 0) {
        if (nsel) {
            Ent *e = &G.e[sel[0]];
            if (nsel > 1) snprintf(s, sizeof s, TR("%d selecionados"), nsel); else snprintf(s, sizeof s, "%s", nome_tipo(e->civ, e->tipo));
            texto(s, 10, H - BAR_ALT + 8, esq > 180, cl, 0);
            s[0] = 0;
            if (e->dono == DONO_NATUREZA) snprintf(s, sizeof s, "%s: %d", TR(NOME_REC[TIPOS_CIV[0][e->tipo].rtipo]), e->recurso / 10);
            else if (e->tipo == T_FAZENDA) snprintf(s, sizeof s, TR("Vida %d/%d"), e->hp, TI(&G, e)->hp);
            else {
                int n = snprintf(s, sizeof s, TR("Vida %d/%d"), e->hp, TI(&G, e)->hp);
                char f[32] = "";
                if (ent_eh_predio(e->tipo) && e->nfila) snprintf(f, sizeof f, TR("fila %d"), e->nfila);
                else if (e->tipo == T_ALDEA && e->carga) snprintf(f, sizeof f, TR("leva %d"), e->carga / 10);
                if (f[0] && n > 0 && n < (int)sizeof s) snprintf(s + n, sizeof s - n, " · %s", f);
            }
            if (esq > 150) texto(s, 10, H - BAR_ALT + 36, 0, (SDL_Color){210, 200, 170, 255}, 0);
        } else if (esq > 200) texto(TR(modo_fundar >= 0 ? "Toque no chão para construir" : "Toque numa unidade"), 10, H - BAR_ALT + 22, 0, (SDL_Color){200, 190, 160, 255}, 0);
    }
    if (pausa || G.vencedor >= 0) {
        SDL_Rect r = {0, 0, W, H};
        SDL_SetRenderDrawColor(ren, 0, 0, 0, 150); SDL_RenderFillRect(ren, &r);
        texto(TR(G.vencedor == JOG_AZUL ? "Vitória!" : G.vencedor == JOG_VERMELHO ? "Derrota" : "Pausa"), W / 2, bot[0].r.y - 30, 1, cl, 1);
    }
    for (int n = 0; n < nbot; n++) desenha_botao(&bot[n]);
    if (menu_ordem) { monta_menu_ordem(); for (int n = 0; n < nmenu; n++) desenha_botao(&menu_b[n]); }
    if (msg[0] && agora - msg_t < 2500) texto(msg, W / 2, H - BAR_ALT - 24, 1, (SDL_Color){255, 230, 150, 255}, 1);
    desenha_tutorial(agora);
apresenta:
    grava_quadro(agora);
    t_cpu_acum += SDL_GetTicks() - agora;
    Uint32 tp = SDL_GetTicks();
    apresenta_quadro();
    t_pres_acum += SDL_GetTicks() - tp;
}

/* ------------------------------------------------------------------ toque */

static int ent_em_f(int sx, int sy, int so_minhas, int so_predios)
{
    int melhor = NADA; float md = 1e9;
    for (int n = nitens - 1; n >= 0; n--) {
        Ent *e = &G.e[itens[n].k];
        if (e->estado == E_MORTO) continue;
        if (so_minhas && e->dono != JOG_AZUL) continue;
        if (so_predios && !ent_eh_predio(e->tipo)) continue;
        int t = tam_de(e->tipo);
        float e_ = escala, cx = itens[n].sx * fz(), cy = itens[n].sy * fz() - (t ? t * 10 : 14) * e_;
        float rx = t ? t * 28 * e_ : (22 * e_ > 22 ? 22 * e_ : 22), ry = t ? t * 22 * e_ : (26 * e_ > 26 ? 26 * e_ : 26);  /* ≥ 44 px */
        if (e->tipo == T_TORRE) { cy -= 30 * e_; ry += 20 * e_; }
        if (e->tipo == T_ARIETE) { rx *= 1.5f; }
        float dx = (sx - cx) / rx, dy = (sy - cy) / ry, d = dx * dx + dy * dy;
        if (t >= 2) d += 1;                 /* prédios grandes perdem para unidades e recursos na mesma área */
        if (d < (t >= 2 ? 2 : 1) && d < md) { md = d; melhor = itens[n].k; }
    }
    return melhor;
}
static int ent_em(int sx, int sy, int so_minhas) { return ent_em_f(sx, sy, so_minhas, 0); }

static void cmd_sel(int tipo, int alvo, int32_t x, int32_t y)
{
    Cmd c; memset(&c, 0, sizeof c);
    c.tipo = tipo; c.jog = JOG_AZUL; c.alvo = alvo; c.x = x; c.y = y;
    for (int n = 0; n < nsel && c.n < 64; n++) {
        Ent *e = &G.e[sel[n]];
        if (e->vivo && e->dono == JOG_AZUL && ent_eh_unidade(e) && e->estado != E_MORTO) c.ids[c.n++] = sel[n];
    }
    if (c.n) { jogo_comando(&G, &c); toca(S_ORDEM, 250); }
}

/* aldeãs selecionadas e um prédio próprio: obra a terminar, fazenda pronta, ou depósito do que elas carregam */
static int aldeas_usam(const Ent *p)
{
    if (!sel_tem_tipo(T_ALDEA)) return 0;
    if (!ent_pronto(p)) return 1;                 /* em obra: ajudar a construir (várias = mais rápido) */
    if (p->tipo == T_FAZENDA) return 1;           /* fazenda pronta é recurso: trabalhar nela */
    return 0;                                     /* pronto (22/12, teste de uso): seleciona o prédio e esquece a aldeã */
}

static void toque_mapa(int sx, int sy, int segurou)
{
    if (modo_fundar >= 0) {   /* construir (21/12): tocar no chão só leva o fantasma; quem funda é o ✓ Confirmar */
        float ti, tj; ladrilho_tela(sx, sy, &ti, &tj);
        int t = tam_de(modo_fundar);
        fund_i = (int)floorf(ti - t / 2.0f + 0.5f); fund_j = (int)floorf(tj - t / 2.0f + 0.5f);
        return;
    }
    if (segurou && sel_tem_unidades()) { menu_ordem = 1; menu_x = sx; menu_y = sy; monta_menu_ordem(); return; }
    int k = ent_em(sx, sy, 0);
    Uint32 agora = t_ev ? t_ev : SDL_GetTicks();
    /* Toque duplo (20/12): o 2º toque vale pelo lugar do 1º (até 40 px), não pelo que está embaixo do dedo agora. A aldeã
     * coletando anda e fica colada na árvore: o 2º toque caía na árvore (virava ordem de coletar) e só 1 ficava
     * selecionada. Tempo pela hora do evento (um quadro lento entre os dois toques não desfaz o duplo). */
    int ddx = sx - ult_toque_x, ddy = sy - ult_toque_y;
    fprintf(stderr, "imperios: toque (%d,%d) evento %u, quadro %u, %u ms e %d px do anterior (tipo %d), embaixo %s%s\n",
            sx, sy, (unsigned)agora, (unsigned)SDL_GetTicks(), (unsigned)(agora - ult_toque_t), (int)sqrtf((float)(ddx * ddx + ddy * ddy)),
            ult_toque_tipo, k == NADA ? "nada" : TIPOS_CIV[0][G.e[k].tipo].nome, k != NADA && G.e[k].dono == JOG_AZUL ? " (meu)" : "");
    if (ult_toque_tipo >= 0 && agora - ult_toque_t < 400 && ddx * ddx + ddy * ddy <= 40 * 40) {
        int tipo = ult_toque_tipo;
        nsel = 0;
        for (int n = 0; n < nitens; n++) {
            Ent *f = &G.e[itens[n].k];
            if (f->dono == JOG_AZUL && f->tipo == tipo && f->estado != E_MORTO && nsel < MAX_ENT) sel[nsel++] = itens[n].k;
        }
        ult_toque_tipo = -1;   /* um 3º toque rápido não repete */
        return;
    }
    /* obra embaixo da própria construtora (22/12): o toque caía na aldeã selecionada, que fica em cima da obra; com aldeãs
     * selecionadas, tocar numa delas em cima de um prédio em obra vale pelo prédio */
    if (k != NADA && eh_sel(k) && G.e[k].dono == JOG_AZUL && ent_eh_unidade(&G.e[k]) && sel_tem_tipo(T_ALDEA)) {
        int p = ent_em_f(sx, sy, 1, 1);
        if (p != NADA && !ent_pronto(&G.e[p])) k = p;
    }
    if (k != NADA) {
        Ent *e = &G.e[k];
        if (e->dono == JOG_AZUL) {
            if (ent_eh_predio(e->tipo) && !(nsel == 1 && sel[0] == k) && aldeas_usam(e)) {
                cmd_sel(C_ALVO, k, 0, 0);                 /* aldeãs: constrói, trabalha na fazenda, entrega */
                marc_x = sx; marc_y = sy; marc_t = agora;
            } else { nsel = 1; sel[0] = k; toca(S_CLIQUE, 100); }
            ult_toque_t = agora; ult_toque_tipo = ent_eh_unidade(e) && nsel == 1 && sel[0] == k ? e->tipo : -1;
            ult_toque_x = sx; ult_toque_y = sy;
        } else if (sel_tem_unidades()) {
            cmd_sel(C_ALVO, k, 0, 0);
            marc_x = sx; marc_y = sy; marc_t = agora;
        } else { nsel = 1; sel[0] = k; toca(S_CLIQUE, 100); }
        return;
    }
    if (sel_tem_unidades()) {
        float ti, tj; ladrilho_tela(sx, sy, &ti, &tj);
        if (ti < 0 || tj < 0 || ti >= MAPA || tj >= MAPA) return;
        cmd_sel(C_MOVER, NADA, (int32_t)(ti * SUB), (int32_t)(tj * SUB));
        marc_x = sx; marc_y = sy; marc_t = agora;
    } else nsel = 0;
}

static int exercito, recursos_teste, pausa_inicial, direto;
static char cen_arg[24];
/* F3.4: começa o cenário k (menu Cenários, ou "Jogar de novo" no fim de um cenário) */
static void cenario_comeca(int k)
{
    if (k < 0 || k >= ncens) return;
    cen_esc = k;
    cenario_monta(&G, &cens[k]);
    civ_jogador = cens[k].civ; menu_dif = cens[k].nivel;
    prepara_partida();
    tela_modo = TM_JOGO; pausa = 0;
    char m[96]; snprintf(m, sizeof m, "%s", cen_nome(cens[k].id)); aviso(m);
}

static void novo_jogo(uint32_t semente)
{
    jogo_novo(&G, semente, civ_jogador, 1 - civ_jogador);
    G.ia_ligada[JOG_VERMELHO] = 1;
    G.ia_nivel[JOG_VERMELHO] = menu_dif;
    if (exercito) jogo_exercito(&G, exercito / 2);
    if (recursos_teste) for (int r = 0; r < R_N; r++) G.jog[JOG_AZUL].recursos[r] = recursos_teste * 10;   /* só teste */
    prepara_partida();
    if (exercito) centra_em(31.5f, 31.5f); else centra_em(base_ti[JOG_AZUL] - 1, base_tj[JOG_AZUL] - 2);
}

/* interface de uma partida nova ou carregada (F3.2): seleção, minimapa, arte das civilizações, câmera na base azul */
static void prepara_partida(void)
{
    for (int k = 0; k < MAX_ENT; k++) ant_x[k] = -1, odo[k] = 0;
    nsel = 0; modo_fundar = -1; pausa = 0; menu_ordem = 0; pag_construir = 0;
    venc_ant = -1; fim_id[0] = 0;
    for (int k = 0; k < G.nent; k++) if (G.e[k].vivo && G.e[k].tipo == T_CENTRO && G.e[k].dono < MAX_JOG) {
        base_ti[G.e[k].dono] = G.e[k].x / (float)SUB; base_tj[G.e[k].dono] = G.e[k].y / (float)SUB;
    }
    cria_minimapa();
    carrega_partida(1);
    if (z2_carregado) carrega_partida(2);
    zoom = 1; escala = 1;   /* partida nova ou carregada: zoom 1× (a arte 2× continua na memória se já subiu) */
    venc_ant = G.vencedor;
    centra_em(base_ti[JOG_AZUL] - 1, base_tj[JOG_AZUL] - 2);   /* 22/12: a pedra da base entra na vista inicial */
    if (esc_arg > 0) muda_zoom(esc_arg, W / 2.0f, (H - BAR_ALT) / 2.0f);
}

static void botao(Botao *b)
{
    if (!b->ativo) {
        int falta_era = b->sub[0] != 0;
        if (b->acao == B_FUNDA || b->acao == B_TREINA || b->acao == B_ERA) aviso(TR(falta_era ? "Precisa da Era II" : "Recursos insuficientes"));
        return;
    }
    toca(S_CLIQUE, 60);
    est_pedido = 1;
    if (botao_menu(b)) return;
    switch (b->acao) {
    case B_FUNDA: {   /* escolheu o prédio: o fantasma aparece no meio da tela, no lugar livre mais perto */
        modo_fundar = b->arg; fund_esp = 0;
        int t = tam_de(modo_fundar);
        float ti, tj; ladrilho_tela(W / 2.0f, (H - BAR_ALT + TOPO) / 2.0f, &ti, &tj);
        int ci = (int)floorf(ti - t / 2.0f + 0.5f), cj = (int)floorf(tj - t / 2.0f + 0.5f);
        fund_i = ci; fund_j = cj;
        for (int r = 0; r <= 6 && !pode_fundar(&G, modo_fundar, fund_i, fund_j); r++)
            for (int dj = -r; dj <= r; dj++) for (int di = -r; di <= r; di++)
                if ((abs(di) == r || abs(dj) == r) && pode_fundar(&G, modo_fundar, ci + di, cj + dj) &&
                    !pode_fundar(&G, modo_fundar, fund_i, fund_j)) { fund_i = ci + di; fund_j = cj + dj; }
        break; }
    case B_FUND_OK:
        if (modo_fundar >= 0 && fund_i >= 0 && pode_fundar(&G, modo_fundar, fund_i, fund_j)) {
            Cmd c; memset(&c, 0, sizeof c);
            c.tipo = C_FUNDA; c.jog = JOG_AZUL; c.x = fund_i; c.y = fund_j; c.arg = modo_fundar; c.alvo = fund_esp;
            for (int n = 0; n < nsel && c.n < 64; n++) if (G.e[sel[n]].tipo == T_ALDEA && G.e[sel[n]].dono == JOG_AZUL) c.ids[c.n++] = sel[n];
            jogo_comando(&G, &c);
            toca(S_ORDEM, 0);
            modo_fundar = -1; fund_i = -1; pag_construir = 0;
        } else aviso(TR("Lugar ocupado"));
        break;
    case B_FUND_GIRA: fund_esp = !fund_esp; break;
    case B_FUND_CANCELA: modo_fundar = -1; fund_i = -1; break;   /* volta à lista de prédios */
    case B_CONSTRUIR: pag_construir = 1; break;
    case B_VOLTA: pag_construir = 0; modo_fundar = -1; break;
    case B_TREINA: case B_ERA: {
        Cmd c; memset(&c, 0, sizeof c);
        c.tipo = b->acao == B_ERA ? C_ERA : C_TREINA; c.jog = JOG_AZUL; c.alvo = b->alvo; c.arg = b->arg;
        jogo_comando(&G, &c);
        if (b->acao == B_ERA) aviso(TR("Avançando de era…"));
        break; }
    case B_PARA: cmd_sel(C_PARA, NADA, 0, 0); menu_ordem = 0; break;
    case B_DESMARCA: nsel = 0; menu_ordem = 0; ult_toque_tipo = -1; toca(S_CLIQUE, 100); break;
    case B_AMOVER: case B_TRABALHO: case B_RECUA: {
        float ti, tj; ladrilho_tela(menu_x, menu_y, &ti, &tj);
        cmd_sel(b->acao == B_AMOVER ? C_AMOVER : b->acao == B_TRABALHO ? C_TRABALHO : C_RECUA, NADA, (int32_t)(ti * SUB), (int32_t)(tj * SUB));
        if (b->acao == B_AMOVER) { marc_x = menu_x; marc_y = menu_y; marc_t = SDL_GetTicks(); }
        menu_ordem = 0; break; }
    case B_OCIOSA: {
        static int ult = -1;
        for (int n = 1; n <= G.nent; n++) {
            int k = (ult + n) % G.nent;
            Ent *e = &G.e[k];
            if (e->vivo && e->dono == JOG_AZUL && e->tipo == T_ALDEA && e->ordem == O_NADA && e->estado != E_MORTO) {
                ult = k; nsel = 1; sel[0] = k; centra_em(e->x / (float)SUB, e->y / (float)SUB); return;
            }
        }
        aviso(TR("Nenhuma aldeã ociosa")); break; }
    case B_MENU: pausa = 1; autossalva(); break;
    case B_CONTINUA: pausa = 0; if (G.vencedor >= 0) G.vencedor = -2; break;
    case B_NOVO: { int k = cen_indice(G.cen.id); fim_sai(); if (k >= 0) cenario_comeca(k); else novo_jogo(SDL_GetTicks()); break; }
    case B_RANKING: tela_volta = tela_modo == TM_INICIO ? TM_INICIO : TM_JOGO; ranking_abre(); break;
    case B_ABERTURA: perfil.abertura = !perfil.abertura; if (perfil_grava(&perfil)) aviso(TR("Não consegui gravar o perfil")); break;
    case B_NOME: nome_volta = tela_modo == TM_OPCOES ? TM_OPCOES : -1; nome_comeca(); break;
    case B_FILTRO: rk_filtro = b->arg; rk_cen = -1; break;
    case B_RK_CEN: rk_cen = rk_cen + 1 >= ncens ? 0 : rk_cen + 1; break;
    case B_RK_VOLTA: tela_voltar(); break;
    case B_NOME_OK: nome_confirma(0); break;
    case B_NOME_PULA: nome_confirma(1); break;
    case B_FIM_MENU: fim_sai(); if (menu_ativo) inicio_abre(); break;
    case B_CIV: civ_jogador = 1 - civ_jogador; break;
    case B_SOM: som_ligado = !som_ligado; break;
    case B_SAIR: sair = 1; break;
    }
}

static int botao_em(int x, int y)
{
    for (int n = 0; n < nbot; n++) {
        SDL_Rect r = bot[n].r;
        if (x >= r.x - 2 && x < r.x + r.w + 2 && y >= r.y - 6 && y < r.y + r.h + 6) return n;
    }
    return -1;
}

static void dedo_baixa(SDL_FingerID id, float x, float y)
{
    t_ult_toque = SDL_GetTicks();
    if (ndedos >= 4) return;
    Dedo *d = &dedos[ndedos++];
    d->id = id; d->x = d->x0 = x; d->y = d->y0 = y; d->t0 = SDL_GetTicks(); d->ativo = 1;
    if (tela_modo != TM_JOGO) { gesto = 1; return; }      /* telas extras: só toque simples */
    if (ndedos == 2) {
        gesto = 2;
        pin_d0 = hypotf(dedos[0].x - dedos[1].x, dedos[0].y - dedos[1].y);
        pin_esc0 = escala;
        pin_wx = (dedos[0].x + dedos[1].x) / 2 / escala + cam_x; pin_wy = (dedos[0].y + dedos[1].y) / 2 / escala + cam_y;
        return;
    }
    if (ndedos > 2) return;
    if (y < TOPO) { gesto = 0; return; }
    if (painel_k >= 0 && y >= painel_r.y && y < H - BAR_ALT) { gesto = 1; dedos[ndedos - 1].y0 = y; return; }
    if (!menu_ordem && x >= mini.x && x < mini.x + mini.w && y >= mini.y && y < mini.y + mini.h && !pausa) { gesto = 4; return; }
    gesto = 1;
}

static void dedo_move(SDL_FingerID id, float x, float y)
{
    t_ult_toque = SDL_GetTicks();
    if (tela_modo != TM_JOGO) return;
    for (int n = 0; n < ndedos; n++) {
        if (dedos[n].id != id) continue;
        float dx = x - dedos[n].x, dy = y - dedos[n].y;
        dedos[n].x = x; dedos[n].y = y;
        if (gesto == 2) {
            /* pinça contínua: escala proporcional à distância entre os dedos; o ponto do mundo que estava entre eles
             * no começo acompanha o ponto médio (pinça e rolar com dois dedos no mesmo gesto) */
            float d = hypotf(dedos[0].x - dedos[1].x, dedos[0].y - dedos[1].y);
            float mx = (dedos[0].x + dedos[1].x) / 2, my = (dedos[0].y + dedos[1].y) / 2;
            float s = pin_d0 > 20 ? pin_esc0 * d / pin_d0 : escala;
            escala_ancorada(s, pin_wx, pin_wy, mx, my);
        } else if (gesto == 4) {
            float a = (x - mini.x - mini.w / 2.0f) / (mini.w / 2.0f) * MAPA, b = (y - mini.y) / (float)mini.h * 2 * MAPA;
            centra_em((a + b) / 2, (b - a) / 2);
        } else if (gesto == 1 && ndedos == 1 && !menu_ordem) {
            if (hypotf(x - dedos[n].x0, y - dedos[n].y0) > 14) {
                if (modo_fundar >= 0) gesto = 5;
                else if (dedos[n].y0 < H - BAR_ALT && dedos[n].y0 >= TOPO && !(painel_k >= 0 && dedos[n].y0 >= painel_r.y)) {
                    if (SDL_GetTicks() - dedos[n].t0 >= SEGURA_MS) { gesto = 3; caixa_x0 = dedos[n].x0; caixa_y0 = dedos[n].y0; }
                    else {   /* arrastar: câmera, com o que já andou desde o toque */
                        gesto = 6;
                        cam_x -= (x - dedos[n].x0) / escala; cam_y -= (y - dedos[n].y0) / escala; limita_camera();
                    }
                }
            }
        } else if (gesto == 6 && ndedos == 1) {
            cam_x -= dx / escala; cam_y -= dy / escala; limita_camera();
        }
        if (gesto == 3) { caixa_x1 = x; caixa_y1 = y; }
        if ((gesto == 5 || (modo_fundar >= 0 && gesto == 1)) && y < H - BAR_ALT) {
            float ti, tj; ladrilho_tela(x, y, &ti, &tj);
            int t = tam_de(modo_fundar >= 0 ? modo_fundar : T_CASA);
            fund_i = (int)floorf(ti - t / 2.0f + 0.5f); fund_j = (int)floorf(tj - t / 2.0f + 0.5f);
        }
        return;
    }
}

static void dedo_sobe(SDL_FingerID id, float x, float y)
{
    t_ult_toque = SDL_GetTicks();
    int n;
    for (n = 0; n < ndedos && dedos[n].id != id; n++) ;
    if (n == ndedos) return;
    Dedo d = dedos[n];
    memmove(&dedos[n], &dedos[n + 1], sizeof(Dedo) * (ndedos - n - 1));
    ndedos--;
    if (gesto == 2) { if (!ndedos) gesto = 0; return; }       /* fim do gesto de 2 dedos: nada de toque */
    if (ndedos) return;
    int g = gesto; gesto = 0;
    est_pedido = 1;   /* estado novo já no quadro seguinte (22/12: em modo ocioso o quadro do toque podia ser o último por um tempo) */
    if (g == 6) return;                                        /* arrastou a câmera: não é toque nem ordem */
    if (tela_modo != TM_JOGO) {
        if (toque_tela(d.x0, d.y0, x, y)) return;
        int b = botao_em((int)d.x0, (int)d.y0);
        if (b >= 0 && b == botao_em((int)x, (int)y)) botao(&bot[b]);
        return;
    }
    if (tutorial_toque(d.x0, d.y0, x, y)) return;
    if (g == 4) {
        float a = (x - mini.x - mini.w / 2.0f) / (mini.w / 2.0f) * MAPA, b = (y - mini.y) / (float)mini.h * 2 * MAPA;
        centra_em((a + b) / 2, (b - a) / 2);
        return;
    }
    if (menu_ordem) {
        monta_menu_ordem();
        for (int k = 0; k < nmenu; k++) {
            SDL_Rect r = menu_b[k].r;
            if (x >= r.x - 4 && x < r.x + r.w + 4 && y >= r.y - 4 && y < r.y + r.h + 4) { botao(&menu_b[k]); menu_ordem = 0; return; }
        }
        menu_ordem = 0;
        /* fora do menu: fecha; se foi num botão da barra (Menu, Parar…), o botão vale (antes o toque se perdia) */
        int bb = botao_em((int)d.x0, (int)d.y0);
        if (bb >= 0 && bb == botao_em((int)x, (int)y)) botao(&bot[bb]);
        return;
    }
    int b = botao_em((int)d.x0, (int)d.y0);
    if (b >= 0 && b == botao_em((int)x, (int)y)) { botao(&bot[b]); return; }
    if (b >= 0 || pausa || G.vencedor >= 0) return;
    if (d.y0 >= H - BAR_ALT || d.y0 < TOPO) return;
    if (painel_k >= 0 && d.y0 >= painel_r.y && d.y0 < painel_r.y + painel_r.h) return;   /* fundo do painel do prédio */
    if (g == 3) {
        int x0 = caixa_x0 < x ? caixa_x0 : x, x1 = caixa_x0 < x ? x : caixa_x0;
        int y0 = caixa_y0 < y ? caixa_y0 : y, y1 = caixa_y0 < y ? y : caixa_y0;
        int ns = 0;
        for (int k = 0; k < nitens; k++) {
            Ent *e = &G.e[itens[k].k];
            if (e->dono != JOG_AZUL || !ent_eh_unidade(e) || e->estado == E_MORTO) continue;
            float sx = itens[k].sx * fz(), sy = itens[k].sy * fz() - 14 * escala;
            if (sx >= x0 && sx <= x1 && sy >= y0 && sy <= y1) sel[ns++] = itens[k].k;
        }
        if (ns) { nsel = ns; toca(S_CLIQUE, 100); }
        return;
    }
    toque_mapa((int)x, (int)y, g == 1 && SDL_GetTicks() - d.t0 >= SEGURA_MS && hypotf(x - d.x0, y - d.y0) < 14);
}

/* ------------------------------------------------------------------ estado para o teste de toque */
static char arq_estado[256];
static void escreve_estado(void)
{
    if (!arq_estado[0]) return;
    char tmp[300]; snprintf(tmp, sizeof tmp, "%s.tmp", arq_estado);
    FILE *f = fopen(tmp, "w");
    if (!f) return;
    Jogador *J = &G.jog[JOG_AZUL];
    fprintf(f, "tempos %.1f %.1f %d\n", ms_cpu, ms_pres, nitens);
    if (modo_fundar >= 0 && fund_i >= 0) {   /* construir: ladrilho, válido, espelhado e o centro do fantasma em px de tela */
        int t = tam_de(modo_fundar); float gx, gy; tela_px(fund_i + t / 2.0f, fund_j + t / 2.0f, &gx, &gy);
        fprintf(f, "fund %d %d %d %d %d %d\n", fund_i, fund_j, pode_fundar(&G, modo_fundar, fund_i, fund_j), fund_esp, (int)gx, (int)gy);
    }
    fprintf(f, "painel %d %d\n", painel_k, painel_k >= 0 ? painel_r.y : 0);
    fprintf(f, "icones %d\n", ico_tex != NULL);
    fprintf(f, "colet4 %d %d %d %d\n", J->coletado[0] / 10, J->coletado[1] / 10, J->coletado[2] / 10, J->coletado[3] / 10);
    fprintf(f, "passo %u\njanela %d %d\ncam %.1f %.1f %d %.2f\nmodo %d\nfps %.1f %d\nrecursos %d %d %d %d\nrec4 %d %d %d %d\nera %d\ncivs %d %d\n"
               "idioma %s\nsom %d %d\npagina %d\nsel %d",
            G.passo, W, H, cam_x, cam_y, zoom, escala, modo_fundar, fps_med, q_alvo, J->recursos[0] / 10, J->recursos[1] / 10, J->pop, J->pop_max,
            J->recursos[0] / 10, J->recursos[1] / 10, J->recursos[2] / 10, J->recursos[3] / 10, J->era, G.jog[0].civ, G.jog[1].civ,
            idioma_atual(), som_ok, sons_carregados, pag_construir, nsel);
    for (int n = 0; n < nsel && n < 64; n++) fprintf(f, " %d", sel[n]);
    fprintf(f, "\n");
    for (int n = 0; n < nitens; n++) {
        Ent *e = &G.e[itens[n].k];
        int t = tam_de(e->tipo);
        float px = itens[n].sx * fz(), cy = itens[n].sy * fz() - (t ? t * 10 : 14) * escala;
        if (e->tipo == T_TORRE) cy -= 30 * escala;
        if (px < 0 || px >= W || cy < TOPO || cy >= H - BAR_ALT) continue;
        fprintf(f, "ent %d %s %d %d %d %d %d %d %d %d %d %d\n", itens[n].k, TIPOS_CIV[0][e->tipo].nome, e->dono, (int)px, (int)cy,
                e->ordem, e->estado, e->alvo, e->carga, ent_pronto(e), e->nfila,
                ent_eh_predio(e->tipo) && TIPOS_CIV[0][e->tipo].tempo ? e->obra * 100 / TIPOS_CIV[0][e->tipo].tempo : 100);
    }
    for (int n = 0; n < nbot; n++) fprintf(f, "botao %d %d %d %d %d %d %d %s\n", bot[n].acao, bot[n].r.x + bot[n].r.w / 2, bot[n].r.y + bot[n].r.h / 2,
                                           bot[n].r.w, bot[n].r.h, bot[n].ativo, bot[n].arg, bot[n].rot);
    if (menu_ordem) for (int n = 0; n < nmenu; n++) fprintf(f, "menub %d %d %d\n", menu_b[n].acao, menu_b[n].r.x + menu_b[n].r.w / 2, menu_b[n].r.y + menu_b[n].r.h / 2);
    estado_telas(f);
    fprintf(f, "evpausa %u %u", ev_pausa, q_pausa);
    for (int k = 0; k < 32; k++) if (ev_tipo[k]) fprintf(f, " %x:%u", k << 8, ev_tipo[k]);
    fprintf(f, "\n");
    fprintf(f, "minimapa %d %d %d %d\nmenu %d\npausa %d\nvencedor %d\nfim\n", mini.x, mini.y, mini.w, mini.h, menu_ordem, pausa, G.vencedor);
    fclose(f);
    rename(tmp, arq_estado);
}

/* ------------------------------------------------------------------ medidas */
static long rss_kb(void)
{
    FILE *f = fopen("/proc/self/status", "r"); char l[128]; long v = 0;
    if (!f) return 0;
    while (fgets(l, sizeof l, f)) if (!strncmp(l, "VmRSS:", 6)) v = atol(l + 6);
    fclose(f); return v;
}
static double cpu_s(void)
{
    FILE *f = fopen("/proc/self/stat", "r"); unsigned long u = 0, s = 0;
    if (!f) return 0;
    if (fscanf(f, "%*d %*s %*c %*d %*d %*d %*d %*d %*u %*u %*u %*u %*u %lu %lu", &u, &s) != 2) u = s = 0;
    fclose(f); return (u + s) / (double)sysconf(_SC_CLK_TCK);
}

/* sons dos eventos do jogador azul (e dos golpes/flechas/mortes na tela) */
static void sons_do_passo(void)
{
    if (tela_modo == TM_ABERTURA) return;
    int ev = G.jog[JOG_AZUL].eventos, ev2 = G.jog[JOG_VERMELHO].eventos;
    if (ev & EV_PRONTO) { toca(S_PRONTO, 500); }
    if (ev & EV_TREINOU) toca(S_TREINOU, 500);
    if (ev & EV_ERA) { toca(S_ERA, 0); aviso(TR("Era II alcançada!")); }
    if (ev & EV_SOB_ATAQUE) {
        static Uint32 ult;
        Uint32 a = SDL_GetTicks();
        if (!ult || a - ult > 15000) { toca(S_ALERTA, 0); aviso(TR("Sob ataque!")); }
        ult = a;
    }
    if ((ev | ev2) & EV_GOLPE) toca(S_GOLPE, 350);
    if ((ev | ev2) & EV_FLECHA) toca(S_FLECHA, 400);
    if ((ev | ev2) & EV_MORTE) toca(S_MORTE, 700);
}

/* ------------------------------------------------------------------ principal */
int main(int argc, char **argv)
{
    int bench = 0, demo = 0, mudo = 0; uint32_t semente = 0; int janela = 0;
    const char *idioma = NULL;
    const char *d = getenv("IMPERIOS_DADOS");
    if (d) snprintf(dir_dados, sizeof dir_dados, "%s", d);
    for (int a = 1; a < argc; a++) {
        if (!strcmp(argv[a], "--teste")) {
            /* uma passada só (antes rodava duas: na tela e no arquivo; a 2ª via estado velho da 1ª) */
            FILE *f = fopen("/tmp/imperios-teste.txt", "w+");
            int r = teste_roda(f ? f : stdout);
            if (f) { rewind(f); char b[4096]; size_t n; while ((n = fread(b, 1, sizeof b, f)) > 0) fwrite(b, 1, n, stdout); fclose(f); }
            return r;
        }
        else if (!strcmp(argv[a], "--bench") && a + 1 < argc) { bench = atoi(argv[++a]); demo = 1; }
        else if (!strcmp(argv[a], "--exercito") && a + 1 < argc) exercito = atoi(argv[++a]);
        else if (!strcmp(argv[a], "--recursos") && a + 1 < argc) recursos_teste = atoi(argv[++a]);
        else if (!strcmp(argv[a], "--demo")) demo = 1;
        else if (!strcmp(argv[a], "--mudo")) mudo = 1;
        else if (!strcmp(argv[a], "--pausa")) pausa_inicial = 1;
        else if (!strcmp(argv[a], "--sem-abertura")) sem_abertura = 1;
        else if (!strcmp(argv[a], "--direto")) direto = 1;
        else if (!strcmp(argv[a], "--escala") && a + 1 < argc) esc_arg = strtof(argv[++a], NULL);
        else if (!strcmp(argv[a], "--cenario") && a + 1 < argc) snprintf(cen_arg, sizeof cen_arg, "%s", argv[++a]);   /* testes: entra no cenário */
        else if (!strcmp(argv[a], "--ve-tudo")) sem_nevoa_tela = 1;   /* depuração: desenha sem névoa (a IA continua sem ver) */          /* sem menu principal: entra na partida (testes da Fase 2) */
        else if (!strcmp(argv[a], "--dif") && a + 1 < argc) { int d = atoi(argv[++a]); menu_dif = d < 0 ? 0 : d >= NIVEL_N ? NIVEL_N - 1 : d; }
        else if (!strcmp(argv[a], "--quadros") && a + 1 < argc) snprintf(dir_quadros, sizeof dir_quadros, "%s", argv[++a]);
        else if (!strcmp(argv[a], "--teste-vitoria") && a + 1 < argc) teste_vitoria = atoi(argv[++a]);
        else if (!strcmp(argv[a], "--teste-derrota") && a + 1 < argc) teste_derrota = atoi(argv[++a]);
        else if (!strcmp(argv[a], "--civ") && a + 1 < argc) civ_jogador = atoi(argv[++a]) ? CIV_ROMA : CIV_ATENAS;
        else if (!strcmp(argv[a], "--idioma") && a + 1 < argc) idioma = argv[++a];
        else if (!strcmp(argv[a], "--semente") && a + 1 < argc) semente = (uint32_t)atoi(argv[++a]);
        else if (!strcmp(argv[a], "--estado") && a + 1 < argc) snprintf(arq_estado, sizeof arq_estado, "%s", argv[++a]);
        else if (!strcmp(argv[a], "--dados") && a + 1 < argc) snprintf(dir_dados, sizeof dir_dados, "%s", argv[++a]);
        else if (!strcmp(argv[a], "--janela")) janela = 1;
    }
    idioma_inicia(idioma);
    SDL_SetHint(SDL_HINT_RENDER_DRIVER, "opengles2");
    SDL_SetHint(SDL_HINT_TOUCH_MOUSE_EVENTS, "0");
    SDL_SetHint(SDL_HINT_MOUSE_TOUCH_EVENTS, "1");
    SDL_SetHint(SDL_HINT_VIDEO_X11_NET_WM_BYPASS_COMPOSITOR, "0");
    clock_gettime(CLOCK_MONOTONIC, &t_inicio);
    SDL_SetHint(SDL_HINT_NO_SIGNAL_HANDLERS, "1");   /* quem trata SIGTERM/SIGINT é o jogo (pede_saida) */
    {
        struct sigaction sa; memset(&sa, 0, sizeof sa); sa.sa_handler = pede_saida; sigemptyset(&sa.sa_mask);
        sigaction(SIGTERM, &sa, NULL); sigaction(SIGINT, &sa, NULL); sigaction(SIGHUP, &sa, NULL);
    }
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_TIMER) < 0) { fprintf(stderr, "SDL: %s\n", SDL_GetError()); return 1; }
    if (sair_sinal) { fprintf(stderr, "imperios: SIGTERM antes de abrir a janela\n"); return 0; }   /* nada de GL ainda */
    SDL_DisplayMode dm;
    if (!SDL_GetDesktopDisplayMode(0, &dm)) { W = dm.w; H = dm.h; }
    if (janela) { W = 800; H = 480; }
    win = SDL_CreateWindow("Brisa Impérios", SDL_WINDOWPOS_UNDEFINED, SDL_WINDOWPOS_UNDEFINED, W, H,
                           janela ? 0 : SDL_WINDOW_FULLSCREEN_DESKTOP);
    if (!win) { fprintf(stderr, "SDL: %s\n", SDL_GetError()); return 1; }
    fprintf(stderr, "imperios: janela %ld ms\n", ms_desde(&t_inicio));
    gl_antigo = getenv("IMPERIOS_GL_ANTIGO") && atoi(getenv("IMPERIOS_GL_ANTIGO"));
    ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
    gl_finish = (void (*)(void))SDL_GL_GetProcAddress("glFinish");
    if (!ren) ren = SDL_CreateRenderer(win, -1, 0);
    if (sair_sinal) {   /* SIGTERM enquanto o GL abria (~1 s no tablet): desmonta já, nada foi desenhado */
        fprintf(stderr, "imperios: SIGTERM durante a abertura do GL\n");
        if (ren) SDL_DestroyRenderer(ren);
        SDL_DestroyWindow(win); SDL_QuitSubSystem(SDL_INIT_VIDEO);
        fprintf(stderr, "imperios: saída QuitSubSystem em %ld ms\n", ms_desde(&t_sinal));
        _exit(0);
    }
    SDL_RendererInfo ri; SDL_GetRendererInfo(ren, &ri);
    fprintf(stderr, "imperios: renderizador %ld ms\n", ms_desde(&t_inicio));
    SDL_GetRendererOutputSize(ren, &W, &H);
    if (H > W) BAR_ALT = 72;
    IMG_Init(IMG_INIT_PNG);
    TTF_Init();
    fonte = TTF_OpenFont("/usr/share/fonts/dejavu/DejaVuSans.ttf", 14);
    fonte_g = TTF_OpenFont("/usr/share/fonts/dejavu/DejaVuSans-Bold.ttf", 18);
    if (!fonte) fonte = TTF_OpenFont("/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf", 14);
    if (!fonte_g) fonte_g = TTF_OpenFont("/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf", 18);
    {   /* logotipo e títulos: Cinzel (OFL 1.1) */
        char f[600]; snprintf(f, sizeof f, "%s/fontes/Cinzel-Bold-latin.ttf", dir_dados);
        fonte_logo = TTF_OpenFont(f, 52); fonte_titulo = TTF_OpenFont(f, 40);
        if (!fonte_logo) { fonte_logo = fonte_g; fonte_titulo = fonte_g; }
    }
    sem_extras = bench || demo;
    menu_ativo = !sem_extras && !direto;
    if (!sem_extras) { char dc[600]; snprintf(dc, sizeof dc, "%s/cenarios", dir_dados); ncens = cenario_lista(dc, cens, CEN_MAX); }
    perfil_ok = perfil_carrega(&perfil);
    if (!idioma && perfil.idioma[0]) idioma_define(perfil.idioma);   /* escolhido nas Opções do jogo */
    SDL_StopTextInput();
    fprintf(stderr, "imperios: fontes e perfil %ld ms\n", ms_desde(&t_inicio));
    som_inicia(mudo || bench);
    fprintf(stderr, "imperios: som %ld ms\n", ms_desde(&t_inicio));
    Uint32 t_carga = SDL_GetTicks();
    if (!carrega_terreno(1)) { fprintf(stderr, "imperios: arte incompleta em %s\n", dir_dados); return 2; }
    {   /* ícones dos recursos (22/12) */
        char p[700]; snprintf(p, sizeof p, "%s/icones.png", dir_dados);
        SDL_Surface *s = IMG_Load(p);
        if (s) { ico_tex = SDL_CreateTextureFromSurface(ren, s); SDL_FreeSurface(s); }
        if (ico_tex) SDL_SetTextureScaleMode(ico_tex, SDL_ScaleModeLinear);
        else fprintf(stderr, "imperios: sem %s (ícones viram quadradinhos)\n", p);
    }
    cria_sombra();
    novo_jogo(semente ? semente : 7);
    if (cen_arg[0]) { int k = cen_indice(cen_arg); if (k < 0) { fprintf(stderr, "imperios: cenário '%s' não existe\n", cen_arg); return 2; } cenario_comeca(k); }
    t_carga = SDL_GetTicks() - t_carga;
    fprintf(stderr, "imperios: pronto %ld ms depois de abrir\n", ms_desde(&t_inicio));
    fprintf(stderr, "imperios: renderizador %s, %dx%d, arte em %u ms (%.1f MB de texturas), RSS %ld kB, idioma %s, som %d (%d sons)\n",
            ri.name, W, H, t_carga, bytes_tex / 1e6, rss_kb(), idioma_atual(), som_ok, sons_carregados);
    if (demo) G.ia_ligada[JOG_AZUL] = 1;
    if (pausa_inicial) pausa = 1;
    if (!sem_extras && !sem_abertura && perfil.abertura) abertura_comeca();
    else if (!perfil_ok && !sem_extras) { tela_volta = TM_INICIO; nome_comeca(); }
    else if (menu_ativo) inicio_abre();
    if (exercito) {   /* bench de carga: os exércitos avançam um contra o outro */
        for (int k = 0; k < G.nent; k++) {
            Ent *e = &G.e[k];
            if (!e->vivo || !ent_eh_unidade(e) || e->tipo == T_ALDEA || e->dono >= MAX_JOG) continue;
            Cmd c; memset(&c, 0, sizeof c);
            c.tipo = C_AMOVER; c.jog = e->dono; c.n = 1; c.ids[0] = k;
            c.x = (e->dono ? 26 : 37) * SUB; c.y = (e->dono ? 37 : 26) * SUB;
            jogo_comando(&G, &c);
        }
    }
    Uint32 t0 = SDL_GetTicks(), t_ult = t0, t_est = 0, acum = 0, t_quadro = t0;
    t_ms_passo = t0; t_ult_toque = t0;
    double cpu0 = cpu_s();
    int quadros = 0, q_lentos = 0; Uint32 pior = 0; long rss_max = 0;
    int ociosa = 0, sujo = 0;
    while (!sair && !sair_sinal) {
        SDL_Event ev;
        int teve_evento = 0;
        /* pausa/fim: só redesenha com evento (ou a cada 1 s) — CPU em repouso perto de zero */
        if (quieto(SDL_GetTicks()) && !bench && ociosa) {
            /* sem SDL_WaitEventTimeout: no X do tablet ele girava a 98% de CPU acordando com tráfego do X que não vira evento
             * do SDL (20/12, com o dispositivo de toque virtual aberto); 30 ms de sono entre consultas custa ~1% */
            SDL_Delay(30);
        }
        while (SDL_PollEvent(&ev)) {
            teve_evento = 1;
            if (pausa) { ev_pausa++; if (ev.type < 0x2000) ev_tipo[ev.type >> 8]++; }
            switch (ev.type) {
            case SDL_QUIT: sair = 1; break;
            case SDL_FINGERDOWN: dedo_baixa(ev.tfinger.fingerId, ev.tfinger.x * W, ev.tfinger.y * H); break;
            case SDL_FINGERMOTION: dedo_move(ev.tfinger.fingerId, ev.tfinger.x * W, ev.tfinger.y * H); break;
            case SDL_FINGERUP: t_ev = ev.tfinger.timestamp; dedo_sobe(ev.tfinger.fingerId, ev.tfinger.x * W, ev.tfinger.y * H); break;
            case SDL_TEXTINPUT: if (tela_modo == TM_NOME) nome_tecla(&ev); break;
            case SDL_MOUSEWHEEL:   /* PC: roda do mouse = zoom contínuo no ponto do ponteiro */
                if (tela_modo == TM_JOGO && !pausa && ev.wheel.y) {
                    int mx, my; SDL_GetMouseState(&mx, &my);
                    muda_zoom(escala * (ev.wheel.y > 0 ? 1.15f : 1 / 1.15f), mx, my);
                    t_ult_toque = SDL_GetTicks();
                }
                break;
            case SDL_KEYDOWN:
                if (tela_modo == TM_NOME) { nome_tecla(&ev); break; }
                if (ev.key.keysym.sym == SDLK_ESCAPE || ev.key.keysym.sym == SDLK_AC_BACK) { pausa = !pausa; if (pausa) autossalva(); }
                break;
            case SDL_WINDOWEVENT:
                if (ev.window.event == SDL_WINDOWEVENT_SIZE_CHANGED) { SDL_GetRendererOutputSize(ren, &W, &H); BAR_ALT = H > W ? 72 : 64; limita_camera(); }
                if (ev.window.event == SDL_WINDOWEVENT_FOCUS_LOST && !demo && !pausa) { pausa = 1; autossalva(); }
                break;
            }
        }
        Uint32 agora = SDL_GetTicks(), dt = agora - t_ult;
        t_ult = agora;
        if (dt > 250) dt = 250;
        if (tela_modo == TM_ABERTURA || (tela_modo == TM_JOGO && !pausa && G.vencedor == -1)) {
            acum += dt;
            while (acum >= PASSO_MS) {
                for (int k = 0; k < G.nent; k++) { ant_x[k] = G.e[k].x; ant_y[k] = G.e[k].y; }
                jogo_passo(&G);
                anda_odometro();
                sons_do_passo();
                acum -= PASSO_MS;
                t_ms_passo = agora - acum;
                for (int n = 0; n < nsel; n++) if (!G.e[sel[n]].vivo || G.e[sel[n]].estado == E_MORTO) { sel[n--] = sel[--nsel]; }
            }
        }
        if (tela_modo == TM_ABERTURA) {
            Uint32 ta = agora - tela_t0;
            long r = rss_kb(); if (r > ab_rss_pico) ab_rss_pico = r;
            if (ta >= AB_DURA) abertura_fim(0); else abertura_camera(ta);
        }
        if (tela_modo == TM_JOGO && G.vencedor == -1) {
            if (teste_vitoria >= 0 && G.passo >= (uint32_t)teste_vitoria * 10) teste_mata(JOG_VERMELHO);
            if (teste_derrota >= 0 && G.passo >= (uint32_t)teste_derrota * 10) teste_mata(JOG_AZUL);
        }
        tutorial_atualiza();
        if (venc_ant == -1 && G.vencedor >= 0 && tela_modo == TM_JOGO && !bench) fim_comeca();
        if (tela_modo != TM_ABERTURA) venc_ant = G.vencedor;
        if (bench) {   /* câmera passeia: base azul, meio, base vermelha; zoom 2× na segunda metade */
            float f = (agora - t0) / (bench * 1000.0f);
            if (f > 0.5f && escala < 2 && esc_arg <= 0) muda_zoom(2, W / 2, H / 2);
            float s = fmodf(f * 2, 1.0f);
            if (exercito) centra_em(28 + s * 8, 36 - s * 8);
            else centra_em(12 + s * 40, 50 - s * 36);
        }
        /* ritmo: 30 q/s com toque recente, 20 q/s depois de 8 s sem toque, pausa = por evento */
        int parado = !bench && agora - t_ult_toque > 8000 && tela_modo == TM_JOGO;
        if (quieto(agora)) {
            if (teve_evento) sujo = 1;
            /* pausado: redesenha com evento, no máximo a 30 q/s (uma enxurrada de eventos não vira laço apertado), ou a cada 1 s */
            if (!bench && ociosa && agora - t_quadro < 1000 && !(sujo && agora - t_quadro >= 33)) continue;   /* o while confere sair_sinal */
            q_alvo = 1;
        } else q_alvo = parado ? 20 : 30;
        Uint32 intervalo = 1000 / q_alvo;
        if (q_alvo > 1 && agora - t_quadro < intervalo) { SDL_Delay(intervalo - (agora - t_quadro) > 2 ? intervalo - (agora - t_quadro) - 1 : 1); continue; }
        /* ritmo por prazo acumulado (20/12): com "t_quadro = agora" cada atraso do SDL_Delay se somava e 20 q/s viravam 19,9;
         * atrasou mais de 2 quadros (abriu tela, carregou), recomeça a contar daqui */
        if (q_alvo > 1 && agora - t_quadro < 2 * intervalo) t_quadro += intervalo; else t_quadro = agora;
        desenha();
        sujo = 0;
        if (pausa) q_pausa++;
        ociosa = quieto(agora);
        Uint32 tq = SDL_GetTicks() - agora;
        quadros++;
        if (tq > pior && quadros > 10) pior = tq;
        if (tq > 50) q_lentos++;
        q_acum++;
        if (agora - t_fps0 >= 1000) {   /* q/s do último segundo e o custo médio por quadro */
            fps_med = q_acum * 1000.0f / (agora - t_fps0);
            ms_cpu = t_cpu_acum / (float)q_acum; ms_pres = t_pres_acum / (float)q_acum;
            q_acum = t_cpu_acum = t_pres_acum = 0; t_fps0 = agora;
        }
        if (agora - t_est >= 500 || est_pedido) {   /* depois de um botão: estado novo já no quadro seguinte */
            escreve_estado(); t_est = agora; est_pedido = 0;
            long r = rss_kb(); if (r > rss_max) rss_max = r;
        }
        if (bench && agora - t0 >= (Uint32)bench * 1000) break;
    }
    Uint32 ts0 = SDL_GetTicks();
    if (sair_sinal) fprintf(stderr, "imperios: SIGTERM/SIGINT na tela %d, %ld ms depois de abrir; o laço viu %ld ms depois do sinal\n",
                            tela_modo, ms_desde(&t_inicio) - ms_desde(&t_sinal), ms_desde(&t_sinal));
#define MARCA(o) fprintf(stderr, "imperios: saída %s em %u ms\n", o, SDL_GetTicks() - ts0)
    autossalva();   /* sair no meio da partida: "Continuar" no menu da próxima vez */
    MARCA("autossalva");
    SDL_StopTextInput();   /* antes de desmontar: a tela de nome deixa a entrada de texto (IME do X) ligada */
    MARCA("StopTextInput");
    alarm(5);   /* saída garantida: se a liberação do GL/ALSA pendurar, o SIGALRM encerra o processo */
    fprintf(stderr, "imperios: saindo\n");
    if (bench) {
        double seg = (SDL_GetTicks() - t0) / 1000.0, cpu = cpu_s() - cpu0;
        int nun = 0; for (int k = 0; k < G.nent; k++) if (G.e[k].vivo && ent_eh_unidade(&G.e[k]) && G.e[k].estado != E_MORTO) nun++;
        FILE *f = fopen("/tmp/imperios-bench.txt", "w");
        for (int v = 0; v < 2; v++) {
            FILE *o = v ? f : stdout;
            if (!o) continue;
            fprintf(o, "bench %.1f s: %.1f q/s, pior quadro %u ms, %d quadros > 50 ms, RSS máx %ld kB, CPU %.0f%%, "
                       "texturas %.1f MB, arte em %u ms, renderizador %s %dx%d, passo %u, entidades %d, unidades vivas %d\n",
                    seg, quadros / seg, pior, q_lentos, rss_max, 100 * cpu / seg, bytes_tex / 1e6, t_carga, ri.name, W, H, G.passo, G.nent, nun);
        }
        if (f) fclose(f);
    }
    /* sem Mix_CloseAudio/SDL_Quit: no tablet a liberação do GL (lima) ou do ALSA pendurou a saída (20/12);
     * o kernel solta GPU, áudio e a conexão com o X quando o processo termina */
    if (!gl_antigo && ren) {
        /* saída ordenada da parte gráfica (20/12): o lima travou (ppmmu page fault) no processo GL seguinte quando este
         * saía com jobs no ar e a janela/contexto ainda vivos no X; glFinish, solta texturas, renderizador e janela e espera
         * o X confirmar. Áudio e SDL_Quit continuam de fora (penduravam); o alarm(5) acima garante a saída. */
        SDL_RenderFlush(ren); if (gl_finish) gl_finish();
        MARCA("glFinish");
        tex_lixo_esvazia();
        SDL_DestroyRenderer(ren); ren = NULL;
        MARCA("DestroyRenderer");
        if (win) SDL_DestroyWindow(win);
        MARCA("DestroyWindow");
        SDL_QuitSubSystem(SDL_INIT_VIDEO);
        MARCA("QuitSubSystem");
    }
    fflush(NULL);
    _exit(0);
}

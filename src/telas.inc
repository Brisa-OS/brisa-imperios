/* telas.inc — telas fora da partida do Brisa Impérios (incluído no tela.c, usa os globais de lá):
 *   abertura (≤ 8 s, pulável com um toque): a própria partida recém-criada, numa cópia descartável do estado, com céu de
 *     amanhecer, a câmera descendo sobre a vila, uma coluna de hoplitas marchando (a simulação anima) e o logotipo em Cinzel;
 *   nome do jogador (1ª vez; campo no alto, acima do teclado);
 *   fim de partida: bandeira subindo sobre o centro conquistado, unidades comemorando, painel com as estatísticas;
 *     derrota em versão sóbria; grava no ranking local;
 *   ranking: top 10, filtro por civilização.
 * Nada aqui precisa de arte nova além da fonte do logotipo (dados/fontes/Cinzel-Bold-latin.ttf, OFL 1.1, 31 KB). */
#include "ranking.h"
#include "salva.h"
#include "cenario.h"
#include <time.h>

enum { TM_JOGO, TM_ABERTURA, TM_NOME, TM_RANKING, TM_FIM, TM_INICIO, TM_NOVA, TM_VAGAS, TM_OPCOES, TM_CREDITOS, TM_AJUDA, TM_CEN, TM_N };
enum { B_RANKING = 16, B_ABERTURA, B_FILTRO, B_RK_VOLTA, B_NOME_OK, B_NOME_PULA, B_FIM_MENU, B_NOME,
       /* Fase 3 (F3.7): menu principal, nova partida, vagas, opções, créditos, como jogar */
       B_INI_CONT, B_INI_NOVA, B_INI_CARREGAR, B_INI_OPCOES, B_INI_CREDITOS, B_INI_AJUDA, B_VOLTA_TELA,
       B_ESC_CIV, B_ESC_DIF, B_COMECAR, B_VAGA, B_SALVAR, B_MENU_PRINC, B_IDIOMA, B_VAGAS_N, B_TUTORIAL,
       /* F3.4: cenários */
       B_INI_CEN, B_CEN, B_CEN_COMECAR, B_RK_CEN };
#define AB_DURA 7600           /* ms da abertura */
#define FIM_ANIM 3600          /* ms da animação de vitória/derrota antes do painel */

static int tela_modo = TM_JOGO;
static Uint32 tela_t0;
static Perfil perfil;
static int perfil_ok, sem_extras, sem_abertura, teste_vitoria = -1, teste_derrota = -1;
static TTF_Font *fonte_logo, *fonte_titulo;
static SDL_Texture *logo_tex, *sub_tex; static int logo_w, logo_h, sub_w, sub_h;
static Jogo G_salvo;
static float cam_fim_x, cam_fim_y;
static int ab_durou = -1, ab_pulou;
static int fim_vit, fim_pos = -1, fim_pontos, fim_tempo, fim_recorde, fim_gravou;
static char fim_id[17];
static float base_ti[MAX_JOG], base_tj[MAX_JOG];
static char nome_buf[RANK_NOME];
static Partida rk[RANK_MAX]; static int nrk, rk_filtro = -1, rk_cen = -1;   /* rk_cen: índice em cens (-1 = partidas livres) */
static CenarioDef cens[CEN_MAX]; static int ncens, cen_esc;
/* cenário pelo id (para a partida carregada e o ranking); -1 se não está mais nos dados */
static int cen_indice(const char *id) { for (int k = 0; id && *id && k < ncens; k++) if (!strcmp(cens[k].id, id)) return k; return -1; }
static const char *cen_nome(const char *id) { int k = cen_indice(id); if (k < 0) return id; int en = !strcmp(idioma_atual(), "en") && cens[k].nome[1][0]; return cens[k].nome[en]; }
static const char *cen_objetivo(int k) { int en = !strcmp(idioma_atual(), "en") && cens[k].objetivo[1][0]; return cens[k].objetivo[en]; }
static int venc_ant = -1;
/* menu principal (F3.7) e vagas (F3.2) */
static int menu_ativo;                 /* 0 com --direto, --bench, --demo: os testes antigos entram direto na partida */
static int menu_dif = NIVEL_NORMAL;    /* nível da IA vermelha na próxima partida */
static int tela_volta = TM_JOGO;
static int nome_volta = -1;          /* tela de nome aberta pelas Opções: volta para ela */       /* para onde o "Voltar" leva (TM_INICIO ou a pausa da partida) */
static int vagas_salvar;               /* tela de vagas: 1 = salvar, 0 = carregar */
static SalvaInfo vinfo[SALVA_MAX_VAGAS + 1]; static int vok[SALVA_MAX_VAGAS + 1];
static SDL_Texture *menu_tit; static int menu_tit_w, menu_tit_h;
static void prepara_partida(void);
static void cenario_comeca(int k);
static void inicio_abre(void);
static int autossalva(void);
static void tela_voltar(void);
static void vagas_le(void);
static long ab_rss0, ab_rss_pico;
static char dir_quadros[300]; static int n_quadros; static Uint32 ult_quadro;

/* --quadros DIR: grava a tela (400x240) a cada 250 ms na abertura e no fim, para o GIF (só teste; antes do Present) */
static void grava_quadro(Uint32 agora)
{
    if (!dir_quadros[0] || n_quadros >= 80 || agora - ult_quadro < 250) return;
    int anim = tela_modo == TM_ABERTURA || (tela_modo == TM_FIM && agora - tela_t0 < FIM_ANIM + 1500);
    if (!anim) return;
    ult_quadro = agora;
    SDL_Surface *s = SDL_CreateRGBSurfaceWithFormat(0, W, H, 32, SDL_PIXELFORMAT_ABGR8888);
    if (!s) return;
    if (!SDL_RenderReadPixels(ren, NULL, SDL_PIXELFORMAT_ABGR8888, s->pixels, s->pitch)) {
        SDL_Surface *m = SDL_CreateRGBSurfaceWithFormat(0, W / 2, H / 2, 32, SDL_PIXELFORMAT_ABGR8888);
        if (m) {
            SDL_BlitScaled(s, NULL, m, NULL);
            char arq[400]; snprintf(arq, sizeof arq, "%s/%s-%03d-%05u.png", dir_quadros, tela_modo == TM_ABERTURA ? "abertura" : fim_vit ? "vitoria" : "derrota", n_quadros, agora - tela_t0);
            IMG_SavePNG(m, arq);
            SDL_FreeSurface(m);
            n_quadros++;
        }
    }
    SDL_FreeSurface(s);
}
static long rss_kb(void);

/* teste: derruba o centro e as unidades de um jogador (vitória/derrota forçada) */
static void teste_mata(int jog)
{
    for (int k = 0; k < G.nent; k++) {
        Ent *e = &G.e[k];
        if (e->vivo && e->dono == jog && e->estado != E_MORTO && (e->tipo == T_CENTRO || ent_eh_unidade(e) || (G.cen.tipo == CEN_DESTRUIR && k == G.cen.alvo))) e->dano_rec += e->hp + 1;
    }
}

/* o laço principal desenha por evento (CPU perto de zero) quando nada se mexe na tela */
static int quieto(Uint32 agora)
{
    if (tela_modo == TM_ABERTURA) return 0;
    if (tela_modo == TM_FIM) return agora - tela_t0 > FIM_ANIM + 600;
    return pausa || G.vencedor >= 0 || tela_modo == TM_NOME || tela_modo == TM_RANKING || tela_modo >= TM_INICIO;
}

static void novo_jogo(uint32_t semente);
static void desenha_botao(Botao *b);

static SDL_Texture *tex_texto(TTF_Font *f, const char *s, int *w, int *h)
{
    if (!f) return NULL;
    SDL_Surface *sf = TTF_RenderUTF8_Blended(f, s, (SDL_Color){255, 255, 255, 255});
    if (!sf) return NULL;
    SDL_Texture *t = SDL_CreateTextureFromSurface(ren, sf);
    *w = sf->w; *h = sf->h;
    SDL_FreeSurface(sf);
    if (t) SDL_SetTextureBlendMode(t, SDL_BLENDMODE_BLEND);
    return t;
}

static void tex_desenha(SDL_Texture *t, int w, int h, float cx, float cy, float esc, SDL_Color c, int alfa)
{
    if (!t || alfa <= 0) return;
    SDL_SetTextureColorMod(t, c.r, c.g, c.b);
    SDL_SetTextureAlphaMod(t, alfa > 255 ? 255 : alfa);
    SDL_Rect r = {(int)(cx - w * esc / 2), (int)(cy - h * esc / 2), (int)(w * esc), (int)(h * esc)};
    SDL_RenderCopy(ren, t, NULL, &r);
}

static void retangulo(int x, int y, int w, int h, SDL_Color c)
{
    SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(ren, c.r, c.g, c.b, c.a);
    SDL_Rect r = {x, y, w, h}; SDL_RenderFillRect(ren, &r);
}

static void disco(float cx, float cy, float raio, SDL_Color c)
{
    SDL_Vertex v[26]; int idx[72], n = 0;
    v[0] = (SDL_Vertex){{cx, cy}, c, {0, 0}};
    for (int k = 0; k <= 24; k++) {
        float a = k * 6.2831853f / 24;
        v[k + 1] = (SDL_Vertex){{cx + cosf(a) * raio, cy + sinf(a) * raio}, c, {0, 0}};
        if (k) { idx[n++] = 0; idx[n++] = k; idx[n++] = k + 1; }
    }
    SDL_RenderGeometry(ren, NULL, v, 26, idx, n);
}

/* faixa vertical em degradê (de y0 com a cor a até y1 com a cor b) */
static void degrade(float y0, float y1, SDL_Color a, SDL_Color b)
{
    SDL_Vertex v[4] = {{{0, y0}, a, {0, 0}}, {{(float)W, y0}, a, {0, 0}}, {{(float)W, y1}, b, {0, 0}}, {{0, y1}, b, {0, 0}}};
    int idx[6] = {0, 1, 2, 0, 2, 3};
    SDL_RenderGeometry(ren, NULL, v, 4, idx, 6);
}

static float suave(float x) { if (x < 0) x = 0; if (x > 1) x = 1; return x * x * (3 - 2 * x); }

/* ------------------------------------------------------------------ perfil e nome */
/* Teclado PRÓPRIO na tela de nome (20/12): o teclado do sistema faz "dock" e o gerenciador encolhe a janela GL em tela
 * cheia; numa dessas a GPU (lima) leu um buffer já liberado e travou (ppmmu0 page fault). Desenhado pelo SDL: nenhuma
 * janela externa, nada de redimensionar, e o toque do teste chega direto. Teclado físico continua valendo (SDL_TEXTINPUT). */
typedef struct { const char *min, *mai, *id; SDL_Rect r; } Tecla;
static Tecla tec[48]; static int ntec, tec_pag, tec_shift;
static const char *TEC_L[2][3][10] = {
    {{"q", "w", "e", "r", "t", "y", "u", "i", "o", "p"}, {"a", "s", "d", "f", "g", "h", "j", "k", "l", NULL}, {"z", "x", "c", "v", "b", "n", "m", NULL}},
    {{"á", "à", "â", "ã", "é", "ê", "í", "ó", "ô", "õ"}, {"ú", "ü", "ç", "ñ", "-", "'", ".", "1", "2", NULL}, {"3", "4", "5", "6", "7", "8", "9", "0"}}};
static const char *TEC_U[2][3][10] = {
    {{"Q", "W", "E", "R", "T", "Y", "U", "I", "O", "P"}, {"A", "S", "D", "F", "G", "H", "J", "K", "L", NULL}, {"Z", "X", "C", "V", "B", "N", "M", NULL}},
    {{"Á", "À", "Â", "Ã", "É", "Ê", "Í", "Ó", "Ô", "Õ"}, {"Ú", "Ü", "Ç", "Ñ", "-", "'", ".", "1", "2", NULL}, {"3", "4", "5", "6", "7", "8", "9", "0"}}};

static void monta_teclado(void)
{
    ntec = 0;
    int kw = (W - 8) / 10, kh = 54, y0 = H - 4 * (kh + 6) - 2;
    for (int l = 0; l < 3; l++) {
        int n = 0; while (n < 10 && TEC_L[tec_pag][l][n]) n++;
        int x0 = (W - n * kw) / 2;
        for (int k = 0; k < n; k++)
            tec[ntec++] = (Tecla){TEC_L[tec_pag][l][k], TEC_U[tec_pag][l][k], NULL, {x0 + k * kw + 2, y0 + l * (kh + 6), kw - 4, kh}};
    }
    int y3 = y0 + 2 * (kh + 6), y4 = y0 + 3 * (kh + 6);
    /* 3ª linha: letras centradas; ⇧ e ⌫ ocupam as sobras dos lados, sem encostar nas letras (rodada 6: o ⌫ cobria o "m") */
    int n3 = 0; while (n3 < 10 && TEC_L[tec_pag][2][n3]) n3++;
    int l3a = (W - n3 * kw) / 2, l3b = l3a + n3 * kw, lado = l3a - 4 - 6;
    tec[ntec++] = (Tecla){"⇧", "⇧", "shift", {4, y3, lado, kh}};
    tec[ntec++] = (Tecla){"⌫", "⌫", "apaga", {l3b + 6, y3, W - 4 - (l3b + 6), kh}};
    tec[ntec++] = (Tecla){tec_pag ? "ABC" : "áé 123", tec_pag ? "ABC" : "ÁÉ 123", "pag", {4, y4, 2 * kw - 4, kh}};
    tec[ntec++] = (Tecla){" ", " ", "esp", {4 + 2 * kw, y4, W - 8 - 4 * kw - 4, kh}};
    tec[ntec++] = (Tecla){"OK", "OK", "ok", {W - 4 - 2 * kw + 4, y4, 2 * kw - 4, kh}};
}

static int tec_maiuscula(void)
{
    size_t n = strlen(nome_buf);
    return tec_shift || n == 0 || nome_buf[n - 1] == ' ';   /* maiúscula no começo de cada palavra */
}

static void nome_confirma(int pular);
static void tecla_aperta(Tecla *t)
{
    if (t->id && !strcmp(t->id, "shift")) { tec_shift = !tec_shift; return; }
    if (t->id && !strcmp(t->id, "pag")) { tec_pag = !tec_pag; monta_teclado(); return; }
    if (t->id && !strcmp(t->id, "ok")) { nome_confirma(0); return; }
    if (t->id && !strcmp(t->id, "apaga")) {
        size_t n = strlen(nome_buf);
        while (n && (nome_buf[n - 1] & 0xC0) == 0x80) n--;
        if (n) n--;
        nome_buf[n] = 0; return;
    }
    const char *s = tec_maiuscula() ? t->mai : t->min;
    if (t->id && !strcmp(t->id, "esp") && (!nome_buf[0] || nome_buf[strlen(nome_buf) - 1] == ' ')) return;
    size_t a = strlen(nome_buf), b = strlen(s);
    if (a + b < sizeof nome_buf - 1 && a + b <= 30) { memcpy(nome_buf + a, s, b + 1); tec_shift = 0; }
}

static int teclado_toque(float x0, float y0, float x, float y)
{
    for (int k = 0; k < ntec; k++) {
        SDL_Rect r = tec[k].r;
        int den = x0 >= r.x - 2 && x0 < r.x + r.w + 2 && y0 >= r.y - 3 && y0 < r.y + r.h + 3;
        int fim = x >= r.x - 6 && x < r.x + r.w + 6 && y >= r.y - 6 && y < r.y + r.h + 6;
        if (den && fim) { toca(S_CLIQUE, 40); tecla_aperta(&tec[k]); return 1; }
    }
    return 0;
}

static void nome_comeca(void)
{
    tela_modo = TM_NOME; tela_t0 = SDL_GetTicks();
    snprintf(nome_buf, sizeof nome_buf, "%s", perfil.nome);
    tec_pag = 0; tec_shift = 0; monta_teclado();
    SDL_StartTextInput();
}

static void nome_confirma(int pular)
{
    if (pular) snprintf(nome_buf, sizeof nome_buf, "%s", TR("Jogador"));
    char limpo[RANK_NOME]; ranking_nome_limpo(limpo, nome_buf);
    if (!limpo[0]) { aviso(TR("Digite um nome")); return; }
    snprintf(perfil.nome, sizeof perfil.nome, "%s", limpo);
    if (perfil_grava(&perfil)) aviso(TR("Não consegui gravar o perfil"));
    perfil_ok = 1;
    SDL_StopTextInput();
    if (nome_volta >= 0) { tela_modo = nome_volta; nome_volta = -1; }   /* veio das Opções */
    else if (menu_ativo) inicio_abre();
    else tela_modo = TM_JOGO;
}

static void nome_tecla(const SDL_Event *ev)
{
    if (ev->type == SDL_TEXTINPUT) {
        size_t a = strlen(nome_buf), b = strlen(ev->text.text);
        if (a + b < sizeof nome_buf - 1) memcpy(nome_buf + a, ev->text.text, b + 1);
    } else if (ev->type == SDL_KEYDOWN) {
        SDL_Keycode k = ev->key.keysym.sym;
        if (k == SDLK_BACKSPACE) {   /* apaga a última letra inteira (UTF-8) */
            size_t n = strlen(nome_buf);
            while (n && (nome_buf[n - 1] & 0xC0) == 0x80) n--;
            if (n) n--;
            nome_buf[n] = 0;
        } else if (k == SDLK_RETURN || k == SDLK_KP_ENTER) nome_confirma(0);
    }
}

/* ------------------------------------------------------------------ abertura */
static void abertura_camera(Uint32 t)
{
    float e = suave(t / 5200.0f);
    cam_x = cam_fim_x; cam_y = cam_fim_y - 320 * (1 - e);
}

static void abertura_comeca(void)
{
    ab_rss0 = ab_rss_pico = rss_kb();
    memcpy(&G_salvo, &G, sizeof G);
    G.ia_ligada[0] = G.ia_ligada[1] = 0;
    /* coluna de hoplitas (com dois cavaleiros na frente) cruzando a vila diante do centro */
    float bi = base_ti[JOG_AZUL], bj = base_tj[JOG_AZUL];
    for (int k = 0; k < 10; k++) {
        int fila = k / 2, lado = k % 2;
        float ti = bi - 7 - fila * 1.1f + lado * 0.8f, tj = bj + 5 + fila * 1.1f + lado * 0.8f;
        int tipo = k < 2 ? T_CAVAL : T_INF;
        int e = ent_cria(&G, tipo, JOG_AZUL, (int32_t)(ti * SUB), (int32_t)(tj * SUB));
        if (e < 0) continue;
        Cmd c; memset(&c, 0, sizeof c);
        c.tipo = C_MOVER; c.jog = JOG_AZUL; c.n = 1; c.ids[0] = (int16_t)e;
        c.x = (int32_t)((ti + 15) * SUB); c.y = (int32_t)((tj - 15) * SUB);
        jogo_comando(&G, &c);
    }
    for (int k = 0; k < MAX_ENT; k++) ant_x[k] = -1;
    centra_em(bi + 1.5f, bj - 1.5f);
    cam_fim_x = cam_x; cam_fim_y = cam_y;
    if (fonte_logo && !logo_tex) logo_tex = tex_texto(fonte_logo, "Brisa Impérios", &logo_w, &logo_h);
    if (fonte_g && !sub_tex) sub_tex = tex_texto(fonte_g, TR("Atenienses · Romanos"), &sub_w, &sub_h);
    tela_modo = TM_ABERTURA; tela_t0 = SDL_GetTicks(); ab_pulou = 0;
    abertura_camera(0);
}

static void abertura_fim(int pulou)
{
    ab_durou = (int)(SDL_GetTicks() - tela_t0); ab_pulou = pulou;
    memcpy(&G, &G_salvo, sizeof G);
    for (int k = 0; k < MAX_ENT; k++) ant_x[k] = -1;
    if (logo_tex) { tex_destroi(logo_tex); logo_tex = NULL; }
    if (sub_tex) { tex_destroi(sub_tex); sub_tex = NULL; }
    tela_modo = TM_JOGO;
    centra_em(base_ti[JOG_AZUL] - 1, base_tj[JOG_AZUL] - 2);   /* 22/12: a pedra da base entra na vista inicial */
    if (!perfil_ok && !sem_extras) { tela_volta = TM_INICIO; nome_comeca(); }
    else if (menu_ativo) inicio_abre();
}

static void desenha_abertura(Uint32 agora)
{
    float t = agora - tela_t0, e = suave(t / 5200.0f);
    /* amanhecer sobre a vila: escuro → laranja → luz do dia */
    float hy = (H * 0.62f) * (1 - e) - 70 * e;            /* horizonte: sobe até sair da tela */
    int esc = (int)(160 * (1 - suave(t / 2600.0f)));
    int lar = (int)(85 * (1 - suave(t / 6200.0f)));
    retangulo(0, 0, W, H, (SDL_Color){255, 140, 60, (Uint8)lar});
    retangulo(0, 0, W, H, (SDL_Color){10, 12, 40, (Uint8)esc});
    if (hy > -60) {
        SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_BLEND);
        degrade(-1, hy, (SDL_Color){28, 38, 92, 255}, (SDL_Color){245, 168, 96, 255});
        degrade(hy, hy + 60, (SDL_Color){245, 168, 96, 255}, (SDL_Color){245, 168, 96, 0});
        float sol = hy - 14 - 46 * suave(t / 4200.0f);
        disco(W * 0.68f, sol, 64, (SDL_Color){255, 210, 140, 50});
        disco(W * 0.68f, sol, 26, (SDL_Color){255, 232, 170, 255});
        degrade(hy - 2, hy + 18, (SDL_Color){245, 168, 96, 0}, (SDL_Color){245, 168, 96, 255});   /* sol "atrás" do horizonte */
    }
    /* faixas de cinema */
    retangulo(0, 0, W, 34, (SDL_Color){0, 0, 0, 255});
    retangulo(0, H - 34, W, 34, (SDL_Color){0, 0, 0, 255});
    /* logotipo */
    float a = suave((t - 3300) / 900.0f);
    if (a > 0) {
        float s = 1.22f - 0.22f * a, cy = H * 0.30f;
        tex_desenha(logo_tex, logo_w, logo_h, W / 2 + 3, cy + 3, s, (SDL_Color){0, 0, 0, 255}, (int)(160 * a));
        tex_desenha(logo_tex, logo_w, logo_h, W / 2, cy, s, (SDL_Color){246, 214, 140, 255}, (int)(255 * a));
        float b = suave((t - 4300) / 700.0f);
        tex_desenha(sub_tex, sub_w, sub_h, W / 2 + 1, cy + logo_h / 2 + 22, 1, (SDL_Color){0, 0, 0, 255}, (int)(150 * b));
        tex_desenha(sub_tex, sub_w, sub_h, W / 2, cy + logo_h / 2 + 21, 1, (SDL_Color){250, 238, 210, 255}, (int)(255 * b));
    }
    texto(TR("Toque para pular"), W - 12 - 70, H - 17, 0, (SDL_Color){170, 160, 140, 255}, 1);
    float f = suave((t - (AB_DURA - 600)) / 600.0f);
    if (f > 0) retangulo(0, 0, W, H, (SDL_Color){0, 0, 0, (Uint8)(255 * f)});
}

/* ------------------------------------------------------------------ fim de partida */
static void fim_comeca(void)
{
    fim_vit = G.vencedor == JOG_AZUL;
    fim_tempo = (int)(G.passo / 10);
    fim_pontos = jogo_pontos(&G, JOG_AZUL);
    fim_pos = -1; fim_recorde = 0; fim_gravou = 0; fim_id[0] = 0;
    pausa = 0; menu_ordem = 0; pag_construir = 0; modo_fundar = -1; nsel = 0;
    if (!sem_extras && perfil_ok) {
        Partida p; memset(&p, 0, sizeof p);
        ranking_novo_id(p.id); ranking_data(p.data, time(NULL));
        snprintf(p.nome, sizeof p.nome, "%s", perfil.nome);
        p.civ = G.jog[JOG_AZUL].civ; p.dif = G.ia_nivel[JOG_VERMELHO]; p.vitoria = fim_vit; p.tempo_s = fim_tempo; p.pontos = fim_pontos;
        snprintf(p.aparelho, sizeof p.aparelho, "%s", perfil.aparelho);
        snprintf(p.cenario, sizeof p.cenario, "%s", G.cen.id);   /* F3.4: cada cenário tem a sua classificação */
        char arq[480]; snprintf(arq, sizeof arq, "%s/ranking", ranking_dir());
        nrk = ranking_carrega(arq, rk, RANK_MAX);
        nrk = ranking_insere(rk, nrk, RANK_MAX, &p);
        fim_gravou = ranking_grava(arq, rk, nrk) == 0;
        static int idx[RANK_MAX];   /* posição dentro da categoria (partidas livres ou o mesmo cenário) */
        int ni = p.cenario[0] ? ranking_filtra_cen(rk, nrk, p.cenario, idx, RANK_MAX) : ranking_filtra(rk, nrk, -1, idx, RANK_MAX);
        for (int k = 0; k < ni; k++) if (!strcmp(rk[idx[k]].id, p.id)) fim_pos = k;
        fim_recorde = fim_vit && fim_pos == 0;
        snprintf(fim_id, sizeof fim_id, "%s", p.id);
    }
    if (!sem_extras && menu_ativo) { char a0[600]; salva_arquivo(0, a0, sizeof a0); unlink(a0); }   /* acabou: nada a continuar */
    int lado = fim_vit ? JOG_VERMELHO : JOG_AZUL;   /* a bandeira sobe sobre o centro conquistado (ou o nosso, perdido) */
    centra_em(base_ti[lado], base_tj[lado] + 1);
    tela_modo = TM_FIM; tela_t0 = SDL_GetTicks();
    if (fonte_titulo && !logo_tex) logo_tex = tex_texto(fonte_titulo, TR(fim_vit ? "Vitória!" : "Derrota"), &logo_w, &logo_h);
    toca(fim_vit ? S_ERA : S_ALERTA, 0);
}

static void fim_sai(void)
{
    if (logo_tex) { tex_destroi(logo_tex); logo_tex = NULL; }
    tela_modo = TM_JOGO;
}

/* pulo das unidades do vencedor (desenha) */
static float fim_pulo(const Ent *e, int k, Uint32 agora)
{
    if (tela_modo != TM_FIM || !fim_vit || e->dono != JOG_AZUL || !ent_eh_unidade(e) || e->estado == E_MORTO) return 0;
    float f = (agora + k * 137) / 150.0f;
    return fabsf(sinf(f)) * 7 * zoom;
}

static void bandeira_grande(float sx, float sy, float subida, SDL_Color c, Uint32 agora)
{
    float alt = 92 * escala, larg = 40 * escala, ph = 26 * escala;
    retangulo((int)sx - 1, (int)(sy - alt), 3 * escala, (int)alt, (SDL_Color){70, 52, 34, 255});
    disco(sx + 0.5f, sy - alt, 3.5f * escala, (SDL_Color){230, 200, 110, 255});
    float topo = sy - 12 * escala - (alt - 16 * escala) * subida - ph;
    SDL_Vertex v[14]; int idx[36], n = 0;
    for (int k = 0; k < 7; k++) {   /* pano ondulando: 6 fatias */
        float x = sx + 2 + larg * k / 6.0f, o = sinf(agora / 180.0f - k * 0.9f) * 3 * escala * k / 6.0f;
        SDL_Color cc = c; int l = 18 * (k % 2); cc.r = (Uint8)(c.r * (255 - l) / 255); cc.g = (Uint8)(c.g * (255 - l) / 255); cc.b = (Uint8)(c.b * (255 - l) / 255);
        v[2 * k] = (SDL_Vertex){{x, topo + o}, cc, {0, 0}};
        v[2 * k + 1] = (SDL_Vertex){{x, topo + ph + o}, cc, {0, 0}};
        if (k) { int a = 2 * (k - 1); idx[n++] = a; idx[n++] = a + 2; idx[n++] = a + 1; idx[n++] = a + 1; idx[n++] = a + 2; idx[n++] = a + 3; }
    }
    SDL_RenderGeometry(ren, NULL, v, 14, idx, n);
}

static void desenha_fim(Uint32 agora)
{
    float t = agora - tela_t0;
    int lado = fim_vit ? JOG_VERMELHO : JOG_AZUL, cor = fim_vit ? JOG_AZUL : JOG_VERMELHO;
    if (!fim_vit) retangulo(0, 0, W, H, (SDL_Color){20, 20, 24, (Uint8)(150 * suave(t / 2500.0f))});   /* derrota: escurece */
    float sx, sy; tela_px(base_ti[lado], base_tj[lado], &sx, &sy);
    bandeira_grande(sx, sy, suave((t - 300) / 2400.0f), COR_JOG[cor], agora);
    float a = suave((t - FIM_ANIM) / 500.0f);
    if (a <= 0) {   /* título durante a animação */
        float b = suave((t - 1200) / 700.0f);
        SDL_Color cl = fim_vit ? (SDL_Color){246, 214, 140, 255} : (SDL_Color){200, 200, 200, 255};
        tex_desenha(logo_tex, logo_w, logo_h, W / 2 + 3, 63, 1, (SDL_Color){0, 0, 0, 255}, (int)(150 * b));
        tex_desenha(logo_tex, logo_w, logo_h, W / 2, 60, 1, cl, (int)(255 * b));
        texto(TR("Toque para ver o resultado"), W / 2, H - 20, 0, (SDL_Color){220, 210, 190, 255}, 1);
        return;
    }
    /* painel com as estatísticas */
    int pw = W < 560 ? W - 20 : 540, px = W / 2 - pw / 2, py = 14, ph = H - 28;
    retangulo(0, 0, W, H, (SDL_Color){0, 0, 0, (Uint8)(110 * a)});
    retangulo(px, py, pw, ph, (SDL_Color){28, 24, 19, (Uint8)(235 * a)});
    SDL_SetRenderDrawColor(ren, 190, 160, 100, (Uint8)(255 * a));
    SDL_Rect borda_r = {px, py, pw, ph}; SDL_RenderDrawRect(ren, &borda_r);
    SDL_Color ouro = fim_vit ? (SDL_Color){246, 214, 140, 255} : (SDL_Color){205, 205, 205, 255}, cl = {245, 236, 218, 255}, fr = {200, 188, 165, 255};
    tex_desenha(logo_tex, logo_w, logo_h, W / 2, py + 34, 1, ouro, (int)(255 * a));
    const Jogador *J = &G.jog[JOG_AZUL];
    char s[128]; int y = py + 70, xl = px + 34;
    snprintf(s, sizeof s, TR("Tempo de partida: %02d:%02d"), fim_tempo / 60, fim_tempo % 60); texto(s, xl, y, 1, cl, 0); y += 30;
    texto(TR("Recursos coletados:"), xl, y, 0, fr, 0); y += 22;
    for (int r = 0, x = xl; r < R_N; r++, x += 116) {
        retangulo(x, y + 4, 12, 12, COR_REC[r]);
        snprintf(s, sizeof s, "%d", J->coletado[r] / 10); texto(s, x + 18, y, 1, cl, 0);
    }
    y += 32;
    snprintf(s, sizeof s, TR("Unidades treinadas: %d   ·   perdas: %d"), J->treinou, J->mortes); texto(s, xl, y, 0, cl, 0); y += 24;
    snprintf(s, sizeof s, TR("Inimigos abatidos: %d   ·   prédios construídos: %d"), J->matou, J->construiu); texto(s, xl, y, 0, cl, 0); y += 30;
    snprintf(s, sizeof s, TR("Pontos: %d"), fim_pontos); texto(s, xl, y, 1, ouro, 0);
    if (fim_pos >= 0) {
        if (fim_recorde) snprintf(s, sizeof s, "%s", TR("Novo recorde! 1º lugar no ranking"));
        else snprintf(s, sizeof s, TR("%dº lugar no ranking"), fim_pos + 1);
        texto(s, px + pw - 34 - 230, y + 2, 0, fim_recorde ? (SDL_Color){255, 220, 120, 255} : fr, 0);
    }
    for (int n = 0; n < nbot; n++) desenha_botao(&bot[n]);
}

/* ------------------------------------------------------------------ ranking */
static void ranking_abre(void)
{
    char arq[480]; snprintf(arq, sizeof arq, "%s/ranking", ranking_dir());
    nrk = ranking_carrega(arq, rk, RANK_MAX);
    rk_filtro = -1;
    rk_cen = tela_modo == TM_FIM || tela_modo == TM_JOGO ? cen_indice(G.cen.id) : -1;   /* do fim de um cenário: a classificação dele */
    tela_modo = TM_RANKING; tela_t0 = SDL_GetTicks();
}

static int rk_vis[10], nrk_vis;

static void desenha_ranking(void)
{
    retangulo(0, 0, W, H, (SDL_Color){0, 0, 0, 170});
    int pw = W < 760 ? W - 16 : 744, px = W / 2 - pw / 2;
    retangulo(px, 8, pw, H - 16, (SDL_Color){28, 24, 19, 238});
    SDL_Color ouro = {246, 214, 140, 255}, cl = {245, 236, 218, 255}, fr = {190, 178, 155, 255};
    if (rk_cen >= 0) { char t[96]; snprintf(t, sizeof t, "%s — %s", TR("Ranking"), cen_nome(cens[rk_cen].id)); texto(t, W / 2, 28, 1, ouro, 1); }
    else texto(TR("Ranking"), W / 2, 28, 1, ouro, 1);
    nrk_vis = rk_cen >= 0 ? ranking_filtra_cen(rk, nrk, cens[rk_cen].id, rk_vis, 10) : ranking_filtra(rk, nrk, rk_filtro, rk_vis, 10);
    int c[7] = {px + 16, px + 48, px + 300, px + 392, px + 482, px + 560, px + 650};
    int y = 112;
    if (pw < 700) { c[2] = px + 250; c[3] = px + 330; c[4] = px + 410; c[5] = px + 470; c[6] = px + 540; }
    const char *cab[7] = {"#", TR("Nome"), TR("Civ."), TR("Resultado"), TR("Tempo"), TR("Pontos"), TR("Data")};
    for (int k = 0; k < 7; k++) texto(cab[k], c[k], y, 0, fr, 0);
    y += 24;
    if (!nrk_vis) texto(TR(rk_cen >= 0 ? "Ninguém jogou este cenário ainda." : "Nenhuma partida ainda: vença uma para entrar aqui!"), W / 2, y + 60, 0, cl, 1);
    char s[64];
    for (int n = 0; n < nrk_vis; n++, y += 26) {
        const Partida *p = &rk[rk_vis[n]];
        SDL_Color cc = !strcmp(p->id, fim_id) ? (SDL_Color){255, 222, 130, 255} : cl;
        if (n % 2 == 0) retangulo(px + 8, y - 3, pw - 16, 24, (SDL_Color){255, 255, 255, 14});
        snprintf(s, sizeof s, "%d", n + 1); texto(s, c[0], y, 0, cc, 0);
        texto(p->nome, c[1], y, 0, cc, 0);
        texto(TR(p->civ ? "Roma" : "Atenas"), c[2], y, 0, cc, 0);
        texto(TR(p->vitoria ? "Vitória" : "Derrota"), c[3], y, 0, p->vitoria ? cc : fr, 0);
        snprintf(s, sizeof s, "%02d:%02d", p->tempo_s / 60, p->tempo_s % 60); texto(s, c[4], y, 0, cc, 0);
        snprintf(s, sizeof s, "%d", p->pontos); texto(s, c[5], y, 0, cc, 0);
        if (strlen(p->data) >= 10) { snprintf(s, sizeof s, "%.2s/%.2s", p->data + 8, p->data + 5); texto(s, c[6], y, 0, cc, 0); }
    }
    for (int n = 0; n < nbot; n++) desenha_botao(&bot[n]);
}

static void desenha_nome(Uint32 agora)
{
    retangulo(0, 0, W, H, (SDL_Color){14, 12, 10, 235});
    SDL_Color ouro = {246, 214, 140, 255}, cl = {245, 236, 218, 255};
    texto(TR("Bem-vindo ao Brisa Impérios!"), W / 2, 22, 1, ouro, 1);
    texto(TR("Seu nome no ranking (fica só neste tablet):"), bot[0].r.x - 400 + 4, 46, 0, cl, 0);
    SDL_Rect f = {bot[0].r.x - 400, 66, 392, 52};   /* campo à esquerda do OK, no alto: o teclado ocupa a parte de baixo */
    retangulo(f.x, f.y, f.w, f.h, (SDL_Color){246, 240, 226, 255});
    SDL_SetRenderDrawColor(ren, 190, 160, 100, 255); SDL_RenderDrawRect(ren, &f);
    int w = nome_buf[0] ? texto(nome_buf, f.x + 12, f.y + 15, 1, (SDL_Color){30, 25, 20, 255}, 0) : 0;
    retangulo(f.x + 14 + w, f.y + 12, 2, 28, (SDL_Color){60, 50, 40, 255});   /* cursor fixo: a tela só redesenha com evento */
    for (int n = 0; n < nbot; n++) desenha_botao(&bot[n]);
    if (msg[0] && agora - msg_t < 2500) texto(msg, W / 2, 140, 1, (SDL_Color){255, 200, 120, 255}, 1);
    monta_teclado();
    int mai = tec_maiuscula();
    retangulo(0, tec[0].r.y - 8, W, H - tec[0].r.y + 8, (SDL_Color){24, 21, 17, 255});
    for (int k = 0; k < ntec; k++) {
        Tecla *t = &tec[k];
        int esp = t->id != NULL;
        SDL_Color fundo = esp ? (SDL_Color){58, 52, 42, 255} : (SDL_Color){78, 70, 56, 255};
        if (t->id && !strcmp(t->id, "ok")) fundo = (SDL_Color){70, 96, 52, 255};
        if (t->id && !strcmp(t->id, "shift") && tec_shift) fundo = (SDL_Color){110, 96, 60, 255};
        retangulo(t->r.x, t->r.y, t->r.w, t->r.h, fundo);
        SDL_SetRenderDrawColor(ren, 150, 128, 84, 255); SDL_RenderDrawRect(ren, &t->r);
        const char *rot = t->id && !strcmp(t->id, "esp") ? TR("espaço") : mai ? t->mai : t->min;
        texto(rot, t->r.x + t->r.w / 2, t->r.y + t->r.h / 2, 1, (SDL_Color){250, 242, 225, 255}, 1);
    }
}

/* ------------------------------------------------------------------ tutorial guiado (F3.3) */
/* 5 passos numa partida calma (IA vermelha desligada): selecionar, coletar, construir casa, treinar, zoom.
 * Balão no alto com o passo e "Pular"; seta pulando sobre o alvo; cada passo avança sozinho ao ser cumprido. */
enum { TUT_FORA, TUT_SELECIONA, TUT_COLETA, TUT_CASA, TUT_TREINA, TUT_ZOOM, TUT_FIM };
static int tut_passo; static Uint32 tut_t;
static SDL_Rect tut_pula, tut_balao;
static int tut_treinou0;

static void tutorial_comeca(void)
{
    int civ = civ_jogador, dif = menu_dif;
    novo_jogo(4242);
    G.ia_ligada[JOG_VERMELHO] = 0;   /* ninguém ataca durante o tutorial */
    civ_jogador = civ; menu_dif = dif;
    tela_modo = TM_JOGO; pausa = 0;
    tut_passo = TUT_SELECIONA; tut_t = SDL_GetTicks(); tut_treinou0 = G.jog[JOG_AZUL].treinou;
}

static void tutorial_termina(int pulou)
{
    tut_passo = TUT_FORA;
    perfil.tutorial = 1;
    if (perfil_ok && perfil_grava(&perfil)) aviso(TR("Não consegui gravar o perfil"));
    else if (pulou) aviso(TR("Tutorial pulado: ele fica em Como jogar"));
}

static void tutorial_atualiza(void)
{
    if (!tut_passo || tela_modo != TM_JOGO) return;
    int antes = tut_passo;
    switch (tut_passo) {
    case TUT_SELECIONA:
        for (int n = 0; n < nsel; n++) if (G.e[sel[n]].dono == JOG_AZUL && G.e[sel[n]].tipo == T_ALDEA) tut_passo = TUT_COLETA;
        break;
    case TUT_COLETA:
        for (int n = 0; n < nsel; n++) { Ent *e = &G.e[sel[n]]; if (e->tipo == T_ALDEA && e->ordem == O_COLETAR) tut_passo = TUT_CASA; }
        break;
    case TUT_CASA:
        for (int k = 0; k < G.nent; k++) if (G.e[k].vivo && G.e[k].dono == JOG_AZUL && G.e[k].tipo == T_CASA) tut_passo = TUT_TREINA;
        break;
    case TUT_TREINA:
        for (int k = 0; k < G.nent; k++) { Ent *e = &G.e[k]; if (e->vivo && e->dono == JOG_AZUL && e->tipo == T_CENTRO && e->nfila > 0) tut_passo = TUT_ZOOM; }
        if (G.jog[JOG_AZUL].treinou > tut_treinou0) tut_passo = TUT_ZOOM;
        break;
    case TUT_ZOOM:
        if (zoom == 2) tut_passo = TUT_FIM;
        break;
    case TUT_FIM:
        if (SDL_GetTicks() - tut_t > 6000) tutorial_termina(0);
        break;
    }
    if (tut_passo != antes) {
        tut_t = SDL_GetTicks(); toca(S_PRONTO, 0); est_pedido = 1;
        /* passo 4: tira a seleção (com a aldeã selecionada, tocar no centro seria uma ordem para ela, não seleção) */
        if (tut_passo == TUT_TREINA) { nsel = 0; pag_construir = 0; modo_fundar = -1; }
    }
}

/* alvo da seta, em coordenadas de tela (0 = sem seta) */
static int tutorial_alvo(float *sx, float *sy)
{
    int alvo = NADA;
    switch (tut_passo) {
    case TUT_SELECIONA: case TUT_TREINA: {
        int tipo = tut_passo == TUT_SELECIONA ? T_ALDEA : T_CENTRO;
        if (tut_passo == TUT_TREINA) for (int n = 0; n < nbot; n++) if (bot[n].acao == B_TREINA && bot[n].arg == T_ALDEA) {
            *sx = bot[n].r.x + bot[n].r.w / 2; *sy = bot[n].r.y; return 1; }
        float cx = W / 2, cy = H / 2, md = 1e9f;
        for (int k = 0; k < G.nent; k++) {
            Ent *e = &G.e[k];
            if (!e->vivo || e->dono != JOG_AZUL || e->tipo != tipo) continue;
            float x, y; tela_px(e->x / (float)SUB, e->y / (float)SUB, &x, &y);
            float d = (x - cx) * (x - cx) + (y - cy) * (y - cy);
            if (d < md) { md = d; alvo = k; *sx = x; *sy = y - (tipo == T_CENTRO ? 50 : 26) * escala; }
        }
        return alvo != NADA; }
    case TUT_COLETA: {
        if (!nsel) return 0;
        Ent *a = &G.e[sel[0]]; float md = 1e18f;
        for (int k = 0; k < G.nent; k++) {
            Ent *e = &G.e[k];
            if (!e->vivo || e->tipo != T_ARVORE) continue;
            float d = (float)(e->x - a->x) * (e->x - a->x) + (float)(e->y - a->y) * (e->y - a->y);
            if (d < md) { md = d; alvo = k; }
        }
        if (alvo == NADA) return 0;
        tela_px(G.e[alvo].x / (float)SUB, G.e[alvo].y / (float)SUB, sx, sy); *sy -= 40 * escala;
        return 1; }
    case TUT_CASA:
        for (int n = 0; n < nbot; n++)
            if ((!pag_construir && modo_fundar < 0 && bot[n].acao == B_CONSTRUIR) || (pag_construir && modo_fundar < 0 && bot[n].acao == B_FUNDA && bot[n].arg == T_CASA) ||
                (modo_fundar >= 0 && bot[n].acao == B_FUND_OK)) {
                *sx = bot[n].r.x + bot[n].r.w / 2; *sy = bot[n].r.y; return 1; }
        return 0;
    }
    return 0;
}

static void desenha_tutorial(Uint32 agora)
{
    if (!tut_passo || tela_modo != TM_JOGO || pausa) return;
    static const char *TXT[TUT_FIM + 1] = {NULL,
        "1/5  Toque numa aldeã para selecioná-la.",
        "2/5  Agora toque numa árvore: a aldeã vai cortar madeira.",
        "3/5  Construir → Casa; arraste a casa para um lugar verde e toque em ✓ Confirmar.",
        "4/5  Toque no centro da vila e depois em Aldeã.",
        "5/5  Arraste um dedo para mover o mapa; afaste dois dedos para aproximar.",
        "Muito bem! Desmarcar (na barra) limpa a seleção. Agora é com você!"};
    int bw = mini.x - 24 > 360 ? mini.x - 24 : W - 32;   /* não cobre o minimapa */
    tut_balao = (SDL_Rect){16, TOPO + 8, bw, 46};
    retangulo(tut_balao.x, tut_balao.y, tut_balao.w, tut_balao.h, (SDL_Color){24, 21, 17, 225});
    SDL_SetRenderDrawColor(ren, 220, 180, 90, 255); SDL_RenderDrawRect(ren, &tut_balao);
    texto(TR(TXT[tut_passo]), tut_balao.x + 14, tut_balao.y + 14, 0, (SDL_Color){250, 240, 220, 255}, 0);
    tut_pula = (SDL_Rect){tut_balao.x + tut_balao.w - 96, tut_balao.y + 4, 88, 38};
    if (tut_passo != TUT_FIM) {
        retangulo(tut_pula.x, tut_pula.y, tut_pula.w, tut_pula.h, (SDL_Color){70, 62, 48, 240});
        SDL_SetRenderDrawColor(ren, 190, 160, 100, 255); SDL_RenderDrawRect(ren, &tut_pula);
        texto(TR("Pular"), tut_pula.x + tut_pula.w / 2, tut_pula.y + tut_pula.h / 2, 0, (SDL_Color){250, 240, 220, 255}, 1);
    }
    float sx, sy;
    if (tutorial_alvo(&sx, &sy)) {   /* seta para baixo, pulando */
        float p = 6 * sinf(agora / 150.0f);
        SDL_Vertex v[3] = {{{sx, sy + p}, {255, 210, 80, 255}, {0, 0}}, {{sx - 14, sy - 22 + p}, {255, 210, 80, 255}, {0, 0}},
                           {{sx + 14, sy - 22 + p}, {255, 210, 80, 255}, {0, 0}}};
        SDL_RenderGeometry(ren, NULL, v, 3, NULL, 0);
    }
}

/* toque no balão: "Pular" encerra; o resto do balão não passa para o jogo */
static int tutorial_toque(float x0, float y0, float x, float y)
{
    if (!tut_passo || pausa) return 0;
    SDL_Rect r = tut_pula;
    if (tut_passo != TUT_FIM && x0 >= r.x - 6 && x0 < r.x + r.w + 6 && y0 >= r.y - 6 && y0 < r.y + r.h + 6 && x >= r.x - 10 && x < r.x + r.w + 10) {
        tutorial_termina(1); return 1;
    }
    r = tut_balao;
    return x0 >= r.x && x0 < r.x + r.w && y0 >= r.y && y0 < r.y + r.h;
}

/* ------------------------------------------------------------------ menu principal e vagas (Fase 3: F3.7 e F3.2) */
static const char *NOME_DIF[NIVEL_N] = {"Fácil", "Normal", "Difícil"};

/* autossalvamento (vaga 0): ao pausar, ao ir para o menu e ao sair; só partida em andamento e de verdade */
static int autossalva(void)
{
    if (sem_extras || !menu_ativo || tela_modo != TM_JOGO || G.vencedor != -1 || teste_vitoria >= 0 || teste_derrota >= 0) return -1;
    SalvaInfo si; memset(&si, 0, sizeof si);
    snprintf(si.nome, sizeof si.nome, "%s", perfil.nome);
    ranking_data(si.data, time(NULL));
    si.civ = G.jog[JOG_AZUL].civ; si.dif = G.ia_nivel[JOG_VERMELHO]; si.passo = G.passo; si.era = G.jog[JOG_AZUL].era; si.pop = G.jog[JOG_AZUL].pop;
    snprintf(si.cen, sizeof si.cen, "%s", G.cen.id);
    char arq[600]; salva_arquivo(0, arq, sizeof arq);
    int r = salva_grava(arq, &G, &si);
    vagas_le();   /* a lista de vagas (e o estado dos testes) mostra o autossalvamento na hora */
    return r;
}

static void vagas_le(void)
{
    char arq[600];
    for (int k = 0; k <= SALVA_MAX_VAGAS; k++) {
        vok[k] = 0;
        if (k > perfil.vagas) continue;
        salva_arquivo(k, arq, sizeof arq);
        vok[k] = salva_info(arq, &vinfo[k]) == SALVA_OK;
    }
}

static void inicio_abre(void)
{
    pausa = 0; menu_ordem = 0; nsel = 0; modo_fundar = -1; pag_construir = 0;
    vagas_le();
    tela_modo = TM_INICIO; tela_volta = TM_INICIO; tela_t0 = SDL_GetTicks();
    if (!menu_tit && fonte_logo) menu_tit = tex_texto(fonte_logo, "Brisa Impérios", &menu_tit_w, &menu_tit_h);
}

static void vagas_abre(int salvar)
{
    vagas_salvar = salvar; vagas_le();
    tela_volta = tela_modo == TM_INICIO ? TM_INICIO : TM_JOGO;
    tela_modo = TM_VAGAS; tela_t0 = SDL_GetTicks();
}

static void tela_voltar(void)
{
    if (tela_volta == TM_INICIO && menu_ativo) { inicio_abre(); return; }
    tela_modo = TM_JOGO; pausa = G.vencedor == -1;
}

/* carrega a vaga k e entra na partida (pausada no ponto salvo: o jogador toca "Continuar") */
static void vaga_carrega(int k)
{
    char arq[600]; salva_arquivo(k, arq, sizeof arq);
    static Jogo novo; SalvaInfo si;
    int r = salva_carrega(arq, &novo, &si);
    if (r) { char m[96]; snprintf(m, sizeof m, "%s: %s", TR("Não consegui carregar"), TR(salva_erro(r))); aviso(m); return; }
    memcpy(&G, &novo, sizeof G);
    civ_jogador = G.jog[JOG_AZUL].civ; menu_dif = G.ia_nivel[JOG_VERMELHO];
    prepara_partida();
    tela_modo = TM_JOGO; pausa = 0;
    aviso(TR("Partida carregada"));
}

static void vaga_toca(int k)
{
    if (!vagas_salvar) { if (vok[k]) vaga_carrega(k); else aviso(TR("Vaga vazia")); return; }
    SalvaInfo si; memset(&si, 0, sizeof si);
    snprintf(si.nome, sizeof si.nome, "%s", perfil.nome);
    ranking_data(si.data, time(NULL));
    si.civ = G.jog[JOG_AZUL].civ; si.dif = G.ia_nivel[JOG_VERMELHO]; si.passo = G.passo; si.era = G.jog[JOG_AZUL].era; si.pop = G.jog[JOG_AZUL].pop;
    snprintf(si.cen, sizeof si.cen, "%s", G.cen.id);
    char arq[600]; salva_arquivo(k, arq, sizeof arq);
    int r = salva_grava(arq, &G, &si);
    char m[96]; snprintf(m, sizeof m, r ? "%s" : "%s %d", TR(r ? "Não consegui salvar" : "Salvo na vaga"), k);
    aviso(m);
    vagas_le();
    if (!r) tela_voltar();
}

static void vaga_rotulo(int k, char *s, int cap)
{
    if (!vok[k]) { snprintf(s, cap, "%s %d: %s", TR("Vaga"), k, TR("vazia")); return; }
    const SalvaInfo *v = &vinfo[k];
    int t = (int)(v->passo / 10);
    char d[8] = ""; if (strlen(v->data) >= 16) snprintf(d, sizeof d, "%.2s/%.2s", v->data + 8, v->data + 5);
    char pre[32];
    if (k) snprintf(pre, sizeof pre, "%s %d", TR("Vaga"), k); else snprintf(pre, sizeof pre, "%s", TR("Automático"));
    if (v->cen[0]) snprintf(s, cap, "%s · %.40s · %02d:%02d · %s", pre, cen_nome(v->cen), t / 60, t % 60, d);
    else snprintf(s, cap, "%s · %s · %s · %02d:%02d · %s", pre, TR(v->civ ? "Romanos" : "Atenienses"),
                  TR(NOME_DIF[v->dif >= 0 && v->dif < NIVEL_N ? v->dif : 1]), t / 60, t % 60, d);
}

static void desenha_menu(Uint32 agora)
{
    retangulo(0, 0, W, H, (SDL_Color){10, 9, 7, 185});
    SDL_Color ouro = {246, 214, 140, 255}, cl = {245, 236, 218, 255}, fr = {190, 178, 155, 255};
    int y = 34;
    switch (tela_modo) {
    case TM_INICIO:
        if (menu_tit) tex_desenha(menu_tit, menu_tit_w, menu_tit_h, W / 2, 58, 1, ouro, 255);
        else texto("Brisa Impérios", W / 2, 58, 1, ouro, 1);
        if (perfil.nome[0]) { char s[96]; snprintf(s, sizeof s, "%s, %s", TR("Olá"), perfil.nome); texto(s, W / 2, 102, 0, fr, 1); }
        break;
    case TM_NOVA: {
        texto(TR("Nova partida"), W / 2, y, 1, ouro, 1);
        texto(TR("Civilização"), W / 2, 74, 0, fr, 1);
        texto(TR("Dificuldade do computador"), W / 2, 174, 0, fr, 1);
        static const char *DESC[NIVEL_N] = {"Ataca tarde e pouco: bom para aprender.", "Equilibrado: expande e ataca em ondas.",
                                            "Rápido e agressivo, com economia forte."};
        texto(TR(DESC[menu_dif]), W / 2, 276, 0, cl, 1);
        break; }
    case TM_VAGAS:
        texto(TR(vagas_salvar ? "Salvar partida" : "Carregar partida"), W / 2, y, 1, ouro, 1);
        break;
    case TM_CEN:
        texto(TR("Cenários"), W / 2, y, 1, ouro, 1);
        if (ncens) {
            const CenarioDef *d = &cens[cen_esc];
            int largo = W > H, x0 = largo ? 300 : 24, larg = W - x0 - 24, yy = largo ? 78 : 96 + ncens * 66;
            texto(cen_nome(d->id), x0, yy, 1, ouro, 0);
            yy = paragrafo(cen_objetivo(cen_esc), x0, yy + 40, larg, cl);
            char s[120];
            snprintf(s, sizeof s, "%s · %s %s", TR(d->civ ? "Romanos" : "Atenienses"), TR("computador"), TR(NOME_DIF[d->nivel]));
            texto(s, x0, yy + 14, 0, fr, 0);
            int rk_n = 0; Partida melhor; memset(&melhor, 0, sizeof melhor);
            for (int k = 0; k < nrk; k++) if (!strcmp(rk[k].cenario, d->id) && rk[k].vitoria && (!rk_n++ || rk[k].pontos > melhor.pontos)) melhor = rk[k];
            if (rk_n) { snprintf(s, sizeof s, "%s: %s, %d %s", TR("Recorde"), melhor.nome, melhor.pontos, TR("pontos")); texto(s, x0, yy + 42, 0, fr, 0); }
        }
        break;
    case TM_OPCOES:
        texto(TR("Opções"), W / 2, y, 1, ouro, 1);
        break;
    case TM_CREDITOS: {
        texto(TR("Créditos"), W / 2, y, 1, ouro, 1);
        static const char *L[] = {
            "Brisa Impérios — parte do Brisa OS. Código: GPL-3.0 ou posterior.",
            "Arte e sons: 0 A.D. © Wildfire Games — CC BY-SA 3.0",
            "(modelos renderizados em 2D para o tablet; lista de artistas em CREDITOS.md)",
            "Fonte do título: Cinzel, de Natanael Gama — SIL Open Font License 1.1",
            "Textos: DejaVu Sans. Bibliotecas: SDL2, SDL2_image, SDL2_ttf, SDL2_mixer (zlib).",
            "Obrigado a todos que fazem software livre!", NULL};
        for (int k = 0; L[k]; k++) texto(TR(L[k]), W / 2, 90 + k * 34, 0, k == 5 ? ouro : cl, 1);
        break; }
    case TM_AJUDA: {
        texto(TR("Como jogar"), W / 2, y, 1, ouro, 1);
        static const char *L[][2] = {
            {"Tocar", "seleciona; com seleção, toque curto no destino, recurso ou inimigo"},
            {"Arrastar 1 dedo", "move o mapa (mesmo com unidades selecionadas)"},
            {"Segurar e arrastar", "caixa: seleciona as unidades dentro dela"},
            {"Dois toques", "seleciona as unidades do mesmo tipo que estão na tela"},
            {"Pinça", "aproxima e afasta, acompanhando os dedos"},
            {"Segurar 0,5 s", "menu de ordens: Atacar aqui, Parar, Trabalhar"},
            {"Desmarcar", "botão na barra: limpa a seleção"},
            {"Construir", "arraste o prédio até ficar verde; ↻ espelha, ✓ confirma, ✕ cancela"},
            {"Minimapa", "toque nele para levar a câmera"},
            {"Menu", "pausa, salva, opções; a partida se salva sozinha ao pausar e ao sair"},
            {NULL, NULL}};
        for (int k = 0; L[k][0]; k++) {
            texto(TR(L[k][0]), 40, 66 + k * 31, 1, ouro, 0);
            texto(TR(L[k][1]), 236, 70 + k * 31, 0, cl, 0);
        }
        break; }
    default: break;
    }
    for (int n = 0; n < nbot; n++) desenha_botao(&bot[n]);
    if (msg[0] && agora - msg_t < 2500) texto(msg, W / 2, H - 100, 1, (SDL_Color){255, 200, 120, 255}, 1);
}

/* grade de botões centrada: n botões, c colunas, largura bw, altura bh, a partir de y0 */
static void grade(int primeiro, int c, int bw, int bh, int y0)
{
    int n = nbot - primeiro, por = (n + c - 1) / c;
    for (int k = 0; k < n; k++) {
        int col = k / por, lin = k % por;
        bot[primeiro + k].r = (SDL_Rect){W / 2 - (c * bw + (c - 1) * 16) / 2 + col * (bw + 16), y0 + lin * (bh + 10), bw, bh};
    }
}

static void monta_botoes_menu(void)
{
    Botao *b; char s[96];
    int largo = W > H;
    switch (tela_modo) {
    case TM_INICIO: {
        int p = nbot;
        BOT(B_INI_CONT, TR("Continuar"), 0); b->ativo = vok[0];
        if (vok[0]) { int t = (int)(vinfo[0].passo / 10); snprintf(b->sub, sizeof b->sub, "%.30s · %02d:%02d", vinfo[0].cen[0] ? cen_nome(vinfo[0].cen) : TR(vinfo[0].civ ? "Romanos" : "Atenienses"), t / 60, t % 60); }
        BOT(B_INI_NOVA, TR("Nova partida"), 0);
        if (ncens) BOT(B_INI_CEN, TR("Cenários"), 0);
        int tem = 0; for (int k = 1; k <= perfil.vagas; k++) tem |= vok[k];
        BOT(B_INI_CARREGAR, TR("Carregar"), 0); b->ativo = tem || vok[0];
        BOT(B_RANKING, TR("Ranking"), 0);
        BOT(B_INI_AJUDA, TR("Como jogar"), 0);
        if (!perfil.tutorial) snprintf(b->sub, sizeof b->sub, "%s", TR("comece por aqui"));
        BOT(B_INI_OPCOES, TR("Opções"), 0);
        BOT(B_INI_CREDITOS, TR("Créditos"), 0);
        BOT(B_SAIR, TR("Sair"), 0);
        grade(p, largo ? 2 : 1, largo ? 300 : 320, 56, largo ? 128 : 150);
        break; }
    case TM_CEN: {
        int p = nbot;
        for (int k = 0; k < ncens; k++) {
            BOT(B_CEN, cen_nome(cens[k].id), k); if (k == cen_esc) b->ativo = 2;
            static const char *TIPO_ROT[CEN_N] = {"", "Defender", "Destruir", "Era II"};
            snprintf(b->sub, sizeof b->sub, "%s · %d min", TR(TIPO_ROT[cens[k].tipo]), cens[k].prazo_s / 60);
        }
        if (largo) for (int k = 0; k < nbot - p; k++) bot[p + k].r = (SDL_Rect){24, 78 + k * 70, 256, 60};
        else grade(p, 1, W - 48, 56, 84);
        BOT(B_CEN_COMECAR, TR("Começar"), 0); b->r = (SDL_Rect){W / 2 + 8, H - 80, 228, 60}; b->ativo = ncens > 0;
        BOT(B_VOLTA_TELA, TR("Voltar"), 0); b->r = (SDL_Rect){W / 2 - 236, H - 80, 228, 60};
        break; }
    case TM_NOVA: {
        for (int c = 0; c < CIV_N; c++) {
            BOT(B_ESC_CIV, TR(c ? "Romanos" : "Atenienses"), c);
            b->r = (SDL_Rect){W / 2 - 236 + c * 244, 92, 228, 60}; if (civ_jogador == c) b->ativo = 2;
        }
        for (int d = 0; d < NIVEL_N; d++) {
            BOT(B_ESC_DIF, TR(NOME_DIF[d]), d);
            b->r = (SDL_Rect){W / 2 - 240 + d * 164, 194, 152, 60}; if (menu_dif == d) b->ativo = 2;
        }
        BOT(B_COMECAR, TR("Começar"), 0); b->r = (SDL_Rect){W / 2 + 8, H - 88, 228, 60};
        BOT(B_VOLTA_TELA, TR("Voltar"), 0); b->r = (SDL_Rect){W / 2 - 236, H - 88, 228, 60};
        break; }
    case TM_VAGAS: {
        int p = nbot;
        for (int k = vagas_salvar ? 1 : 0; k <= perfil.vagas; k++) {
            vaga_rotulo(k, s, sizeof s); BOT(B_VAGA, s, k);
            if (!vagas_salvar && !vok[k]) b->ativo = 0;
        }
        int n = nbot - p, c = largo && n > 5 ? 2 : 1;
        grade(p, c, c == 2 ? 372 : (W - 64 < 640 ? W - 64 : 640), n > 8 ? 40 : 46, 64);
        BOT(B_VOLTA_TELA, TR("Voltar"), 0); b->r = (SDL_Rect){W / 2 - 114, H - 72, 228, 56};
        break; }
    case TM_OPCOES: {
        int p = nbot;
        if (som_ok) BOT(B_SOM, TR(som_ligado ? "Som: ligado" : "Som: desligado"), 0);
        BOT(B_IDIOMA, !strcmp(idioma_atual(), "en") ? "Language: English" : "Idioma: Português", 0);
        BOT(B_ABERTURA, TR(perfil.abertura ? "Abertura: ligada" : "Abertura: desligada"), 0);
        snprintf(s, sizeof s, "%.12s: %.30s", TR("Nome"), perfil.nome[0] ? perfil.nome : "—"); BOT(B_NOME, s, 0);
        snprintf(s, sizeof s, "%s: %d", TR("Vagas de salvamento"), perfil.vagas); BOT(B_VAGAS_N, s, 0);
        grade(p, largo ? 2 : 1, largo ? 320 : 320, 56, 80);
        BOT(B_VOLTA_TELA, TR("Voltar"), 0); b->r = (SDL_Rect){W / 2 - 114, H - 76, 228, 56};
        break; }
    case TM_CREDITOS:
        BOT(B_VOLTA_TELA, TR("Voltar"), 0); b->r = (SDL_Rect){W / 2 - 114, H - 76, 228, 56};
        break;
    case TM_AJUDA:
        BOT(B_TUTORIAL, TR("Tutorial"), 0); b->r = (SDL_Rect){W / 2 + 8, H - 76, 228, 56};
        BOT(B_VOLTA_TELA, TR("Voltar"), 0); b->r = (SDL_Rect){W / 2 - 236, H - 76, 228, 56};
        break;
    default: break;
    }
}

/* ações dos botões do menu (chamada pelo botao() do tela.c); devolve 1 se tratou */
static int botao_menu(Botao *b)
{
    switch (b->acao) {
    case B_INI_CONT: vaga_carrega(0); return 1;
    case B_INI_NOVA: tela_modo = TM_NOVA; return 1;
    case B_INI_CEN: {   /* o ranking alimenta o "Recorde" de cada cenário */
        char arq[480]; snprintf(arq, sizeof arq, "%s/ranking", ranking_dir()); nrk = ranking_carrega(arq, rk, RANK_MAX);
        if (cen_esc >= ncens) cen_esc = 0;
        tela_modo = TM_CEN; return 1; }
    case B_CEN: cen_esc = b->arg; return 1;
    case B_CEN_COMECAR: if (cen_esc < ncens) cenario_comeca(cen_esc); return 1;
    case B_INI_CARREGAR: vagas_abre(0); return 1;
    case B_INI_OPCOES: tela_volta = tela_modo == TM_INICIO ? TM_INICIO : TM_JOGO; tela_modo = TM_OPCOES; return 1;
    case B_INI_CREDITOS: tela_modo = TM_CREDITOS; return 1;
    case B_INI_AJUDA: tela_volta = tela_modo == TM_INICIO ? TM_INICIO : TM_JOGO; tela_modo = TM_AJUDA; return 1;
    case B_VOLTA_TELA: if (tela_modo == TM_NOVA || tela_modo == TM_CREDITOS || tela_modo == TM_CEN) inicio_abre(); else tela_voltar(); return 1;
    case B_ESC_CIV: civ_jogador = b->arg; return 1;
    case B_ESC_DIF: menu_dif = b->arg; return 1;
    case B_COMECAR: novo_jogo(SDL_GetTicks()); tela_modo = TM_JOGO; return 1;
    case B_VAGA: vaga_toca(b->arg); return 1;
    case B_SALVAR: vagas_abre(1); return 1;
    case B_MENU_PRINC: autossalva(); inicio_abre(); return 1;
    case B_IDIOMA:
        idioma_define(!strcmp(idioma_atual(), "en") ? "pt" : "en");
        snprintf(perfil.idioma, sizeof perfil.idioma, "%s", idioma_atual());
        if (perfil_grava(&perfil)) aviso(TR("Não consegui gravar o perfil"));
        return 1;
    case B_VAGAS_N:
        perfil.vagas = perfil.vagas >= SALVA_MAX_VAGAS ? 1 : perfil.vagas + 1;
        if (perfil_grava(&perfil)) aviso(TR("Não consegui gravar o perfil"));
        vagas_le(); return 1;
    case B_TUTORIAL: tutorial_comeca(); return 1;
    }
    return 0;
}

/* botões das telas extras (monta_botoes) */
static void monta_botoes_tela(void)
{
    Botao *b;
    switch (tela_modo) {
    case TM_NOME:
        BOT(B_NOME_OK, TR("OK"), 0); b->r = (SDL_Rect){W / 2 + 120, 66, 84, 52};
        BOT(B_NOME_PULA, TR("Pular"), 0); b->r = (SDL_Rect){W / 2 + 212, 66, 96, 52};
        break;
    case TM_RANKING: {
        static const int F[3] = {-1, CIV_ATENAS, CIV_ROMA};
        static const char *R[3] = {"Todas", "Atenienses", "Romanos"};
        int nb = ncens ? 4 : 3, bw = ncens ? 146 : 152, x0 = W / 2 - (nb * bw + (nb - 1) * 10) / 2;
        for (int k = 0; k < 3; k++) { BOT(B_FILTRO, TR(R[k]), F[k]); b->r = (SDL_Rect){x0 + k * (bw + 10), 50, bw, 50}; if (rk_cen < 0 && rk_filtro == F[k]) b->ativo = 2; }
        if (ncens) {   /* cada toque passa para o próximo cenário */
            BOT(B_RK_CEN, rk_cen >= 0 ? cen_nome(cens[rk_cen].id) : TR("Cenários"), 0); b->r = (SDL_Rect){x0 + 3 * (bw + 10), 50, bw, 50};
            if (rk_cen >= 0) { b->ativo = 2; snprintf(b->sub, sizeof b->sub, "%d/%d", rk_cen + 1, ncens); }
        }
        BOT(B_RK_VOLTA, TR("Voltar"), 0); b->r = (SDL_Rect){W / 2 - 110, H - 72, 220, 56};
        break; }
    case TM_INICIO: case TM_NOVA: case TM_VAGAS: case TM_OPCOES: case TM_CREDITOS: case TM_AJUDA: case TM_CEN:
        monta_botoes_menu();
        break;
    case TM_FIM:
        if (SDL_GetTicks() - tela_t0 < FIM_ANIM) break;
        BOT(B_NOVO, TR("Jogar de novo"), 0); b->r = (SDL_Rect){W / 2 - 236, H - 92, 228, 60};
        BOT(B_FIM_MENU, TR("Menu"), 0); b->r = (SDL_Rect){W / 2 + 8, H - 92, 228, 60};
        break;
    }
}

/* toque nas telas extras: devolve 1 se consumiu */
static int toque_tela(float x0, float y0, float x, float y)
{
    if (tela_modo == TM_NOME && teclado_toque(x0, y0, x, y)) return 1;
    if (tela_modo == TM_ABERTURA) { abertura_fim(1); return 1; }
    if (tela_modo == TM_FIM && SDL_GetTicks() - tela_t0 < FIM_ANIM) { tela_t0 = SDL_GetTicks() - FIM_ANIM; return 1; }
    return 0;
}

/* estado para os testes */
static void estado_telas(FILE *f)
{
    static const char *NOME[TM_N] = {"jogo", "abertura", "nome", "ranking", "fim", "inicio", "nova", "vagas", "opcoes", "creditos", "ajuda", "cenarios"};
    fprintf(f, "tela %s %u\nabertura %d %d %ld %ld %d\nperfil %d %d %s\ncampo %s\n", NOME[tela_modo], SDL_GetTicks() - tela_t0, ab_durou, ab_pulou, ab_rss0, ab_rss_pico, logo_tex ? logo_w * logo_h * 4 / 1024 : 0,
            perfil_ok, perfil.abertura, perfil.nome, nome_buf);
    fprintf(f, "fim %d %d %d %d %d %d\n", fim_vit, fim_pontos, fim_pos, fim_recorde, fim_gravou, fim_tempo);
    fprintf(f, "tutorial %d %d\n", tut_passo, perfil.tutorial);
    fprintf(f, "cenarios %d %d\n", ncens, cen_esc);
    for (int k = 0; k < ncens; k++) fprintf(f, "cen %d %s %s %d\n", k, cens[k].id, cenario_tipo_nome(cens[k].tipo), cens[k].prazo_s);
    {   int a = G.cen.alvo, vivo = a >= 0 && a < G.nent && G.e[a].vivo && G.e[a].tipo == G.cen.alvo_tipo;
        fprintf(f, "cenario %s %s %d %d %d %d\n", G.cen.id[0] ? G.cen.id : "-", cenario_tipo_nome(G.cen.tipo), cenario_restante_s(&G), vivo, G.cen.ondas, rk_cen); }
    if (tut_passo && tela_modo == TM_JOGO) { float x, y; if (tutorial_alvo(&x, &y)) fprintf(f, "tut_alvo %d %d\n", (int)x, (int)y); fprintf(f, "tut_pula %d %d\n", tut_pula.x + tut_pula.w / 2, tut_pula.y + tut_pula.h / 2); }
    fprintf(f, "menu_dif %d %d %d\nvagas %d %d\n", menu_dif, civ_jogador, G.ia_nivel[JOG_VERMELHO], perfil.vagas, vagas_salvar);
    for (int k = 0; k <= perfil.vagas && k <= SALVA_MAX_VAGAS; k++) fprintf(f, "vaga %d %d %u %d %d %s\n", k, vok[k], vok[k] ? vinfo[k].passo : 0, vok[k] ? vinfo[k].civ : -1, vok[k] ? vinfo[k].dif : -1, vok[k] && vinfo[k].cen[0] ? vinfo[k].cen : "-");
    if (tela_modo == TM_NOME)
        for (int k = 0; k < ntec; k++) fprintf(f, "tecla %s %d %d\n", tec[k].id ? tec[k].id : tec[k].min, tec[k].r.x + tec[k].r.w / 2, tec[k].r.y + tec[k].r.h / 2);
    if (tela_modo == TM_RANKING) {
        fprintf(f, "rank %d %d %d %s\n", nrk, rk_filtro, nrk_vis, rk_cen >= 0 ? cens[rk_cen].id : "-");
        for (int n = 0; n < nrk_vis; n++) {
            const Partida *p = &rk[rk_vis[n]];
            fprintf(f, "rankl %d %d %d %d %d %s\n", n + 1, p->civ, p->vitoria, p->pontos, p->tempo_s, p->nome);
        }
    }
}

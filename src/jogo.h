/* Brisa Impérios — Fase 2 "jogo mínimo" (20/12/2026). GPL-3.0-ou-posterior.
 * jogo.h: estado da partida e a simulação determinística (só inteiros, 10 passos por segundo).
 * A simulação não conhece SDL: o teste automático (teste.c) roda sem tela, no notebook e no tablet.
 * Fase 2: 4 recursos, 2 eras, 6 unidades, 8 prédios, 2 civilizações (Atenienses e Romanos). */
#ifndef JOGO_H
#define JOGO_H
#include <stdint.h>

#define MAPA      64            /* mapa quadrado MAPA × MAPA ladrilhos */
#define SUB       256           /* posição em 1/256 de ladrilho */
#define PASSO_MS  100           /* 10 passos por segundo */
#define MAX_ENT   900
#define MAX_CAM   96            /* pontos de caminho por unidade */
#define ORC_NOS   6000          /* nós de A* por passo; passou disso, a busca fica para o passo seguinte */
#define MAX_JOG   2
#define MAX_FILA  5
#define NADA      (-1)

enum { TER_GRAMA, TER_GRAMA2, TER_TERRA, TER_AREIA, TER_AGUA, TER_FLORESTA, TER_N };
enum {  /* unidades */ T_ALDEA, T_INF, T_ESCAR, T_QUARTA, T_CAVAL, T_ARIETE,
        /* prédios */  T_CENTRO, T_CASA, T_ARMAZEM, T_CELEIRO, T_FAZENDA, T_QUARTEL, T_TORRE, T_TEMPLO,
        /* recursos */ T_ARVORE, T_ARBUSTO, T_PEDRA, T_METAL, T_N };
#define T_UNID_N   6
#define T_PRED_0   T_CENTRO
#define T_PRED_N   T_TEMPLO
enum { E_PARADO, E_ANDANDO, E_COLETANDO, E_LEVANDO, E_CONSTRUINDO, E_ATACANDO, E_MORTO };
enum { R_MADEIRA, R_COMIDA, R_PEDRA, R_METAL, R_N };
enum { O_NADA, O_MOVER, O_COLETAR, O_CONSTRUIR, O_ATACAR, O_LEVAR, O_AMOVER };   /* ordem de longo prazo */
enum { C_MOVER, C_ALVO, C_FUNDA, C_TREINA, C_PARA, C_ERA, C_AMOVER, C_TRABALHO, C_RECUA };
enum { CIV_ATENAS, CIV_ROMA, CIV_N };
enum { DANO_CORTE, DANO_LANCA, DANO_DISTANCIA, DANO_CERCO };   /* tipo de ataque (multiplicadores em sim.c) */

#define JOG_AZUL      0
#define JOG_VERMELHO  1
#define DONO_NATUREZA 255
#define ERA_MAX       2

typedef struct {
    const char *nome;
    int hp, tam;              /* tam: lado em ladrilhos (prédios/recursos), 0 = unidade */
    int vel;                  /* 1/256 ladrilho por passo */
    int ataque, recarga, alcance, dano;   /* dano por golpe, passos entre golpes, alcance (1/256), tipo de dano */
    int custo[R_N], tempo;    /* custo em unidades; tempo de treino/obra em passos */
    int pop, casa_pop;        /* ocupa / fornece população */
    int recurso, rtipo;       /* quantidade inicial (décimos) e tipo (recursos) */
    int visao;                /* ladrilhos */
    int era;                  /* era mínima */
    int produz;               /* prédio onde se treina (unidades) */
    int deposito;             /* prédios: máscara de recursos aceitos (1 << R_x) */
} TipoInfo;
extern const TipoInfo TIPOS_CIV[CIV_N][T_N];
extern const char *NOME_CIV[CIV_N];

typedef struct {
    uint8_t vivo, tipo, dono, estado;
    int32_t x, y;             /* centro, em 1/256 de ladrilho */
    int16_t hp, dir;          /* dir 0..7 (índice da folha de sprites) */
    int16_t alvo;             /* entidade alvo da ordem */
    uint8_t ordem, carga_tipo;
    int16_t carga;            /* em décimos de unidade */
    int16_t recurso;          /* recursos: quanto resta (décimos); fazenda: infinita */
    int16_t obra;             /* prédios: passos de obra feitos; >= tempo = pronto */
    int16_t recarga;          /* passos até o próximo golpe */
    int16_t fila[MAX_FILA], nfila, prog;   /* prédios: fila de treino (T_ERA_FILA = avanço de era) */
    int32_t tx, ty;           /* destino atual (1/256) */
    int32_t dx_, dy_;         /* destino final do ataque em movimento (O_AMOVER) */
    uint16_t cam[MAX_CAM];    /* caminho: índices de ladrilho, do fim para o começo */
    int16_t ncam;
    int16_t repath;
    uint32_t t_estado;        /* passo em que o estado atual começou (animação) */
    uint32_t t_morte;
    int16_t ultimo_rec;       /* último recurso coletado (para voltar a ele) */
    int16_t ultimo_alvo_x, ultimo_alvo_y;   /* para o desenho do projétil (ladrilho × 16) */
    int16_t dano_rec;         /* dano recebido neste passo (resolução simultânea) */
    int16_t atacante;         /* último que bateu (para reagir) */
    uint8_t amover;           /* o ataque atual veio de um ataque em movimento */
    uint8_t civ;              /* civilização do dono (cópia, para o desenho) */
} Ent;
#define T_ERA_FILA 99         /* item da fila do centro que avança a era */
#define TEMPO_ERA 400         /* passos do avanço de era */

typedef struct {
    int tipo, jog;
    int n; int16_t ids[64];
    int32_t x, y;             /* C_MOVER/C_AMOVER em 1/256; C_FUNDA em ladrilho */
    int alvo, arg;
} Cmd;

typedef struct {
    int recursos[R_N];        /* décimos */
    int pop, pop_max;
    int civ, era;
    int coletado[R_N];        /* total coletado (estatística/teste) */
    int mortes, matou, treinou, construiu;
    int eventos;              /* bits de eventos do passo para o som (EV_*) */
} Jogador;
enum { EV_PRONTO = 1, EV_TREINOU = 2, EV_ATAQUE = 4, EV_MORTE = 8, EV_ERA = 16, EV_SOB_ATAQUE = 32, EV_GOLPE = 64, EV_FLECHA = 128 };

/* cenário (F3.4) em andamento: só o que a simulação precisa; textos e roteiro ficam no arquivo .cen (cenario.h) */
enum { CEN_LIVRE, CEN_DEFENDER, CEN_DESTRUIR, CEN_ERA, CEN_N };
typedef struct {
    int tipo;                     /* CEN_* (0 = partida livre) */
    char id[16];                  /* nome do arquivo sem .cen (ranking, salvamento) */
    uint32_t prazo;               /* passos; defender: vence ao chegar; destruir/era: perde ao chegar */
    int alvo, alvo_tipo;          /* destruir: entidade do acampamento (e o tipo, contra a reutilização da vaga) */
    uint32_t onda_ini, onda_cada; /* defender: ondas de soldados (passos) */
    int onda_n, onda_cresce, ondas;
} Cenario;

#define MAX_CMDS 256
typedef struct {
    uint32_t passo, semente, rng;
    uint8_t ter[MAPA * MAPA];
    int16_t ocup[MAPA * MAPA];    /* entidade que bloqueia o ladrilho, NADA se livre */
    Ent e[MAX_ENT];
    int nent;
    Jogador jog[MAX_JOG];
    Cmd cmds[MAX_CMDS];
    int ncmds;
    int ia_ligada[MAX_JOG];
    int ia_ataques[MAX_JOG];      /* ataques lançados pela IA (teste) */
    int ia_nivel[MAX_JOG];        /* NIVEL_FACIL/NORMAL/DIFICIL (Fase 3); jogo_novo põe NORMAL */
    uint32_t ia_prox[MAX_JOG];
    int vencedor;                 /* -1 = em andamento */
    int caminhos, caminhos_nos;   /* estatística do A* */
    int nos_passo, adiados;       /* orçamento do A* por passo (nós) e buscas adiadas */
    /* névoa de guerra (F3.6): bit 0 = visto agora, bit 1 = já explorado; refeita a cada 2 passos. nevoa = 0 vê tudo */
    int nevoa;
    uint8_t vis[MAX_JOG][MAPA * MAPA];
    int ia_mil_visto[MAX_JOG];    /* estimativa do exército inimigo: o maior que viu, menos as baixas inimigas desde então */
    int ia_mortes_vistas[MAX_JOG];
    Cenario cen;                  /* F3.4 — SEMPRE o último campo: o salvamento v2 (sem ele) carrega com cen zerado */
} Jogo;
#define VIS_AGORA    1
#define VIS_EXPLORADO 2

/* mapa.c */
void mapa_gera(Jogo *g, uint32_t semente);
int  mapa_livre(const Jogo *g, int i, int j);           /* passável para unidades */
int  pode_fundar(const Jogo *g, int tipo, int i, int j); /* i,j = canto do prédio */
uint32_t rng_prox(uint32_t *s);

/* caminho.c */
int  caminho_acha(Jogo *g, Ent *u, int gi, int gj, int alvo_ent);

/* sim.c */
const TipoInfo *TI(const Jogo *g, const Ent *e);        /* atributos da entidade (com a civilização do dono) */
const TipoInfo *TJ(const Jogo *g, int jog, int tipo);   /* atributos de um tipo para um jogador */
int  ent_cria(Jogo *g, int tipo, int dono, int32_t x, int32_t y);
void ent_tira(Jogo *g, Ent *e);                          /* some do mapa na hora (sem morte) */
void jogo_base(int jog, int *i, int *j);                 /* ladrilho do centro inicial de cada jogador */
void cenario_passo(Jogo *g);                             /* cenario.c: ondas, vitória e derrota do cenário */
void jogo_novo(Jogo *g, uint32_t semente, int civ_azul, int civ_verm);
void jogo_exercito(Jogo *g, int por_lado);
int  jogo_pontos(const Jogo *g, int jog);                 /* pontos da partida (ranking): coleta, combate, obras, era, vitória */              /* bench: põe exércitos no meio do mapa */
int  jogo_pontos_feito(const Jogo *g, int jog);         /* só o que foi feito (sem a vitória) */
void jogo_comando(Jogo *g, const Cmd *c);
void jogo_passo(Jogo *g);
uint32_t jogo_hash(const Jogo *g);
int  ent_pronto(const Ent *e);
int  ent_eh_unidade(const Ent *e);
int  ent_eh_predio(int tipo);
int  ent_eh_recurso(int tipo);
int  dist2(const Ent *a, const Ent *b);
int  ent_alcanca(const Jogo *g, const Ent *u, const Ent *t, int alcance);
int  pode_pagar(const Jogo *g, int jog, int tipo);
int  deposito_mais_perto(Jogo *g, const Ent *u, int rtipo);
int  custo_era(int r);
void nevoa_atualiza(Jogo *g);
int  jogo_ve(const Jogo *g, int jog, const Ent *e);       /* unidade/prédio à vista agora (o próprio sempre) */
int  jogo_conhece(const Jogo *g, int jog, const Ent *e);  /* à vista, ou prédio/recurso em área já explorada */

/* ia.c */
enum { NIVEL_FACIL, NIVEL_NORMAL, NIVEL_DIFICIL, NIVEL_N };
void ia_pensa(Jogo *g, int jog);
extern int ia_trapacas;
int  ia_intervalo(const Jogo *g, int jog);   /* passos entre duas "pensadas" da IA (depende do nível) */

static inline int ent_idx(const Jogo *g, const Ent *e) { return (int)(e - g->e); }
#endif

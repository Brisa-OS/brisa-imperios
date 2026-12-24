/* Brisa Impérios — salvar e carregar a partida (Fase 3, F3.2). GPL-3.0-ou-posterior.
 * A simulação é determinística e o Jogo não tem ponteiros: o arquivo é o próprio Jogo (comprimido por sequências de
 * bytes iguais), com cabeçalho de versão, tamanho, checksum e um resumo para a lista de vagas. Gravação atômica.
 * Vagas: 0 = autossalvamento (ao sair e ao pausar), 1..N = manuais (N = perfil "vagas", padrão 3). */
#ifndef SALVA_H
#define SALVA_H
#include "jogo.h"

#define SALVA_VERSAO 3          /* sobe quando o Jogo muda de forma. v3 (21/12): + Jogo.cen e SalvaInfo.cen.
                                 * A v2 (sem cenário) ainda carrega: o Jogo vem com cen zerado (partida livre) */
#define SALVA_MAX_VAGAS 9

typedef struct {
    char nome[48];              /* jogador */
    char data[17];              /* AAAA-MM-DDTHH:MM */
    int civ, dif;               /* civilização do azul, nível da IA vermelha */
    uint32_t passo;             /* tempo de jogo = passo / 10 s */
    int era, pop;               /* do azul, para a lista */
    char cen[16];               /* v3: id do cenário ("" = partida livre) */
} SalvaInfo;

enum { SALVA_OK = 0, SALVA_SEM_ARQUIVO = -1, SALVA_ESTRAGADO = -2, SALVA_OUTRA_VERSAO = -3, SALVA_ERRO_GRAVAR = -4 };

int  salva_grava(const char *arq, const Jogo *g, const SalvaInfo *info);    /* SALVA_OK ou erro */
int  salva_carrega(const char *arq, Jogo *g, SalvaInfo *info);             /* g só é tocado se der certo */
int  salva_info(const char *arq, SalvaInfo *info);                           /* só o resumo (lista de vagas) */
void salva_arquivo(int vaga, char *buf, int cap);                            /* <ranking_dir>/salva-<vaga>.bimp */
const char *salva_erro(int codigo);
int  salva_grava_v2(const char *arq, const Jogo *g, const SalvaInfo *info);  /* só para o teste da migração */
#endif

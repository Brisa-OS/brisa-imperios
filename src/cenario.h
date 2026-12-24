/* Brisa Impérios — cenários (Fase 3, F3.4). GPL-3.0-ou-posterior.
 *
 * Um cenário é um arquivo de texto em dados/cenarios/<id>.cen: uma chave e o valor por linha, '#' começa comentário.
 * O arquivo é validado inteiro no carregamento: chave desconhecida, valor fora da faixa ou chave obrigatória faltando
 * recusam o cenário (com a linha e o motivo), e o menu simplesmente não o lista.
 *
 *   ordem 1                      posição na lista do menu
 *   nome Defenda a vila          (obrigatório)   nome.en Defend the village
 *   objetivo Resista por …       (obrigatório)   objetivo.en …          (um parágrafo; o menu quebra as linhas)
 *   tipo defender                (obrigatório)   defender | destruir | era
 *   prazo 600                    segundos (30–3600). defender: vence quem resistir até lá; destruir/era: perde ao chegar
 *   civ 0                        civilização do jogador (0 Atenienses, 1 Romanos); a do computador é a outra
 *   nivel 1                      nível da IA vermelha (0 fácil, 1 normal, 2 difícil)
 *   ia 1                         IA vermelha ligada (economia e ataques próprios) ou 0 (só o roteiro)
 *   semente 4242                 mapa
 *   recursos 300 300 100 100     do jogador: madeira comida pedra metal (0–20000)
 *   recursos_ia 300 300 100 100
 *   sem_centro 1                 o jogador 1 (vermelho) começa sem centro e sem as unidades iniciais
 *   alvo quartel 1 0 0           destruir: prédio-alvo (tipo dono di dj), a partir da base do dono
 *   onda 90 120 4 2              defender: 1ª onda aos 90 s, depois a cada 120 s, 4 soldados, +2 por onda
 *   poe infantaria 0 3 2         entidade extra (tipo dono di dj), em ladrilhos a partir da base do dono (até 32);
 *                                di e dj positivos = na direção do inimigo (espelhado para o vermelho)
 *
 * Tipos: aldea infantaria escaramucador quarta cavaleiro ariete centro casa armazem celeiro fazenda quartel torre templo. */
#ifndef CENARIO_H
#define CENARIO_H
#include "jogo.h"

#define CEN_MAX_POE 32
#define CEN_MAX 8                 /* cenários listados no menu */

typedef struct { int tipo, dono, di, dj; } CenPoe;
typedef struct {
    char id[16];
    int ordem;
    char nome[2][48], objetivo[2][320];          /* [0] português, [1] inglês (vazio = usa o português) */
    int tipo, prazo_s, civ, nivel, ia, sem_centro;
    uint32_t semente;
    int rec[2][R_N];                             /* unidades (não décimos); -1 = o padrão do jogo */
    CenPoe alvo; int tem_alvo;
    int onda[4]; int tem_onda;
    CenPoe poe[CEN_MAX_POE]; int npoe;
} CenarioDef;

/* lê e valida; 0 = ok, senão -1 e o motivo em erro ("linha 7: prazo fora de 30–3600") */
int  cenario_le(const char *arq, CenarioDef *d, char *erro, int cap);
int  cenario_le_texto(const char *texto, const char *id, CenarioDef *d, char *erro, int cap);
/* monta a partida: jogo_novo + o que o cenário muda. Liga a IA vermelha conforme o arquivo */
void cenario_monta(Jogo *g, const CenarioDef *d);
/* lista os cenários válidos do diretório (ordenados por "ordem", depois id); devolve quantos */
int  cenario_lista(const char *dir, CenarioDef *v, int max);
const char *cenario_tipo_nome(int tipo);
int  cenario_restante_s(const Jogo *g);          /* segundos até o prazo (0 se não há prazo) */
#endif

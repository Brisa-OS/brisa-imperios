/* ranking.h — ranking local do Brisa Impérios (offline, um arquivo de texto por aparelho).
 *
 * Formato "brisa-imperios ranking v1" (TSV, UTF-8, uma partida por linha, linhas com # são comentário):
 *   id  data  nome  civ  dificuldade  resultado  tempo_s  pontos  aparelho
 *   - id: 16 hex aleatórios (únicos por partida: base para sincronizar com um ranking online no futuro);
 *   - data: AAAA-MM-DDTHH:MM (hora local);
 *   - civ: atenas|roma; dificuldade: facil|normal|dificil (até a Fase 2b sempre "facil", com a IA que hoje é a Normal); resultado: vitoria|derrota;
 *   - aparelho: id do perfil (16 hex), para o servidor separar tablets com o mesmo nome de jogador.
 * Gravação atômica: escreve <arq>.novo, fsync, rename.
 */
#ifndef RANKING_H
#define RANKING_H
#include <time.h>
#include <stddef.h>

#define RANK_MAX 200            /* partidas guardadas no arquivo (21/12: 100 → 200, com os cenários) */
#define RANK_NOME 48            /* bytes do nome (UTF-8, até ~24 letras acentuadas) */

typedef struct {
    char id[17];
    char data[17];
    char nome[RANK_NOME];
    int civ;                    /* 0 atenas, 1 roma */
    int dif;                    /* 0 fácil, 1 normal, 2 difícil (= NIVEL_* do jogo.h) */
    int vitoria;                /* 1 vitória, 0 derrota */
    int tempo_s, pontos;
    char aparelho[17];
    char cenario[16];           /* 10ª coluna (21/12, opcional): id do cenário; vazio = partida livre */
} Partida;

int  ranking_carrega(const char *arq, Partida *v, int max);           /* devolve quantas leu (0 se não existe) */
int  ranking_grava(const char *arq, const Partida *v, int n);         /* 0 = ok */
void ranking_ordena(Partida *v, int n);                               /* vitórias, pontos ↓, tempo ↑, data ↑ */
int  ranking_insere(Partida *v, int n, int max, const Partida *p);   /* ordena e corta em max; devolve o novo n */
int  ranking_filtra(const Partida *v, int n, int civ, int *idx, int max);   /* partidas livres; civ < 0 = todas */
int  ranking_filtra_cen(const Partida *v, int n, const char *cen, int *idx, int max);   /* só as do cenário */
void ranking_nome_limpo(char *dst, const char *src);                  /* tira tab/controle, corta UTF-8 inteiro */
void ranking_novo_id(char *id17);
void ranking_data(char *d17, time_t t);

/* perfil: <dir>/perfil (nome=, abertura=0|1, aparelho=, vagas=N) */
typedef struct { char nome[RANK_NOME]; int abertura; char aparelho[17]; int vagas; char idioma[4]; int tutorial; } Perfil;   /* idioma: "" = o do sistema */   /* vagas: salvamentos manuais (1–9, padrão 3) */
int  grava_atomico(const char *arq, const char *conteudo, size_t len);   /* .novo + fsync + rename; 0 = ok */
const char *ranking_dir(void);                    /* $IMPERIOS_PERFIL ou $HOME/.local/share/brisa-imperios (cria) */
int  perfil_carrega(Perfil *p);                   /* 1 se havia nome */
int  perfil_grava(const Perfil *p);
#endif

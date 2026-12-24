/* texto.c — textos do jogo em português (a chave) e inglês. GPL-3.0-ou-posterior.
 * Idioma: --idioma xx, ou ESTACAO_IDIOMA, ou a chave "idioma=" do /mnt/sd/estacao.conf (Brisa OS); padrão pt.
 * Texto sem tradução aparece em português (nunca some). Catálogo embutido: o jogo é um projeto à parte e roda
 * fora da Brisa (notebook) sem os catálogos do sistema. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *EN[][2] = {
    {"Aldeã", "Villager"}, {"Hoplita", "Hoplite"}, {"Legionário", "Legionary"}, {"Escaramuçador", "Skirmisher"},
    {"Arqueiro", "Archer"}, {"Triário", "Triarius"}, {"Cavaleiro", "Cavalry"}, {"Aríete", "Battering ram"},
    {"Centro da cidade", "Town center"}, {"Centro", "Center"}, {"Casa", "House"}, {"Armazém", "Storehouse"},
    {"Celeiro", "Granary"}, {"Fazenda", "Farm"}, {"Quartel", "Barracks"}, {"Torre", "Tower"}, {"Templo", "Temple"},
    {"Árvore", "Tree"}, {"Arbusto de frutas", "Berry bush"}, {"Pedra", "Stone"}, {"Ouro", "Gold"},
    {"Madeira", "Wood"}, {"Comida", "Food"},
    {"Atenienses", "Athenians"}, {"Romanos", "Romans"},
    {"Menu", "Menu"}, {"Ociosa", "Idle"}, {"Construir", "Build"}, {"Voltar", "Back"}, {"Parar", "Stop"},
    {"Atacar aqui", "Attack here"}, {"Trabalhar", "Work"}, {"Recuar", "Retreat"},
    {"Era II", "Age II"}, {"Era I", "Age I"}, {"Avançar", "Advance"},
    {"Continuar", "Continue"}, {"Ver mapa", "View map"}, {"Novo jogo", "New game"}, {"Sair", "Quit"},
    {"Som: ligado", "Sound: on"}, {"Som: desligado", "Sound: off"},
    {"Jogar com: Atenienses", "Play as: Athenians"}, {"Jogar com: Romanos", "Play as: Romans"},
    {"Vitória!", "Victory!"}, {"Derrota", "Defeat"}, {"Pausa", "Paused"},
    {"Recursos insuficientes", "Not enough resources"}, {"Lugar ocupado", "Place is blocked"},
    {"Nenhuma aldeã ociosa", "No idle villager"}, {"Precisa da Era II", "Requires Age II"},
    {"Toque no chão para construir", "Tap the ground to build"}, {"Toque numa unidade", "Tap a unit"},
    {"%d selecionados", "%d selected"}, {"Vida %d/%d", "Health %d/%d"}, {"fila %d", "queue %d"},
    {"leva %d", "carries %d"}, {"Pop %d/%d", "Pop %d/%d"}, {"Era %s", "Age %s"},
    {"Carregando…", "Loading…"}, {"Sob ataque!", "Under attack!"}, {"Era II alcançada!", "Age II reached!"},
    {"Avançando de era…", "Advancing age…"},
    {"Atenienses · Romanos", "Athenians · Romans"}, {"Bem-vindo ao Brisa Impérios!", "Welcome to Brisa Impérios!"},
    {"Seu nome no ranking (fica só neste tablet):", "Your name for the ranking (stays on this tablet):"},
    {"Digite um nome", "Type a name"}, {"Jogador", "Player"}, {"OK", "OK"}, {"Pular", "Skip"}, {"espaço", "space"},
    {"Não consegui gravar o perfil", "Could not save the profile"}, {"Nome", "Name"},
    {"Abertura: ligada", "Intro: on"}, {"Abertura: desligada", "Intro: off"},
    {"Toque para pular", "Tap to skip"}, {"Toque para ver o resultado", "Tap to see the results"},
    {"Jogar de novo", "Play again"}, {"Tempo de partida: %02d:%02d", "Game time: %02d:%02d"},
    {"Recursos coletados:", "Resources gathered:"}, {"Unidades treinadas: %d   ·   perdas: %d", "Units trained: %d   ·   losses: %d"},
    {"Inimigos abatidos: %d   ·   prédios construídos: %d", "Enemies killed: %d   ·   buildings built: %d"},
    {"Pontos: %d", "Score: %d"}, {"Novo recorde! 1º lugar no ranking", "New record! #1 in the ranking"},
    {"%dº lugar no ranking", "#%d in the ranking"}, {"Ranking", "Ranking"}, {"Todas", "All"},
    {"Civ.", "Civ."}, {"Resultado", "Result"}, {"Tempo", "Time"}, {"Pontos", "Score"}, {"Data", "Date"},
    {"Atenas", "Athens"}, {"Roma", "Rome"}, {"Vitória", "Victory"},
    {"Nenhuma partida ainda: vença uma para entrar aqui!", "No games yet: win one to get in here!"}, {"Pronto", "Done"}, {"População máxima", "Population limit"},
    {"Fila cheia", "Queue full"}, {"Constrói casas", "Build houses"},
    /* Fase 3: menu, vagas, opções, créditos, como jogar, tutorial */
    {"(modelos renderizados em 2D para o tablet; lista de artistas em CREDITOS.md)", "(models rendered in 2D for the tablet; artists listed in CREDITOS.md)"},
    {"1/5  Toque numa aldeã para selecioná-la.", "1/5  Tap a villager to select her."},
    {"2/5  Agora toque numa árvore: a aldeã vai cortar madeira.", "2/5  Now tap a tree: the villager will chop wood."},
    {"3/5  Construir → Casa; arraste a casa para um lugar verde e toque em ✓ Confirmar.", "3/5  Build → House; drag the house to a green spot and tap ✓ Confirm."},
    {"✓ Confirmar", "✓ Confirm"}, {"Em obra: %d%%", "Building: %d%%"},
    {"Selecione aldeãs e toque no prédio para construir", "Select villagers and tap the building to build"},
    {"+5 de população", "+5 population"}, {"Comida sem fim: uma aldeã trabalha aqui", "Endless food: one villager works here"},
    {"Recebe:", "Accepts:"}, {"↻ Girar", "↻ Flip"}, {"✕ Cancelar", "✕ Cancel"}, {"lugar ocupado", "blocked"},
    {"arraste o prédio até ficar verde; ↻ espelha, ✓ confirma, ✕ cancela", "drag the building until it turns green; ↻ flips, ✓ confirms, ✕ cancels"},
    {"4/5  Toque no centro da vila e depois em Aldeã.", "4/5  Tap the town center, then Villager."},
    {"5/5  Arraste um dedo para mover o mapa; afaste dois dedos para aproximar.", "5/5  Drag one finger to move the map; spread two fingers to zoom in."},
    {"Arrastar 1 dedo", "Drag 1 finger"},
    {"Segurar e arrastar", "Hold and drag"},
    {"Desmarcar", "Deselect"},
    {"Arte e sons: 0 A.D. © Wildfire Games — CC BY-SA 3.0", "Art and sounds: 0 A.D. © Wildfire Games — CC BY-SA 3.0"},
    {"Ataca tarde e pouco: bom para aprender.", "Attacks late and lightly: good for learning."},
    {"Automático", "Autosave"},
    {"Brisa Impérios — parte do Brisa OS. Código: GPL-3.0 ou posterior.", "Brisa Impérios — part of Brisa OS. Code: GPL-3.0 or later."},
    {"Carregar", "Load"},
    {"Civilização", "Civilization"},
    {"Começar", "Start"},
    {"Como jogar", "How to play"},
    {"Créditos", "Credits"},
    {"Dificuldade do computador", "Computer difficulty"},
    {"Difícil", "Hard"},
    
    {"Dois toques", "Double tap"},
    {"Equilibrado: expande e ataca em ondas.", "Balanced: expands and attacks in waves."},
    {"Fonte do título: Cinzel, de Natanael Gama — SIL Open Font License 1.1", "Title font: Cinzel, by Natanael Gama — SIL Open Font License 1.1"},
    {"Fácil", "Easy"},
    {"Menu principal", "Main menu"},
    {"Minimapa", "Minimap"},
    {"Muito bem! Desmarcar (na barra) limpa a seleção. Agora é com você!", "Well done! Deselect (on the bar) clears the selection. Now it's up to you!"},
    {"Normal", "Normal"},
    {"Nova partida", "New game"},
    {"Não consegui carregar", "Could not load"},
    {"Obrigado a todos que fazem software livre!", "Thanks to everyone who makes free software!"},
    {"Olá", "Hello"},
    {"Opções", "Options"},
    {"Partida carregada", "Game loaded"},
    {"Pinça", "Pinch"},
    {"Rápido e agressivo, com economia forte.", "Fast and aggressive, with a strong economy."},
    {"Salvar", "Save"},
    {"Segurar 0,5 s", "Hold 0.5 s"},
    {"Textos: DejaVu Sans. Bibliotecas: SDL2, SDL2_image, SDL2_ttf, SDL2_mixer (zlib).", "Text: DejaVu Sans. Libraries: SDL2, SDL2_image, SDL2_ttf, SDL2_mixer (zlib)."},
    {"Tocar", "Tap"},
    {"Tutorial", "Tutorial"},
    {"Tutorial pulado: ele fica em Como jogar", "Tutorial skipped: it stays under How to play"},
    {"Vaga", "Slot"},
    {"Vaga vazia", "Empty slot"},
    {"Vagas de salvamento", "Save slots"},
    {"aproxima e afasta, acompanhando os dedos", "zooms in and out, following your fingers"},
    {"arquivo estragado", "damaged file"},
    {"comece por aqui", "start here"},
    {"de outra versão do jogo", "from another game version"},
    {"erro ao gravar", "write error"},
    {"menu de ordens: Atacar aqui, Parar, Trabalhar", "order menu: Attack here, Stop, Work"},
    {"pausa, salva, opções; a partida se salva sozinha ao pausar e ao sair", "pause, save, options; the game autosaves on pause and exit"},
    {"move o mapa (mesmo com unidades selecionadas)", "moves the map (even with units selected)"},
    {"botão na barra: limpa a seleção", "button on the bar: clears the selection"},
    {"seleciona as unidades do mesmo tipo que estão na tela", "selects units of the same type on screen"},
    {"caixa: seleciona as unidades dentro dela", "box: selects the units inside it"},
    {"seleciona; com seleção, toque curto no destino, recurso ou inimigo", "selects; with a selection, a short tap on a destination, resource or enemy"},
    {"sem arquivo", "no file"},
    {"toque nele para levar a câmera", "tap it to move the camera"},
    {"vazia", "empty"},
    {"Salvo na vaga", "Saved to slot"},
    {"Não consegui salvar", "Could not save"},
    {"Salvar partida", "Save game"},
    {"Carregar partida", "Load game"},
    {"Cenários", "Scenarios"}, {"Defender", "Defend"}, {"Destruir", "Destroy"}, {"computador", "computer"},
    {"Recorde", "Record"}, {"pontos", "points"}, {"faltam", "time left"}, {"prazo", "time left"},
    {"Resista", "Hold out"}, {"Destrua o quartel", "Destroy the barracks"}, {"Chegue à Era II", "Reach Age II"},
    {"Ninguém jogou este cenário ainda.", "Nobody has played this scenario yet."},
    {NULL, NULL}
};

static int ingles;

void idioma_inicia(const char *forcado)
{
    const char *v = forcado && *forcado ? forcado : getenv("ESTACAO_IDIOMA");
    char linha[128], cod[8] = "pt";
    if (v && *v) snprintf(cod, sizeof cod, "%s", v);
    else {
        FILE *f = fopen("/mnt/sd/estacao.conf", "r");
        if (f) {
            while (fgets(linha, sizeof linha, f))
                if (!strncmp(linha, "idioma=", 7)) { sscanf(linha + 7, "%7[a-z]", cod); }
            fclose(f);
        }
    }
    ingles = !strncmp(cod, "en", 2);
}

const char *idioma_atual(void) { return ingles ? "en" : "pt"; }
void idioma_define(const char *cod) { ingles = cod && !strncmp(cod, "en", 2); }   /* Opções do jogo (F3.7) */

const char *TR(const char *pt)
{
    if (!ingles || !pt) return pt;
    for (int k = 0; EN[k][0]; k++) if (!strcmp(EN[k][0], pt)) return EN[k][1];
    return pt;
}

# Brisa Impérios — linha de arte (Fase 0)

Jogo de estratégia em tempo real para o Brisa OS (tablet A13, 800×480), com sprites 2D isométricos
**renderizados a partir da arte livre do 0 A.D.** (CC BY-SA 3.0, ver `CREDITOS.md`). Desenho do jogo: `docs/29-brisa-imperios.md`.

Este diretório guarda só **código e prévias pequenas**. A arte bruta do 0 A.D. e os quadros renderizados ficam
no servidor de build do projeto, em `/srv/brisa-imperios/` (endereço fora deste repositório).

## Conteúdo

| Arquivo | O que é |
|---|---|
| `arte/zad.py` | Leitor dos dados do 0 A.D.: malhas `.pmd`, animações `.psa`, actors/variants XML, skinning (numpy) e props aninhados |
| `arte/renderiza.py` | Roda dentro do Blender (`-b -P`): monta o actor, posa cada quadro, renderiza cor + máscara da cor do jogador |
| `arte/pos.py` | Pós-processamento (Pillow): 1× e 2×, nitidez, contorno, paleta, atlas PNG + JSON, cena de prova, GIF, relatório e conferências |
| `arte/fase0.json` | Lista de trabalhos da Fase 0 (aldeã, hoplita, casa em 3 estados, árvores, 6 terrenos) |
| `arte/imperios-arte.sh` | Roda tudo (render → pós → conferência) com `nice -n 15 ionice -c3` e no máximo 6 threads |
| `previas/` | Cena 800×480 e 1600×960, GIF da aldeã andando nas 8 direções, folha 1×, relatório da última rodada |

## Servidor de build (preparação, 20/12/2026)

- Pastas: `/srv/brisa-imperios/{ferramentas,fontes,0ad,arte,saida,logs,trabalho}` (dono: usuário do projeto).
- **Blender 4.5.18 LTS** (tarball oficial `blender-4.5.18-linux-x64.tar.xz`,
  sha256 `1109ac2261edee8d1074283ddefc6f150a7590e1d6c73ac00144ce64cc81ffad`, conferido com o `.sha256` oficial)
  em `ferramentas/blender-4.5.18-linux-x64` (link `ferramentas/blender`). O Python do Blender (3.11) já traz numpy.
- **0 A.D. 0.28.0** (`0ad-0.28.0-unix-data.tar.xz` de releases.wildfiregames.com,
  sha256 `e844b30ae2102c47e0a4fff2f0e0ef05ba0cebb1890aa72276fa12457c39526f`, conferido com o `.sha256sum` oficial;
  a assinatura minisign não foi conferida). Do `public.zip` foram extraídos só `art/` e `simulation/templates/`
  (2,7 GB) em `/srv/brisa-imperios/0ad/`.
- Pacotes apt instalados (bibliotecas que o Blender pede sem tela + Pillow): `libxi6 libsm6 libxrender1 libxxf86vm1
  libxfixes3 libgl1 libegl1 python3-pil`.
- Regras do servidor: ele também roda serviços do Brisa (contêineres): **não mexer neles**; tudo com prioridade
  baixa; Blender com no máximo 6 threads; nada de reiniciar servidor ou Docker.

## Como rodar

```sh
# no servidor, com os scripts em /srv/brisa-imperios/arte/
/srv/brisa-imperios/arte/imperios-arte.sh            # usa fase0.json
# saída: /srv/brisa-imperios/saida/<data-hora>/{render,final}  (link saida/ultima)
# código de saída 0 = todas as conferências passaram (relatorio.txt)
```

## Câmera, luz e escala (fixas para o jogo todo)

- **Ortográfica**, elevação **30°**, azimute **45°**: o chão vira losango 2:1, tile **64×32** (1×) / **128×64** (2×).
- Render a **4×** da escala do jogo e redução por LANCZOS (alfa pré-multiplicado) para 1× e 2×; alfa final de 1 bit.
- **Escala:** 30 px por unidade do 0 A.D. no render 4× (= 7,5 px/unidade no 1×) para unidades → aldeã com
  **32 px** de altura no 1×; prédios e árvores com **0,6×** desse valor (como todo RTS 2D, prédios menores que o real).
  Um tile 64×32 cobre ≈ 6 unidades do 0 A.D. de lado (para unidades); a casa grega ocupa ≈ 1,5 tile.
- **8 direções:** o modelo gira de 45° em 45° (d0…d7); a correspondência exata d → rumo na tela será fixada na Fase 1, junto com o motor.
- **Luz:** sol fixo vindo da esquerda-cima da tela + céu neutro (Cycles na CPU, 24 amostras, 2 rebatidas); sem
  sombra projetada (o jogo desenha a dele).
- **Cor do jogador:** materiais `player_trans*` do 0 A.D. usam o alfa da textura como máscara. O render de cor pinta
  essa área de cinza neutro e um 2º render (emissão) gera a **máscara** (`*_m.png`, 1 bit); o jogo tinge a área pela
  luminância × cor do jogador (`tinge()` em `pos.py`).
- **Terreno:** cada terreno é renderizado como um bloco de 4×4 tiles com a textura repetindo uma vez por bloco; o
  pós corta 16 losangos (com 1 px de sangria). Tile `(i mod 4, j mod 4)` emenda sem costura. A água do 0 A.D. é shader,
  então o tile de água é a areia molhada com azul por cima (provisório).

## Formatos de saída (`final/`)

- `<unidade>_<z>x.png` (paleta de 64 cores + transparente), `<unidade>_<z>x_m.png` (máscara 1 bit) e
  `<unidade>_<z>x.json`: por animação `direcoes`, `quadros`, `ms` (por quadro), `celula` [w,h], `ancora` [x,y]
  (pixel do pé/centro do prédio dentro da célula) e `xy` (canto de cada quadro, direção a direção).
- `terreno_<z>x.png` + `.json` (6 terrenos × 16 tiles).
- `cena_800x480.png`, `cena_1600x960.png`, `aldea_andando_8dir.gif`, `folha_unidades_2x.png`, `relatorio.{txt,json}`.

## Fase 1 — protótipo (20/12/2026)

| Arquivo | O que é |
|---|---|
| `src/jogo.h`, `sim.c`, `mapa.c`, `caminho.c`, `ia.c` | Simulação determinística (inteiros, 10 passos/s), mapa, A*, IA |
| `src/tela.c` | SDL2 (GLES2): desenho, toque, interface, `--teste`, `--bench N`, `--estado ARQ`, `--demo`, `--janela` |
| `src/teste.c` | Teste da simulação (também `imperios-teste` no notebook) |
| `src/toque-teste.c`, `src/teste-toque.sh` | Dedo virtual (uinput) e o roteiro de toque que roda no tablet |
| `arte/fase1.json`, `arte/exporta.py` | Trabalhos de arte da Fase 1; conversão dos atlas para `dados/` |
| `dados/` | Atlas 1×/2× tingíveis + terreno (0,9 MB, CC BY-SA 3.0, obra derivada do 0 A.D.) |

```sh
cd src
make teste                      # simulação no notebook
make tablet                     # imperios + imperios-toque (toolchain do Buildroot)
# no tablet (em /tmp/imperios, com dados/):
IMPERIOS_DADOS=dados ./imperios                 # jogar
./imperios --teste                              # simulação  -> /tmp/imperios-teste.txt
DIR=/tmp/imperios flock /tmp/tablet-teste.lock sh teste-toque.sh   # toque -> /tmp/imperios-toque.txt
./imperios --bench 60                           # desempenho -> /tmp/imperios-bench.txt
```
Resultados e medidas: `docs/29-brisa-imperios.md` §14 e `previas/relatorio-fase1-*.txt`.

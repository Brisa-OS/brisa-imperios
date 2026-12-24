🇧🇷 Português · [🇺🇸 English](README.en.md)

# Brisa Impérios

<p align="center"><img src="docs/tela.png" width="80%" alt="Captura de tela no tablet"></p>

Estratégia em tempo real **feita para o toque**, para tablets fracos: colete madeira, comida, pedra e ouro,
construa a cidade, avance para a Era II e conquiste o império rival. Faz parte do [Brisa OS](https://github.com/Brisa-OS/brisa-os),
mas roda em qualquer Linux com SDL2.

- **Atenienses** ou **Romanos**, computador em 3 níveis (Fácil, Normal, Difícil), névoa de guerra.
- **Cenários** curtos com objetivo próprio: *Defenda a vila*, *Destrua o acampamento*, *Corrida para a Era II*
  (formato de texto simples em `dados/cenarios/`, ver `src/cenario.h`).
- **Toque:** tocar seleciona e dá a ordem; arrastar faz a caixa; dois toques pegam todas do mesmo tipo; dois dedos
  rolam; pinça aproxima; segurar abre o menu de ordens. Alvos de 44 px ou mais.
- Tutorial, "Como jogar", 3 vagas de salvamento + salvamento automático, ranking local por cenário, português e inglês.
- Leve: ~25 quadros/s num Allwinner A13 (Cortex-A8 1 GHz, Mali-400, 512 MB) com 20 unidades; ≥ 20 com 100.

## Hardware

O Brisa OS foi feito e testado em **um aparelho específico**. Em outro hardware precisa de adaptação (DTS, U-Boot,
drivers e calibração do touch são deste tablet), mas a interface, a loja e os apps independem dele: veja
[quais tablets têm mais chance](https://github.com/Brisa-OS/brisa-os/blob/main/docs/15-compatibilidade.md) e
[como portar](https://github.com/Brisa-OS/brisa-os/blob/main/docs/16-portar-para-outra-placa.md).

| Item | Peça |
|---|---|
| Tablet | **Ainol Novo 7 Rainbow** (7"), placa-mãe genérica **SC3076N_V02** (revisão V02, 2012; usada por várias marcas) |
| SoC | **Allwinner A13** (sun5i): 1 núcleo **ARM Cortex-A8** a 1 GHz, GPU **Mali-400 MP1** (Mesa/lima) |
| PMIC | X-Powers **AXP209** |
| RAM | **512 MB** DDR3 (2× SK Hynix H5TQ2G83EFR, barramento de 16 bits) |
| Armazenamento | NAND **Hynix H27UBG8T2BTR** de 4 GB (MLC, usada em modo SLC = ~2 GB) + microSD |
| Tela | LCD RGB de 7", **800×480**, backlight de LEDs |
| Touch | capacitivo, sensor LT70020A1 com controlador **Silead GSL1680** (I2C) |
| Wi-Fi | **Realtek RTL8188EUS** (USB, 802.11n; trocado pelo autor, driver `rtl8xxxu`). Original: MediaTek MT7601U |
| Bateria | 3,7 V, 2300 mAh |
| Botões | Liga, Volume −/+, Home (LRADC) |
| Conectores | micro-USB OTG (também usado no modo FEL para gravação), microSD, carregador DC, fone |

Detalhes, fotos da placa e o diário da engenharia reversa: [`docs/01-hardware.md`](https://github.com/Brisa-OS/brisa-os/blob/main/docs/01-hardware.md).

## Compilar

```sh
cd src
make teste                 # simulação, sem tela (gcc): mapa, economia, combate, IA, cenários, salvar, ranking
make pc                    # o jogo no PC (SDL2, SDL2_image, SDL2_ttf, SDL2_mixer)
make tablet O=<saída do Buildroot>   # binário ARM com a toolchain do Buildroot
IMPERIOS_DADOS=../dados ../saida/pc/imperios --janela
```

No Brisa OS o jogo é um pacote da loja (`buildroot/brisa-imperios`, receita em `loja/`).

## Testes automáticos

`imperios --teste` (simulação), `src/teste-menu.sh` (menu, salvar/carregar, opções, tutorial, cenários, saída por
SIGTERM em menos de 1 s; também no PC com Xvfb), `src/teste-telas.sh`, `src/teste-toque.sh` e `src/teste-duplo.sh`
(no tablet, com um dedo virtual pelo uinput).

## Arte e licenças

- **Código** (`src/`, `arte/*.py`, scripts): **GPL-3.0 ou posterior** (`LICENSE`).
- **Arte e sons** (`dados/`, `previas/`, `midia/`): sprites renderizados a partir dos modelos do **0 A.D.**
  © Wildfire Games e efeitos sonoros do 0 A.D., **CC BY-SA 3.0** (obra derivada, mesma licença).
  Lista de artistas e arquivos de origem em [`CREDITOS.md`](CREDITOS.md); licença da arte, modificações e o que é
  desenho nosso em [`dados/LICENCA-ARTE.md`](dados/LICENCA-ARTE.md). O ícone da loja também é CC BY-SA 3.0.
- Fonte do título: **Cinzel** (Natanael Gama), SIL Open Font License 1.1.
- A linha de produção da arte (Blender sem tela + Pillow) está em `arte/` e é descrita em
  [`docs/linha-de-arte.md`](docs/linha-de-arte.md). A arte bruta do 0 A.D. não faz parte deste repositório.

## Autores

Criado em parceria por **Alan Grossi** e **Claude** (Anthropic), em 2026: o Alan define o produto, monta e testa o
hardware e aprova cada versão; o Claude, pelo Claude Code, escreve o código, os scripts de build e a documentação.
Os commits levam os dois nomes.

[🇧🇷 Português](README.md) · 🇺🇸 English

# Brisa Empires (Brisa Impérios)

<p align="center"><img src="docs/tela.png" width="80%" alt="Screenshot on the tablet"></p>

Real-time strategy **made for touch**, for low-end tablets: gather wood, food, stone and gold, build your city,
advance to Age II and conquer the rival empire. Part of [Brisa OS](https://github.com/Brisa-OS/brisa-os), but it runs on
any Linux with SDL2.

- **Athenians** or **Romans**, computer opponent in 3 levels (Easy, Normal, Hard), fog of war.
- Short **scenarios** with their own goals: *Defend the village*, *Destroy the camp*, *Race to Age II*
  (plain-text format in `dados/cenarios/`, see `src/cenario.h`).
- **Touch:** tap selects and gives orders; drag draws a selection box; double tap picks every unit of the same type;
  two fingers scroll; pinch zooms; long press opens the order menu. Targets of 44 px or more.
- Tutorial, "How to play", 3 save slots + autosave, local ranking per scenario, Portuguese and English.
- Light: ~25 fps on an Allwinner A13 (Cortex-A8 1 GHz, Mali-400, 512 MB) with 20 units; ≥ 20 with 100.

## Hardware

Brisa OS was built and tested on **one specific device**. Other hardware needs adapting (the DTS, U-Boot, drivers
and touch calibration are this tablet's), but the interface, the store and the apps do not depend on it: see
[which tablets are most likely to work](https://github.com/Brisa-OS/brisa-os/blob/main/docs/en/compatibility.md) and
[how to port it](https://github.com/Brisa-OS/brisa-os/blob/main/docs/en/porting.md).

| Item | Part |
|---|---|
| Tablet | **Ainol Novo 7 Rainbow** (7"), generic **SC3076N_V02** mainboard (revision V02, 2012; used by several brands) |
| SoC | **Allwinner A13** (sun5i): single **ARM Cortex-A8** core at 1 GHz, **Mali-400 MP1** GPU (Mesa/lima) |
| PMIC | X-Powers **AXP209** |
| RAM | **512 MB** DDR3 (2× SK Hynix H5TQ2G83EFR, 16-bit bus) |
| Storage | 4 GB **Hynix H27UBG8T2BTR** NAND (MLC, used in SLC mode = ~2 GB) + microSD |
| Display | 7" RGB LCD, **800×480**, LED backlight |
| Touch | capacitive, LT70020A1 sensor with a **Silead GSL1680** controller (I2C) |
| Wi-Fi | **Realtek RTL8188EUS** (USB, 802.11n; swapped in by the author, `rtl8xxxu` driver). Original: MediaTek MT7601U |
| Battery | 3.7 V, 2300 mAh |
| Buttons | Power, Volume −/+, Home (LRADC) |
| Ports | micro-USB OTG (also used in FEL mode for flashing), microSD, DC charger, headphones |

Details, board photos and the reverse-engineering diary (in Portuguese): [`docs/01-hardware.md`](https://github.com/Brisa-OS/brisa-os/blob/main/docs/01-hardware.md).

## Build

```sh
cd src
make teste                 # headless simulation test (gcc): map, economy, combat, AI, scenarios, saves, ranking
make pc                    # the game on a PC (SDL2, SDL2_image, SDL2_ttf, SDL2_mixer)
make tablet O=<Buildroot output>     # ARM binary with the Buildroot toolchain
IMPERIOS_DADOS=../dados ../saida/pc/imperios --janela
```

## Art and licenses

- **Code** (`src/`, `arte/*.py`, scripts): **GPL-3.0-or-later** (`LICENSE`).
- **Art and sounds** (`dados/`, `previas/`, `midia/`): sprites rendered from **0 A.D.** models © Wildfire Games and
  0 A.D. sound effects, **CC BY-SA 3.0** (derivative work, same license). Artists and source files: [`CREDITOS.md`](CREDITOS.md); art license, changes and our own drawings:
  [`dados/LICENCA-ARTE.md`](dados/LICENCA-ARTE.md). The store icon is also CC BY-SA 3.0.
- Title font: **Cinzel** (Natanael Gama), SIL Open Font License 1.1.
- The art pipeline (headless Blender + Pillow) lives in `arte/` ([`docs/linha-de-arte.md`](docs/linha-de-arte.md), in
  Portuguese). Raw 0 A.D. art is not part of this repository.

## Authors

Created together by **Alan Grossi** and **Claude** (Anthropic) in 2026: Alan defines the product, builds and tests
the hardware and approves every release; Claude, through Claude Code, writes the code, the build scripts and the
documentation. Commits carry both names.

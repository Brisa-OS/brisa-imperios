################################################################################
# brisa-imperios — jogo de estratégia do Brisa OS (projeto à parte: projetos/brisa-imperios, docs/29).
# Só pela loja (receita em loja/receitas; publicada em 21/12 com o OK do autor). Código em src/, dados em dados/
# (arte e sons do 0 A.D., CC BY-SA 3.0, créditos em CREDITOS.md). O scripts/03 copia projetos/ para $(BR2_EXTERNAL)/..
################################################################################
BRISA_IMPERIOS_VERSION = 0.6
BRISA_IMPERIOS_SITE = $(BR2_EXTERNAL_AINOL_PATH)/../projetos/brisa-imperios/src
BRISA_IMPERIOS_SITE_METHOD = local
BRISA_IMPERIOS_LICENSE = GPL-3.0+ (código), CC-BY-SA-3.0 (arte e sons do 0 A.D.), OFL-1.1 (fonte Cinzel)
BRISA_IMPERIOS_DEPENDENCIES = sdl2 sdl2_image sdl2_ttf sdl2_mixer
BRISA_IMPERIOS_PROJ = $(BR2_EXTERNAL_AINOL_PATH)/../projetos/brisa-imperios

define BRISA_IMPERIOS_BUILD_CMDS
	cd $(@D) && $(TARGET_CC) $(TARGET_CFLAGS) -std=c11 -D_DEFAULT_SOURCE -O2 -Wall \
		-DDADOS_PADRAO=\"/usr/share/brisa-imperios/dados\" \
		-o brisa-imperios-jogo mapa.c caminho.c sim.c ia.c teste.c ranking.c salva.c tela.c texto.c cenario.c \
		$$($(PKG_CONFIG_HOST_BINARY) --cflags --libs sdl2 SDL2_image SDL2_ttf SDL2_mixer) -lm $(TARGET_LDFLAGS)
endef

define BRISA_IMPERIOS_INSTALL_TARGET_CMDS
	$(INSTALL) -D -m 0755 $(@D)/brisa-imperios-jogo $(TARGET_DIR)/usr/bin/brisa-imperios-jogo
	$(INSTALL) -D -m 0755 $(BRISA_IMPERIOS_PKGDIR)/brisa-imperios $(TARGET_DIR)/usr/bin/brisa-imperios
	mkdir -p $(TARGET_DIR)/usr/share/brisa-imperios/dados
	cp -a $(BRISA_IMPERIOS_PROJ)/dados/. $(TARGET_DIR)/usr/share/brisa-imperios/dados/
	$(INSTALL) -D -m 0644 $(BRISA_IMPERIOS_PROJ)/CREDITOS.md $(TARGET_DIR)/usr/share/brisa-imperios/CREDITOS.md
endef

$(eval $(generic-package))

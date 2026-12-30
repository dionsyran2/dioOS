XORG_FONT_URL := https://www.x.org/archive/individual/font
DEJAVU_URL    := https://sourceforge.net/projects/dejavu/files/dejavu/2.37/dejavu-fonts-ttf-2.37.tar.bz2/download

define install_xorg_font
	if [ ! -f $(TMPDIR)/$(1).tar.xz ]; then wget -P $(TMPDIR) $(XORG_FONT_URL)/$(1).tar.xz; fi; \
	if [ ! -d $(TMPDIR)/$(1) ]; then tar -C $(TMPDIR) -xf $(TMPDIR)/$(1).tar.xz; fi; \
	(cd $(TMPDIR)/$(1) && ./configure --prefix=/usr --with-fontrootdir=/usr/share/fonts/X11 MAPFILES_PATH=$(DISKDIR)/usr/share/fonts/X11/util); \
	$(MAKE) -C $(TMPDIR)/$(1) DESTDIR=$(DISKDIR) install
endef

ACTUAL_FONTS_KIND   = lib
ACTUAL_FONTS_CONFIG = CONFIG_X11

ACTUAL_FONTS_INSTALL_CMDS = \
	$(call install_xorg_font,font-misc-misc-1.1.3) && \
	$(call install_xorg_font,font-cursor-misc-1.0.4) && \
	$(call install_xorg_font,font-adobe-75dpi-1.0.4) && \
	mkdir -p $(DISKDIR)/usr/share/fonts/truetype/dejavu && \
	if [ ! -f $(TMPDIR)/dejavu.tar.bz2 ]; then wget -O $(TMPDIR)/dejavu.tar.bz2 $(DEJAVU_URL); fi && \
	tar -C $(DISKDIR)/usr/share/fonts/truetype/dejavu --strip-components=2 -xjf $(TMPDIR)/dejavu.tar.bz2 "dejavu-fonts-ttf-2.37/ttf/" && \
	mkfontscale $(DISKDIR)/usr/share/fonts/truetype/dejavu && \
	mkfontdir $(DISKDIR)/usr/share/fonts/truetype/dejavu

$(eval $(call generic-package,actual_fonts))
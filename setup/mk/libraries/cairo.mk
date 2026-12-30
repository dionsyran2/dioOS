CAIRO_KIND   = lib
CAIRO_CONFIG = CONFIG_X11
CAIRO_DEPS   = glib libpng freetype pixman libexpat
CAIRO_DIR    = $(TMPDIR)/cairo
CAIRO_GIT    = https://github.com/msteinert/cairo.git

CAIRO_FETCH_CMDS = \
	rm -rf $(CAIRO_DIR) && git clone $(CAIRO_GIT) $(CAIRO_DIR)

CAIRO_CONFIGURE_CMDS = \
	cd $(CAIRO_DIR) && \
	NOCONFIGURE=1 PATH=".:$(PATH)" ./autogen.sh && \
	$(CROSS_ENV) \
	pixman_CFLAGS="-I$(DISKDIR)/usr/include/pixman-1" \
	pixman_LIBS="-L$(DISKDIR)/usr/lib -lpixman-1 -lm" \
	freetype2_CFLAGS="-I$(DISKDIR)/usr/include/freetype2 -I$(DISKDIR)/usr/include" \
	freetype2_LIBS="-L$(DISKDIR)/usr/lib -lfreetype" \
	CPPFLAGS="-I$(DISKDIR)/usr/include" \
	CFLAGS="-O2 -I$(DISKDIR)/usr/include" \
	./configure $(AUTOTOOLS_BASE_ARGS) \
		--enable-xlib \
		--enable-ft \
		--enable-fc \
		--enable-png \
		--enable-pdf \
		--disable-gobject \
		--disable-gtk-doc

CAIRO_BUILD_CMDS   = $(MAKE) -C $(CAIRO_DIR) -j$(NPROC)
CAIRO_INSTALL_CMDS = $(MAKE) -C $(CAIRO_DIR) pkgconfigdir=/usr/share/pkgconfig DESTDIR=$(DISKDIR) install

$(eval $(call generic-package,cairo))
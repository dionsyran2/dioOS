LIBPNG_KIND      = lib
LIBPNG_VERSION   = 1.6.40
LIBPNG_TARBALL   = libpng-$(LIBPNG_VERSION).tar.xz
LIBPNG_SITE      = https://download.sourceforge.net/libpng
LIBPNG_CONFIG    = CONFIG_X11
LIBPNG_CONF_OPTS = --libdir=/lib/x86_64-dioOS-gnu --with-pkgconfigdir=/usr/share/pkgconfig
LIBPNG_INSTALL_CMDS = \
	$(MAKE) -C $(TMPDIR)/libpng-$(LIBPNG_VERSION) pkgconfigdir=/usr/share/pkgconfig DESTDIR=$(DISKDIR) install && \
	ln -sf libpng16 $(DISKDIR)/usr/include/libpng && \
	ln -sf libpng16/png.h $(DISKDIR)/usr/include/png.h && \
	ln -sf libpng16/pngconf.h $(DISKDIR)/usr/include/pngconf.h && \
	ln -sf libpng16/pnglibconf.h $(DISKDIR)/usr/include/pnglibconf.h

$(eval $(call autotools-package,libpng))
LIBICE_KIND      = lib
LIBICE_VERSION   = 1.1.1
LIBICE_TARBALL   = libICE-$(LIBICE_VERSION).tar.xz
LIBICE_DIR       = $(TMPDIR)/libICE-$(LIBICE_VERSION)
LIBICE_SITE      = https://www.x.org/releases/individual/lib
LIBICE_CONFIG    = CONFIG_X11
LIBICE_DEPS      = xorg libudev
LIBICE_CONF_OPTS = --libdir=/lib/x86_64-dioOS-gnu --with-pkgconfigdir=/usr/share/pkgconfig
LIBICE_INSTALL_CMDS = \
	$(MAKE) -C $(LIBICE_DIR) DESTDIR=$(DISKDIR) pkgconfigdir=/usr/share/pkgconfig install && \
	mkdir -p $(DISKDIR)/usr/share/pkgconfig && \
	find $(DISKDIR)/usr/lib/pkgconfig/ -name "*.pc" -exec mv -t $(DISKDIR)/usr/share/pkgconfig/ {} + 2>/dev/null || true && \
	rmdir --ignore-fail-on-non-empty $(DISKDIR)/usr/lib/pkgconfig/ 2>/dev/null || true

$(eval $(call autotools-package,libice))
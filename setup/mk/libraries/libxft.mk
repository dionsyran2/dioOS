LIBXFT_KIND      = lib
LIBXFT_VERSION   = 2.3.8
LIBXFT_TARBALL   = libXft-$(LIBXFT_VERSION).tar.xz
LIBXFT_DIR       = $(TMPDIR)/libXft-$(LIBXFT_VERSION)
LIBXFT_SITE      = https://www.x.org/releases/individual/lib
LIBXFT_CONFIG    = CONFIG_X11
LIBXFT_DEPS      = xorg libexpat libxrenderer
LIBXFT_CONF_OPTS = --libdir=/lib/x86_64-dioOS-gnu
LIBXFT_INSTALL_CMDS = \
	$(MAKE) -C $(LIBXFT_DIR) DESTDIR=$(DISKDIR) install && \
	mkdir -p $(DISKDIR)/usr/share/pkgconfig && \
	find $(DISKDIR)/lib/x86_64-dioOS-gnu/pkgconfig/ -name "*.pc" -exec mv -t $(DISKDIR)/usr/share/pkgconfig/ {} + 2>/dev/null || true && \
	rmdir --ignore-fail-on-non-empty $(DISKDIR)/lib/x86_64-dioOS-gnu/pkgconfig/ 2>/dev/null || true

$(eval $(call autotools-package,libxft))
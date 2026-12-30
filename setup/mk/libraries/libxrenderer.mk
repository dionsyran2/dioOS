LIBXRENDERER_KIND      = lib
LIBXRENDERER_VERSION   = 0.9.11
LIBXRENDERER_TARBALL   = libXrender-$(LIBXRENDERER_VERSION).tar.xz
LIBXRENDERER_DIR       = $(TMPDIR)/libXrender-$(LIBXRENDERER_VERSION)
LIBXRENDERER_SITE      = https://www.x.org/archive/individual/lib
LIBXRENDERER_CONFIG    = CONFIG_X11
LIBXRENDERER_DEPS      = libx11
LIBXRENDERER_CONF_OPTS = --libdir=/lib/x86_64-dioOS-gnu
LIBXRENDERER_INSTALL_CMDS = \
	$(MAKE) -C $(LIBXRENDERER_DIR) DESTDIR=$(DISKDIR) install && \
	mkdir -p $(DISKDIR)/usr/share/pkgconfig && \
	find $(DISKDIR)/lib/x86_64-dioOS-gnu/pkgconfig/ -name "*.pc" -exec mv -t $(DISKDIR)/usr/share/pkgconfig/ {} + 2>/dev/null || true && \
	rmdir --ignore-fail-on-non-empty $(DISKDIR)/lib/x86_64-dioOS-gnu/pkgconfig/ 2>/dev/null || true

$(eval $(call autotools-package,libxrenderer))
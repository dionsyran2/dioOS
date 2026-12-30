LIBXPM_KIND      = lib
LIBXPM_VERSION   = 3.5.17
LIBXPM_TARBALL   = libXpm-$(LIBXPM_VERSION).tar.xz
LIBXPM_DIR       = $(TMPDIR)/libXpm-$(LIBXPM_VERSION)
LIBXPM_SITE      = https://www.x.org/releases/individual/lib
LIBXPM_CONFIG    = CONFIG_X11
LIBXPM_DEPS      = xorg libxt
LIBXPM_CONF_OPTS = --libdir=/lib/x86_64-dioOS-gnu --disable-open-zfile
LIBXPM_INSTALL_CMDS = \
	$(MAKE) -C $(LIBXPM_DIR) DESTDIR=$(DISKDIR) install && \
	mkdir -p $(DISKDIR)/usr/share/pkgconfig && \
	find $(DISKDIR)/lib/x86_64-dioOS-gnu/pkgconfig/ -name "*.pc" -exec mv -t $(DISKDIR)/usr/share/pkgconfig/ {} + 2>/dev/null || true && \
	rmdir --ignore-fail-on-non-empty $(DISKDIR)/lib/x86_64-dioOS-gnu/pkgconfig/ 2>/dev/null || true

$(eval $(call autotools-package,libxpm))
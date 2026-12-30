LIBXT_KIND      = lib
LIBXT_VERSION   = 1.3.0
LIBXT_TARBALL   = libXt-$(LIBXT_VERSION).tar.xz
LIBXT_DIR       = $(TMPDIR)/libXt-$(LIBXT_VERSION)
LIBXT_SITE      = https://www.x.org/releases/individual/lib
LIBXT_CONFIG    = CONFIG_X11
LIBXT_DEPS      = libice libsm
LIBXT_CONF_ENV  = CFLAGS="--sysroot=$(DISKDIR) -O2 -I$(DISKDIR)/usr/include -std=gnu17"
LIBXT_CONF_OPTS = --libdir=/lib/x86_64-dioOS-gnu --disable-malloc0returnsnull
LIBXT_INSTALL_CMDS = \
	$(MAKE) -C $(LIBXT_DIR) DESTDIR=$(DISKDIR) install && \
	mkdir -p $(DISKDIR)/usr/share/pkgconfig && \
	find $(DISKDIR)/lib/x86_64-dioOS-gnu/pkgconfig/ -name "*.pc" -exec mv -t $(DISKDIR)/usr/share/pkgconfig/ {} + 2>/dev/null || true && \
	rmdir --ignore-fail-on-non-empty $(DISKDIR)/lib/x86_64-dioOS-gnu/pkgconfig/ 2>/dev/null || true

$(eval $(call autotools-package,libxt))
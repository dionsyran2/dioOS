LIBSM_KIND      = lib
LIBSM_VERSION   = 1.2.4
LIBSM_TARBALL   = libSM-$(LIBSM_VERSION).tar.xz
LIBSM_DIR       = $(TMPDIR)/libSM-$(LIBSM_VERSION)
LIBSM_SITE      = https://www.x.org/releases/individual/lib
LIBSM_CONFIG    = CONFIG_X11
LIBSM_DEPS      = xorg libudev
LIBSM_CONF_OPTS = --libdir=/lib/x86_64-dioOS-gnu --with-pkgconfigdir=/usr/share/pkgconfig
LIBSM_INSTALL_CMDS = \
	$(MAKE) -C $(LIBSM_DIR) DESTDIR=$(DISKDIR) pkgconfigdir=/usr/lib/pkgconfig install && \
	mkdir -p $(DISKDIR)/usr/share/pkgconfig && \
	find $(DISKDIR)/usr/lib/pkgconfig/ -name "*.pc" -exec mv -t $(DISKDIR)/usr/share/pkgconfig/ {} + 2>/dev/null || true && \
	rmdir --ignore-fail-on-non-empty $(DISKDIR)/usr/lib/pkgconfig/ 2>/dev/null || true

$(eval $(call autotools-package,libsm))
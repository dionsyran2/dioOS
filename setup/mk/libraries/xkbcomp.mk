XKBCOMP_KIND      = lib
XKBCOMP_VERSION   = 1.4.6
XKBCOMP_TARBALL   = xkbcomp-$(XKBCOMP_VERSION).tar.xz
XKBCOMP_DIR       = $(TMPDIR)/xkbcomp-$(XKBCOMP_VERSION)
XKBCOMP_SITE      = https://www.x.org/releases/individual/app
XKBCOMP_CONFIG    = CONFIG_X11
XKBCOMP_DEPS      = xorg
XKBCOMP_CONF_ENV  = PREFIX=/usr
XKBCOMP_CONF_OPTS = --with-xkb-config-root=/usr/share/X11/xkb
XKBCOMP_INSTALL_CMDS = \
	$(MAKE) -C $(XKBCOMP_DIR) DESTDIR=$(DISKDIR) install && \
	mkdir -p $(DISKDIR)/usr/share/pkgconfig && \
	find $(DISKDIR)/usr/lib/pkgconfig/ -name "*.pc" -exec mv -t $(DISKDIR)/usr/share/pkgconfig/ {} + 2>/dev/null || true && \
	rmdir --ignore-fail-on-non-empty $(DISKDIR)/usr/lib/pkgconfig/ 2>/dev/null || true

$(eval $(call autotools-package,xkbcomp))
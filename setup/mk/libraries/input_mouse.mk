INPUT_MOUSE_KIND      = lib
INPUT_MOUSE_VERSION   = 1.9.3
INPUT_MOUSE_TARBALL   = xf86-input-mouse-$(INPUT_MOUSE_VERSION).tar.bz2
INPUT_MOUSE_DIR       = $(TMPDIR)/xf86-input-mouse-$(INPUT_MOUSE_VERSION)
INPUT_MOUSE_SITE      = https://www.x.org/releases/individual/driver
INPUT_MOUSE_CONFIG    = CONFIG_X11
INPUT_MOUSE_DEPS      = xorg libudev
INPUT_MOUSE_CONF_OPTS = --with-pkgconfigdir=/usr/share/pkgconfig
INPUT_MOUSE_INSTALL_CMDS = \
	$(MAKE) -C $(INPUT_MOUSE_DIR) DESTDIR=$(DISKDIR) pkgconfigdir=/usr/share/pkgconfig install && \
	mkdir -p $(DISKDIR)/usr/share/pkgconfig && \
	find $(DISKDIR)/usr/lib/pkgconfig/ -name "*.pc" -exec mv -t $(DISKDIR)/usr/share/pkgconfig/ {} + 2>/dev/null || true && \
	rmdir --ignore-fail-on-non-empty $(DISKDIR)/usr/lib/pkgconfig/ 2>/dev/null || true

$(eval $(call autotools-package,input_mouse))
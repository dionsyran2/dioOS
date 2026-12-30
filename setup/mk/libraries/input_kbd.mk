INPUT_KBD_KIND      = lib
INPUT_KBD_VERSION   = 1.9.0
INPUT_KBD_TARBALL   = xf86-input-keyboard-$(INPUT_KBD_VERSION).tar.bz2
INPUT_KBD_DIR       = $(TMPDIR)/xf86-input-keyboard-$(INPUT_KBD_VERSION)
INPUT_KBD_SITE      = https://www.x.org/releases/individual/driver
INPUT_KBD_CONFIG    = CONFIG_X11
INPUT_KBD_DEPS      = xorg libudev
INPUT_KBD_CONF_OPTS = --with-pkgconfigdir=/usr/share/pkgconfig
INPUT_KBD_INSTALL_CMDS = \
	$(MAKE) -C $(INPUT_KBD_DIR) DESTDIR=$(DISKDIR) pkgconfigdir=/usr/share/pkgconfig install && \
	mkdir -p $(DISKDIR)/usr/share/pkgconfig && \
	find $(DISKDIR)/usr/lib/pkgconfig/ -name "*.pc" -exec mv -t $(DISKDIR)/usr/share/pkgconfig/ {} + 2>/dev/null || true && \
	rmdir --ignore-fail-on-non-empty $(DISKDIR)/usr/lib/pkgconfig/ 2>/dev/null || true

$(eval $(call autotools-package,input_kbd))
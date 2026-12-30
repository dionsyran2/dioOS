LIBXKBFILE_KIND      = lib
LIBXKBFILE_VERSION   = 1.1.2
LIBXKBFILE_TARBALL   = libxkbfile-$(LIBXKBFILE_VERSION).tar.xz
LIBXKBFILE_DIR       = $(TMPDIR)/libxkbfile-$(LIBXKBFILE_VERSION)
LIBXKBFILE_SITE      = https://www.x.org/archive/individual/lib
LIBXKBFILE_CONFIG    = CONFIG_X11
LIBXKBFILE_DEPS      = libx11
LIBXKBFILE_CONF_ENV  = CFLAGS="-O2 -I$(DISKDIR)/usr/include/X11/fonts"
LIBXKBFILE_CONF_OPTS = --libdir=/lib/x86_64-dioOS-gnu
LIBXKBFILE_INSTALL_CMDS = \
	$(MAKE) -C $(LIBXKBFILE_DIR) DESTDIR=$(DISKDIR) install && \
	mkdir -p $(DISKDIR)/usr/share/pkgconfig && \
	find $(DISKDIR)/lib/x86_64-dioOS-gnu/pkgconfig/ -name "*.pc" -exec mv -t $(DISKDIR)/usr/share/pkgconfig/ {} + 2>/dev/null || true && \
	rmdir --ignore-fail-on-non-empty $(DISKDIR)/lib/x86_64-dioOS-gnu/pkgconfig/ 2>/dev/null || true

$(eval $(call autotools-package,libxkbfile))
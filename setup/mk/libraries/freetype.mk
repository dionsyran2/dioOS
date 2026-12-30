FREETYPE_KIND         = lib
FREETYPE_VERSION      = 2.13.2
FREETYPE_TARBALL      = freetype-$(FREETYPE_VERSION).tar.xz
FREETYPE_SITE         = https://download.savannah.gnu.org/releases/freetype
FREETYPE_CONFIG       = CONFIG_X11
FREETYPE_DEPS         = libx11 libpng
FREETYPE_CONF_OPTS    = --libdir=/lib/x86_64-dioOS-gnu --with-brotli=no --with-bzip2=no --with-harfbuzz=no
FREETYPE_MAKE_OPTS    = V=1
FREETYPE_INSTALL_CMDS = \
	$(MAKE) -C $(TMPDIR)/freetype-$(FREETYPE_VERSION) pkgconfigdir=/usr/share/pkgconfig DESTDIR=$(DISKDIR) install && \
	mkdir -p $(DISKDIR)/usr/share/pkgconfig && \
	find $(DISKDIR)/lib/x86_64-dioOS-gnu/pkgconfig/ -name "*.pc" -exec mv -t $(DISKDIR)/usr/share/pkgconfig/ {} + 2>/dev/null || true && \
	rmdir --ignore-fail-on-non-empty $(DISKDIR)/lib/x86_64-dioOS-gnu/pkgconfig/ 2>/dev/null || true

$(eval $(call autotools-package,freetype))
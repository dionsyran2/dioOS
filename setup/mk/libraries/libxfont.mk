LIBXFONT_KIND         = lib
LIBXFONT_VERSION      = 2.0.6
LIBXFONT_TARBALL      = libXfont2-$(LIBXFONT_VERSION).tar.xz
LIBXFONT_DIR          = $(TMPDIR)/libXfont2-$(LIBXFONT_VERSION)
LIBXFONT_SITE         = https://www.x.org/releases/individual/lib
LIBXFONT_CONFIG       = CONFIG_X11
LIBXFONT_DEPS         = libx11 libfontenc freetype xorgproto xtrans
LIBXFONT_CONF_ENV     = CFLAGS="-O2 -I$(DISKDIR)/usr/include/X11/fonts"
LIBXFONT_CONF_OPTS    = \
	--libdir=/lib/x86_64-dioOS-gnu \
	--disable-devel-docs \
	--with-pkgconfigdir=/usr/share/pkgconfig \
	Z_LIBS="-L$(DISKDIR)/usr/lib -lz" \
	BZ2_LIBS="-L$(DISKDIR)/usr/lib -lbz2"
LIBXFONT_INSTALL_OPTS = pkgconfigdir=/usr/share/pkgconfig

$(eval $(call autotools-package,libxfont))
LIBFONTENC_KIND      = lib
LIBFONTENC_VERSION   = 1.1.8
LIBFONTENC_TARBALL   = libfontenc-$(LIBFONTENC_VERSION).tar.xz
LIBFONTENC_SITE      = https://www.x.org/releases/individual/lib
LIBFONTENC_CONFIG    = CONFIG_X11
LIBFONTENC_DEPS      = glibc
LIBFONTENC_CONF_OPTS = \
	--libdir=/lib/x86_64-dioOS-gnu \
	--with-pkgconfigdir=/usr/share/pkgconfig \
	--with-png=yes \
	--with-zlib=yes \
	--with-brotli=no \
	--with-harfbuzz=no
LIBFONTENC_INSTALL_OPTS = pkgconfigdir=/usr/share/pkgconfig

$(eval $(call autotools-package,libfontenc))
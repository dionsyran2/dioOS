LIBTIFF_KIND         = lib
LIBTIFF_VERSION      = 4.6.0
LIBTIFF_TARBALL      = tiff-$(LIBTIFF_VERSION).tar.gz
LIBTIFF_DIR          = $(TMPDIR)/tiff-$(LIBTIFF_VERSION)
LIBTIFF_SITE         = https://download.osgeo.org/libtiff
LIBTIFF_DEPS         = glibc zlib libjpeg
LIBTIFF_CONF_OPTS    = --libdir=/lib/x86_64-dioOS-gnu --with-pkgconfigdir=/usr/share/pkgconfig --disable-webp --disable-zstd
LIBTIFF_INSTALL_OPTS = pkgconfigdir=/usr/share/pkgconfig

$(eval $(call autotools-package,libtiff))
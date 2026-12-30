LIBXML2_KIND         = lib
LIBXML2_VERSION      = 2.12.6
LIBXML2_TARBALL      = libxml2-$(LIBXML2_VERSION).tar.xz
LIBXML2_DIR          = $(TMPDIR)/libxml2-$(LIBXML2_VERSION)
LIBXML2_SITE         = https://download.gnome.org/sources/libxml2/2.12
LIBXML2_DEPS         = glibc
LIBXML2_CONF_OPTS    = --libdir=/lib/x86_64-dioOS-gnu --with-pkgconfigdir=/usr/share/pkgconfig --disable-static --without-python
LIBXML2_INSTALL_OPTS = pkgconfigdir=/usr/share/pkgconfig

$(eval $(call autotools-package,libxml2))
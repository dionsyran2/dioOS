LIBXINERAMA_KIND         = lib
LIBXINERAMA_VERSION      = 1.1.5
LIBXINERAMA_TARBALL      = libXinerama-$(LIBXINERAMA_VERSION).tar.xz
LIBXINERAMA_DIR          = $(TMPDIR)/libXinerama-$(LIBXINERAMA_VERSION)
LIBXINERAMA_SITE         = https://www.x.org/releases/individual/lib
LIBXINERAMA_CONFIG       = CONFIG_X11
LIBXINERAMA_DEPS         = xorg libexpat
LIBXINERAMA_CONF_OPTS    = --libdir=/lib/x86_64-dioOS-gnu --with-pkgconfigdir=/usr/share/pkgconfig
LIBXINERAMA_INSTALL_OPTS = pkgconfigdir=/usr/share/pkgconfig

$(eval $(call autotools-package,libxinerama))
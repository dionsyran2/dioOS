LIBXAW_KIND         = lib
LIBXAW_VERSION      = 1.0.16
LIBXAW_TARBALL      = libXaw-$(LIBXAW_VERSION).tar.xz
LIBXAW_DIR          = $(TMPDIR)/libXaw-$(LIBXAW_VERSION)
LIBXAW_SITE         = https://www.x.org/archive/individual/lib
LIBXAW_CONFIG       = CONFIG_X11
LIBXAW_DEPS         = glibc libxt libxmu libxpm libxext
LIBXAW_CONF_OPTS    = --libdir=/lib/x86_64-dioOS-gnu
LIBXAW_INSTALL_OPTS = pkgconfigdir=/usr/share/pkgconfig

$(eval $(call autotools-package,libxaw))
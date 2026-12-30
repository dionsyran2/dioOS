LIBXMU_KIND         = lib
LIBXMU_VERSION      = 1.2.1
LIBXMU_TARBALL      = libXmu-$(LIBXMU_VERSION).tar.xz
LIBXMU_DIR          = $(TMPDIR)/libXmu-$(LIBXMU_VERSION)
LIBXMU_SITE         = https://www.x.org/releases/individual/lib
LIBXMU_CONFIG       = CONFIG_X11
LIBXMU_DEPS         = xorg
LIBXMU_CONF_OPTS    = --libdir=/lib/x86_64-dioOS-gnu --with-pkgconfigdir=/usr/share/pkgconfig
LIBXMU_INSTALL_OPTS = pkgconfigdir=/usr/share/pkgconfig

$(eval $(call autotools-package,libxmu))
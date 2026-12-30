UTIL_MACROS_KIND         = lib
UTIL_MACROS_VERSION      = 1.20.0
UTIL_MACROS_TARBALL      = util-macros-$(UTIL_MACROS_VERSION).tar.xz
UTIL_MACROS_DIR          = $(TMPDIR)/util-macros-$(UTIL_MACROS_VERSION)
UTIL_MACROS_SITE         = https://www.x.org/archive/individual/util
UTIL_MACROS_CONFIG       = CONFIG_X11
UTIL_MACROS_CONF_OPTS    = --with-pkgconfigdir=/usr/share/pkgconfig
UTIL_MACROS_INSTALL_OPTS = pkgconfigdir=/usr/share/pkgconfig

$(eval $(call autotools-package,util_macros))
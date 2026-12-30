XTRANS_KIND         = lib
XTRANS_VERSION      = 1.5.0
XTRANS_TARBALL      = xtrans-$(XTRANS_VERSION).tar.xz
XTRANS_DIR          = $(TMPDIR)/xtrans-$(XTRANS_VERSION)
XTRANS_SITE         = https://www.x.org/archive/individual/lib
XTRANS_CONFIG       = CONFIG_X11
XTRANS_DEPS         = glibc util_macros
XTRANS_CONF_OPTS    = --with-pkgconfigdir=/usr/share/pkgconfig
XTRANS_INSTALL_OPTS = pkgconfigdir=/usr/share/pkgconfig

$(eval $(call autotools-package,xtrans))
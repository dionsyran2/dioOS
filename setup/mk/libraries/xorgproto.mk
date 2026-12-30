XORGPROTO_KIND         = lib
XORGPROTO_VERSION      = 2024.1
XORGPROTO_TARBALL      = xorgproto-$(XORGPROTO_VERSION).tar.xz
XORGPROTO_DIR          = $(TMPDIR)/xorgproto-$(XORGPROTO_VERSION)
XORGPROTO_SITE         = https://www.x.org/archive/individual/proto
XORGPROTO_CONFIG       = CONFIG_X11
XORGPROTO_DEPS         = glibc util_macros
XORGPROTO_CONF_OPTS    = --with-pkgconfigdir=/usr/share/pkgconfig
XORGPROTO_INSTALL_OPTS = pkgconfigdir=/usr/share/pkgconfig

$(eval $(call autotools-package,xorgproto))
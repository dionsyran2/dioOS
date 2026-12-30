XCBPROTO_KIND         = lib
XCBPROTO_VERSION      = 1.16.0
XCBPROTO_TARBALL      = xcb-proto-$(XCBPROTO_VERSION).tar.xz
XCBPROTO_DIR          = $(TMPDIR)/xcb-proto-$(XCBPROTO_VERSION)
XCBPROTO_SITE         = https://xorg.freedesktop.org/archive/individual/proto
XCBPROTO_CONFIG       = CONFIG_X11
XCBPROTO_DEPS         = glibc util_macros
XCBPROTO_CONF_OPTS    = --with-pkgconfigdir=/usr/share/pkgconfig
XCBPROTO_INSTALL_OPTS = pkgconfigdir=/usr/share/pkgconfig

$(eval $(call autotools-package,xcbproto))
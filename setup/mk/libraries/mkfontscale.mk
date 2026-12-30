MKFONTSCALE_KIND         = lib
MKFONTSCALE_VERSION      = 1.2.2
MKFONTSCALE_TARBALL      = mkfontscale-$(MKFONTSCALE_VERSION).tar.xz
MKFONTSCALE_DIR          = $(TMPDIR)/mkfontscale-$(MKFONTSCALE_VERSION)
MKFONTSCALE_SITE         = https://www.x.org/pub/individual/app
MKFONTSCALE_CONFIG       = CONFIG_X11
MKFONTSCALE_CONF_OPTS    = --with-pkgconfigdir=/usr/share/pkgconfig
MKFONTSCALE_INSTALL_OPTS = pkgconfigdir=/usr/share/pkgconfig

$(eval $(call autotools-package,mkfontscale))
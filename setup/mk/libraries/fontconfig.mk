FONTCONFIG_KIND         = lib
FONTCONFIG_VERSION      = 2.14.2
FONTCONFIG_SITE         = https://www.freedesktop.org/software/fontconfig/release
FONTCONFIG_CONFIG       = CONFIG_X11
FONTCONFIG_DEPS         = xorg libexpat
FONTCONFIG_CONF_OPTS    = --disable-docs --disable-nls --libdir=/lib/x86_64-dioOS-gnu --with-pkgconfigdir=/usr/share/pkgconfig
FONTCONFIG_INSTALL_OPTS = pkgconfigdir=/usr/share/pkgconfig

$(eval $(call autotools-package,fontconfig))
ATK_KIND    = lib
ATK_VERSION = 2.20.0
ATK_TARBALL = atk-$(ATK_VERSION).tar.xz
ATK_SITE    = https://download.gnome.org/sources/atk/2.20
ATK_CONFIG  = CONFIG_X11
ATK_DEPS    = glib
ATK_CONF_ENV = \
	CPPFLAGS="-I$(DISKDIR)/usr/include -I$(DISKDIR)/usr/include/glib-2.0 -I$(DISKDIR)/usr/lib/glib-2.0/include -I$(DISKDIR)/usr/include/cairo" \
	CFLAGS="-O2 -Wno-error=incompatible-pointer-types -DGLIB_DISABLE_DEPRECATION_WARNINGS -I$(DISKDIR)/usr/include"
ATK_CONF_OPTS    = --build=x86_64-pc-linux-gnu --disable-introspection --with-pkgconfigdir=/usr/share/pkgconfig
ATK_MAKE_OPTS    = GLIB_MKENUMS="$(DISKDIR)/usr/bin/glib-mkenums" GLIB_GENMARSHAL="$(DISKDIR)/usr/bin/glib-genmarshal"
ATK_INSTALL_OPTS = pkgconfigdir=/usr/share/pkgconfig

$(eval $(call autotools-package,atk))
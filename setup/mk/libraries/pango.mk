PANGO_KIND    = lib
PANGO_VERSION = 1.28.4
PANGO_TARBALL = pango-$(PANGO_VERSION).tar.bz2
PANGO_DIR     = $(TMPDIR)/pango-$(PANGO_VERSION)
PANGO_SITE    = https://download.gnome.org/sources/pango/1.28
PANGO_CONFIG  = CONFIG_X11
PANGO_DEPS    = glib cairo
PANGO_CONF_ENV = \
	CPPFLAGS="-I$(DISKDIR)/usr/include -I$(DISKDIR)/usr/include/glib-2.0 -I$(DISKDIR)/usr/lib/glib-2.0/include -I$(DISKDIR)/usr/include/cairo" \
	CFLAGS="-O2 -Wno-error=incompatible-pointer-types -DGLIB_DISABLE_DEPRECATION_WARNINGS -I$(DISKDIR)/usr/include" \
	CXXFLAGS="--sysroot=$(DISKDIR) -O2 -std=gnu++98 -I$(DISKDIR)/usr/include"
PANGO_CONF_OPTS    = --build=x86_64-pc-linux-gnu --disable-introspection --with-x
PANGO_MAKE_OPTS    = GLIB_MKENUMS="$(DISKDIR)/usr/bin/glib-mkenums" GLIB_GENMARSHAL="$(DISKDIR)/usr/bin/glib-genmarshal"
PANGO_INSTALL_OPTS = pkgconfigdir=/usr/share/pkgconfig

$(eval $(call autotools-package,pango))
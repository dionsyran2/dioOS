GDK_PIXBUF_KIND    = lib
GDK_PIXBUF_VERSION = 2.26.5
GDK_PIXBUF_TARBALL = gdk-pixbuf-$(GDK_PIXBUF_VERSION).tar.xz
GDK_PIXBUF_DIR     = $(TMPDIR)/gdk-pixbuf-$(GDK_PIXBUF_VERSION)
GDK_PIXBUF_SITE    = https://download.gnome.org/sources/gdk-pixbuf/2.26
GDK_PIXBUF_CONFIG  = CONFIG_X11
GDK_PIXBUF_DEPS    = glib libpng libtiff
GDK_PIXBUF_CONF_ENV = \
	CPPFLAGS="-I$(DISKDIR)/usr/include -I$(DISKDIR)/usr/include/glib-2.0 -I$(DISKDIR)/usr/lib/glib-2.0/include -I$(DISKDIR)/usr/include/cairo" \
	CFLAGS="-O2 -Wno-error=incompatible-pointer-types -DGLIB_DISABLE_DEPRECATION_WARNINGS -I$(DISKDIR)/usr/include"
GDK_PIXBUF_CONF_OPTS    = --build=x86_64-pc-linux-gnu --disable-introspection --with-libpng gio_can_sniff=yes
GDK_PIXBUF_MAKE_OPTS    = GLIB_MKENUMS="$(DISKDIR)/usr/bin/glib-mkenums" GLIB_GENMARSHAL="$(DISKDIR)/usr/bin/glib-genmarshal"
GDK_PIXBUF_INSTALL_OPTS = pkgconfigdir=/usr/share/pkgconfig

$(eval $(call autotools-package,gdk_pixbuf))
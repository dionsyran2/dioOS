GDK2_KIND    = lib
GDK2_VERSION = 2.24.33
GDK2_TARBALL = gtk+-$(GDK2_VERSION).tar.xz
GDK2_DIR     = $(TMPDIR)/gtk+-$(GDK2_VERSION)
GDK2_SITE    = https://download.gnome.org/sources/gtk+/2.24
GDK2_CONFIG  = CONFIG_X11
GDK2_DEPS    = xorg glib cairo pango atk gdk_pixbuf
GDK2_CONF_ENV = \
	CPPFLAGS="--sysroot=$(DISKDIR) -O2 -fpermissive -Wno-error=implicit-int -Wno-error=incompatible-pointer-types -DGLIB_DISABLE_DEPRECATION_WARNINGS -I$(DISKDIR)/usr/include -I$(DISKDIR)/usr/include/cairo -I$(DISKDIR)/usr/include/glib-2.0 -I$(DISKDIR)/usr/lib/glib-2.0/include -I$(DISKDIR)/usr/include/pango-1.0 -I$(DISKDIR)/usr/include/gdk-pixbuf-2.0 -I$(DISKDIR)/usr/include/gio-unix-2.0 -I$(DISKDIR)/usr/include/atk-1.0" \
	CFLAGS="-O2 -fpermissive -Wno-error=implicit-int -Wno-error=incompatible-pointer-types -DGLIB_DISABLE_DEPRECATION_WARNINGS -I$(DISKDIR)/usr/include -I$(DISKDIR)/usr/include/cairo -I$(DISKDIR)/usr/include/glib-2.0 -I$(DISKDIR)/usr/lib/glib-2.0/include -I$(DISKDIR)/usr/include/pango-1.0 -I$(DISKDIR)/usr/include/gdk-pixbuf-2.0 -I$(DISKDIR)/usr/include/gio-unix-2.0 -I$(DISKDIR)/usr/include/atk-1.0" \
	LDFLAGS="-L$(DISKDIR)/lib/x86_64-dioOS-gnu -L$(DISKDIR)/usr/lib -Wl,-rpath-link=$(DISKDIR)/lib/x86_64-dioOS-gnu -Wl,-rpath-link=$(DISKDIR)/usr/lib -no-pie"
GDK2_CONF_OPTS    = --build=x86_64-pc-linux-gnu --disable-introspection --with-gdktarget=x11
GDK2_MAKE_OPTS    = GLIB_MKENUMS="$(DISKDIR)/usr/bin/glib-mkenums" GLIB_GENMARSHAL="$(DISKDIR)/usr/bin/glib-genmarshal"
GDK2_INSTALL_OPTS = pkgconfigdir=/usr/share/pkgconfig

$(eval $(call autotools-package,gdk2))
LEAFPAD_VERSION  = 0.8.17
LEAFPAD_SITE     = https://download-mirror.savannah.gnu.org/releases/leafpad
LEAFPAD_CONFIG   = CONFIG_LEAFPAD
LEAFPAD_DEPS     = gdk2
LEAFPAD_CONF_ENV = \
	CPPFLAGS="--sysroot=$(DISKDIR) -I$(DISKDIR)/usr/include -I$(DISKDIR)/usr/include/gtk-2.0 -I$(DISKDIR)/usr/include/glib-2.0 -I$(DISKDIR)/usr/lib/glib-2.0/include -I$(DISKDIR)/usr/include/cairo -I$(DISKDIR)/usr/include/pango-1.0 -I$(DISKDIR)/usr/lib/gtk-2.0/include -I$(DISKDIR)/usr/include/gdk-pixbuf-2.0 -I$(DISKDIR)/usr/include/gio-unix-2.0 -I$(DISKDIR)/usr/include/atk-1.0" \
	CFLAGS="--sysroot=$(DISKDIR) -O2 -I$(DISKDIR)/usr/include -I$(DISKDIR)/usr/include/gtk-2.0 -I$(DISKDIR)/usr/include/glib-2.0 -I$(DISKDIR)/usr/lib/glib-2.0/include -I$(DISKDIR)/usr/include/cairo -I$(DISKDIR)/usr/include/pango-1.0 -I$(DISKDIR)/usr/lib/gtk-2.0/include -I$(DISKDIR)/usr/include/gdk-pixbuf-2.0 -I$(DISKDIR)/usr/include/gio-unix-2.0 -I$(DISKDIR)/usr/include/atk-1.0"

$(eval $(call autotools-package,leafpad))
LIB_PACKAGES += build_gdk2

GDK2+_VERSION = gtk+-2.24.33
GDK2+_TARBALL = $(GDK2+_VERSION).tar.xz
GDK2+_URL = https://download.gnome.org/sources/gtk+/2.24/$(GDK2+_TARBALL)

build_gdk2: build_xorg build_glib build_cairo build_pango build_atk build_gdk_pixbuf
ifeq ($(CONFIG_X11),y)
ifeq ($(DISABLE_ALL),y)

ifeq ($(BUILD_GDK2),y)
	$(MAKE) make_gdk2
endif

else
	$(MAKE) make_gdk2
endif
endif

make_gdk2:
	@echo "Building gtk+2 ..."
	@if [ ! -f $(TMPDIR)/$(GDK2+_TARBALL) ]; then wget -P $(TMPDIR) $(GDK2+_URL); fi
	@tar -C $(TMPDIR) -xf $(TMPDIR)/$(GDK2+_TARBALL)
	
	find $(DISKDIR) -name "*.la" -delete

	cd $(TMPDIR)/$(GDK2+_VERSION) && \
	PKG_CONFIG_DIR="" \
	PKG_CONFIG_SYSROOT_DIR="$(DISKDIR)" \
	PKG_CONFIG_LIBDIR="$(DISKDIR)/usr/share/pkgconfig:$(DISKDIR)/usr/lib/pkgconfig" \
	./configure --prefix=/usr \
		--host=$(TARGET_ARCH) \
		--build=x86_64-pc-linux-gnu \
		--with-sysroot=$(DISKDIR) \
		--disable-introspection \
		--with-gdktarget=x11 \
		CPPFLAGS="--sysroot=$(DISKDIR) -O2 -fpermissive -Wno-error=implicit-int -Wno-error=incompatible-pointer-types -DGLIB_DISABLE_DEPRECATION_WARNINGS -I$(DISKDIR)/usr/include -I$(DISKDIR)/usr/include/cairo  -I$(DISKDIR)/usr/include/glib-2.0  -I$(DISKDIR)/usr/lib/glib-2.0/include -I$(DISKDIR)/usr/include/pango-1.0 -I$(DISKDIR)/usr/include/gdk-pixbuf-2.0 -I$(DISKDIR)/usr/include/gio-unix-2.0 -I$(DISKDIR)/usr/include/atk-1.0" \
		CFLAGS="-O2 -fpermissive -Wno-error=implicit-int -Wno-error=incompatible-pointer-types -DGLIB_DISABLE_DEPRECATION_WARNINGS -I$(DISKDIR)/usr/include -I$(DISKDIR)/usr/include/cairo  -I$(DISKDIR)/usr/include/glib-2.0  -I$(DISKDIR)/usr/lib/glib-2.0/include -I$(DISKDIR)/usr/include/pango-1.0 -I$(DISKDIR)/usr/include/gdk-pixbuf-2.0 -I$(DISKDIR)/usr/include/gio-unix-2.0 -I$(DISKDIR)/usr/include/atk-1.0" \
		LDFLAGS="-L$(DISKDIR)/lib/x86_64-dioOS-gnu -L$(DISKDIR)/usr/lib -Wl,-rpath-link=$(DISKDIR)/lib/x86_64-dioOS-gnu -Wl,-rpath-link=$(DISKDIR)/usr/lib -no-pie"

	$(MAKE) -C $(TMPDIR)/$(GDK2+_VERSION) -j$(NPROC) \
		GLIB_MKENUMS="$(DISKDIR)/usr/bin/glib-mkenums" \
		GLIB_GENMARSHAL="$(DISKDIR)/usr/bin/glib-genmarshal"
	$(MAKE) -C $(TMPDIR)/$(GDK2+_VERSION) pkgconfigdir=/usr/share/pkgconfig DESTDIR=$(DISKDIR) install
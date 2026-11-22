LIB_PACKAGES += build_gdk_pixbuf

GDK_PIXBUF_VERSION = gdk-pixbuf-2.26.5
GDK_PIXBUF_TARBALL = $(GDK_PIXBUF_VERSION).tar.xz
GDK_PIXBUF_URL = https://download.gnome.org/sources/gdk-pixbuf/2.26/$(GDK_PIXBUF_TARBALL)

build_gdk_pixbuf: build_glib build_libpng build_libtiff
ifeq ($(CONFIG_X11),y)
ifeq ($(DISABLE_ALL),y)

ifeq ($(BUILD_GDK_PIXBUF),y)
	$(MAKE) make_gdk_pixbuf
endif

else
	$(MAKE) make_gdk_pixbuf
endif
endif

make_gdk_pixbuf: 
	@echo "Building GdkPixbuf..."
	@if [ ! -f $(TMPDIR)/$(GDK_PIXBUF_TARBALL) ]; then wget -P $(TMPDIR) $(GDK_PIXBUF_URL); fi
	@tar -C $(TMPDIR) -xf $(TMPDIR)/$(GDK_PIXBUF_TARBALL)

	find $(DISKDIR) -name "*.la" -delete

	cd $(TMPDIR)/$(GDK_PIXBUF_VERSION) && \
	PKG_CONFIG_DIR="" \
	PKG_CONFIG_PATH="$(DISKDIR)/usr/lib/pkgconfig:$(DISKDIR)/usr/share/pkgconfig" \
	PKG_CONFIG_LIBDIR="$(DISKDIR)/usr/lib/pkgconfig:$(DISKDIR)/usr/share/pkgconfig" \
	PKG_CONFIG_SYSROOT_DIR="$(DISKDIR)" \
	./configure --prefix=/usr \
		--host=$(TARGET_ARCH) \
		--build=x86_64-pc-linux-gnu \
		--with-sysroot=$(DISKDIR) \
		--disable-introspection \
		--with-libpng \
		PKG_CONFIG="pkg-config" \
		CPPFLAGS="-I$(DISKDIR)/usr/include -I$(DISKDIR)/usr/include/glib-2.0 -I$(DISKDIR)/usr/lib/glib-2.0/include -I$(DISKDIR)/usr/include/cairo" \
		CFLAGS="-O2 -Wno-error=incompatible-pointer-types -DGLIB_DISABLE_DEPRECATION_WARNINGS -I$(DISKDIR)/usr/include" \
		LDFLAGS="-L$(DISKDIR)/lib/x86_64-dioOS-gnu -L$(DISKDIR)/usr/lib -Wl,-rpath-link=$(DISKDIR)/lib/x86_64-dioOS-gnu -Wl,-rpath-link=$(DISKDIR)/usr/lib" \
		gio_can_sniff=yes

	$(MAKE) -C $(TMPDIR)/$(GDK_PIXBUF_VERSION) \
		GLIB_MKENUMS="$(DISKDIR)/usr/bin/glib-mkenums" \
		GLIB_GENMARSHAL="$(DISKDIR)/usr/bin/glib-genmarshal" \
		-j$(NPROC)
		
	$(MAKE) -C $(TMPDIR)/$(GDK_PIXBUF_VERSION) pkgconfigdir=/usr/share/pkgconfig DESTDIR=$(DISKDIR) install
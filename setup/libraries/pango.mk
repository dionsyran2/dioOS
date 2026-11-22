LIB_PACKAGES += build_pango

PANGO_VERSION = pango-1.28.4
PANGO_TARBALL = $(PANGO_VERSION).tar.bz2
PANGO_URL = https://download.gnome.org/sources/pango/1.28/$(PANGO_TARBALL)

# Add cairo to the dependency chain here
build_pango: build_glib build_cairo
ifeq ($(CONFIG_X11),y)
ifeq ($(DISABLE_ALL),y)

ifeq ($(BUILD_PANGO),y)
	$(MAKE) make_pango
endif

else
	$(MAKE) make_pango
endif
endif

make_pango:
	@echo "Building pango..."  
	@if [ ! -f $(TMPDIR)/$(PANGO_TARBALL) ]; then wget -P $(TMPDIR) $(PANGO_URL); fi
	@tar -C $(TMPDIR) -xf $(TMPDIR)/$(PANGO_TARBALL)

	find $(DISKDIR) -name "*.la" -delete

	cd $(TMPDIR)/$(PANGO_VERSION) && \
	PKG_CONFIG_DIR="" \
	PKG_CONFIG_PATH="$(DISKDIR)/usr/lib/pkgconfig:$(DISKDIR)/usr/share/pkgconfig" \
	PKG_CONFIG_LIBDIR="$(DISKDIR)/usr/lib/pkgconfig:$(DISKDIR)/usr/share/pkgconfig" \
	PKG_CONFIG_SYSROOT_DIR="$(DISKDIR)" \
	./configure \
		--prefix=/usr \
		--host=$(TARGET_ARCH) \
		--build=x86_64-pc-linux-gnu \
		--disable-introspection \
		--with-x \
		PKG_CONFIG="pkg-config" \
		CPPFLAGS="-I$(DISKDIR)/usr/include -I$(DISKDIR)/usr/include/glib-2.0 -I$(DISKDIR)/usr/lib/glib-2.0/include -I$(DISKDIR)/usr/include/cairo" \
		CFLAGS="-O2 -Wno-error=incompatible-pointer-types -DGLIB_DISABLE_DEPRECATION_WARNINGS -I$(DISKDIR)/usr/include" \
		LDFLAGS="-L$(DISKDIR)/lib/x86_64-dioOS-gnu -L$(DISKDIR)/usr/lib -Wl,-rpath-link=$(DISKDIR)/lib/x86_64-dioOS-gnu -Wl,-rpath-link=$(DISKDIR)/usr/lib"

	$(MAKE) -C $(TMPDIR)/$(PANGO_VERSION) \
		GLIB_MKENUMS="$(DISKDIR)/usr/bin/glib-mkenums" \
		GLIB_GENMARSHAL="$(DISKDIR)/usr/bin/glib-genmarshal"
		
	$(MAKE) -C $(TMPDIR)/$(PANGO_VERSION) pkgconfigdir=/usr/share/pkgconfig DESTDIR=$(DISKDIR) install
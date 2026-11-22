PACKAGES += build_leafpad

LEAFPAD_VERSION =  leafpad-0.8.17
LEAFPAD_TARBALL = $(LEAFPAD_VERSION).tar.gz
LEAFPAD_URL = https://download-mirror.savannah.gnu.org/releases/leafpad/$(LEAFPAD_TARBALL)

build_leafpad: build_gdk2
ifeq ($(CONFIG_LEAFPAD),y)

ifeq ($(DISABLE_ALL),y)

ifeq ($(BUILD_LEAFPAD),y)
	$(MAKE) make_leafpad
endif

else
	$(MAKE) make_leafpad
endif
endif

make_leafpad:
	@echo "Building leafpad..."
	@if [ ! -f $(TMPDIR)/$(LEAFPAD_TARBALL) ]; then wget -P $(TMPDIR) $(LEAFPAD_URL); fi
	@tar -C $(TMPDIR) -xf $(TMPDIR)/$(LEAFPAD_TARBALL)
	
	cd $(TMPDIR)/$(LEAFPAD_VERSION) && \
	PKG_CONFIG_DIR="" \
	PKG_CONFIG_PATH="$(DISKDIR)/usr/lib/pkgconfig:$(DISKDIR)/usr/share/pkgconfig" \
	PKG_CONFIG_LIBDIR="$(DISKDIR)/usr/lib/pkgconfig:$(DISKDIR)/usr/share/pkgconfig" \
	PKG_CONFIG_SYSROOT_DIR="$(DISKDIR)" \
	./configure \
		--prefix=/usr \
		--host=$(TARGET_ARCH) \
		--with-sysroot=$(DISKDIR) \
		PKG_CONFIG="pkg-config" \
		CC="$(CROSS_GCC)" \
		CPPFLAGS="--sysroot=$(DISKDIR)  -I$(DISKDIR)/usr/include -I$(DISKDIR)/usr/include/gtk-2.0 -I$(DISKDIR)/usr/include/glib-2.0  -I$(DISKDIR)/usr/lib/glib-2.0/include -I$(DISKDIR)/usr/include/cairo -I$(DISKDIR)/usr/include/pango-1.0 -I$(DISKDIR)/usr/lib/gtk-2.0/include -I$(DISKDIR)/usr/include/gdk-pixbuf-2.0 -I$(DISKDIR)/usr/include/gio-unix-2.0 -I$(DISKDIR)/usr/include/atk-1.0" \
		CFLAGS="--sysroot=$(DISKDIR) -O2 -I$(DISKDIR)/usr/include -I$(DISKDIR)/usr/include/gtk-2.0 -I$(DISKDIR)/usr/include/glib-2.0  -I$(DISKDIR)/usr/lib/glib-2.0/include -I$(DISKDIR)/usr/include/cairo -I$(DISKDIR)/usr/include/pango-1.0 -I$(DISKDIR)/usr/lib/gtk-2.0/include -I$(DISKDIR)/usr/include/gdk-pixbuf-2.0 -I$(DISKDIR)/usr/include/gio-unix-2.0 -I$(DISKDIR)/usr/include/atk-1.0" \
		LDFLAGS="-L$(DISKDIR)/lib/x86_64-dioOS-gnu -L$(DISKDIR)/usr/lib -Wl,-rpath-link=$(DISKDIR)/lib/x86_64-dioOS-gnu"

	$(MAKE) -C $(TMPDIR)/$(LEAFPAD_VERSION) -j$(NPROC)
	$(MAKE) -C $(TMPDIR)/$(LEAFPAD_VERSION) DESTDIR=$(DISKDIR) install
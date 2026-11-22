LIB_PACKAGES += build_cairo

CAIRO_GIT = https://github.com/msteinert/cairo.git
CAIRO_PATH := $(TMPDIR)/cairo

build_cairo: build_glib build_libpng build_freetype build_pixman build_libexpat
ifeq ($(CONFIG_X11),y)
ifeq ($(DISABLE_ALL),y)

ifeq ($(BUILD_CAIRO),y)
	$(MAKE) make_cairo
endif

else
	$(MAKE) make_cairo
endif
endif

make_cairo: 
	@echo "Building cairo..."
	@rm -rf $(CAIRO_PATH)
	@git clone $(CAIRO_GIT) $(CAIRO_PATH)

	find $(DISKDIR) -name "*.la" -delete

	cd $(CAIRO_PATH) && \
	NOCONFIGURE=1 PATH=".:$(PATH)" ./autogen.sh && \
	PKG_CONFIG_DIR="" \
	PKG_CONFIG_PATH="$(DISKDIR)/usr/lib/pkgconfig:$(DISKDIR)/usr/share/pkgconfig" \
	PKG_CONFIG_LIBDIR="$(DISKDIR)/usr/lib/pkgconfig:$(DISKDIR)/usr/share/pkgconfig" \
	PKG_CONFIG_SYSROOT_DIR="$(DISKDIR)" \
	pixman_CFLAGS="-I$(DISKDIR)/usr/include/pixman-1" \
	pixman_LIBS="-L$(DISKDIR)/usr/lib -lpixman-1 -lm" \
	freetype2_CFLAGS="-I$(DISKDIR)/usr/include/freetype2 -I$(DISKDIR)/usr/include" \
	freetype2_LIBS="-L$(DISKDIR)/usr/lib -lfreetype" \
	./configure --prefix=/usr \
		--host=$(TARGET_ARCH) \
		--with-sysroot=$(DISKDIR) \
		--enable-xlib \
		--enable-ft \
		--enable-fc \
		--enable-png \
		--enable-pdf \
		--disable-gobject \
		--disable-gtk-doc \
		PKG_CONFIG="pkg-config" \
		CC="$(CROSS_GCC)" \
		CPPFLAGS="-I$(DISKDIR)/usr/include" \
		CFLAGS="-O2 -I$(DISKDIR)/usr/include" \
		LDFLAGS="-L$(DISKDIR)/lib/x86_64-dioOS-gnu -L$(DISKDIR)/usr/lib -Wl,-rpath-link=$(DISKDIR)/lib/x86_64-dioOS-gnu -Wl,-rpath-link=$(DISKDIR)/usr/lib -Wl,-rpath-link=$(DISKDIR)/lib"

	$(MAKE) -C $(CAIRO_PATH) -j$(NPROC)
	$(MAKE) -C $(CAIRO_PATH) pkgconfigdir=/usr/share/pkgconfig DESTDIR=$(DISKDIR) install
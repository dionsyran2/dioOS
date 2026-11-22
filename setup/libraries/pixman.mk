LIB_PACKAGES += build_pixman

PIXMAN_VERSION = pixman-0.42.2
PIXMAN_URL = https://xorg.freedesktop.org/archive/individual/lib/$(PIXMAN_VERSION).tar.gz

build_pixman: build_libx11
ifeq ($(CONFIG_X11),y)
ifeq ($(DISABLE_ALL),y)

ifeq ($(BUILD_PIXMAN),y)
	$(MAKE) make_pixman
endif

else
	$(MAKE) make_pixman
endif
endif

make_pixman:
	@echo "Building pixman..."
	@if [ ! -f $(TMPDIR)/$(PIXMAN_VERSION).tar.gz ]; then wget -P $(TMPDIR) $(PIXMAN_URL); fi
	@tar -C $(TMPDIR) -xf $(TMPDIR)/$(PIXMAN_VERSION).tar.gz
	
	cd $(TMPDIR)/$(PIXMAN_VERSION) && \
	PKG_CONFIG_DIR="" \
	PKG_CONFIG_PATH="$(DISKDIR)/usr/lib/pkgconfig:$(DISKDIR)/usr/share/pkgconfig" \
	PKG_CONFIG_LIBDIR="$(DISKDIR)/usr/lib/pkgconfig:$(DISKDIR)/usr/share/pkgconfig" \
	PKG_CONFIG_SYSROOT_DIR="$(DISKDIR)" \
	./configure \
		--prefix=/usr \
		--libdir=/lib/x86_64-dioOS-gnu \
		--host=$(TARGET_ARCH) \
		--with-sysroot=$(DISKDIR) \
		--disable-gtk \
		--disable-libpng \
		PKG_CONFIG="pkg-config" \
		CPPFLAGS="--sysroot=$(DISKDIR) -I$(DISKDIR)/usr/include" \
		CFLAGS="--sysroot=$(DISKDIR) -O2 -I$(DISKDIR)/usr/include" \
		LDFLAGS="-L$(DISKDIR)/lib/x86_64-dioOS-gnu -L$(DISKDIR)/usr/lib -Wl,-rpath-link=$(DISKDIR)/lib/x86_64-dioOS-gnu" \
		LIBS="-lm"

	$(MAKE) -C $(TMPDIR)/$(PIXMAN_VERSION) -j$(NPROC)
	$(MAKE) -C $(TMPDIR)/$(PIXMAN_VERSION) pkgconfigdir=/usr/share/pkgconfig DESTDIR=$(DISKDIR) install
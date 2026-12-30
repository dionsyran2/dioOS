LIBJPEG_KIND    = lib
LIBJPEG_VERSION = 3.0.1
LIBJPEG_TARBALL = libjpeg-turbo-$(LIBJPEG_VERSION).tar.gz
LIBJPEG_DIR     = $(TMPDIR)/libjpeg-turbo-$(LIBJPEG_VERSION)
LIBJPEG_URL     = https://github.com/libjpeg-turbo/libjpeg-turbo/archive/refs/tags/$(LIBJPEG_VERSION).tar.gz
LIBJPEG_DEPS    = glibc

LIBJPEG_FETCH_CMDS = \
	if [ ! -f $(TMPDIR)/$(LIBJPEG_TARBALL) ]; then wget -O $(TMPDIR)/$(LIBJPEG_TARBALL) $(LIBJPEG_URL); fi

LIBJPEG_EXTRACT_CMDS = \
	rm -rf $(LIBJPEG_DIR) && tar -C $(TMPDIR) -xf $(TMPDIR)/$(LIBJPEG_TARBALL)

LIBJPEG_CONFIGURE_CMDS = \
	mkdir -p $(LIBJPEG_DIR)/build && \
	cd $(LIBJPEG_DIR)/build && \
	cmake .. \
		-DCMAKE_POLICY_VERSION_MINIMUM=3.5 \
		-DCMAKE_INSTALL_PREFIX=/usr \
		-DCMAKE_INSTALL_LIBDIR=/lib/x86_64-dioOS-gnu \
		-DCMAKE_SYSTEM_NAME=Linux \
		-DCMAKE_SYSTEM_PROCESSOR=x86_64 \
		-DCMAKE_C_COMPILER="$(CROSS_GCC)" \
		-DCMAKE_SYSROOT=$(DISKDIR) \
		-DCMAKE_FIND_ROOT_PATH=$(DISKDIR) \
		-DCMAKE_FIND_ROOT_PATH_MODE_PROGRAM=NEVER \
		-DCMAKE_FIND_ROOT_PATH_MODE_LIBRARY=ONLY \
		-DCMAKE_FIND_ROOT_PATH_MODE_INCLUDE=ONLY \
		-DCMAKE_C_FLAGS="--sysroot=$(DISKDIR) -I$(DISKDIR)/usr/include" \
		-DCMAKE_SHARED_LINKER_FLAGS="-L$(DISKDIR)/lib/x86_64-dioOS-gnu -L$(DISKDIR)/usr/lib -Wl,-rpath-link,$(DISKDIR)/lib/x86_64-dioOS-gnu" \
		-DCMAKE_EXE_LINKER_FLAGS="-L$(DISKDIR)/lib/x86_64-dioOS-gnu -L$(DISKDIR)/usr/lib -Wl,-rpath-link,$(DISKDIR)/lib/x86_64-dioOS-gnu" \
		-DCMAKE_TRY_COMPILE_TARGET_TYPE=STATIC_LIBRARY \
		-DWITH_JPEG8=1 \
		-DCMAKE_INSTALL_DEFAULT_PKGCONFIGDIR=/usr/share/pkgconfig

LIBJPEG_BUILD_CMDS = $(MAKE) -C $(LIBJPEG_DIR)/build -j$(NPROC)

LIBJPEG_INSTALL_CMDS = \
	$(MAKE) -C $(LIBJPEG_DIR)/build DESTDIR=$(DISKDIR) install && \
	mkdir -p $(DISKDIR)/usr/share/pkgconfig && \
	find $(DISKDIR)/lib/x86_64-dioOS-gnu/pkgconfig/ -name "*.pc" -exec mv -t $(DISKDIR)/usr/share/pkgconfig/ {} + 2>/dev/null || true && \
	rmdir --ignore-fail-on-non-empty $(DISKDIR)/lib/x86_64-dioOS-gnu/pkgconfig/ 2>/dev/null || true

$(eval $(call generic-package,libjpeg))
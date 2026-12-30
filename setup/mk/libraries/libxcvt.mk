LIBXCVT_KIND    = lib
LIBXCVT_VERSION = 0.1.2
LIBXCVT_TARBALL = libxcvt-$(LIBXCVT_VERSION).tar.xz
LIBXCVT_DIR     = $(TMPDIR)/libxcvt-$(LIBXCVT_VERSION)
LIBXCVT_URL     = https://www.x.org/releases/individual/lib/$(LIBXCVT_TARBALL)
LIBXCVT_CONFIG  = CONFIG_X11
LIBXCVT_DEPS    = libx11

LIBXCVT_FETCH_CMDS = \
	if [ ! -f $(TMPDIR)/$(LIBXCVT_TARBALL) ]; then wget -P $(TMPDIR) $(LIBXCVT_URL); fi

LIBXCVT_EXTRACT_CMDS = \
	if [ ! -d $(LIBXCVT_DIR) ]; then tar -C $(TMPDIR) -xf $(TMPDIR)/$(LIBXCVT_TARBALL); fi

LIBXCVT_CONFIGURE_CMDS = \
	printf '%s\n' \
		"[binaries]" \
		"c = '$(CROSS_GCC)'" \
		"cpp = '$(CROSS_GXX)'" \
		"ar = '$(TOOLCHAIN_DIR)/bin/$(TARGET_ARCH)-ar'" \
		"strip = '$(TOOLCHAIN_DIR)/bin/$(TARGET_ARCH)-strip'" \
		"pkgconfig = 'pkg-config'" \
		"[built-in options]" \
		"c_args = ['--sysroot=$(DISKDIR)', '-I$(DISKDIR)/usr/include']" \
		"cpp_args = ['--sysroot=$(DISKDIR)', '-I$(DISKDIR)/usr/include']" \
		"c_link_args = ['--sysroot=$(DISKDIR)', '-L$(DISKDIR)/lib/x86_64-dioOS-gnu', '-L$(DISKDIR)/usr/lib', '-lffi', '-Wl,-rpath-link,$(DISKDIR)/lib/x86_64-dioOS-gnu', '-Wl,-rpath-link,$(DISKDIR)/usr/lib']" \
		"cpp_link_args = ['--sysroot=$(DISKDIR)', '-L$(DISKDIR)/lib/x86_64-dioOS-gnu', '-L$(DISKDIR)/usr/lib', '-lffi', '-Wl,-rpath-link,$(DISKDIR)/lib/x86_64-dioOS-gnu', '-Wl,-rpath-link,$(DISKDIR)/usr/lib']" \
		"[properties]" \
		"sys_root = '$(DISKDIR)'" \
		"pkg_config_libdir = ['$(DISKDIR)/usr/share/pkgconfig']" \
		"needs_exe_wrapper = true" \
		"[host_machine]" \
		"system = 'linux'" \
		"cpu_family = 'x86_64'" \
		"cpu = 'x86_64'" \
		"endian = 'little'" \
		> $(LIBXCVT_DIR)/cross_file.txt && \
	cd $(LIBXCVT_DIR) && \
	PKG_CONFIG_SYSROOT_DIR="$(DISKDIR)" \
	meson setup build --cross-file cross_file.txt --prefix=/usr --libdir=lib/

LIBXCVT_BUILD_CMDS = ninja -C $(LIBXCVT_DIR)/build

LIBXCVT_INSTALL_CMDS = \
	DESTDIR=$(DISKDIR) ninja -C $(LIBXCVT_DIR)/build install && \
	mkdir -p $(DISKDIR)/usr/share/pkgconfig && \
	find $(DISKDIR)/usr/lib/pkgconfig/ -name "*.pc" -exec mv -t $(DISKDIR)/usr/share/pkgconfig/ {} + 2>/dev/null || true && \
	rmdir --ignore-fail-on-non-empty $(DISKDIR)/usr/lib/pkgconfig/ 2>/dev/null || true

$(eval $(call generic-package,libxcvt))
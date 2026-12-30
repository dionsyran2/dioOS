GLIB_KIND    = lib
GLIB_VERSION = 2.70.5
GLIB_TARBALL = glib-$(GLIB_VERSION).tar.xz
GLIB_DIR     = $(TMPDIR)/glib-$(GLIB_VERSION)
GLIB_URL     = https://download.gnome.org/sources/glib/2.70/$(GLIB_TARBALL)
GLIB_DEPS    = glibc libffi

GLIB_FETCH_CMDS = \
	if [ ! -f $(TMPDIR)/$(GLIB_TARBALL) ]; then wget -P $(TMPDIR) $(GLIB_URL); fi

GLIB_EXTRACT_CMDS = \
	rm -rf $(GLIB_DIR) && tar -C $(TMPDIR) -xf $(TMPDIR)/$(GLIB_TARBALL)

GLIB_CONFIGURE_CMDS = \
	printf '%s\n' \
		"[binaries]" \
		"c = '$(CROSS_GCC)'" \
		"cpp = '$(CROSS_GXX)'" \
		"ar = '$(TOOLCHAIN_DIR)/bin/$(TARGET_ARCH)-ar'" \
		"strip = '$(TOOLCHAIN_DIR)/bin/$(TARGET_ARCH)-strip'" \
		"pkgconfig = 'pkg-config'" \
		"[built-in options]" \
		"c_args = ['--sysroot=$(DISKDIR)', '-Wno-error=missing-include-dirs', '-Wno-error', '-Wno-array-bounds', '-Wno-stringop-overflow']" \
		"cpp_args = ['--sysroot=$(DISKDIR)', '-Wno-error=missing-include-dirs', '-Wno-error', '-Wno-array-bounds', '-Wno-stringop-overflow']" \
		"c_link_args = ['--sysroot=$(DISKDIR)', '-L$(DISKDIR)/lib/x86_64-dioOS-gnu', '-L$(DISKDIR)/usr/lib', '-Wl,-rpath-link,$(DISKDIR)/lib/x86_64-dioOS-gnu', '-Wl,-rpath-link,$(DISKDIR)/usr/lib']" \
		"cpp_link_args = ['--sysroot=$(DISKDIR)', '-L$(DISKDIR)/lib/x86_64-dioOS-gnu', '-L$(DISKDIR)/usr/lib', '-Wl,-rpath-link,$(DISKDIR)/lib/x86_64-dioOS-gnu', '-Wl,-rpath-link,$(DISKDIR)/usr/lib']" \
		"[properties]" \
		"pkg_config_libdir = ['$(DISKDIR)/usr/lib/pkgconfig', '$(DISKDIR)/usr/share/pkgconfig']" \
		"needs_exe_wrapper = true" \
		"[host_machine]" \
		"system = 'linux'" \
		"cpu_family = 'x86_64'" \
		"cpu = 'x86_64'" \
		"endian = 'little'" \
		> $(GLIB_DIR)/cross_file.txt && \
	cd $(GLIB_DIR) && \
	PKG_CONFIG_SYSROOT_DIR="$(DISKDIR)" \
	meson setup -Dtests=false -Diconv=auto -Dwerror=false --cross-file cross_file.txt --prefix=/usr build .

GLIB_BUILD_CMDS   = ninja -C $(GLIB_DIR)/build
GLIB_INSTALL_CMDS = DESTDIR=$(DISKDIR) ninja -C $(GLIB_DIR)/build install && mkdir -p $(DISKDIR)/usr/share/pkgconfig

$(eval $(call generic-package,glib))
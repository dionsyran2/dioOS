LIMINE_VERSION = 9.5.1
LIMINE_TARBALL = limine-$(LIMINE_VERSION).tar.gz
LIMINE_DIR     = $(BOOTDIR)/limine-$(LIMINE_VERSION)
LIMINE_URL     = https://github.com/limine-bootloader/limine/releases/download/v$(LIMINE_VERSION)/$(LIMINE_TARBALL)

LIMINE_FETCH_CMDS = \
	if [ ! -f $(BOOTDIR)/$(LIMINE_TARBALL) ]; then wget -P $(BOOTDIR) $(LIMINE_URL); fi

LIMINE_EXTRACT_CMDS = \
	if [ ! -d $(LIMINE_DIR) ]; then tar -C $(BOOTDIR) -xf $(BOOTDIR)/$(LIMINE_TARBALL); fi

LIMINE_CONFIGURE_CMDS = cd $(LIMINE_DIR) && ./bootstrap && ./configure --enable-uefi-x86-64
LIMINE_BUILD_CMDS     = $(MAKE) -C $(LIMINE_DIR) -j$(NPROC)
LIMINE_INSTALL_CMDS   = cp $(LIMINE_DIR)/bin/BOOTX64.EFI $(BOOTDIR)

$(eval $(call generic-package,limine))
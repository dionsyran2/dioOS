BUSYBOX_CONFIG = CONFIG_BUSYBOX
BUSYBOX_DIR    = $(TMPDIR)/busybox
BUSYBOX_GIT    = https://github.com/mirror/busybox

BUSYBOX_FETCH_CMDS = \
	if [ ! -d $(BUSYBOX_DIR) ]; then git clone $(BUSYBOX_GIT) $(BUSYBOX_DIR); fi

BUSYBOX_EXTRACT_CMDS = :

BUSYBOX_CONFIGURE_CMDS = \
	$(MAKE) -C $(BUSYBOX_DIR) defconfig && \
	sed -i 's/^CONFIG_\(NANDWRITE\|NANDDUMP\|FLASHCP\|FLASH_ERASEALL\|FLASH_LOCK\|FLASH_UNLOCK\|TC\)=y/\# CONFIG_\1 is not set/' $(BUSYBOX_DIR)/.config && \
	sed -i 's/^\(CONFIG_UBI[A-Z_]*\)=y/\# \1 is not set/' $(BUSYBOX_DIR)/.config && \
	sed -i 's|^CONFIG_EXTRA_CFLAGS=.*|CONFIG_EXTRA_CFLAGS="--sysroot=$(DISKDIR) -I$(DISKDIR)/usr/include"|' $(BUSYBOX_DIR)/.config

BUSYBOX_BUILD_CMDS = \
	$(MAKE) -C $(BUSYBOX_DIR) -j$(NPROC) \
		CC="$(CROSS_GCC) -I$(DISKDIR)/usr/include" \
		EXTRA_CFLAGS="--sysroot=$(DISKDIR)" \
		EXTRA_LDFLAGS="--sysroot=$(DISKDIR) -L$(DISKDIR)/lib/x86_64-dioOS-gnu -L$(DISKDIR)/lib -L$(DISKDIR)/usr/lib -Wl,-rpath-link=$(DISKDIR)/lib/x86_64-dioOS-gnu"

BUSYBOX_INSTALL_CMDS = \
	$(MAKE) -C $(BUSYBOX_DIR) CONFIG_PREFIX=$(DISKDIR) install && \
	if [ ! -f $(DISKDIR)/usr/bin/bash ]; then ln -s /bin/sh $(DISKDIR)/usr/bin/bash; fi

$(eval $(call generic-package,busybox))
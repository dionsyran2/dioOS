GLIBC_KIND    = lib
GLIBC_VERSION = 2.42
GLIBC_TARBALL = glibc-$(GLIBC_VERSION).tar.xz
GLIBC_DIR     = $(TMPDIR)/glibc-$(GLIBC_VERSION)
GLIBC_URL     = $(GNU_MIRROR)/gnu/glibc/$(GLIBC_TARBALL)

GLIBC_FETCH_CMDS = \
	if [ ! -f $(TMPDIR)/$(GLIBC_TARBALL) ]; then wget -P $(TMPDIR) $(GLIBC_URL); fi

GLIBC_EXTRACT_CMDS = \
	if [ ! -d $(GLIBC_DIR) ]; then tar -C $(TMPDIR) -xf $(TMPDIR)/$(GLIBC_TARBALL); fi

GLIBC_CONFIGURE_CMDS = \
	rm -rf $(GLIBC_DIR)/build && mkdir -p $(GLIBC_DIR)/build && \
	cd $(GLIBC_DIR)/build && \
	../configure \
		libc_cv_slibdir=/lib/x86_64-dioOS-gnu \
		--prefix=/usr \
		--disable-werror \
		--libdir=/lib/x86_64-dioOS-gnu \
		--host=x86_64-pc-linux-gnu

GLIBC_BUILD_CMDS = $(MAKE) -C $(GLIBC_DIR)/build -j$(NPROC)

GLIBC_INSTALL_CMDS = \
	$(MAKE) -C $(GLIBC_DIR)/build DESTDIR=$(DISKDIR) install && \
	mkdir -p $(DISKDIR)/lib64 && \
	cp $(DISKDIR)/lib/x86_64-dioOS-gnu/ld-linux-x86-64.so.2 $(DISKDIR)/lib64/ && \
	cp $(DISKDIR)/lib/x86_64-dioOS-gnu/ld-linux-x86-64.so.2 $(DISKDIR)/lib/ && \
	cp $(DISKDIR)/lib/x86_64-dioOS-gnu/{crt1.o,crti.o,crtn.o} $(DISKDIR)/lib64/

$(eval $(call generic-package,glibc))
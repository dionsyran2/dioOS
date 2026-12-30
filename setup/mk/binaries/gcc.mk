GCC_VERSION  = 12.3.0
GCC_TARBALL  = gcc-$(GCC_VERSION).tar.xz
GCC_SITE     = https://ftp.gnu.org/gnu/gcc/gcc-$(GCC_VERSION)
GCC_BUILDDIR = $(TMPDIR)/build-gcc
GCC_DEPS     = binutils
GCC_CONF_OPTS = \
	--target=$(TARGET_ARCH) \
	--enable-languages=c,c++ \
	--disable-multilib \
	--disable-nls \
	--disable-bootstrap \
	--disable-werror \
	--disable-libsanitizer

GCC_EXTRACT_CMDS = \
	rm -rf $(TMPDIR)/gcc-$(GCC_VERSION) && \
	tar -C $(TMPDIR) -xf $(TMPDIR)/$(GCC_TARBALL) && \
	cd $(TMPDIR)/gcc-$(GCC_VERSION) && ./contrib/download_prerequisites

$(eval $(call autotools-package,gcc))
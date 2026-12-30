BINUTILS_VERSION   = 2.40
BINUTILS_SITE      = https://ftp.gnu.org/gnu/binutils
BINUTILS_BUILDDIR  = $(TMPDIR)/build-binutils
BINUTILS_CONF_OPTS = \
	--target=$(TARGET_ARCH) \
	--with-sysroot=/ \
	--disable-nls \
	--disable-werror \
	--disable-gprofng

$(eval $(call autotools-package,binutils))
NCURSES_KIND    = lib
NCURSES_VERSION = 6.3
NCURSES_TARBALL = ncurses-$(NCURSES_VERSION).tar.gz
NCURSES_DIR     = $(TMPDIR)/ncurses-$(NCURSES_VERSION)
NCURSES_SITE    = $(GNU_MIRROR)/gnu/ncurses
NCURSES_DEPS    = glibc
NCURSES_CONF_OPTS = \
	--libdir=/lib/x86_64-dioOS-gnu \
	--build=x86_64-host-linux-gnu \
	--with-termlib \
	--with-shared \
	--without-debug \
	--without-normal \
	--disable-widec \
	--without-cxx \
	--without-cxx-binding

$(eval $(call autotools-package,ncurses))
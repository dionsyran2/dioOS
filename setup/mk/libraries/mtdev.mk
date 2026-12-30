MTDEV_KIND      = lib
MTDEV_VERSION   = 1.1.6
MTDEV_TARBALL   = mtdev-$(MTDEV_VERSION).tar.bz2
MTDEV_DIR       = $(TMPDIR)/mtdev-$(MTDEV_VERSION)
MTDEV_SITE      = http://bitmath.org/code/mtdev
MTDEV_CONFIG    = CONFIG_X11
MTDEV_CONF_OPTS = --disable-static

$(eval $(call autotools-package,mtdev))
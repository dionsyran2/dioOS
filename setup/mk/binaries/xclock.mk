XCLOCK_VERSION   = 1.1.1
XCLOCK_TARBALL   = xclock-$(XCLOCK_VERSION).tar.xz
XCLOCK_SITE      = https://www.x.org/releases/individual/app
XCLOCK_CONFIG    = CONFIG_X11
XCLOCK_DEPS      = libxaw libxmu libxrenderer libxft
XCLOCK_CONF_OPTS = LIBS="-lm"

$(eval $(call autotools-package,xclock))
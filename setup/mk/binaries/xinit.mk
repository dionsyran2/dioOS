XINIT_VERSION   = 1.4.2
XINIT_SITE      = https://www.x.org/releases/individual/app
XINIT_CONFIG    = CONFIG_X11
XINIT_CONF_OPTS = --with-xinitdir=/etc/X11/xinit

$(eval $(call autotools-package,xinit))
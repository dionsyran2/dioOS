SUDO_VERSION        = 1.9.17p2
SUDO_SITE           = https://www.sudo.ws/dist
SUDO_CONFIG         = CONFIG_SUDO
SUDO_INSTALL_PREFIX = sudo

$(eval $(call autotools-package,sudo))
XTERM_VERSION   = 409
XTERM_TARBALL   = xterm-$(XTERM_VERSION).tgz
XTERM_SITE      = https://www.invisible-island.net/archives/xterm
XTERM_CONFIG    = CONFIG_XTERM
XTERM_CONF_OPTS = \
	--x-includes=$(DISKDIR)/usr/include \
	--x-libraries=$(DISKDIR)/lib/x86_64-dioOS-gnu \
	--disable-setuid \
	--disable-setgid \
	--enable-mini-luit \
	--with-tty-group=tty \
	--disable-imake \
	LIBS="-lXaw -lXmu -lXt -lX11 -lXext -lxcb -lXau -lXdmcp -lICE -lSM -lncurses -ltinfo -lz"

XTERM_FETCH_CMDS = \
	if [ ! -f $(TMPDIR)/$(XTERM_TARBALL) ]; then wget --no-check-certificate -P $(TMPDIR) $(XTERM_SITE)/$(XTERM_TARBALL); fi

$(eval $(call autotools-package,xterm))
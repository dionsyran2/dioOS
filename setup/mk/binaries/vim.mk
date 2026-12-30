VIM_CONFIG = CONFIG_VIM
VIM_DIR    = $(TMPDIR)/vim
VIM_GIT    = https://github.com/vim/vim.git

VIM_FETCH_CMDS = \
	if [ ! -d $(VIM_DIR) ]; then git clone $(VIM_GIT) $(VIM_DIR); fi

VIM_CONFIGURE_CMDS = \
	cd $(VIM_DIR) && \
	$(CROSS_ENV) \
	./configure $(AUTOTOOLS_BASE_ARGS) \
		--build=x86_64-host-linux-gnu

VIM_BUILD_CMDS   = $(MAKE) -C $(VIM_DIR) -j$(NPROC)
VIM_INSTALL_CMDS = $(MAKE) -C $(VIM_DIR) DESTDIR=$(DISKDIR) install

$(eval $(call generic-package,vim))
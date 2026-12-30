-include $(SETUPDIR)/.config

include $(SETUPDIR)/mk/env.mk
include $(SETUPDIR)/mk/pkg-generic.mk
include $(SETUPDIR)/mk/pkg-autotools.mk

include $(sort $(wildcard $(SETUPDIR)/mk/binaries/*.mk))
include $(sort $(wildcard $(SETUPDIR)/mk/libraries/*.mk))
include $(SETUPDIR)/Tools.inc

STDCXX_PATH := $(shell $(CROSS_GCC) -print-file-name=libstdc++.so.6)
LIBGCC_PATH := $(shell $(CROSS_GCC) -print-file-name=libgcc_s.so.1)

initfs:
	rm -rf $(OSDIR)/tmp_initfs
	mkdir -p $(OSDIR)/tmp_initfs/{dev,proc,sbin,fonts,bin,lib/x86_64-dioOS-gnu,lib64,etc}
	cp $(DISKDIR)/fonts/* $(OSDIR)/tmp_initfs/fonts/
	cp -r $(DISKDIR)/bin/* $(OSDIR)/tmp_initfs/bin/
	cp $(DISKDIR)/lib/x86_64-dioOS-gnu/ld-linux-x86-64.so.2 $(OSDIR)/tmp_initfs/lib/
	cp $(DISKDIR)/lib/x86_64-dioOS-gnu/ld-linux-x86-64.so.2 $(OSDIR)/tmp_initfs/lib/x86_64-dioOS-gnu/
	cp $(DISKDIR)/lib/x86_64-dioOS-gnu/ld-linux-x86-64.so.2 $(OSDIR)/tmp_initfs/lib64/
	cp -r $(DISKDIR)/lib/x86_64-dioOS-gnu/{libc*,libm*,libz*,libresolv*,libblk*} $(OSDIR)/tmp_initfs/lib/x86_64-dioOS-gnu/
	-cp $(DISKDIR)/etc/* $(OSDIR)/tmp_initfs/etc/
	-cp $(DISKDIR)/sbin/* $(OSDIR)/tmp_initfs/sbin/
	cp $(OSDIR)/setup/init_script $(OSDIR)/tmp_initfs/init
	cd $(OSDIR)/tmp_initfs && tar --format=ustar -cf $(OSDIR)/initfs.tar *
	rm -rf $(OSDIR)/tmp_initfs

copy_cpp_libs:
	@echo "Locating toolchain C++ libraries..."
	@mkdir -p $(DISKDIR)/lib/x86_64-dioOS-gnu/
	@sudo cp -P $$(dirname $(STDCXX_PATH))/libstdc++.so* $(DISKDIR)/lib/x86_64-dioOS-gnu/
	@sudo cp -P $$(dirname $(LIBGCC_PATH))/libgcc_s.so* $(DISKDIR)/lib/x86_64-dioOS-gnu/
	@sudo chown -R $(shell id -u):$(shell id -g) $(DISKDIR)/lib/x86_64-dioOS-gnu/

.PHONY: setup setup-help cleansetup
.SILENT: setup setup-help
setup:
	$(MAKE) -C $(KERNELDIR) setup
	@if [ ! -f $(CROSS_GCC) ]; then $(MAKE) tools; fi

	@printf "\e[32mRunning Setup\e[0m\n"
	@mkdir -p $(TMPDIR) $(DISKDIR)/{bin,lib,etc,usr/include,usr/bin}
	@if [ ! -d $(DISKDIR)/fonts ]; then cp -r $(SETUPDIR)/fonts $(DISKDIR)/fonts; fi

	cd $(SETUPDIR) && kconfig mconf dioOS_config

	cp $(SETUPDIR)/inittab $(SETUPDIR)/profile $(DISKDIR)/etc/
	cp -r $(SETUPDIR)/include/* $(DISKDIR)/usr/include/
	find $(DISKDIR) -name "*.la" -delete

	$(MAKE) $(LIB_PACKAGES)
	echo "Library build complete: $(LIB_PACKAGES)"
	$(MAKE) $(PACKAGES)
	echo "Binary build complete: $(PACKAGES)"

	@if [ ! -f $(DISKDIR)/etc/passwd ]; then python3 $(SETUPDIR)/user_creator.py; fi
	@if [ ! -f $(DISKDIR)/bin/bash ]; then ln -s /usr/bin/bash $(DISKDIR)/bin/bash; fi

	rm -rf $(TMPDIR)
	$(MAKE) copy_cpp_libs
	@cp -r $(SETUPDIR)/X11 $(DISKDIR)/etc/

setup-help:
	printf "\e[1mdioOS Setup Flags:\e[0m\n"
	printf "  ONLY=pkg1,pkg2\tBuild only the listed packages\n"
	printf "  DISABLE_ALL=y\t\tDisable all recipes unless BUILD_<NAME>=y\n\n"
	printf "\e[1mRegistered packages:\e[0m\n"
	for entry in $(sort $(ALL_HELP_FLAGS)); do printf "  %s\n" "$$entry"; done

cleansetup:
	rm -rf $(TMPDIR)
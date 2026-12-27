OUT ?= ./build
MESON ?= ./meson/meson.py
MESON_OPTS ?=

define scanner-gen-data-file
endef

.PHONY: all
all: build

$(OUT)/build.ninja:
	$(MESON) setup $(OUT) \
		$(MESON_OPTS) \
		-Dbuildtype=debug -Ddebug=true -Doptimization=1 \
		-Dprefix=$(abspath $(OUT)/pfx)

$(OUT)/swan: $(OUT)/build.ninja phony
	ninja -C $(OUT) swan core.mod/mod.so

$(OUT)/libswan/libswan_test: $(OUT)/build.ninja phony
	ninja -C $(OUT) libswan/libswan_test

SRCS = $(shell find \
	include src core.mod libswan libcygnet launcher \
	-name '*.cc' -or -name '*.h')

.PHONY: llrun
llrun:
	${MAKE} run CMD='lldb --'

.PHONY: gdrun
gdrun:
	${MAKE} run CMD='gdb -ex "set debuginfod enabled off" --args'

.PHONY: run
run: pfx
	cd $(OUT)/pfx && $(CMD) ./bin/swan --mod $(abspath core.mod) --world default.swan

.PHONY: run-mp
run-mp: pfx
	cd $(OUT)/pfx && $(CMD) ./bin/swan --mod $(abspath core.mod) --mp-host localhost

.PHONY: launcher
launcher: pfx
	cd $(OUT)/pfx && $(CMD) ./bin/swan-launcher

.PHONY: build
build: $(OUT)/build.ninja
	ninja -C $(OUT)

.PHONY: pfx
pfx: build
	ninja -C $(OUT) install >/dev/null

.PHONY: core.mod
core.mod: pfx
	cd $(OUT)/pfx && ./bin/swan-build $(abspath core.mod) .
	$(OUT)/swan-scanner actions core.mod >core.mod/src/data/actions.x.new
	$(OUT)/swan-scanner sounds core.mod >core.mod/src/data/sounds.x.new
	$(OUT)/swan-scanner sprites core.mod >core.mod/src/data/sprites.x.new
	$(OUT)/swan-scanner tiles core.mod >core.mod/src/data/tiles.x.new
	changed=0; for it in actions sounds sprites tiles; do \
		if diff core.mod/src/data/$$it.x core.mod/src/data/$$it.x.new; \
			then rm core.mod/src/data/$$it.x.new; \
			else mv core.mod/src/data/$$it.x.new core.mod/src/data/$$it.x; changed=1; \
		fi \
	done; \
	if [ $$changed = 1 ]; then $(MAKE) core.mod; fi

.PHONY: setup
setup: $(OUT)/build.ninja

.PHONY: check
check: $(OUT)/libswan/libswan_test
	cd $(OUT) && ./libswan/libswan_test

.PHONY: llcheck
llcheck: $(OUT)/libswan/libswan_test
	cd $(OUT) && lldb ./libswan/libswan_test

.PHONY: gdcheck
gdcheck: $(OUT)/libswan/libswan_test
	cd $(OUT) && gdb ./libswan/libswan_test

.PHONY: clean
clean:
	ninja -C $(OUT) clean

.PHONY: cleanall
cleanall:
	rm -rf $(OUT)

.PHONY: format
format:
	uncrustify -c uncrustify.cfg -l cpp --replace --no-backup $(SRCS)

.PHONY: clock
cloc:
	cloc $(SRCS)

.PHONY: phony
phony:

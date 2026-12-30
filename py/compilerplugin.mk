MICROPY_USE_COMPILER_PLUGIN ?= auto
CHECKS_PLUGIN := $(shell $(PYTHON) $(TOP)/tools/build_compiler_plugin.py --compiler $(CC) --build-dir $(BUILD) --mode $(MICROPY_USE_COMPILER_PLUGIN) --print-plugin-name)

.PHONY: plugin
plugin: $(CHECKS_PLUGIN)

ifneq ($(CHECKS_PLUGIN),)
CFLAGS += -fplugin=$(CHECKS_PLUGIN)
$(CHECKS_PLUGIN): $(TOP)/tools/micropython_checks.cc
	$(ECHO) "PLUGIN $@"
	$(Q)$(PYTHON) $(TOP)/tools/build_compiler_plugin.py --compiler $(CC) --build-dir $(BUILD) --mode $(MICROPY_USE_COMPILER_PLUGIN) --build-plugin

# All objects depend on the checks plugin
$(OBJ): $(CHECKS_PLUGIN)

# And so do these very special targets
QSTR_GLOBAL_REQUIREMENTS += $(CHECKS_PLUGIN)
endif

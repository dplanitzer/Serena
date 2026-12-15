# --------------------------------------------------------------------------
# Build variables
#

GD_TEST_SOURCES_DIR := $(GD_TEST_PROJECT_DIR)
GD_TEST_OBJS_DIR := $(LIB_OBJS_DIR)/libgd/test

GD_TEST_C_SOURCES := $(wildcard $(GD_TEST_SOURCES_DIR)/*.c)
GD_TEST_OBJS := $(patsubst $(GD_TEST_SOURCES_DIR)/%.c, $(GD_TEST_OBJS_DIR)/%.o, $(GD_TEST_C_SOURCES))
GD_TEST_C_INCLUDES := -I$(LIBGD_HEADERS_DIR) -I$(LIBGD_PROJECT_DIR)/src -I$(LIBC_HEADERS_DIR) -I$(KERNEL_HEADERS_DIR) -I$(GD_TEST_SOURCES_DIR)

GD_TEST_CC_DONTWARN := -dontwarn=208,214


# --------------------------------------------------------------------------
# Build rules
#

.PHONY: clean-gd-tests $(GD_TEST_OBJS_DIR)


build-gd-tests: $(GD_TEST_FILE)

$(GD_TEST_OBJS): | $(GD_TEST_OBJS_DIR)

$(GD_TEST_OBJS_DIR):
	$(call mkdir_if_needed,$(GD_TEST_OBJS_DIR))


$(GD_TEST_FILE): $(CSTART_FILE) $(GD_TEST_OBJS) $(LIBGD_FILE) $(LIBC_FILE)
	@echo Linking libgd Tests
	@$(LD) $(USER_LD_CONFIG) -s -o $@ $^


$(GD_TEST_OBJS_DIR)/%.o : $(GD_TEST_SOURCES_DIR)/%.c
	@echo $<
	@$(CC) $(USER_CC_CONFIG) $(CC_KOPT_SETTING) $(CC_GEN_DEBUG_INFO) $(CC_PREPROC_DEFS) $(GD_TEST_C_INCLUDES) $(GD_TEST_CC_DONTWARN) -o $@ $<


clean-gd-tests:
	$(call rm_if_exists,$(GD_TEST_OBJS_DIR))

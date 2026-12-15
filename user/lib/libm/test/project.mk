# --------------------------------------------------------------------------
# Build variables
#

M_TEST_SOURCES_DIR := $(M_TEST_PROJECT_DIR)
M_TEST_OBJS_DIR := $(LIB_OBJS_DIR)/libm/test

M_TEST_C_SOURCES := $(wildcard $(M_TEST_SOURCES_DIR)/*.c)
M_TEST_OBJS := $(patsubst $(M_TEST_SOURCES_DIR)/%.c, $(M_TEST_OBJS_DIR)/%.o, $(M_TEST_C_SOURCES))
M_TEST_C_INCLUDES := -I$(LIBM_HEADERS_DIR) -I$(LIBC_HEADERS_DIR) -I$(KERNEL_HEADERS_DIR) -I$(M_TEST_SOURCES_DIR)

M_TEST_CC_DONTWARN := -dontwarn=208,214


# --------------------------------------------------------------------------
# Build rules
#

.PHONY: clean-m-tests $(M_TEST_OBJS_DIR)


build-m-tests: $(M_TEST_FILE)

$(M_TEST_OBJS): | $(M_TEST_OBJS_DIR)

$(M_TEST_OBJS_DIR):
	$(call mkdir_if_needed,$(M_TEST_OBJS_DIR))


$(M_TEST_FILE): $(CSTART_FILE) $(M_TEST_OBJS) $(LIBM_FILE) $(LIBC_FILE)
	@echo Linking libm Tests
	@$(LD) $(USER_LD_CONFIG) -s -o $@ $^


$(M_TEST_OBJS_DIR)/%.o : $(M_TEST_SOURCES_DIR)/%.c
	@echo $<
	@$(CC) $(USER_CC_CONFIG) $(CC_KOPT_SETTING) $(CC_GEN_DEBUG_INFO) $(CC_PREPROC_DEFS) $(M_TEST_C_INCLUDES) $(M_TEST_CC_DONTWARN) -o $@ $<


clean-m-tests:
	$(call rm_if_exists,$(M_TEST_OBJS_DIR))

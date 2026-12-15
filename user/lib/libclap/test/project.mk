# --------------------------------------------------------------------------
# Build variables
#

CLAP_TEST_SOURCES_DIR := $(CLAP_TEST_PROJECT_DIR)
CLAP_TEST_OBJS_DIR := $(LIB_OBJS_DIR)/libclap/test

CLAP_TEST_C_SOURCES := $(wildcard $(CLAP_TEST_SOURCES_DIR)/*.c)
CLAP_TEST_OBJS := $(patsubst $(CLAP_TEST_SOURCES_DIR)/%.c, $(CLAP_TEST_OBJS_DIR)/%.o, $(CLAP_TEST_C_SOURCES))
CLAP_TEST_C_INCLUDES := -I$(LIBCLAP_HEADERS_DIR) -I$(LIBC_HEADERS_DIR) -I$(KERNEL_HEADERS_DIR) -I$(CLAP_TEST_SOURCES_DIR)

CLAP_TEST_CC_DONTWARN := -dontwarn=208,214


# --------------------------------------------------------------------------
# Build rules
#

.PHONY: clean-clap-tests $(CLAP_TEST_OBJS_DIR)


build-clap-tests: $(CLAP_TEST_FILE)

$(CLAP_TEST_OBJS): | $(CLAP_TEST_OBJS_DIR)

$(CLAP_TEST_OBJS_DIR):
	$(call mkdir_if_needed,$(CLAP_TEST_OBJS_DIR))


$(CLAP_TEST_FILE): $(CSTART_FILE) $(CLAP_TEST_OBJS) $(LIBCLAP_FILE) $(LIBC_FILE)
	@echo Linking libclap Tests
	@$(LD) $(USER_LD_CONFIG) -s -o $@ $^


$(CLAP_TEST_OBJS_DIR)/%.o : $(CLAP_TEST_SOURCES_DIR)/%.c
	@echo $<
	@$(CC) $(USER_CC_CONFIG) $(CC_KOPT_SETTING) $(CC_GEN_DEBUG_INFO) $(CC_PREPROC_DEFS) $(CLAP_TEST_C_INCLUDES) $(CLAP_TEST_CC_DONTWARN) -o $@ $<


clean-clap-tests:
	$(call rm_if_exists,$(CLAP_TEST_OBJS_DIR))

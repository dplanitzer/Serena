#============================================================================
# libc
#============================================================================
# --------------------------------------------------------------------------
# Build variables
#

PATH_C_SOURCES := $(wildcard $(PATH_SOURCES_DIR)/*.c)

PATH_OBJS := $(patsubst $(PATH_SOURCES_DIR)/%.c,$(PATH_OBJS_DIR)/%.o,$(PATH_C_SOURCES))
PATH_DEPS := $(PATH_OBJS:.o=.d)

PATH_C_INCLUDES := -I$(LIBC_HEADERS_DIR) -I$(KERNEL_HEADERS_DIR) -I$(LIBC_SOURCES_DIR) -I$(PATH_SOURCES_DIR)

#PATH_GENERATE_DEPS = -deps -depfile=$(patsubst $(PATH_OBJS_DIR)/%.o,$(PATH_OBJS_DIR)/%.d,$@)
PATH_GENERATE_DEPS := 


# --------------------------------------------------------------------------
# Build rules
#

$(PATH_OBJS): | $(PATH_OBJS_DIR) $(PRODUCT_LIB_DIR)

$(PATH_OBJS_DIR):
	$(call mkdir_if_needed,$(PATH_OBJS_DIR))

-include $(PATH_DEPS)

$(PATH_OBJS_DIR)/%.o : $(PATH_SOURCES_DIR)/%.c
	@echo $<
	@$(CC) $(USER_CC_CONFIG) $(CC_OPT_SETTING) $(CC_GEN_DEBUG_INFO) $(CC_PREPROC_DEFS) $(PATH_C_INCLUDES) $(LIBC_CC_DONTWARN) $(PATH_GENERATE_DEPS) -o $@ $<

# --------------------------------------------------------------------------
# Build variables
#

WCS_C_SOURCES := $(wildcard $(WCS_SOURCES_DIR)/*.c)

WCS_OBJS := $(patsubst $(WCS_SOURCES_DIR)/%.c,$(WCS_OBJS_DIR)/%.o,$(WCS_C_SOURCES))
WCS_DEPS := $(WCS_OBJS:.o=.d)

WCS_C_INCLUDES := -I$(LIBC_HEADERS_DIR) -I$(KERNEL_HEADERS_DIR) -I$(LIBC_SOURCES_DIR) -I$(WCS_SOURCES_DIR)

#WCS_GENERATE_DEPS = -deps -depfile=$(patsubst $(WCS_OBJS_DIR)/%.o,$(WCS_OBJS_DIR)/%.d,$@)
WCS_GENERATE_DEPS := 


# --------------------------------------------------------------------------
# Build rules
#

$(WCS_OBJS): | $(WCS_OBJS_DIR) $(PRODUCT_LIB_DIR)

$(WCS_OBJS_DIR):
	$(call mkdir_if_needed,$(WCS_OBJS_DIR))

-include $(WCS_DEPS)

$(WCS_OBJS_DIR)/%.o : $(WCS_SOURCES_DIR)/%.c
	@echo $<
	@$(CC) $(USER_CC_CONFIG) $(CC_OPT_SETTING) $(CC_GEN_DEBUG_INFO) $(CC_PREPROC_DEFS) $(WCS_C_INCLUDES) $(LIBC_CC_DONTWARN) $(WCS_GENERATE_DEPS) -o $@ $<

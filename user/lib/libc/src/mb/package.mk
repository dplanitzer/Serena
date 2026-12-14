# --------------------------------------------------------------------------
# Build variables
#

MB_C_SOURCES := $(wildcard $(MB_SOURCES_DIR)/*.c)

MB_OBJS := $(patsubst $(MB_SOURCES_DIR)/%.c,$(MB_OBJS_DIR)/%.o,$(MB_C_SOURCES))
MB_DEPS := $(MB_OBJS:.o=.d)

MB_C_INCLUDES := -I$(LIBC_HEADERS_DIR) -I$(KERNEL_HEADERS_DIR) -I$(LIBC_SOURCES_DIR) -I$(MB_SOURCES_DIR)

#MB_GENERATE_DEPS = -deps -depfile=$(patsubst $(MB_OBJS_DIR)/%.o,$(MB_OBJS_DIR)/%.d,$@)
MB_GENERATE_DEPS := 


# --------------------------------------------------------------------------
# Build rules
#

$(MB_OBJS): | $(MB_OBJS_DIR) $(PRODUCT_LIB_DIR)

$(MB_OBJS_DIR):
	$(call mkdir_if_needed,$(MB_OBJS_DIR))

-include $(MB_DEPS)

$(MB_OBJS_DIR)/%.o : $(MB_SOURCES_DIR)/%.c
	@echo $<
	@$(CC) $(USER_CC_CONFIG) $(CC_OPT_SETTING) $(CC_GEN_DEBUG_INFO) $(CC_PREPROC_DEFS) $(MB_C_INCLUDES) $(LIBC_CC_DONTWARN) $(MB_GENERATE_DEPS) -o $@ $<

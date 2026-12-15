# --------------------------------------------------------------------------
# Build variables
#

VBCCEXT_C_SOURCES := $(wildcard $(VBCCEXT_SOURCES_DIR)/*.c)

VBCCEXT_OBJS := $(patsubst $(VBCCEXT_SOURCES_DIR)/%.c,$(VBCCEXT_OBJS_DIR)/%.o,$(VBCCEXT_C_SOURCES))
VBCCEXT_DEPS := $(VBCCEXT_OBJS:.o=.d)

#VBCCEXT_GENERATE_DEPS = -deps -depfile=$(patsubst $(VBCCEXT_OBJS_DIR)/%.o,$(VBCCEXT_OBJS_DIR)/%.d,$@)
VBCCEXT_GENERATE_DEPS := 


# --------------------------------------------------------------------------
# Build rules
#

$(VBCCEXT_OBJS): | $(VBCCEXT_OBJS_DIR) $(PRODUCT_LIB_DIR)

$(VBCCEXT_OBJS_DIR):
	$(call mkdir_if_needed,$(VBCCEXT_OBJS_DIR))

-include $(VBCCEXT_DEPS)

$(VBCCEXT_OBJS_DIR)/%.o : $(VBCCEXT_SOURCES_DIR)/%.c
	@echo $<
	@$(CC) $(USER_CC_CONFIG) $(CC_OPT_SETTING) $(CC_GEN_DEBUG_INFO) $(CC_PREPROC_DEFS) $(LIBM_C_INCLUDES) $(LIBM_CC_DEFS) -I$(VBCCEXT_SOURCES_DIR) -I$(KERNEL_HEADERS_DIR) $(LIBM_CC_DONTWARN) $(VBCCEXT_GENERATE_DEPS) -o $@ $<

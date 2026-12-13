#============================================================================
# libc
#============================================================================
# --------------------------------------------------------------------------
# Build variables
#

# The kei forwarders jump directly to the kernel functions in the kei table
ARCH_M68K_VBCC_ASM_SOURCES := $(ARCH_M68K_VBCC_SOURCES_DIR)/divmod64_kei.s \
							  $(ARCH_M68K_VBCC_SOURCES_DIR)/intflt_kei.s \
							  $(ARCH_M68K_VBCC_SOURCES_DIR)/mul64_kei.s \
							  $(ARCH_M68K_VBCC_SOURCES_DIR)/rshlsh64_kei.s

ARCH_M68K_VBCC_OBJS := $(patsubst $(ARCH_M68K_VBCC_SOURCES_DIR)/%.s,$(ARCH_M68K_VBCC_OBJS_DIR)/%.o,$(ARCH_M68K_VBCC_ASM_SOURCES))

ARCH_M68K_VBCC_ASM_INCLUDES := -I$(ARCH_M68K_VBCC_SOURCES_DIR)


# --------------------------------------------------------------------------
# Build rules
#

$(ARCH_M68K_VBCC_OBJS): | $(ARCH_M68K_VBCC_OBJS_DIR) $(PRODUCT_LIB_DIR)

$(ARCH_M68K_VBCC_OBJS_DIR):
	$(call mkdir_if_needed,$(ARCH_M68K_VBCC_OBJS_DIR))

$(ARCH_M68K_VBCC_OBJS_DIR)/%.o : $(ARCH_M68K_VBCC_SOURCES_DIR)/%.s
	@echo $<
	@$(AS) $(USER_ASM_CONFIG) $(ARCH_M68K_VBCC_ASM_INCLUDES) -o $@ $<


#============================================================================
# libsc
#============================================================================
# --------------------------------------------------------------------------
# Build variables
#

ARCH_M68K_VBCC_SC_ASM_SOURCES := $(ARCH_M68K_VBCC_SOURCES_DIR)/__divsint64_020.s \
								 $(ARCH_M68K_VBCC_SOURCES_DIR)/__divsint64_060.s \
								 $(ARCH_M68K_VBCC_SOURCES_DIR)/__divuint64_020.s \
								 $(ARCH_M68K_VBCC_SOURCES_DIR)/__divuint64_060.s \
								 $(ARCH_M68K_VBCC_SOURCES_DIR)/__lshint64.s \
								 $(ARCH_M68K_VBCC_SOURCES_DIR)/__modsint64_020.s \
								 $(ARCH_M68K_VBCC_SOURCES_DIR)/__modsint64_060.s \
								 $(ARCH_M68K_VBCC_SOURCES_DIR)/__moduint64_020.s \
								 $(ARCH_M68K_VBCC_SOURCES_DIR)/__moduint64_060.s \
								 $(ARCH_M68K_VBCC_SOURCES_DIR)/__mulint64.s \
								 $(ARCH_M68K_VBCC_SOURCES_DIR)/__rshsint64.s \
								 $(ARCH_M68K_VBCC_SOURCES_DIR)/__rshuint64.s \
								 $(ARCH_M68K_VBCC_SOURCES_DIR)/__uint64toflt64.s \
								 $(ARCH_M68K_VBCC_SOURCES_DIR)/__sint64toflt64.s \
								 $(ARCH_M68K_VBCC_SOURCES_DIR)/__flt64touint64.s \
								 $(ARCH_M68K_VBCC_SOURCES_DIR)/__flt64tosint64.s

ARCH_M68K_VBCC_SC_OBJS := $(patsubst $(ARCH_M68K_VBCC_SOURCES_DIR)/%.s,$(ARCH_M68K_VBCC_SC_OBJS_DIR)/%.o,$(ARCH_M68K_VBCC_SC_ASM_SOURCES))


# --------------------------------------------------------------------------
# Build rules
#

$(ARCH_M68K_VBCC_SC_OBJS): | $(ARCH_M68K_VBCC_SC_OBJS_DIR) $(PRODUCT_LIB_DIR)

$(ARCH_M68K_VBCC_SC_OBJS_DIR):
	$(call mkdir_if_needed,$(ARCH_M68K_VBCC_SC_OBJS_DIR))

$(ARCH_M68K_VBCC_SC_OBJS_DIR)/%.o : $(ARCH_M68K_VBCC_SOURCES_DIR)/%.s
	@echo $<
	@$(AS) $(KERNEL_ASM_CONFIG) $(ARCH_M68K_VBCC_ASM_INCLUDES) -o $@ $<

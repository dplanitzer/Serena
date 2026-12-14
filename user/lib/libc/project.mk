# --------------------------------------------------------------------------
# Build variables
#

LIBC_SOURCES_DIR := $(LIBC_PROJECT_DIR)/src
LIBC_OBJS_DIR := $(LIB_OBJS_DIR)/libc
LIBSC_OBJS_DIR := $(LIB_OBJS_DIR)/libsc

ARCH_M68K_SOURCES_DIR := $(LIBC_SOURCES_DIR)/arch/m68k
ARCH_M68K_OBJS_DIR := $(LIBC_OBJS_DIR)/arch/m68k
ARCH_M68K_SC_OBJS_DIR := $(LIBSC_OBJS_DIR)/arch/m68k

ARCH_M68K_VBCC_SOURCES_DIR := $(LIBC_SOURCES_DIR)/arch/m68k-vbcc
ARCH_M68K_VBCC_OBJS_DIR := $(LIBC_OBJS_DIR)/arch/m68k-vbcc
ARCH_M68K_VBCC_SC_OBJS_DIR := $(LIBSC_OBJS_DIR)/arch/m68k-vbcc

EXT_SOURCES_DIR := $(LIBC_SOURCES_DIR)/ext
EXT_OBJS_DIR := $(LIBC_OBJS_DIR)/ext
EXT_SC_OBJS_DIR := $(LIBSC_OBJS_DIR)/ext

FS_SOURCES_DIR := $(LIBC_SOURCES_DIR)/fs
FS_OBJS_DIR := $(LIBC_OBJS_DIR)/fs

HOST_SOURCES_DIR := $(LIBC_SOURCES_DIR)/host
HOST_OBJS_DIR := $(LIBC_OBJS_DIR)/host

IEEEFP_SOURCES_DIR := $(LIBC_SOURCES_DIR)/ieeefp
IEEEFP_OBJS_DIR := $(LIBC_OBJS_DIR)/ieeefp

LOCALE_SOURCES_DIR := $(LIBC_SOURCES_DIR)/locale
LOCALE_OBJS_DIR := $(LIBC_OBJS_DIR)/locale

MB_SOURCES_DIR := $(LIBC_SOURCES_DIR)/mb
MB_OBJS_DIR := $(LIBC_OBJS_DIR)/mb

MALLOC_SOURCES_DIR := $(LIBC_SOURCES_DIR)/malloc
MALLOC_OBJS_DIR := $(LIBC_OBJS_DIR)/malloc
MALLOC_SC_OBJS_DIR := $(LIBSC_OBJS_DIR)/malloc

PATH_SOURCES_DIR := $(LIBC_SOURCES_DIR)/path
PATH_OBJS_DIR := $(LIBC_OBJS_DIR)/path

PROC_SOURCES_DIR := $(LIBC_SOURCES_DIR)/proc
PROC_OBJS_DIR := $(LIBC_OBJS_DIR)/proc

STDIO_SOURCES_DIR := $(LIBC_SOURCES_DIR)/stdio
STDIO_OBJS_DIR := $(LIBC_OBJS_DIR)/stdio

STDLIB_SOURCES_DIR := $(LIBC_SOURCES_DIR)/stdlib
STDLIB_OBJS_DIR := $(LIBC_OBJS_DIR)/stdlib
STDLIB_SC_OBJS_DIR := $(LIBSC_OBJS_DIR)/stdlib

STRING_SOURCES_DIR := $(LIBC_SOURCES_DIR)/string
STRING_OBJS_DIR := $(LIBC_OBJS_DIR)/string
STRING_SC_OBJS_DIR := $(LIBSC_OBJS_DIR)/string

SYNCH_SOURCES_DIR := $(LIBC_SOURCES_DIR)/synch
SYNCH_OBJS_DIR := $(LIBC_OBJS_DIR)/synch

SERENA_SOURCES_DIR := $(LIBC_SOURCES_DIR)/serena
SERENA_OBJS_DIR := $(LIBC_OBJS_DIR)/serena

SIGNAL_SOURCES_DIR := $(LIBC_SOURCES_DIR)/signal
SIGNAL_OBJS_DIR := $(LIBC_OBJS_DIR)/signal

TIME_SOURCES_DIR := $(LIBC_SOURCES_DIR)/time
TIME_OBJS_DIR := $(LIBC_OBJS_DIR)/time

VCPU_SOURCES_DIR := $(LIBC_SOURCES_DIR)/vcpu
VCPU_OBJS_DIR := $(LIBC_OBJS_DIR)/vcpu

WCS_SOURCES_DIR := $(LIBC_SOURCES_DIR)/wcs
WCS_OBJS_DIR := $(LIBC_OBJS_DIR)/wcs


CSTART_C_SOURCE := $(LIBC_SOURCES_DIR)/_cstart.c
LIBC_C_INCLUDES := -I$(LIBC_HEADERS_DIR) -I$(KERNEL_HEADERS_DIR) -I$(LIBC_SOURCES_DIR)


# --------------------------------------------------------------------------
# Build rules
#

.PHONY: clean-libc clean-libsc $(LIBC_OBJS_DIR) $(LIBSC_OBJS_DIR)


build-libc: $(LIBC_FILE) $(CSTART_FILE)

build-libsc: $(LIBSC_FILE)

$(LIBC_OBJS_DIR):
	$(call mkdir_if_needed,$(LIBC_OBJS_DIR))

$(LIBSC_OBJS_DIR):
	$(call mkdir_if_needed,$(LIBSC_OBJS_DIR))


-include $(ARCH_M68K_SOURCES_DIR)/package.mk
-include $(ARCH_M68K_VBCC_SOURCES_DIR)/package.mk
-include $(EXT_SOURCES_DIR)/package.mk
-include $(FS_SOURCES_DIR)/package.mk
-include $(HOST_SOURCES_DIR)/package.mk
-include $(IEEEFP_SOURCES_DIR)/package.mk
-include $(LOCALE_SOURCES_DIR)/package.mk
-include $(MALLOC_SOURCES_DIR)/package.mk
-include $(MB_SOURCES_DIR)/package.mk
-include $(PATH_SOURCES_DIR)/package.mk
-include $(PROC_SOURCES_DIR)/package.mk
-include $(STDIO_SOURCES_DIR)/package.mk
-include $(STDLIB_SOURCES_DIR)/package.mk
-include $(STRING_SOURCES_DIR)/package.mk
-include $(SYNCH_SOURCES_DIR)/package.mk
-include $(SERENA_SOURCES_DIR)/package.mk
-include $(SIGNAL_SOURCES_DIR)/package.mk
-include $(TIME_SOURCES_DIR)/package.mk
-include $(VCPU_SOURCES_DIR)/package.mk
-include $(WCS_SOURCES_DIR)/package.mk


# libc (hosted)
$(LIBC_FILE): $(ARCH_M68K_OBJS) $(ARCH_M68K_VBCC_OBJS) $(EXT_OBJS) \
			  $(IEEEFP_OBJS) $(LOCALE_OBJS) $(MALLOC_OBJS) $(STDIO_OBJS) \
			  $(STDLIB_OBJS) $(STRING_OBJS) $(SYNCH_OBJS) $(SERENA_OBJS) \
			  $(SIGNAL_OBJS) $(TIME_OBJS) $(FS_OBJS) $(HOST_OBJS) \
			  $(PATH_OBJS) $(PROC_OBJS) $(VCPU_OBJS) $(MB_OBJS) $(WCS_OBJS)
	@echo Making libc.a
	$(LIBTOOL) create $@ $^


# _start() function
$(CSTART_FILE) : $(CSTART_C_SOURCE) | $(PRODUCT_LIB_DIR)
	@echo $<
	@$(CC) $(USER_CC_CONFIG) $(CC_OPT_SETTING) $(CC_PREPROC_DEFS) $(LIBC_C_INCLUDES) -o $@ $<


#libsc (freestanding)
$(LIBSC_FILE): $(ARCH_M68K_SC_OBJS) $(ARCH_M68K_VBCC_SC_OBJS) $(EXT_SC_OBJS) \
			   $(MALLOC_SC_OBJS) $(STDLIB_SC_OBJS) $(STRING_SC_OBJS)
	@echo Making libsc.a
	$(LIBTOOL) create $@ $^


clean-libc:
	$(call rm_if_exists,$(LIBC_OBJS_DIR))

clean-libsc:
	$(call rm_if_exists,$(LIBSC_OBJS_DIR))

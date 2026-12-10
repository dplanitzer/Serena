# --------------------------------------------------------------------------
# Builds:
#   diskimage
#	libtool
#	keymap
#   makerom
#
# and puts them inside the build/tools folder.
#

TARGETS := all diskimage libtool keymap makerom clean

.PHONY: default $(TARGETS)

ifeq ($(OS),Windows_NT)
SUB_MAKEFILE := Makefile-windows
else
UNAME_S := $(shell uname -s)
ifeq ($(UNAME_S),Linux)
SUB_MAKEFILE := Makefile-posix
else 
ifeq ($(UNAME_S),Darwin)
SUB_MAKEFILE := Makefile-posix
else
$(error Unsupported operating system: $(UNAME_S))
endif
endif
endif

default: all

$(TARGETS):
	$(MAKE) -f $(SUB_MAKEFILE) --no-print-directory $@

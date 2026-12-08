# Build the chat_runtime Hexagon DSP skeleton.
#
# Requires the Qualcomm Hexagon SDK (Linux / WSL recommended) with the Hexagon
# toolchain for your DSP architecture (v68/v69/v73/v75/v79...).
#
#   make HEXAGON_SDK_ROOT=/opt/hexagon-sdk HEXAGON_ARCH=v73
#
# Output: libchat_runtime_hexagon.so

HEXAGON_SDK_ROOT ?= /opt/hexagon-sdk
HEXAGON_TOOL_VER ?= 8.8.06
HEXAGON_ARCH    ?= v73

TOOLS := $(HEXAGON_SDK_ROOT)/tools/HEXAGON_Tools/$(HEXAGON_TOOL_VER)/Tools/bin

# `CC` is predefined by GNU Make as "cc", so `CC ?= ...` would never apply and
# the host compiler would be used (it rejects -G0/-mvXX). Only replace Make's
# built-in default; command-line and environment overrides still win.
ifeq ($(origin CC),default)
CC := $(TOOLS)/hexagon-clang
endif

SDK_INCS := -I$(HEXAGON_SDK_ROOT)/incs \
            -I$(HEXAGON_SDK_ROOT)/incs/stddef

CFLAGS  ?= -O3 -G0 -fPIC -m$(HEXAGON_ARCH) -Wall -Wextra
CFLAGS  += $(SDK_INCS)
LDFLAGS ?= -shared -Wl,-soname,libchat_runtime_hexagon.so

# Uncomment to enable FARF logging from the DSP (needs HAP_farf, see README).
# CFLAGS += -DCHAT_RUNTIME_HEXAGON_DEBUG

TARGET := libchat_runtime_hexagon.so
SRC    := chat_runtime_hexagon_skel.c
HDR    := chat_runtime_hexagon_protocol.h chat_runtime_hexagon_kernels.h

HOST_CC ?= cc

.PHONY: all clean test

all: $(TARGET)

$(TARGET): $(SRC) $(HDR)
	@test -x "$(CC)" || { \
	  echo "error: Hexagon compiler not found: $(CC)" >&2; \
	  echo "  set HEXAGON_SDK_ROOT and HEXAGON_TOOL_VER, or CC=/path/to/hexagon-clang" >&2; \
	  exit 1; }
	$(CC) $(CFLAGS) $(LDFLAGS) -o $@ $(SRC)

# Run the same matvec kernels on the host to validate the packing math.
test: kernel_test
	./kernel_test

kernel_test: kernel_test.c chat_runtime_hexagon_kernels.h
	$(HOST_CC) -O2 -Wall -Wextra -o $@ kernel_test.c

clean:
	rm -f $(TARGET) kernel_test

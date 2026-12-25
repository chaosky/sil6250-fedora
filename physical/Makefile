# SPDX-License-Identifier: MIT
# Example: make -C physical OUT=/tmp/sil6250-check
OUT ?= sil6250-check
PKG_CONFIG ?= pkg-config
PACKAGES = libfprint-2 gio-unix-2.0

.PHONY: all test
all: $(OUT)

$(OUT): check.c Makefile
	$(PKG_CONFIG) --exists $(PACKAGES)
	$(CC) $(CPPFLAGS) $(CFLAGS) -fPIE -pie -Wl,-z,now,-z,relro -std=c11 -Wall -Wextra -Wformat=2 -Werror=format-security \
	    $$($(PKG_CONFIG) --cflags $(PACKAGES)) check.c $(LDFLAGS) \
	    $$($(PKG_CONFIG) --libs $(PACKAGES)) -ldl $(LDLIBS) -o "$@"

test: $(OUT)
	"$(abspath $(OUT))" --help >/dev/null
	python3 -B -m unittest -v test_report

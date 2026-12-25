#!/usr/bin/env bash
# SPDX-License-Identifier: MIT
set -euo pipefail
cd "$(dirname "$0")/.."
gcc -fPIC -O2 -std=c11 -Wall -Wextra -Werror $(pkg-config --cflags glib-2.0) -Iinclude -c tests/fixture.c -o build/test/fixture.o
ar rcs build/test/libsil6250_ffi.a build/test/fixture.o

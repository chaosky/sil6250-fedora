#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Apply the SIL6250 driver to an unpacked libfprint 1.94.100 source tree."""
from pathlib import Path
import argparse


def insert_once(text, anchor, addition):
    if text.count(anchor) != 1:
        raise SystemExit(f"Unexpected Meson layout around {anchor!r}")
    if anchor + addition in text:
        return text
    return text.replace(anchor, anchor + addition)


def overlay(root):
    if root.is_symlink():
        raise SystemExit("Expected a source directory")
    top = root / "meson.build"
    lib = root / "libfprint/meson.build"
    tests = root / "tests/meson.build"
    driver = root / "libfprint/drivers/sil6250.c"
    if any(p.is_symlink() or not p.resolve().is_relative_to(root.resolve())
           for p in (top, lib, tests, driver)):
        raise SystemExit("Unexpected path in source tree")
    text = top.read_text()
    if "version: '1.94.100'," not in text:
        raise SystemExit("This overlay requires libfprint 1.94.100")
    text = insert_once(text, "    'secugen': {},\n",
                       "    'sil6250': { 'helper': ['sil6250'] },\n")
    text = insert_once(text, "        optional_deps += openssl_dep\n",
                       "    elif i == 'sil6250'\n"
                       "        optional_deps += dependency('sil6250-ffi', method: 'pkg-config')\n")
    sources = insert_once(lib.read_text(), "    'secugen' : files('drivers/secugen.c'),\n",
                          "    'sil6250' : files('drivers/sil6250.c'),\n")
    sources = insert_once(sources, "    'openssl': files(),\n",
                          "    'sil6250': files(),\n")
    # The non-introspection branch iterates a Meson dictionary, not a list.
    test_text = tests.read_text().replace("foreach driver_test: drivers_tests\n",
                                          "foreach driver_test, _ : drivers_tests\n")
    source = Path(__file__).with_name("sil6250.c").read_text()
    if driver.exists() and driver.read_text() != source:
        raise SystemExit("Refusing to overwrite a different SIL6250 driver")
    for path, content in ((driver, source), (top, text), (lib, sources), (tests, test_text)):
        if not path.exists() or path.read_text() != content:
            path.write_text(content)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", type=Path, help="dedicated build copy of libfprint")
    overlay(parser.parse_args().source)

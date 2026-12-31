#!/usr/bin/env python3
"""Unit tests for PE import-table and ELF DT_NEEDED/GLIBC checks."""
from __future__ import annotations

import importlib.util
from pathlib import Path
import struct
import tempfile
import unittest
from unittest.mock import patch

SCRIPT = Path(__file__).resolve().parent / "verify-binary-deps.py"
SPEC = importlib.util.spec_from_file_location("verify_binary_deps", SCRIPT)
MOD = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(MOD)


def build_synthetic_pe(dll_names: list[str], pe32_plus: bool = False) -> bytes:
    """Construct a minimal PE32 or PE32+ buffer with a single .rdata import section."""
    e_lfanew = 0x80
    opt_size = 0xF0 if pe32_plus else 0xE0
    sec_off = e_lfanew + 24 + opt_size
    raw_off = 0x400
    vaddr = 0x1000

    rdata = bytearray()
    desc_count = len(dll_names) + 1
    names_base = desc_count * 20
    name_rvas: list[int] = []
    name_bytes = bytearray()
    for name in dll_names:
        name_rvas.append(vaddr + names_base + len(name_bytes))
        name_bytes.extend(name.encode("ascii") + b"\x00")
    for rva in name_rvas:
        rdata.extend(struct.pack("<IIIII", 0, 0, 0, rva, 0))
    rdata.extend(b"\x00" * 20)
    rdata.extend(name_bytes)

    buf = bytearray(raw_off + len(rdata))
    buf[:2] = b"MZ"
    struct.pack_into("<I", buf, 0x3C, e_lfanew)
    buf[e_lfanew : e_lfanew + 4] = b"PE\x00\x00"
    struct.pack_into("<H", buf, e_lfanew + 6, 1)
    struct.pack_into("<H", buf, e_lfanew + 20, opt_size)

    opt_off = e_lfanew + 24
    if pe32_plus:
        struct.pack_into("<H", buf, opt_off, 0x20B)
        struct.pack_into("<I", buf, opt_off + 108, 16)
        dirs_off = opt_off + 112
    else:
        struct.pack_into("<H", buf, opt_off, 0x10B)
        struct.pack_into("<I", buf, opt_off + 92, 16)
        dirs_off = opt_off + 96

    if dll_names:
        struct.pack_into("<II", buf, dirs_off + 8, vaddr, desc_count * 20)

    buf[sec_off : sec_off + 8] = b".rdata\x00\x00"
    struct.pack_into("<IIII", buf, sec_off + 8, len(rdata), vaddr, len(rdata), raw_off)
    buf[raw_off : raw_off + len(rdata)] = rdata
    return bytes(buf)


class VerifyBinaryDepsTests(unittest.TestCase):
    def setUp(self) -> None:
        self.tmp = tempfile.TemporaryDirectory()
        self.root = Path(self.tmp.name)

    def tearDown(self) -> None:
        self.tmp.cleanup()

    def test_pe32_and_pe32_plus_allowed_imports(self) -> None:
        for name, is_plus in (("ok32.exe", False), ("ok64.dll", True)):
            p = self.root / name
            p.write_bytes(build_synthetic_pe(["KERNEL32.dll", "USER32.dll", "api-ms-win-crt-runtime-l1-1-0.dll"], is_plus))
            self.assertEqual(MOD.check_pe(p), [])

    def test_pe_rejects_non_system_dll(self) -> None:
        p = self.root / "bad.exe"
        p.write_bytes(build_synthetic_pe(["KERNEL32.dll", "libwinpthread-1.dll"]))
        errors = MOD.check_pe(p)
        self.assertEqual(len(errors), 1)
        self.assertIn("libwinpthread-1.dll", errors[0])

    def test_pe_zero_import_directory(self) -> None:
        p = self.root / "empty.dll"
        p.write_bytes(build_synthetic_pe([]))
        self.assertEqual(MOD.check_pe(p), [])

    def test_elf_checks_needed_and_glibc_ceiling(self) -> None:
        fake = self.root / "fake.so"
        fake.write_bytes(b"\x7fELF")

        def mock_ok(cmd, text=True, errors="ignore"):
            if cmd[1] == "-d":
                return " 0x0000000000000001 (NEEDED) Shared library: [libc.so.6]\n 0x0000000000000001 (NEEDED) Shared library: [libdl.so.2]\n"
            return "  0x0010:   Name: GLIBC_2.2.5  Flags: none\n  0x0020:   Name: GLIBC_2.28  Flags: none\n"

        with patch.object(MOD.subprocess, "check_output", side_effect=mock_ok):
            self.assertEqual(MOD.check_elf(fake, max_glibc="2.28"), [])

        def mock_bad(cmd, text=True, errors="ignore"):
            if cmd[1] == "-d":
                return " 0x0000000000000001 (NEEDED) Shared library: [libgtk-3.so.0]\n 0x0000000000000001 (NEEDED) Shared library: [libstdc++.so.6]\n"
            return "  0x0010:   Name: GLIBC_2.34  Flags: none\n"

        with patch.object(MOD.subprocess, "check_output", side_effect=mock_bad):
            errs = MOD.check_elf(fake, max_glibc="2.28")
        self.assertTrue(any("libgtk-3.so.0" in e for e in errs))
        self.assertTrue(any("libstdc++.so.6" in e for e in errs))
        self.assertTrue(any("GLIBC_2.34" in e for e in errs))


if __name__ == "__main__":
    unittest.main()

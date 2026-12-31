#!/usr/bin/env python3
"""Verify Windows PE import tables and Linux ELF DT_NEEDED/GLIBC ABI ceilings."""
from __future__ import annotations

import argparse
from pathlib import Path
import re
import struct
import subprocess
import sys

ALLOWED_WIN_DLL_PREFIXES = (
    "api-ms-win-",
    "ext-ms-win-",
)

ALLOWED_WIN_DLLS = {
    "advapi32.dll",
    "bcrypt.dll",
    "bcryptprimitives.dll",
    "cfgmgr32.dll",
    "comctl32.dll",
    "comdlg32.dll",
    "crypt32.dll",
    "d3d9.dll",
    "dbghelp.dll",
    "dwmapi.dll",
    "gdi32.dll",
    "hid.dll",
    "imm32.dll",
    "iphlpapi.dll",
    "kernel32.dll",
    "kernelbase.dll",
    "msimg32.dll",
    "msvcrt.dll",
    "ntdll.dll",
    "ole32.dll",
    "oleaut32.dll",
    "powrprof.dll",
    "propsys.dll",
    "psapi.dll",
    "rpcrt4.dll",
    "sechost.dll",
    "setupapi.dll",
    "shcore.dll",
    "shell32.dll",
    "shlwapi.dll",
    "synchronization.dll",
    "ucrtbase.dll",
    "user32.dll",
    "userenv.dll",
    "uxtheme.dll",
    "version.dll",
    "winhttp.dll",
    "wininet.dll",
    "winmm.dll",
    "winspool.drv",
    "ws2_32.dll",
    "xinput1_4.dll",
}

DEFAULT_ALLOWED_NEEDED = {
    "libc.so.6",
    "libdl.so.2",
    "libm.so.6",
    "libpthread.so.0",
    "librt.so.1",
    "ld-linux-x86-64.so.2",
}

NEEDED_RE = re.compile(r"\(NEEDED\)\s+Shared library:\s+\[([^\]]+)\]")
GLIBC_RE = re.compile(r"\bGLIBC_(\d+)\.(\d+)(?:\.(\d+))?\b")


def parse_version_tuple(version: str) -> tuple[int, int, int]:
    parts = version.strip().split(".")
    if len(parts) not in (2, 3) or not all(p.isdigit() for p in parts):
        raise ValueError(f"Invalid glibc version '{version}'; expected X.Y or X.Y.Z")
    nums = [int(p) for p in parts]
    if len(nums) == 2:
        nums.append(0)
    return (nums[0], nums[1], nums[2])


def pe_imported_dlls(path: Path) -> list[str]:
    """Extract imported DLL names from a PE32 or PE32+ image."""
    data = path.read_bytes()
    if len(data) < 0x40 or data[:2] != b"MZ":
        raise ValueError(f"{path}: not a valid MZ/PE executable")
    pe_off = struct.unpack_from("<I", data, 0x3C)[0]
    if pe_off + 24 > len(data) or data[pe_off : pe_off + 4] != b"PE\x00\x00":
        raise ValueError(f"{path}: missing PE signature at 0x{pe_off:X}")

    num_sections = struct.unpack_from("<H", data, pe_off + 6)[0]
    opt_size = struct.unpack_from("<H", data, pe_off + 20)[0]
    opt_off = pe_off + 24
    if opt_off + opt_size > len(data) or opt_size < 0x60:
        raise ValueError(f"{path}: truncated PE optional header")

    magic = struct.unpack_from("<H", data, opt_off)[0]
    if magic == 0x10B:
        count_off, dirs_off = opt_off + 92, opt_off + 96
    elif magic == 0x20B:
        count_off, dirs_off = opt_off + 108, opt_off + 112
    else:
        raise ValueError(f"{path}: unsupported PE optional header magic 0x{magic:X}")

    if count_off + 4 > opt_off + opt_size:
        raise ValueError(f"{path}: optional header too short for data directory count")
    num_dirs = struct.unpack_from("<I", data, count_off)[0]
    if num_dirs < 2 or dirs_off + 16 > opt_off + opt_size:
        return []

    import_rva, import_size = struct.unpack_from("<II", data, dirs_off + 8)
    if import_rva == 0 or import_size == 0:
        return []

    sec_table = opt_off + opt_size
    if sec_table + num_sections * 40 > len(data):
        raise ValueError(f"{path}: truncated section table")

    sections: list[tuple[int, int, int]] = []
    for idx in range(num_sections):
        entry = sec_table + idx * 40
        vsize, vaddr, raw_size, raw_off = struct.unpack_from("<IIII", data, entry + 8)
        span = max(vsize, raw_size)
        if raw_size and span:
            sections.append((vaddr, span, raw_off))

    def rva_to_off(rva: int) -> int:
        for vaddr, span, raw_off in sections:
            if vaddr <= rva < vaddr + span:
                offset = raw_off + (rva - vaddr)
                if 0 <= offset < len(data):
                    return offset
        raise ValueError(f"{path}: RVA 0x{rva:X} outside mapped PE sections")

    table_off = rva_to_off(import_rva)
    dlls: list[str] = []
    seen: set[str] = set()
    cursor = table_off
    while True:
        if cursor + 20 > len(data):
            raise ValueError(f"{path}: truncated import descriptor table")
        desc = data[cursor : cursor + 20]
        if desc == b"\x00" * 20:
            break
        name_rva = struct.unpack_from("<I", desc, 12)[0]
        if name_rva != 0:
            name_off = rva_to_off(name_rva)
            end = data.find(b"\x00", name_off)
            if end == -1:
                raise ValueError(f"{path}: unterminated DLL name at 0x{name_off:X}")
            name = data[name_off:end].decode("ascii", errors="strict")
            low = name.lower()
            if low not in seen:
                seen.add(low)
                dlls.append(name)
        cursor += 20
    return dlls


def check_pe(path: Path) -> list[str]:
    dlls = pe_imported_dlls(path)
    errors: list[str] = []
    for dll in dlls:
        low = dll.lower()
        if low in ALLOWED_WIN_DLLS or low.startswith(ALLOWED_WIN_DLL_PREFIXES):
            continue
        errors.append(f"{path}: unexpected non-system DLL import '{dll}'")
    return errors


def check_elf(
    path: Path,
    max_glibc: str = "2.28",
    allowed_needed: set[str] | None = None,
    readelf_bin: str = "readelf",
) -> list[str]:
    if allowed_needed is None:
        allowed_needed = DEFAULT_ALLOWED_NEEDED
    ceiling = parse_version_tuple(max_glibc)
    errors: list[str] = []

    dynamic = subprocess.check_output([readelf_bin, "-d", str(path)], text=True, errors="ignore")
    needed = NEEDED_RE.findall(dynamic)
    for lib in sorted(set(needed)):
        if lib not in allowed_needed:
            errors.append(f"{path}: unexpected ELF DT_NEEDED library '{lib}'")

    versions = subprocess.check_output([readelf_bin, "-V", str(path)], text=True, errors="ignore")
    too_new: set[str] = set()
    for major, minor, patch in GLIBC_RE.findall(versions):
        ver = (int(major), int(minor), int(patch or 0))
        if ver > ceiling:
            label = f"GLIBC_{major}.{minor}" + (f".{patch}" if patch else "")
            too_new.add(label)
    for label in sorted(too_new):
        errors.append(f"{path}: requires {label}, exceeding ceiling GLIBC_{max_glibc}")
    return errors


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--pe", nargs="*", type=Path, default=[], help="Windows PE executables or DLLs to check")
    parser.add_argument("--elf", nargs="*", type=Path, default=[], help="Linux ELF binaries or shared libraries to check")
    parser.add_argument("--max-glibc", default="2.28", help="Maximum allowed GLIBC symbol version (default: 2.28)")
    parser.add_argument("--allow-needed", default="", help="Comma-separated extra allowed ELF DT_NEEDED SONAMEs")
    parser.add_argument("--readelf", default="readelf", help="readelf executable path")
    args = parser.parse_args(argv)

    if not args.pe and not args.elf:
        parser.error("Provide at least one --pe or --elf target")

    allowed_needed = set(DEFAULT_ALLOWED_NEEDED)
    if args.allow_needed.strip():
        for entry in args.allow_needed.split(","):
            if entry.strip():
                allowed_needed.add(entry.strip())

    errors: list[str] = []
    for path in args.pe:
        try:
            pe_errors = check_pe(path)
        except Exception as exc:
            errors.append(str(exc))
            continue
        if pe_errors:
            errors.extend(pe_errors)
        else:
            print(f"PASS: PE imports OK for {path}")

    for path in args.elf:
        try:
            elf_errors = check_elf(path, max_glibc=args.max_glibc, allowed_needed=allowed_needed, readelf_bin=args.readelf)
        except Exception as exc:
            errors.append(str(exc))
            continue
        if elf_errors:
            errors.extend(elf_errors)
        else:
            print(f"PASS: ELF deps/ABI (<= GLIBC_{args.max_glibc}) OK for {path}")

    if errors:
        for err in errors:
            print(f"ERROR: {err}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

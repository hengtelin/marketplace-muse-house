#!/usr/bin/env python3
"""Linker-map RAM budget check (design: docs/design/boot-and-memory.md I1/I2).

Plain statics land in internal RAM; ~58 KB of avatar/SD buffers there
exhausted the heap (Step 0c). This asserts, from the build's .map file:
  * .dram0.bss (internal) stays under the ceiling (Step 0d: 43,200 B;
    default ceiling 49,152 B leaves ~6 KB headroom, not 58 KB), and
  * .ext_ram.bss exists in the PSRAM window (0x3c2xxxxx), i.e. the
    EXT_RAM_BSS_ATTR buffers really landed in PSRAM.
Usage: python3 check_ram_budget.py <muse-gadget.map> [--dram-bss-max N]
Exit 0 = within budget, 1 = over / missing section.
"""
import re
import sys
from pathlib import Path

SECTION = re.compile(r"^(\.(?:dram0|ext_ram)\.bss)\s+(0x[0-9a-fA-F]+)\s+(0x[0-9a-fA-F]+)", re.M)
DEFAULT_DRAM_BSS_MAX = 49_152


def parse_sections(map_text):
    return {name: (int(addr, 16), int(size, 16))
            for name, addr, size in SECTION.findall(map_text)}


def check(map_text, dram_bss_max=DEFAULT_DRAM_BSS_MAX):
    sections = parse_sections(map_text)
    problems = []
    dram = sections.get(".dram0.bss")
    if dram is None:
        problems.append(".dram0.bss section not found in map")
    elif dram[1] > dram_bss_max:
        problems.append(
            f".dram0.bss is {dram[1]:,} B, over the {dram_bss_max:,} B ceiling "
            f"by {dram[1] - dram_bss_max:,} B — a large buffer likely lost "
            "its EXT_RAM_BSS_ATTR (see boot-and-memory I1)")
    ext = sections.get(".ext_ram.bss")
    if ext is None:
        problems.append(".ext_ram.bss section not found — PSRAM buffers missing")
    elif not (0x3C200000 <= ext[0] < 0x3C300000):
        problems.append(f".ext_ram.bss at {ext[0]:#010x}, outside PSRAM window 0x3c2xxxxx")
    return sections, problems


def main(argv):
    if len(argv) < 2:
        print(__doc__)
        return 2
    ceiling = DEFAULT_DRAM_BSS_MAX
    if "--dram-bss-max" in argv:
        ceiling = int(argv[argv.index("--dram-bss-max") + 1])
    sections, problems = check(Path(argv[1]).read_text(errors="ignore"), ceiling)
    for name, (addr, size) in sorted(sections.items()):
        print(f"{name}: addr {addr:#010x} size {size:,} B")
    for problem in problems:
        print(f"FAIL {problem}")
    print("RAM budget: " + ("FAIL" if problems else f"OK (.dram0.bss ceiling {ceiling:,} B)"))
    return 1 if problems else 0


if __name__ == "__main__":
    raise SystemExit(main(sys.argv))

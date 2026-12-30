#!/usr/bin/env python3
"""Verify production and scripted VICE builds share one memory layout.

The scripted test binary in tests/vice/script_main.c must declare the same
`#pragma region` layout, soft stack size and source list/flags as src/main.c
and the production Makefile; otherwise a scripted build can move bss_ai/bss_high
and hide a production memory-map regression.  tools/check_map.py validates each
individual map/asm pair; this check keeps the two region declarations from
drifting apart.

Usage: check_parity.py
"""
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools"))
import check_map  # noqa: E402

NUM = r"(?:0x[0-9A-Fa-f]+|\d+)"


def die(msg):
    print("check_parity: ERROR: %s" % msg, file=sys.stderr)
    sys.exit(1)


def parse_main(path):
    text = path.read_text(encoding="utf-8")
    stack = re.findall(r"#pragma\s+stacksize\s*\(\s*(\d+)\s*\)", text)
    heap = re.findall(r"#pragma\s+heapsize\s*\(\s*(\d+)\s*\)", text)
    if len(stack) != 1 or len(heap) != 1:
        die("%s must declare exactly one stacksize and heapsize pragma" % path)
    regions = {}
    pat = re.compile(
        r"#pragma\s+region\s*\(\s*(\w+)\s*,\s*(" + NUM + r")\s*,\s*(" + NUM +
        r")\s*,\s*,\s*,\s*\{([^}]*)\}\s*\)"
    )
    for m in pat.finditer(text):
        name = m.group(1)
        if name in regions:
            die("%s declares region %s twice" % (path, name))
        sections = tuple(s.strip() for s in m.group(4).split(","))
        regions[name] = (int(m.group(2), 0), int(m.group(3), 0), sections)
    if not regions:
        die("%s has no #pragma region declarations" % path)
    return int(stack[0]), int(heap[0]), regions


def check_sources(make_text, script_text):
    make_srcs = set()
    for var in ("GAME_SRCS", "C64_SRCS"):
        m = re.search(r"^%s\s*:=(.*?)(?=^\w+\s*:=|\n\n|\Z)" % var, make_text,
                      re.M | re.S)
        if not m:
            die("Makefile has no %s" % var)
        found = re.findall(r"src/[\w/]+\.c", m.group(1))
        if not found:
            die("Makefile %s lists no sources" % var)
        make_srcs.update(found)
    make_srcs.add("src/main.c")
    script_srcs = set(re.findall(r"src/[\w/]+\.c", script_text))
    script_srcs.add("tests/vice/script_main.c")
    if make_srcs - {"src/main.c"} != script_srcs - {"tests/vice/script_main.c"}:
        die(
            "scripted source list differs from production: missing=%s extra=%s"
            % (
                sorted((make_srcs - {"src/main.c"}) - script_srcs),
                sorted((script_srcs - {"tests/vice/script_main.c"}) - make_srcs),
            )
        )
    expected_flags = {"-tm=c64", "-Os", "-Oo", "-Oz", "-xz"}
    if not expected_flags.issubset(set(make_text.replace("\n", " ").split())):
        die("Makefile OSC_FLAGS does not carry %s" % sorted(expected_flags))
    if "flags=-Os -Oo -Oz -xz" not in script_text or "-tm=c64" not in script_text:
        die("tests/vice/build_script.sh flags differ from production")
    return len(make_srcs - {"src/main.c"})


def main():
    prod_stack, prod_heap, prod_regions = parse_main(ROOT / "src/main.c")
    script_stack, script_heap, script_regions = parse_main(
        ROOT / "tests/vice/script_main.c"
    )
    if (prod_stack, prod_heap) != (script_stack, script_heap):
        die(
            "stack/heap differs: production (%d, %d), scripted (%d, %d)"
            % (prod_stack, prod_heap, script_stack, script_heap)
        )
    if prod_heap != 0:
        die("heapsize must be 0, got %d" % prod_heap)
    if prod_stack < check_map.MIN_SOFT_STACK:
        die("stacksize %d below minimum %d" % (prod_stack, check_map.MIN_SOFT_STACK))
    if prod_regions != script_regions:
        only_prod = sorted(set(prod_regions) - set(script_regions))
        only_script = sorted(set(script_regions) - set(prod_regions))
        changed = sorted(
            name for name in set(prod_regions) & set(script_regions)
            if prod_regions[name] != script_regions[name]
        )
        die(
            "region declarations differ: only production=%s only scripted=%s "
            "changed=%s" % (only_prod, only_script, changed)
        )

    main_reg = prod_regions.get("main")
    if main_reg is None:
        die("missing main region declaration")
    if main_reg[0] != check_map.MAIN_START or main_reg[1] != check_map.STACK_TOP:
        die(
            "main region must be $%04X-$%04X, got $%04X-$%04X"
            % (check_map.MAIN_START, check_map.STACK_TOP, main_reg[0], main_reg[1])
        )
    for name, (exp_start, exp_end) in check_map.EXPECTED_REGIONS.items():
        reg = prod_regions.get(name)
        if reg is None:
            die("tools/check_map.py expects region %s but sources do not declare it" % name)
        if (reg[0], reg[1]) != (exp_start, exp_end):
            die(
                "region %s is $%04X-$%04X in sources, check_map expects $%04X-$%04X"
                % (name, reg[0], reg[1], exp_start, exp_end)
            )

    make_text = (ROOT / "Makefile").read_text(encoding="utf-8")
    script_text = (ROOT / "tests/vice/build_script.sh").read_text(encoding="utf-8")
    src_count = check_sources(make_text, script_text)

    print(
        "layout parity ok: %d regions, %d B stack, %d sources/flags match "
        "production and scripted builds" % (len(prod_regions), prod_stack, src_count)
    )


if __name__ == "__main__":
    main()

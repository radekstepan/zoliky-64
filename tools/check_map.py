#!/usr/bin/env python3
"""Check the Oscar64 memory map and generated assembly for Zoliky/64.

Fails the build on layout or stack-margin violations that the compiler's
overlapping region declarations could otherwise hide:

  * every declared region stays inside its intended physical range and no
    sections overlap the BAL8TRO music regions or each other; the packed
    ro_gap_ai/ro_gap_hi read-only sections stay inside bss_ai/bss_high;
  * `bss` ends before the soft stack, the soft stack budget is at least 683 B,
    and the worst dynamic soft-stack call path (parsed from the generated
    assembly, including an IRQ interrupting `main`) fits in the usable STACK
    section with a safety margin;
  * `mus_r1`/`mus_r2` stay within `$BA00-$BFFF`/`$C622-$CBFF` and `mus_boot`
    within `$CC00-$CFFF`.

Usage: check_map.py <build.map> <build.asm>
"""
import re
import sys


MAIN_START = 0x0880
STACK_TOP = 0xA50C
MIN_SOFT_STACK = 683
MIN_DYNAMIC_MARGIN = 16

# Tightened, disjoint physical regions (see src/main.c and script_main.c).
EXPECTED_REGIONS = {
    "ro_gap_low": (0xA50C, 0xA51B),
    "bss_ai": (0xA51B, 0xBA00),
    "ro_gap_mid": (0xC000, 0xC01D),
    "bss_high": (0xC01D, 0xC622),
    "mus_r1": (0xBA00, 0xC000),
    "mus_r2": (0xC622, 0xCC00),
    "mus_boot": (0xCC00, 0xD000),
}
# The main region's map end shrinks to the dynamic STACK start after the
# stack budget is reserved; the top of the soft stack is sstack's end.
MUSIC_RANGES = {
    "mus_r1": (0xBA00, 0xC000),
    "mus_r2": (0xC622, 0xCC00),
    "mus_boot": (0xCC00, 0xD000),
}


def die(msg):
    print("check_map: ERROR: %s" % msg, file=sys.stderr)
    sys.exit(1)


def parse_map(path):
    sections = {}
    regions = {}
    objects = []
    mode = None
    with open(path, "r", encoding="utf-8") as f:
        for line in f:
            line = line.rstrip("\n")
            if line == "sections":
                mode = "sections"
                continue
            if line == "regions":
                mode = "regions"
                continue
            if line == "objects":
                mode = "objects"
                continue
            if line == "objects by size":
                mode = "sizes"
                continue
            if not line.strip():
                continue
            if mode == "sections":
                m = re.match(r"^([0-9a-f]{4,5}) - ([0-9a-f]{4,5}) : ([^,]+), (\S+)$", line)
                if not m:
                    die("bad sections line in %s: %r" % (path, line))
                start, end = int(m.group(1), 16), int(m.group(2), 16)
                typ, name = m.group(3), m.group(4)
                if name in sections:
                    die("duplicate section %s" % name)
                sections[name] = (start, end, typ)
            elif mode == "regions":
                m = re.match(
                    r"^([0-9a-f]{4,5}) - ([0-9a-f]{4,5}) : ([0-9a-f]{4}), ([0-9a-f]{4}), (\S+)$",
                    line,
                )
                if not m:
                    die("bad regions line in %s: %r" % (path, line))
                regions[m.group(5)] = (
                    int(m.group(1), 16),
                    int(m.group(2), 16),
                    int(m.group(3), 16),
                    int(m.group(4), 16),
                )
            elif mode == "objects":
                m = re.match(
                    r"^([0-9a-f]{4}) - ([0-9a-f]{4}) : ([^,]+), ([^:]+):(\S+)$", line
                )
                if not m:
                    continue
                objects.append(
                    (
                        int(m.group(1), 16),
                        int(m.group(2), 16),
                        m.group(3),
                        m.group(4),
                        m.group(5),
                    )
                )
    if not sections or not regions:
        die("map %s has no sections/regions block" % path)
    return sections, regions, objects


def parse_asm(path):
    funcs = {}          # function -> list of (mnemonic, operands)
    order = []
    current = None
    ins_re = re.compile(r"^([0-9a-f]{4}) : (?:[0-9a-f_]{2} ){3}(.*)$")
    label_re = re.compile(r"^([A-Za-z_$][^\s:]*): ;")
    with open(path, "r", encoding="utf-8") as f:
        for line in f:
            lm = label_re.match(line)
            if lm:
                current = lm.group(1)
                if current not in funcs:
                    funcs[current] = []
                    order.append(current)
                continue
            im = ins_re.match(line)
            if not im or current is None:
                continue
            rest = im.group(1)
            code = rest.split(";", 1)[0].strip()
            if not code:
                continue
            parts = code.split(None, 1)
            mnem = parts[0]
            ops = parts[1].strip() if len(parts) > 1 else ""
            funcs[current].append((mnem, ops))
    if not funcs:
        die("assembly %s has no functions" % path)
    return funcs, order


def resolve_func(addr, ranges, func_names):
    hits = []
    for start, end, name in ranges:
        if start <= addr < end and name in func_names:
            hits.append((start, end, name))
    if not hits:
        return None
    # Prefer an exact function start; aliases are allowed.
    hits.sort(key=lambda x: (x[0] != addr, -(x[1] - x[0])))
    return hits[0][2]


def main():
    if len(sys.argv) != 3:
        print("usage: check_map.py <build.map> <build.asm>", file=sys.stderr)
        sys.exit(2)
    map_path, asm_path = sys.argv[1], sys.argv[2]

    sections, regions, objects = parse_map(map_path)
    funcs, asm_order = parse_asm(asm_path)

    # ---- structural layout ----
    required_sections = [
        "startup", "code", "iec_code", "data", "bss", "stack", "sstack",
        "ro_gap_low", "ro_gap_mid", "ro_gap_ai", "ro_gap_hi",
        "bss_ai", "ai_code", "bss_high",
        "mus_r1", "mus_r2", "mus_boot", "heap", "zeropage",
    ]
    for name in required_sections:
        if name not in sections:
            die("missing section %s in map" % name)

    for name, (exp_start, exp_end) in EXPECTED_REGIONS.items():
        if name not in regions:
            die("missing region %s in map" % name)
        start, end, _nonzero, _used = regions[name]
        if (start, end) != (exp_start, exp_end):
            die(
                "region %s is $%04X-$%04X, expected $%04X-$%04X"
                % (name, start, end, exp_start, exp_end)
            )
        sec_start, sec_end, _typ = sections[name]
        # Oscar64 leaves unreferenced sections empty at $10000-$10000 (or
        # drops them to zero size); an empty section cannot overlap anything.
        if sec_start != sec_end and not (start <= sec_start <= sec_end <= end):
            die(
                "section %s ($%04X-$%04X) escapes its region $%04X-$%04X"
                % (name, sec_start, sec_end, start, end)
            )
    for sec_name, reg_name in (("ro_gap_ai", "bss_ai"), ("ai_code", "bss_ai"), ("ro_gap_hi", "bss_high")):
        reg_start, reg_end = regions[reg_name][0], regions[reg_name][1]
        sec_start, sec_end, _typ = sections[sec_name]
        if sec_start != sec_end and not (reg_start <= sec_start <= sec_end <= reg_end):
            die(
                "section %s ($%04X-$%04X) escapes its region %s $%04X-$%04X"
                % (sec_name, sec_start, sec_end, reg_name, reg_start, reg_end)
            )

    # IEC timing code: the wait_line_t poll loop must stay on one 6502 page
    # (no page-cross branch penalty) and iec_writeb must be 64-byte aligned so
    # its bit loop never crosses a page either.
    def code_obj(name):
        return [
            o for o in objects
            if o[2] == name and o[3] == "NATIVE_CODE" and o[4] in ("code", "ai_code", "iec_code")
        ]

    wt = code_obj("wait_line_t")
    wb = code_obj("iec_writeb")
    # Minimal diagnostic builds dead-strip the IEC/storage layer entirely.
    if wt or wb:
        if len(wt) != 1:
            die("expected one wait_line_t code object, found %d" % len(wt))
        if (wt[0][0] >> 8) != ((wt[0][1] - 1) >> 8):
            die(
                "wait_line_t ($%04X-$%04X) crosses a 6502 page boundary"
                % (wt[0][0], wt[0][1])
            )
        if len(wb) != 1:
            die("expected one iec_writeb code object, found %d" % len(wb))
        if wb[0][0] % 64 != 0:
            die("iec_writeb starts at $%04X, not 64-byte aligned" % wb[0][0])

    if "main" not in regions:
        die("missing main region")
    stack_start, stack_end, stack_typ = sections["stack"]
    if stack_typ != "STACK":
        die("section stack has type %s" % stack_typ)
    sstack_start, sstack_end, _ = sections["sstack"]
    if sstack_end != STACK_TOP:
        die("soft stack top is $%04X, expected $%04X" % (sstack_end, STACK_TOP))

    main_r_start, main_r_end, _nz, _used = regions["main"]
    if main_r_start != MAIN_START:
        die("main region starts at $%04X, expected $%04X" % (main_r_start, MAIN_START))
    if main_r_end != stack_start:
        die("main region ends at $%04X, expected stack start $%04X" % (main_r_end, stack_start))

    soft_stack_budget = STACK_TOP - stack_start
    if soft_stack_budget < MIN_SOFT_STACK:
        die(
            "soft stack budget is %d B, minimum is %d B"
            % (soft_stack_budget, MIN_SOFT_STACK)
        )

    code = sections["code"]
    data = sections["data"]
    bss = sections["bss"]
    if code[0] < MAIN_START:
        die("code starts below $%04X" % MAIN_START)
    if not (code[1] <= data[0] and data[1] <= bss[0]):
        die("code/data/bss are not in order")
    if bss[1] > stack_start:
        die(
            "bss ends at $%04X, overlapping the soft stack at $%04X"
            % (bss[1], stack_start)
        )
    free_before_stack = stack_start - bss[1]

    # Static stack slots and sstack must stay inside the soft-stack budget.
    for name, (start, end, typ) in sections.items():
        if typ == "SSTACK" and name != "sstack":
            if not (stack_end <= start <= end <= sstack_start):
                die("static stack slot %s ($%04X-$%04X) is outside stack frames" % (name, start, end))
    if stack_start > stack_end or stack_end > sstack_start or sstack_start > sstack_end:
        die("stack sections are out of order")

    # Disjoint top-level sections (ignore empty heap/zero page and SSTACK
    # sub-slots, which intentionally overlay static stack frames).
    spans = []
    for name in (
        "startup", "code", "iec_code", "data", "bss", "stack", "sstack",
        "ro_gap_low", "ro_gap_mid", "ro_gap_ai", "ro_gap_hi",
        "bss_ai", "ai_code", "bss_high",
        "mus_r1", "mus_r2", "mus_boot",
    ):
        if name not in sections:
            continue
        start, end, _typ = sections[name]
        if end > start:
            spans.append((start, end, name))
    spans.sort()
    for (s1, e1, n1), (s2, e2, n2) in zip(spans, spans[1:]):
        if s2 < e1:
            die("sections %s ($%04X-$%04X) and %s ($%04X-$%04X) overlap" % (n1, s1, e1, n2, s2, e2))

    # Music boundaries and remaining gaps.
    ai_s, ai_e, _ = sections["bss_ai"]
    hi_s, hi_e, _ = sections["bss_high"]
    r1_s, r1_e, _ = sections["mus_r1"]
    r2_s, r2_e, _ = sections["mus_r2"]
    ai_ends = [e for n in ("ro_gap_ai", "bss_ai", "ai_code")
               for s, e, _t in (sections[n],) if s != e]
    hi_ends = [e for n in ("ro_gap_hi", "bss_high")
               for s, e, _t in (sections[n],) if s != e]
    ai_end = max(ai_ends) if ai_ends else EXPECTED_REGIONS["bss_ai"][0]
    hi_end = max(hi_ends) if hi_ends else EXPECTED_REGIONS["bss_high"][0]
    r1_start = EXPECTED_REGIONS["mus_r1"][0] if r1_s == r1_e else r1_s
    r2_start = EXPECTED_REGIONS["mus_r2"][0] if r2_s == r2_e else r2_s
    if not (ai_end <= 0xBA00 and ai_end <= r1_start):
        die("bss_ai ends at $%04X, colliding with mus_r1 at $%04X" % (ai_end, r1_start))
    if not (hi_end <= 0xC622 and hi_end <= r2_start):
        die("bss_high ends at $%04X, colliding with mus_r2 at $%04X" % (hi_end, r2_start))
    for name, (lo, hi) in MUSIC_RANGES.items():
        s, e, _ = sections[name]
        if s == e:
            continue
        if not (lo <= s <= e <= hi):
            die("music section %s ($%04X-$%04X) outside $%04X-$%04X" % (name, s, e, lo, hi))
    if (r1_s != r1_e and r1_e > 0xC000) or (r2_s != r2_e and r2_e > 0xCC00):
        die("music section crosses its upper bound")
    mb_s, mb_e, _ = sections["mus_boot"]
    if mb_s != mb_e and mb_e > 0xD000:
        die("mus_boot crosses its upper bound")

    # ---- dynamic soft stack worst path, parsed from generated assembly ----
    code_objs = []
    for start, end, name, typ, sec in objects:
        if typ == "NATIVE_CODE" and sec in ("code", "ai_code", "iec_code") and name != "*":
            code_objs.append((start, end, name))
    code_objs.sort()
    asm_names = set(funcs)

    # Frame sizes: prologue LDA SP + 0 / SBC #$NN (and matching epilogues).
    frame = {}
    for name, ins in funcs.items():
        size = 0
        for i, (mnem, ops) in enumerate(ins):
            if mnem == "LDA" and ops.startswith("SP"):
                nxt = ins[i + 1] if i + 1 < len(ins) else ("", "")
                if nxt[0] in ("SBC", "ADC") and nxt[1].startswith("#$"):
                    try:
                        size = max(size, int(nxt[1][2:].split()[0], 16))
                    except ValueError:
                        die("bad SP adjustment in %s: %r" % (name, nxt))
                elif ops.strip() in ("SP + 0", "SP") and not (
                    nxt[0] in ("STA", "DEC", "INC")
                ):
                    die("unrecognized SP use in %s: %s %s" % (name, mnem, ops))
        frame[name] = size

    calls = {}
    for name, ins in funcs.items():
        targets = set()
        for mnem, ops in ins:
            if mnem != "JSR":
                continue
            tm = re.match(r"^\$([0-9a-fA-F]{4})", ops)
            if not tm:
                die("unrecognized JSR target in %s: %r" % (name, ops))
            addr = int(tm.group(1), 16)
            target = resolve_func(addr, code_objs, asm_names)
            if target is None:
                die("cannot resolve JSR $%04X in %s" % (addr, name))
            targets.add(target)
        calls[name] = targets

    memo_depth = {}
    visiting = set()

    def depth_of(name):
        if name in visiting:
            die("recursive call cycle involving %s (unbounded dynamic stack)" % name)
        if name in memo_depth:
            return memo_depth[name]
        if name not in funcs:
            die("call target %s has no assembly function" % name)
        visiting.add(name)
        deepest = 0
        for callee in calls.get(name, ()):
            deepest = max(deepest, depth_of(callee))
        visiting.remove(name)
        memo_depth[name] = frame.get(name, 0) + deepest
        return memo_depth[name]

    if "main" not in funcs:
        die("assembly has no main function")
    main_depth = depth_of("main")
    irq_depth = 0
    irq_found = False
    for root in ("music_irq_hw", "music_irq_kernal"):
        if root in funcs:
            irq_found = True
            irq_depth = max(irq_depth, depth_of(root))
    if not irq_found:
        die("assembly has no music IRQ handler")
    required_dynamic = main_depth + irq_depth

    dynamic_usable = (stack_end - stack_start) - 2
    if dynamic_usable < 0:
        die("invalid STACK section $%04X-$%04X" % (stack_start, stack_end))
    if required_dynamic > dynamic_usable:
        die(
            "dynamic soft stack needs %d B but only %d B are usable"
            % (required_dynamic, dynamic_usable)
        )
    margin = dynamic_usable - required_dynamic
    if margin < MIN_DYNAMIC_MARGIN:
        die(
            "dynamic soft stack margin is %d B (need %d B; worst %d B, usable %d B)"
            % (margin, MIN_DYNAMIC_MARGIN, required_dynamic, dynamic_usable)
        )

    print(
        "map ok: main $%04X-$%04X, bss end $%04X (%d B before stack); "
        "stack %d B total, %d B dynamic usable, worst %d B, margin %d B; "
        "bss_ai end $%04X, bss_high end $%04X, music ok"
        % (
            code[0], bss[1], bss[1], free_before_stack,
            soft_stack_budget, dynamic_usable, required_dynamic, margin,
            ai_end, hi_end,
        )
    )


if __name__ == "__main__":
    main()

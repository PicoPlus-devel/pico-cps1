#!/usr/bin/env python3
"""
Generates cps1/cps_gen.h and cps1/cps_games.h, the CPS1 core's tables, from MAME's capcom/cps1.cpp
and capcom/cps1_v.cpp (license BSD-3-Clause, copyright-holders Paul Leaman):

  - per game, the ROM files of its variants (MAME's ROM_START blocks): where
    each goes (region, load method, offset, ROM_CONTINUE), and which variants
    need it; a file the variants share is listed once;
  - per variant, its hardware: the 68000's clock (the GAME line's machine
    config), the CPS-B's layout (CPS_B_xx), the B-board's gfx mapper and the
    C-board's extra ports (cps1_config_table), the region sizes;
  - the CPS-B layouts and the gfx mappers those variants use.

  - per game, its DIP switches as menu rows and the defaults of each version
    (tools/cps1_inputs.py), its buttons and joystick, and its row of the
    game table (cps_sets[]); the games' enum goes to cps1/cps_games.h.

  tools/mkcps1.py <mame-dir> cps1

<mame-dir> holds cps1.cpp and cps1_v.cpp (~/tmp/claude/cps1-mame, MAME at the
commit in its MAME_COMMIT). The games and their versions are listed in
tools/cps1_games.py.
"""
import os
import re
import sys

REGIONS = {"maincpu": "CPS_R_MAIN", "gfx": "CPS_R_GFX", "audiocpu": "CPS_R_AUDIO", "oki": "CPS_R_OKI",
           "qsound": "CPS_R_QSOUND", "dsp": "CPS_R_DSP", "timekeeper": "CPS_R_NVRAM"}
# The QSound board's DSP has a ROM of its own, which MAME loads with the
# device (qsoundhle.cpp, from qsound.zip), not with the games: a file of
# every QSound set here, found in qsound.zip next to the game's zip. The
# whole file is loaded; the DSP reads its first 4096 words.
QSOUND_DSP = ("dl-1425.bin", 0xd6cf5ef5, 0x6000)
IGNORED_REGIONS = {"aboardplds", "bboardplds", "cboardplds", "dboardplds", "plds", "patchpld", "user1", "user2",
                   "patch", "stars", "audiorom_raw"}
KINDS = {"ROM_LOAD": "CPS_LD_BYTE", "ROM_LOAD16_BYTE": "CPS_LD_16BYTE", "ROM_LOAD16_WORD": "CPS_LD_16WORD",
         "ROM_LOAD16_WORD_SWAP": "CPS_LD_16WORD_SWAP", "ROM_LOAD64_WORD": "CPS_LD_64WORD",
         "ROM_LOAD64_BYTE": "CPS_LD_64BYTE"}
# the 68000's clock of each machine config (cps1.cpp)
CLOCKS = {"cps1_10MHz": 10000000, "forgottn": 10000000, "ganbare": 10000000, "sf2cems6": 10000000,
          "cps1_12MHz": 12000000, "pang3": 12000000, "qsound": 12000000, "wofhfh": 12000000, "sf2m3": 12000000,
          "sf2m10": 12000000, "varthb2": 12000000, "varthb3": 12000000}

# the QSound board's sound CPU: its Kabuki keys, by MAME's init (kabuki.cpp)
KABUKI = {"init_wof": "CPS_KABUKI_WOF", "init_dino": "CPS_KABUKI_DINO", "init_punisher": "CPS_KABUKI_PUNISHER",
          "init_slammast": "CPS_KABUKI_SLAMMAST"}

GFXTYPE = {"GFXTYPE_SPRITES": 1, "GFXTYPE_SCROLL1": 2, "GFXTYPE_SCROLL2": 4, "GFXTYPE_SCROLL3": 8,
           "GFXTYPE_STARS": 16}


def num(s):
    s = s.strip()
    if s == "CODE_SIZE":
        return 0x400000
    neg = s.startswith("-")
    if neg:
        s = s[1:].strip()
    v = int(s, 0)
    return -v if neg else v


def strip_comments(src):
    src = re.sub(r"/\*.*?\*/", "", src, flags=re.S)
    return re.sub(r"//[^\n]*", "", src)


def parse_roms(src):
    """ROM_START blocks: set -> list of (region, kind, name, offset, length, crc, cont list), region info"""
    sets = {}
    for m in re.finditer(r"ROM_START\(\s*(\w+)\s*\)(.*?)ROM_END", src, re.S):
        name, body = m.group(1), m.group(2)
        files, regions = [], {}
        region = None
        for line in body.splitlines():
            line = line.strip()
            r = re.match(r'ROM_REGION\w*\s*\(\s*([^,]+),\s*"(\w+)"\s*,\s*([^)]*)\)', line)
            if r:
                region = r.group(2)
                regions[region] = (num(r.group(1)), r.group(3).strip())
                continue
            f = re.match(r'(ROM_LOAD\w*)\s*\(\s*"([^"]+)",\s*([^,]+),\s*([^,]+),\s*'
                         r'((?:BAD_DUMP\s+)?CRC\(([0-9a-fA-F]+)\)|NO_DUMP)', line)
            if f:
                if region in IGNORED_REGIONS:
                    files.append([region, f.group(1), f.group(2), 0, 0, 0, []])
                    continue
                # a BAD_DUMP with its CRC is the file there is (Gulun.Pa!'s ROM 4,
                # which a ROM_FILL then patches): loaded as it is
                if f.group(1) not in KINDS or f.group(5) == "NO_DUMP":
                    # an error only for the sets asked for (main)
                    files.append([region, "?" + f.group(1) + " " + f.group(5), f.group(2), 0, 0, 0, []])
                    continue
                files.append([region, f.group(1), f.group(2), num(f.group(3)), num(f.group(4)),
                              int(f.group(6), 16), []])
                continue
            c = re.match(r"ROM_CONTINUE\s*\(\s*([^,]+),\s*([^)]+)\)", line)
            if c:
                files[-1][6].append((num(c.group(1)), num(c.group(2))))
                continue
            ig = re.match(r"ROM_IGNORE\s*\(\s*([^)]+)\)", line)
            if ig and region not in IGNORED_REGIONS:
                # the file's rest not loaded (Pang! 3's sound ROM): an offset of -1
                files[-1][6].append((-1, num(ig.group(1))))
                continue
            sc = re.match(r'ROM_COPY\(\s*"gfx",\s*([^,]+),\s*([^,]+),\s*([^)]+)\)', line)
            if sc and region == "stars":
                if num(sc.group(2)) != 0 or num(sc.group(3)) != 0x8000:
                    raise SystemExit("%s: stars copy %s" % (name, line))
                regions["stars"] = regions["stars"] + (num(sc.group(1)),)
                continue
            if re.match(r"ROM_LOAD", line) and region not in IGNORED_REGIONS:
                # a file line not understood: an error for the sets asked for
                files.append([region, "?unparsed " + line.split("(")[0], "", 0, 0, 0, []])
                continue
            fl = re.match(r"ROM_FILL\s*\(\s*([^,]+),\s*([^,]+),\s*([^)]+)\)", line)
            if fl and region == "gfx":
                # bytes of the graphics set after loading (before decoding)
                regions.setdefault("fills", []).append((num(fl.group(1)), num(fl.group(2)), num(fl.group(3))))
                continue
            if re.match(r"ROM_(RELOAD|IGNORE|FILL|COPY|LOAD32)", line) and region not in IGNORED_REGIONS:
                files.append([region, "?" + line.split("(")[0], "", 0, 0, 0, []])
        sets[name] = (files, regions)
    return sets


def parse_games(src):
    games = {}
    for m in re.finditer(r"^GAME\(\s*(\w+),\s*(\w+),\s*(\w+),\s*(\w+),\s*(\w+),\s*(\w+),\s*(\w+),\s*(\w+),\s*"
                         r'"([^"]*)",\s*"([^"]*)"', src, re.M):
        games[m.group(2)] = {"year": m.group(1), "parent": m.group(3), "machine": m.group(4), "input": m.group(5),
                             "init": m.group(7), "rot": m.group(8), "title": m.group(10)}
    # the CPS Changer's sets are consoles: CONS(year, name, parent, compat,
    # machine, input, class, init, company, title, flags), no rotation
    for m in re.finditer(r"^CONS\(\s*(\w+),\s*(\w+),\s*(\w+),\s*(\w+),\s*(\w+),\s*(\w+),\s*(\w+),\s*(\w+),\s*"
                         r'"([^"]*)",\s*"([^"]*)"', src, re.M):
        games[m.group(2)] = {"year": m.group(1), "parent": m.group(3), "machine": m.group(5), "input": m.group(6),
                             "init": m.group(8), "rot": "ROT0", "title": m.group(10)}
    return games


def parse_video(src):
    cpsb = {}
    for m in re.finditer(r"^#define\s+(CPS_B_\w+|HACK_B_\w+)\s+(.*)$", src, re.M):
        body = m.group(2).replace("__not_applicable__", "-1,-1,-1,-1,-1,-1,-1")
        vals = [num(v) for v in re.findall(r"-?\s*0x[0-9a-fA-F]+|-?\s*\d+", body)]
        if len(vals) != 20:
            raise SystemExit("%s: %d values" % (m.group(1), len(vals)))
        cpsb[m.group(1)] = vals
    mappers = {}
    for m in re.finditer(r"^#define\s+(mapper_\w+)\s+\{([^}]*)\},\s*(mapper_\w+_table)", src, re.M):
        sizes = [num(v) for v in m.group(2).split(",")]
        t = re.search(r"static const struct gfx_range %s\[\]\s*=\s*\{(.*?)\n\};" % m.group(3), src, re.S)
        ranges = []
        for e in re.finditer(r"\{\s*([^,{}]+),\s*([^,{}]+),\s*([^,{}]+),\s*([^,{}]+)\s*\}", t.group(1)):
            types = sum(GFXTYPE[x.strip()] for x in e.group(1).split("|"))
            ranges.append((types, num(e.group(2)), num(e.group(3)), num(e.group(4))))
        mappers[m.group(1)] = (sizes, ranges)
    table = {}
    t = re.search(r"cps1_config_table\[\]\s*=\s*\{(.*?)\{nullptr\}", src, re.S).group(1)
    for e in re.finditer(r'\{"(\w+)",\s*(\w+),\s*(mapper_\w+)\s*((?:,\s*[^,}]+)*)\s*\}', t):
        extra = [num(v) for v in e.group(4).split(",")[1:] if v.strip()]
        extra += [0] * (4 - len(extra))
        table[e.group(1)] = (e.group(2), e.group(3), extra)
    return cpsb, mappers, table


def c_str(t):
    return '"' + t.replace('\\', '\\\\').replace('"', '\\"') + '"'


def main():
    if len(sys.argv) != 3:
        print(__doc__)
        return 1
    mame, outdir = sys.argv[1], sys.argv[2]
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
    import cps1_games
    import cps1_inputs
    raw = open(os.path.join(mame, "cps1.cpp")).read()
    src = strip_comments(raw)
    vsrc = strip_comments(open(os.path.join(mame, "cps1_v.cpp")).read())
    commit = open(os.path.join(mame, "MAME_COMMIT")).read().strip()
    roms, games = parse_roms(src), parse_games(src)
    cpsb, mappers, table = parse_video(vsrc)
    macros, blocks = cps1_inputs.parse(src)

    head = ["/* Generated by tools/mkcps1.py from MAME's capcom/cps1.cpp and capcom/cps1_v.cpp",
            " * (license BSD-3-Clause, copyright-holders Paul Leaman), MAME %s, and" % commit[:10],
            " * tools/cps1_games.py - do not edit. */"]
    used_cpsb, used_mappers = [], []
    body, setrows = [], []
    dipnames, dipvalues, diptables = {}, {}, {}
    enum = []
    for game, title, variants in cps1_games.GAMES:
        sets = [v[0] for v in variants]
        if len(sets) > 8:
            raise SystemExit("%s: %d versions, more than 8" % (game, len(sets)))
        # an identifier: a name starting with a digit gets a G (CPS_SET_G3WONDERS)
        enum.append("CPS_SET_%s%s" % ("G" if game[0].isdigit() else "", game.upper()))
        entries, order = {}, []
        sizes, stars = [], []
        for vi, s in enumerate(sets):
            files, regions = roms[s]
            if games[s]["machine"] == "qsound":
                files = files + [["dsp", "ROM_LOAD", QSOUND_DSP[0], 0, QSOUND_DSP[2], QSOUND_DSP[1], []]]
                regions = dict(regions, dsp=(QSOUND_DSP[2], "0"))
            rsz = {}
            for region, info in regions.items():
                if region == "fills":
                    continue
                size, flags = info[0], info[1]
                if region in REGIONS:
                    rsz[region] = [size, "ERASEFF" in flags]
            # the star layers' ROM: 32 KB of the graphics, copied
            stars.append(regions["stars"][2] if "stars" in regions else None)
            main_end = 0
            for region, kind, name, off, length, crc, cont in files:
                if region in IGNORED_REGIONS:
                    continue
                if kind.startswith("?"):
                    raise SystemExit("%s: %s %s not supported" % (s, kind[1:], name))
                if region not in REGIONS:
                    raise SystemExit("%s: region %s" % (s, region))
                total = length + sum(c[1] for c in cont)
                if kind == "ROM_LOAD16_BYTE":
                    end = (off & ~1) + 2 * total
                elif kind in ("ROM_LOAD64_WORD",):
                    end = (off & ~7) + 4 * total
                elif kind == "ROM_LOAD64_BYTE":
                    end = (off & ~7) + 8 * total
                else:
                    end = max([off + length] + [c[0] + c[1] for c in cont])
                if region == "maincpu":
                    main_end = max(main_end, end)
                if len(cont) > 1:
                    raise SystemExit("%s: %s has %d ROM_CONTINUEs" % (s, name, len(cont)))
                # ROM_CONTINUE: the file's rest at another offset (Pang! 3's
                # graphics: each half of a file to its own word of the rows)
                if cont and kind not in ("ROM_LOAD", "ROM_LOAD64_WORD") or (cont and cont[0][0] < 0 and kind != "ROM_LOAD"):
                    raise SystemExit("%s: %s: ROM_CONTINUE with %s" % (s, name, kind))
                key = (crc, total, REGIONS[region], KINDS[kind], off, length,
                       (0xffffffff if cont[0][0] < 0 else cont[0][0]) if cont else 0)
                same = [k for k in entries if k[0] == crc and k[1] == total and k != key]
                if same:
                    raise SystemExit("%s: %s (crc %08x) placed differently in two variants" % (s, name, crc))
                if key not in entries:
                    entries[key] = [name, 0]
                    order.append(key)
                entries[key][1] |= 1 << vi
            rsz["maincpu"][0] = (main_end + 0xffff) & ~0xffff
            sizes.append(rsz)
        allmask = (1 << len(sets)) - 1
        if len(order) > 64:
            raise SystemExit("%s: %d files, more than 64" % (game, len(order)))
        order.sort(key=lambda k: entries[k][1] != allmask)
        body.append("static const cps_romfile_t files_%s[] = {" % game)
        for k in order:
            crc, total, region, kind, off, length, cont = k
            name, mask = entries[k]
            vm = "0" if mask == allmask else " | ".join("V%d" % i for i in range(len(sets)) if mask >> i & 1)
            body.append('    {"%s", 0x%08x, 0x%x, %s, %s, 0x%06x, 0x%x, 0x%x, %s},' %
                        (name, crc, total, region, kind, off, length, cont, vm))
        body.append("}; /* %d files */" % len(order))

        # the hardware, the DIP switches and the controls of each version
        body.append("static const cps_hw_t hw_%s[] = {" % game)
        vd = []
        ctrl0 = None
        for vi, s in enumerate(sets):
            g = games[s]
            if s not in table:
                raise SystemExit("%s: not in cps1_config_table" % s)
            cb, mp, extra = table[s]
            if cb not in used_cpsb:
                used_cpsb.append(cb)
            if mp not in used_mappers:
                used_mappers.append(mp)
            if g["machine"] not in CLOCKS:
                raise SystemExit("%s: machine %s" % (s, g["machine"]))
            qsound, eeprom, crypt, nvram, rasters = "0", "0", "0", "0", 0
            if g["machine"] == "qsound":
                if g["init"] not in KABUKI:
                    raise SystemExit("%s: QSound without the Kabuki keys (%s)" % (s, g["init"]))
                qsound = KABUKI[g["init"]]
                eeprom = "CPS_EEPROM_QSOUND"
            elif g["init"] == "init_ganbare":
                # the low bytes of the work RAM are an M48T35 timekeeper's
                # (MAME's ganbare_ram_r/w), its contents dumped
                nvram = "CPS_NVRAM_M48T35"
                rasters = 1  # MAME's init_rasters: no vblank interrupt of its own
            elif g["init"] == "init_pang3":
                # the program's low bytes from 0x80000 encrypted, the EEPROM
                # in the CPS-B's range (MAME's init_pang3, init_pang3b)
                eeprom, crypt = "CPS_EEPROM_PANG3", "CPS_CRYPT_PANG3"
            elif g["init"] != "empty_init":
                raise SystemExit("%s: init %s not supported" % (s, g["init"]))
            raw = 1 if "audiorom_raw" in roms[s][1] else 0
            fills = roms[s][1].get("fills", [])
            if len(fills) > 1 or any(f[1] > 0xffff for f in fills):
                raise SystemExit("%s: fills %s not supported" % (s, fills))
            fill = fills[0] if fills else (0, 0, 0)
            rs = sizes[vi]
            regs = ", ".join("[%s] = 0x%x" % (REGIONS[r], rs[r][0]) for r in REGIONS if r in rs)
            ff = " | ".join("(1u << %s)" % REGIONS[r] for r in REGIONS if r in rs and rs[r][1]) or "0"
            body.append("    /* %s: %s (%s, %s) */" % (s, g["title"], g["machine"], g["rot"]))
            body.append("    {%d, &cpsb_%s, &%s, 0x%02x, 0x%02x, 0x%02x, 0x%02x, {%s}, %s, %d, 0x%06x, %s, %d, "
                        "0x%06x, %d, 0x%02x, %s, %s, %s, %d}," %
                        (CLOCKS[g["machine"]], cb, mp, extra[0], extra[1], extra[2], extra[3], regs, ff,
                         stars[vi] is not None, stars[vi] or 0, qsound, raw, fill[0], fill[1], fill[2], eeprom, crypt, nvram, rasters))
            ports, ctrl = cps1_inputs.resolve(g["input"], macros, blocks)
            if ctrl0 is None:
                ctrl0 = ctrl
            val = cps1_inputs.defaults(ports)
            rows = cps1_inputs.menu_rows(ports, val)
            tname = "dips_" + g["input"]
            if tname not in diptables:
                lines = []
                for label, port, mask, settings in rows:
                    names = tuple(t for v, t in settings)
                    vals = tuple(v for v, t in settings)
                    nn = dipnames.setdefault(names, "dipn_%d" % len(dipnames))
                    nv = dipvalues.setdefault(vals, "dipv_%d" % len(dipvalues))
                    lines.append('    {%s, %s ". Saving restarts game", CPS_DIP_%s, 0x%02x, %d, %s, %s},' %
                                 (c_str(label), c_str(label), port, mask, len(settings), nn, nv))
                diptables[tname] = lines
            vd.append("    {%s, %d, {0x%02x, 0x%02x, 0x%02x}}," % (tname, len(diptables[tname]), val["DSWA"],
                                                                     val["DSWB"], val["DSWC"]))
        body.append("};")
        body.append("static const cps_variant_dips_t vdips_%s[] = {" % game)
        body += vd
        body.append("};")
        body.append("")
        controls = []
        if ctrl0["way"] == 4:
            controls.append("CPS_CTRL_4WAY")
        if ctrl0["dial"]:
            controls.append("CPS_CTRL_DIAL")
        nbuttons = len(ctrl0["buttons"])
        if game in getattr(cps1_games, "CONTROLS", {}):
            nbuttons, extra = cps1_games.CONTROLS[game]
            controls += extra
        rot = games[sets[0]]["rot"]
        if rot not in ("ROT0", "ROT270"):
            raise SystemExit("%s: %s not supported" % (game, rot))
        setrows.append("    [%s] = {%s, %s, %s, {%s}, {%s}, %d, files_%s, %d, hw_%s, vdips_%s, %d, %s, %d}," % (
            enum[-1], c_str(title), c_str(game.upper()), c_str(sets[0]),
            ", ".join(c_str(s) for s in sets), ", ".join(c_str(v[1]) for v in variants),
            len(sets), game, len(order), game, game, nbuttons, " | ".join(controls) or "0",
            1 if rot == "ROT270" else 0))

    out = list(head)
    out.append("")
    for cb in used_cpsb:
        v = cpsb[cb]
        out.append("static const cps_cpsb_t cpsb_%s = {%s, {%s}, %s, {%s}};" %
                   (cb, ", ".join("%d" % x for x in v[:10]), ", ".join("%d" % x for x in v[10:14]), v[14],
                    ", ".join("0x%02x" % x for x in v[15:20])))
    out.append("")
    for mp in used_mappers:
        msz, ranges = mappers[mp]
        out.append("static const cps_range_t %s_ranges[] = {" % mp)
        for r in ranges:
            out.append("    {0x%02x, 0x%05x, 0x%05x, %d}," % r)
        out.append("};")
        out.append("static const cps_mapper_t %s = {{0x%x, 0x%x, 0x%x, 0x%x}, %s_ranges, %d};" %
                   (mp, msz[0], msz[1], msz[2], msz[3], mp, len(ranges)))
    out.append("")
    out.append("/* the DIP switches' choices: names and values */")
    for names, n in dipnames.items():
        out.append("static const char *const %s[] = {%s};" % (n, ", ".join(c_str(t) for t in names)))
    for vals, n in dipvalues.items():
        out.append("static const uint8_t %s[] = {%s};" % (n, ", ".join("0x%02x" % v for v in vals)))
    out.append("")
    for tname, lines in diptables.items():
        out.append("static const cps_dip_t %s[] = {" % tname)
        out += lines
        out.append("};")
    out.append("")
    out += body
    out.append("#define CPS_GEN_SETS \\")
    out += [r + (" \\" if k < len(setrows) - 1 else "") for k, r in enumerate(setrows)]
    out.append("")
    with open(os.path.join(outdir, "cps_gen.h"), "w") as f:
        f.write("\n".join(out))
    with open(os.path.join(outdir, "cps_games.h"), "w") as f:
        f.write("\n".join(head) + "\n")
        f.write("#ifndef CPS_GAMES_H\n#define CPS_GAMES_H\n\n/* The games (cps1.h). */\ntypedef enum\n{\n")
        for i, e in enumerate(enum):
            f.write("    %s%s,\n" % (e, " = 0" if i == 0 else ""))
        f.write("    CPS_SET_COUNT\n} cps_set_id_t;\n\n")
        f.write("/* The games' folders under `root` (a string literal), '|'-separated: what\n"
                " * the pico-bootLoader's attract mode looks for (FRENS_ATTRACT_DIRS_PSRAM). */\n")
        f.write("#define CPS_ATTRACT_DIRS(root) \\\n    " +
                " \"|\" \\\n    ".join('root "/%s"' % g[0].upper() for g in cps1_games.GAMES) + "\n\n#endif\n")
    for w in cps1_inputs.warnings:
        print("warning:", w, file=sys.stderr)
    print("%d games written to %s/cps_gen.h and cps_games.h" % (len(enum), outdir))
    return 0


if __name__ == "__main__":
    main()

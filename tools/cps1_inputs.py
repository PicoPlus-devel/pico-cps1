"""
The DIP switches and controls of MAME's CPS1 games, from the INPUT_PORTS
blocks of capcom/cps1.cpp (license BSD-3-Clause, copyright-holders Paul
Leaman), for tools/mkcps1.py.

A block is resolved as MAME builds it: PORT_INCLUDE copies the ports of
another block, PORT_START begins a port anew, PORT_MODIFY changes one; a field
added over the bits of an earlier one (with the same condition) takes them
from it. The CPS1_COINAGE_* and CPS1_DIFFICULTY_* macros are expanded from
their #defines.

The rows a menu offers: every DIP switch of DSWA, DSWB and DSWC whose
condition holds at the defaults, but the flipped picture, the freeze, the test
mode, the unused and unknown ones and the cocktail cabinet.
"""
import re

PORTS = ("DSWA", "DSWB", "DSWC")

DEF = {
    "Off": "Off", "On": "On", "No": "No", "Yes": "Yes", "None": "None",
    "Demo_Sounds": "Demo sounds", "Allow_Continue": "Continues", "Free_Play": "Free play",
    "Lives": "Lives", "Difficulty": "Difficulty", "Bonus_Life": "Bonus life",
    "Coin_A": "Coin A", "Coin_B": "Coin B", "Coinage": "Coinage", "Cabinet": "Cabinet",
    "Upright": "Upright", "Cocktail": "Cocktail", "Normal": "Normal", "Medium": "Medium",
    "Easiest": "Easiest", "Easier": "Easier", "Easy": "Easy", "Hard": "Hard", "Harder": "Harder",
    "Hardest": "Hardest", "Very_Easy": "Very easy", "Very_Hard": "Very hard", "Test": "Test",
    "Unknown": "Unknown", "Unused": "Unused", "Flip_Screen": "Flip screen",
}
for c in range(1, 10):
    for k in range(1, 10):
        DEF["%dC_%dC" % (c, k)] = "%d coin%s, %d credit%s" % (c, "s" if c > 1 else "", k, "s" if k > 1 else "")

# not offered: the flipped picture, the freeze, the test mode, what MAME does
# not know, and Varth's "Throttle Game Speed" (MAME: off breaks the game)
SKIP_NAMES = {"Flip screen", "Freeze", "Game Mode", "Unknown", "Unused", "Test", "Throttle Game Speed",
              "Extended Test Mode", "Screen Stop",
              # Pokonyan!'s kiddie-ride hardware: the prize dispenser and the
              # card and body checks
              "Prize Mode", "Card Check", "Body Check",
              # Ganbare! Marine Kun's coin and medal mechanisms and payout
              # hopper (the default Credit Mode needs none), its RAM clear
              # and its test display
              "Medal Setup", "Coin Setup", "Change Setup", "10 Yen Setup", "Payout Setup",
              "Clear RAM", "Tes Mode Display"}

# shorter labels for the menu (at most 18 characters: a row is "label: value"
# in 40 columns)
LABELS = {
    "2 Coins to Start, 1 to Continue": "2 coins to start",
    "Difficulty Level 1": "Difficulty 1",
    "Difficulty Level 2": "Difficulty 2",
    "Internal Diff. on Life Loss": "Diff. on life lost",
    "Starting Level": "Starting level",
    "Coin Slots": "Coin slots",
    "Play Mode": "Players",
    "Stage Magic Continue": "Stage magic cont.",
    "Player's vitality consumption": "Vitality use",
    "Enemy's vitality and attacking power": "Enemy strength",
    "Difficulty Level (Enemy's Strength)": "Enemy strength",
    "Difficulty Level (Player's Strength)": "Player strength",
    "Lives (Midnight Wanderers)": "Lives (Wanderers)",
    "Difficulty (Midnight Wanderers)": "Diff. (Wanderers)",
    "Difficulty (Chariot)": "Diff. (Chariot)",
    "Difficulty (Don't Pull)": "Diff. (Don't Pull)",
    "Enemy's attack frequency": "Enemy attack rate",
    "Enemy's attack power": "Enemy attack power",
    "Wisdom (questions to win game)": "Questions to win",
    "Payout Rate Setup": "Payout rate",
    "Infinite Lives (Cheat)": "Infinite lives",
    "2 Players Game": "2 player game",
}
LABEL_MAX, VALUE_MAX = 18, 20
warnings = []


def short_label(s):
    t = LABELS.get(s, s)
    if len(t) > LABEL_MAX:
        warnings.append("label cut: %r" % t)
        t = t[:LABEL_MAX].rstrip()
    return t


def short_value(s):
    t = s
    for a, b in ((" and every ", ", every "), (" then every ", ", every "), (" & ", ", "),
                 ("Upright 1 Player", "Upright, 1 player"), ("Upright 2 Players", "Upright, 2 players"),
                 (" Players", " players"), ("Level ", ""),
                 ("2 Coins/1 Credit (1 to continue)", "2 coins, 1 to cont."),
                 ("600k 2.000k and 4500k", "600k, 2000k, 4500k"),
                 ("1 Credit/No Continue", "1 credit, no cont."),
                 ("2 Credits/Winner Continue", "2 credits, win stays"),
                 ("2 Coins to Start, 1 to Continue", "2 to start, 1 cont.")):
        t = t.replace(a, b)
    if t == "1 players":
        t = "1 player"
    if len(t) > VALUE_MAX:
        warnings.append("value cut: %r" % t)
        t = t[:VALUE_MAX].rstrip()
    return t


def text(s):
    s = s.strip()
    m = re.match(r'DEF_STR\(\s*(\w+)\s*\)$', s)
    if m:
        return DEF.get(m.group(1), m.group(1).replace("_", " "))
    m = re.match(r'"(.*)"$', s)
    if m:
        return m.group(1)
    raise ValueError("text %r" % s)


def num(s):
    return int(s.strip(), 0)


def args(s):
    """the arguments of a macro call, split at top-level commas"""
    out, depth, cur, quoted = [], 0, "", False
    for ch in s:
        if ch == '"':
            quoted = not quoted
        elif ch == "(" and not quoted:
            depth += 1
        elif ch == ")" and not quoted:
            depth -= 1
        if ch == "," and depth == 0 and not quoted:
            out.append(cur)
            cur = ""
        else:
            cur += ch
    out.append(cur)
    return [a.strip() for a in out]


def calls(line):
    """the macro calls of a line: (name, args) in order"""
    res = []
    i = 0
    while True:
        m = re.compile(r'([A-Z][A-Z0-9_]+)\s*\(').search(line, i)
        if not m:
            break
        depth, j, quoted = 1, m.end(), False
        while j < len(line) and depth:
            if line[j] == '"':
                quoted = not quoted
            elif line[j] == "(" and not quoted:
                depth += 1
            elif line[j] == ")" and not quoted:
                depth -= 1
            j += 1
        res.append((m.group(1), args(line[m.end():j - 1])))
        i = j
    return res


class Field:
    def __init__(self, mask, default, name, cond=None, kind="dip"):
        self.mask, self.default, self.name, self.cond, self.kind = mask, default, name, cond, kind
        self.settings = []  # (value, text)


def parse(src):
    macros = {}
    for m in re.finditer(r'#define\s+(CPS1_\w+)\(diploc\)\s*\\\n((?:.*\\\n)*.*)', src):
        macros[m.group(1)] = [l.rstrip("\\").strip() for l in m.group(2).split("\n")]
    blocks = {}
    for m in re.finditer(r'INPUT_PORTS_START\(\s*(\w+)\s*\)(.*?)INPUT_PORTS_END', src, re.S):
        blocks[m.group(1)] = m.group(2).split("\n")
    return macros, blocks


def resolve(name, macros, blocks, depth=0):
    """ports: name -> list of Field; and the player 1 controls"""
    ports, ctrl = {}, {"buttons": set(), "way": 8, "dial": False}
    cur = None
    lines = []
    for l in blocks[name]:
        l = re.sub(r"//.*", "", l)
        c = calls(l)
        if c and c[0][0] in macros:
            lines += [x for x in macros[c[0][0]]]
        else:
            lines.append(l)
    last = None
    for l in lines:
        for op, a in calls(l):
            if op == "PORT_INCLUDE":
                p2, c2 = resolve(a[0], macros, blocks, depth + 1)
                for k, v in p2.items():
                    ports[k] = list(v)
                ctrl = {"buttons": set(c2["buttons"]), "way": c2["way"], "dial": c2["dial"]}
            elif op == "PORT_START":
                cur = text(a[0])
                ports[cur] = []
                if cur.startswith("DIAL"):
                    ctrl["dial"] = True
            elif op == "PORT_MODIFY":
                cur = text(a[0])
                ports.setdefault(cur, [])
            elif op in ("PORT_DIPNAME",):
                last = add(ports, cur, Field(num(a[0]), num(a[1]), text(a[2])))
            elif op == "PORT_DIPSETTING":
                last.settings.append((num(a[0]), text(a[1])))
            elif op in ("PORT_DIPUNUSED_DIPLOC", "PORT_DIPUNKNOWN_DIPLOC", "PORT_DIPUNUSED", "PORT_DIPUNKNOWN"):
                last = add(ports, cur, Field(num(a[0]), num(a[1]), "Unused", kind="unused"))
            elif op in ("PORT_SERVICE_DIPLOC", "PORT_SERVICE", "PORT_SERVICE_NO_TOGGLE"):
                mask = num(a[0])
                last = add(ports, cur, Field(mask, mask, "Test", kind="unused"))
            elif op == "PORT_CONDITION":
                last.cond = (text(a[0]), num(a[1]), a[2].strip(), num(a[3]))
            elif op == "PORT_BIT" and cur in PORTS:
                # bits of a DIP port that are not switches (the QSound games'
                # DSWA and DSWB, read but kept in the EEPROM): what MAME
                # reads, 1 when active low
                mask = num(a[0])
                low = "IP_ACTIVE_LOW" in a[1]
                last = add(ports, cur, Field(mask, mask if low else 0, "Unused", kind="unused"))
            elif op == "PORT_BIT" and cur == "IN1":
                mask, what = num(a[0]), a[2].strip()
                for f in ports.get(cur, []):
                    pass
                last = None
                if mask & 0xff:
                    bm = re.match(r"IPT_BUTTON(\d)", what)
                    ctrl["buttons"].discard(mask)
                    if bm:
                        ctrl["buttons"].add(mask)
                    if "JOYSTICK" in what and "PORT_4WAY" in l:
                        ctrl["way"] = 4
                    if "JOYSTICK" in what and "PORT_8WAY" in l:
                        ctrl["way"] = 8
            elif op == "PORT_BIT" and cur == "IN2":
                mask, what = num(a[0]), a[2].strip()
                if re.match(r"IPT_BUTTON[456]", what) and "PORT_PLAYER(1)" in l:
                    ctrl["buttons"].add(mask << 16)
    return ports, ctrl


def add(ports, port, f):
    lst = ports.setdefault(port, [])
    for e in lst:
        if e.cond == f.cond:
            e.mask &= ~f.mask
    lst[:] = [e for e in lst if e.mask]
    lst.append(f)
    return f


def defaults(ports):
    val = {p: 0 for p in PORTS}
    for _ in range(3):  # conditions on other ports: settle
        new = {}
        for p in PORTS:
            v = 0
            for f in ports.get(p, []):
                if f.cond is None or holds(f.cond, val):
                    v = (v & ~f.mask) | (f.default & f.mask)
            new[p] = v
        val = new
    return val


def holds(cond, val):
    port, mask, how, value = cond
    v = val.get(port, 0xff) & mask
    return v == value if how == "EQUALS" else v != value


def menu_rows(ports, val):
    rows = []
    for p in PORTS:
        for f in ports.get(p, []):
            if f.kind != "dip" or f.name in SKIP_NAMES:
                continue
            if f.cond is not None and not holds(f.cond, val):
                continue
            settings = [(v & f.mask, t) for v, t in f.settings if t != "Cocktail"]
            if f.name == "Cabinet":
                settings = [(v, t) for v, t in settings if "ocktail" not in t]
            if len(settings) < 2:
                continue
            rows.append((short_label(f.name), p, f.mask, [(v, short_value(t)) for v, t in settings]))
    return rows

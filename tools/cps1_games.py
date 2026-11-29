"""
The games of pico-cps1, for tools/mkcps1.py: per game its name in the core
(enum CPS_SET_<NAME>, its SD card folder in capitals), the title shown, and
its versions in order of preference, each MAME's set name and what is shown
for it. Bootlegs and hacks are left out; a game with more versions than fit
(8, and 64 files in all) keeps its main ones.
"""
GAMES = [
    # wave 1
    ("ghouls", "Ghouls'n Ghosts",
     [("ghouls", "World"), ("ghoulsu", "USA"), ("daimakai", "Japan"), ("daimakair", "Japan resale")]),
    # wave 2
    ("strider", "Strider",
     [("strider", "USA"), ("striderua", "USA, alternate"), ("striderj", "Japan"), ("striderjr", "Japan resale")]),
    ("forgottn", "Forgotten Worlds",
     [("forgottn", "World"), ("forgottnu", "USA"), ("lostwrld", "Japan"), ("forgottnj", "Japan, Forgotten")]),
    ("dynwar", "Dynasty Wars",
     [("dynwar", "USA"), ("dynwarj", "Japan"), ("dynwarjr", "Japan resale")]),
    ("willow", "Willow",
     [("willow", "World"), ("willowu", "USA"), ("willowuo", "USA, old"), ("willowj", "Japan")]),
    ("unsquad", "U.N. Squadron",
     [("unsquad", "USA"), ("area88", "Japan"), ("area88r", "Japan resale")]),
    ("ffight", "Final Fight",
     [("ffight", "World"), ("ffighta", "World, set 2"), ("ffightu", "USA"), ("ffightu1", "USA, set 2"),
      ("ffightj", "Japan"), ("ffightj1", "Japan 900112")]),
    ("msword", "Magic Sword",
     [("msword", "World"), ("mswordr1", "World, older"), ("mswordu", "USA"), ("mswordj", "Japan")]),
    ("mtwins", "Mega Twins",
     [("mtwins", "World"), ("chikij", "Japan")]),
    ("nemo", "Nemo",
     [("nemo", "World"), ("nemor1", "World, older"), ("nemoj", "Japan")]),
    ("cawing", "Carrier Air Wing",
     [("cawing", "World"), ("cawingu", "USA"), ("cawingj", "Japan")]),
    ("3wonders", "Three Wonders",
     [("3wonders", "World"), ("3wondersu", "USA"), ("wonder3", "Japan")]),
    ("kod", "The King of Dragons",
     [("kod", "World"), ("kodu", "USA"), ("kodj", "Japan")]),
    ("captcomm", "Captain Commando",
     [("captcomm", "World"), ("captcommr1", "World, older"), ("captcommu", "USA"), ("captcommj", "Japan")]),
    ("knights", "Knights of the Round",
     [("knights", "World"), ("knightsu", "USA"), ("knightsj", "Japan")]),
    # wave 3: the vertical games (ROT270)
    ("1941", "1941: Counter Attack",
     [("1941", "World"), ("1941r1", "World, older"), ("1941u", "USA"), ("1941j", "Japan")]),
    ("mercs", "Mercs",
     [("mercs", "World"), ("mercsu", "USA"), ("mercsur1", "USA, older"), ("mercsj", "Japan")]),
    ("varth", "Varth",
     [("varth", "World"), ("varthr1", "World, older"), ("varthu", "USA"), ("varthj", "Japan"),
      ("varthjr", "Japan resale")]),
]

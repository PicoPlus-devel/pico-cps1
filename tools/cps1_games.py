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
    # wave 5: Street Fighter II, six buttons
    ("sf2", "Street Fighter II",
     [("sf2", "World 910522"), ("sf2um", "USA 920312"), ("sf2ub", "USA 910214"), ("sf2j", "Japan 911210"),
      ("sf2jl", "Japan 920312")]),
    ("sf2ce", "Street Fighter II': Champion Edition",
     [("sf2ce", "World 920513"), ("sf2ceea", "World 920313"), ("sf2ceub", "USA 920513"), ("sf2ceuc", "USA 920803"),
      ("sf2cejb", "Japan 920513"), ("sf2cejc", "Japan 920803")]),
    ("sf2hf", "Street Fighter II': Hyper Fighting",
     [("sf2hf", "World 921209"), ("sf2hfu", "USA 921209"), ("sf2hfj", "Japan 921209")]),
    # wave 6: 8 MB of graphics each
    ("megaman", "Mega Man: The Power Battle",
     [("megaman", "USA 951006"), ("megamana", "Asia 951006"), ("rockmanj", "Japan 950922")]),
    ("sfzch", "Street Fighter Zero",
     [("sfzch", "CPS Changer, Japan 951020"), ("sfach", "CPS Changer, USA 950727"),
      ("sfzbch", "CPS Changer, Brazil 950727")]),
    # wave 7: the QSound sound board
    ("wof", "Warriors of Fate",
     [("wof", "World 921031"), ("wofr1", "World 921002"), ("wofu", "USA 921031"), ("wofa", "Asia 921005"),
      ("wofj", "Japan 921031")]),
    ("dino", "Cadillacs and Dinosaurs",
     [("dino", "World 930201"), ("dinou", "USA 930201"), ("dinoa", "Asia TW 930223"), ("dinoj", "Japan 930201")]),
    ("punisher", "The Punisher",
     [("punisher", "World 930422"), ("punisheru", "USA 930422"), ("punisherh", "Hispanic 930422"),
      ("punisherj", "Japan 930422")]),
    ("slammast", "Saturday Night Slam Masters",
     [("slammast", "World 930713"), ("slammastu", "USA 930713"), ("mbomberj", "Japan 930713")]),
    ("mbombrd", "Muscle Bomber Duo",
     [("mbombrd", "World 931206"), ("mbombrdj", "Japan 931206")]),
    ("wofch", "Tenchi wo Kurau II",
     [("wofch", "CPS Changer, Japan 921031")]),
    # wave 4: the quiz games, Pokonyan!, Gulun.Pa! and Pang! 3
    ("qad", "Quiz & Dragons",
     [("qad", "USA 920701"), ("qadjr", "Japan resale 940921")]),
    ("cworld2j", "Capcom World 2",
     [("cworld2j", "Japan 920611"), ("cworld2ja", "Japan 920611, no battery"),
      ("cworld2jb", "Japan 920611, 91634B-2")]),
    ("qtono2j", "Quiz Tonosama no Yabou 2",
     [("qtono2j", "Japan 950123")]),
    ("pokonyan", "Pokonyan! Balloon",
     [("pokonyan", "Japan 940322")]),
    ("gulunpa", "Gulun.Pa!",
     [("gulunpa", "Japan 931220, prototype")]),
    ("pang3", "Pang! 3",
     [("pang3", "Europe 950601"), ("pang3r1", "Europe 950511"), ("pang3j", "Japan 950511")]),
    ("ganbare", "Ganbare! Marine Kun",
     [("ganbare", "Japan 2K0411")]),
]

# Controls the generator cannot read from MAME's input ports: a third button
# the game plays (cps1.cpp's generic port has three for every game, most play
# two), and the CPS Changer's six buttons, 1-4 on IN1 and 5-6 on IN0 (in
# place of the coins), where the arcade boards have their extra buttons on a
# CPS-B port.
CONTROLS = {
    "megaman": (3, ["CPS_CTRL_3B"]),  # button 3 changes the weapon
    "sfzch": (6, ["CPS_CTRL_CHANGER"]),
    # Slam Masters' third button (players 1 and 2; the port has players 3
    # and 4's too); Warriors of Fate on the CPS Changer plays two of its six
    "slammast": (3, ["CPS_CTRL_3B"]),
    "mbombrd": (3, ["CPS_CTRL_3B"]),
    "wofch": (2, []),
    # MAME gives Pokonyan! three buttons; the third on the shoulder buttons
    "pokonyan": (3, ["CPS_CTRL_3B"]),
    # Ganbare's test menu: the service switch moves, START (its "hopper
    # switch", IN0 bit 4) confirms, the test switch leaves
    "ganbare": (2, ["CPS_CTRL_SERVICE"]),
    "cworld2j": (4, ["CPS_CTRL_ARCADE_CPU"]),
}

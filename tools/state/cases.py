"""
cases.py - the cases of tools/state_check.py.

  name, what    the case, and what it is in words
  game          1 Screamer, 2 Screamer 2, 3 Screamer Rally
  keys          the frontend's keys, "picture:key[:pictures held],..."
  env           switches of the program for the run (OS_...), and of the core (OS_CORE_START)
  other         switches more, for the process that loads a state: it begins somewhere else
  frames        the last picture
  at            the pictures N a state is kept after
  opt           Core Options, "key=value,..." (else the core's own)
  other_size    Core Options of the game's other size: a state made so is of another edition
                and must be refused
  short         1: in the short check too
"""

S1_ROUND = "100:enter,300:enter,500:enter,700:enter,900:enter,1100:up:700,1500:left:40,1900:esc,2050:down,2100:enter,2500:enter,2700:enter,2900:enter,3100:enter,3300:up:500,3900:esc,4050:down,4100:enter"
S1_TO_RACE = "100:enter,300:enter,500:enter,700:enter,900:enter"

CASES = [
    dict(name='s1-round', what='the intro, the menu, a race by keys, PLAY AGAIN?, the menu, another race, the menu', game=1, short=1,
         other_size='openscreamer_resolution=640x400',
         keys=S1_ROUND, frames=4400, at=[60, 400, 950, 1300, 1700, 1950, 2300, 3000, 3600, 4000, 4200],
         other={'OS_CORE_START': 'build/dec/MAP3 3'}),
    dict(name='s1-intro', what='the intro left alone to its end, the menu, the next intro', game=1,
         keys='', frames=8100, at=[300, 1500, 3000, 4500, 5650, 5750, 6500, 7900, 8050],
         other={'OS_CORE_START': 'build/dec/MAP3 3'}),
    dict(name='s1-championship', what='a championship: its pages, a race that runs out of time, the replay behind PLAY AGAIN?, the table, the loser', game=1,
         keys='100:enter,300:down,350:enter,550:enter,750:enter,950:enter,1150:enter,2900:down,2950:enter,3300:enter,3500:enter,3700:enter',
         frames=4000, at=[450, 650, 850, 1050, 1200, 1400, 2000, 2660, 2800, 2930, 3100, 3400, 3600, 3800],
         other={'OS_CORE_START': 'build/dec/MAP2 2'}),
    dict(name='s1-time-attack', what='time attack: a run, PLAY AGAIN? yes, the second run, the menu', game=1,
         keys='100:enter,300:down,330:down,360:enter,500:enter,700:enter,900:enter,1100:enter,1300:enter,1600:up:900,2600:esc,2700:enter,2900:up:500,3500:esc,3600:down,3650:enter',
         frames=4000, at=[450, 600, 800, 1150, 1250, 1400, 1700, 2200, 2650, 2800, 3100, 3550, 3700, 3900],
         other={'OS_CORE_START': 'build/dec/MAP4 4'}),
    dict(name='s1-cones', what='the name and the options changed, cone carnage with the car thrown about, the menu', game=1,
         keys='100:enter,300:down,320:down,340:down,360:down,380:enter,500:right,550:down,600:right,650:down,700:right,750:down,800:left,850:down,900:right,'
              '1000:esc,1150:up,1170:up,1200:enter,1350:down,1400:enter,1600:enter,1800:enter,2000:enter,2300:up:900,2600:left:60,3000:right:80,3300:esc,3400:down,3450:enter',
         frames=3800, at=[450, 620, 950, 1100, 1300, 1500, 1700, 1900, 2150, 2400, 2700, 3100, 3350, 3500, 3700],
         other={'OS_CORE_START': 'build/dec/MAP1 1'}),
    dict(name='s1-race-keys', what='a race begun by the frontend: the views, the radar, the CD player, the gears, a crash, back on the road, PLAY AGAIN? yes', game=1,
         env={'OS_CORE_START': 'build/dec/MAP2 2', 'OS_CRASHAT': '22'},
         keys='300:up:1500,500:c,600:c,700:f1,800:f3,900:m,1000:p,1100:right,1150:right,1200:enter,1300:left,1350:esc,1500:a,1550:z,1600:left:70,1900:backspace,'
              '2100:esc,2250:enter,2500:up:300,2900:esc,3000:down',
         frames=3040, at=[200, 450, 650, 850, 950, 1050, 1250, 1340, 1450, 1650, 1800, 2000, 2150, 2400, 2950, 3020],
         other={'OS_CORE_START': None}),
    dict(name='s1-robot', what='a race begun by the frontend and driven by the robot to its finish, its laps kept as records', game=1,
         env={'OS_CORE_START': 'build/dec/MAP1 1', 'OS_DRIVE_DEMO': '100000', 'OS_NOTIMER': '1', 'OS_LAPS': '1', 'OS_RECORDTEST': '1'},
         keys='3600:c', frames=3900, at=[200, 600, 1500, 2500, 3000, 3200, 3400, 3550, 3700, 3850],
         other={'OS_CORE_START': 'build/dec/MAP5 5'}),
    dict(name='s1-high', what='640 x 400: the menu, a race, the menu', game=1, opt='openscreamer_resolution=640x400',
         other_size='openscreamer_resolution=320x200',
         keys=S1_ROUND, frames=2400, at=[400, 950, 1300, 1700, 1950, 2300],
         other={'OS_CORE_START': 'build/dec/MAP3 3'}),
    dict(name='s1-pad', what='a controller: the menu, a race with the stick and the buttons, PLAY AGAIN? no', game=1,
         pad='100-104:3,300-304:3,500-504:3,700-704:3,900-904:3,1150-2000:0,1300-1400:100:0:-20000,1500-1600:100:0:15000,1700-1705:9,1800-1900:8,2100-2104:2,2250-2254:5,2300-2304:3',
         frames=2600, at=[400, 950, 1200, 1350, 1550, 1750, 1850, 2050, 2150, 2280, 2400, 2550],
         other={'OS_CORE_START': 'build/dec/MAP3 3'}),
]

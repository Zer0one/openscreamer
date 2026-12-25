"""
cases.py - the cases of tools/state_check.py.

  name, what    the case, and what it is in words
  game          1 Screamer, 2 Screamer 2, 3 Screamer Rally
  keys          the frontend's keys, "picture:key[:pictures held],..." (the core's pictures: fifty a second)
  env           switches of the program for the run (OS_...), and of the core (OS_CORE_START)
  other         switches more, for the process that loads a state: it begins somewhere else
  frames        the last picture
  at            the pictures N a state is kept after
  opt           Core Options, "key=value,..." (else the core's own)
  other_size    Core Options of the game's other size: a state made so is of another edition
                and must be refused
  short         1: in the short check too
"""

S1_ROUND = "83:enter,250:enter,417:enter,583:enter,750:enter,917:up:583,1250:left:33,1583:esc,1708:down,1750:enter,2083:enter,2250:enter,2417:enter,2583:enter,2750:up:417,3250:esc,3375:down,3417:enter"
S1_TO_RACE = "83:enter,250:enter,417:enter,583:enter,750:enter"

CASES = [
    dict(name='s1-round', what='the intro, the menu, a race by keys, PLAY AGAIN?, the menu, another race, the menu', game=1, short=1,
         other_size='openscreamer_resolution=640x400',
         keys=S1_ROUND, frames=3667, at=[50, 333, 792, 1083, 1417, 1625, 1917, 2500, 3000, 3333, 3500],
         other={'OS_CORE_START': 'build/dec/MAP3 3'}),
    dict(name='s1-intro', what='the intro left alone to its end, the menu, the next intro', game=1,
         keys='', frames=6750, at=[250, 1250, 2500, 3750, 4708, 4792, 5417, 6583, 6708],
         other={'OS_CORE_START': 'build/dec/MAP3 3'}),
    dict(name='s1-championship', what='a championship: its pages, a race that runs out of time, the replay behind PLAY AGAIN?, the table, the loser', game=1,
         keys='83:enter,250:down,292:enter,458:enter,625:enter,792:enter,958:enter,2417:down,2458:enter,2750:enter,2917:enter,3083:enter',
         frames=3333, at=[375, 542, 708, 875, 1000, 1167, 1667, 2217, 2333, 2442, 2583, 2833, 3000, 3167],
         other={'OS_CORE_START': 'build/dec/MAP2 2'}),
    dict(name='s1-time-attack', what='time attack: a run, PLAY AGAIN? yes, the second run, the menu', game=1,
         keys='83:enter,250:down,275:down,300:enter,417:enter,583:enter,750:enter,917:enter,1083:enter,1333:up:750,2167:esc,2250:enter,2417:up:417,2917:esc,3000:down,3042:enter',
         frames=3333, at=[375, 500, 667, 958, 1042, 1167, 1417, 1833, 2208, 2333, 2583, 2958, 3083, 3250],
         other={'OS_CORE_START': 'build/dec/MAP4 4'}),
    dict(name='s1-cones', what='the name and the options changed, cone carnage with the car thrown about, the menu', game=1,
         keys='83:enter,250:down,267:down,283:down,300:down,317:enter,417:right,458:down,500:right,542:down,583:right,625:down,667:left,708:down,750:right,'
              '833:esc,958:up,975:up,1000:enter,1125:down,1167:enter,1333:enter,1500:enter,1667:enter,1917:up:750,2167:left:50,2500:right:67,2750:esc,2833:down,2875:enter',
         frames=3167, at=[375, 517, 792, 917, 1083, 1250, 1417, 1583, 1792, 2000, 2250, 2583, 2792, 2917, 3083],
         other={'OS_CORE_START': 'build/dec/MAP1 1'}),
    dict(name='s1-race-keys', what='a race begun by the frontend: the views, the radar, the CD player, the gears, a crash, back on the road, PLAY AGAIN? yes', game=1,
         env={'OS_CORE_START': 'build/dec/MAP2 2', 'OS_CRASHAT': '22'},
         keys='250:up:1250,417:c,500:c,583:f1,667:f3,750:m,833:p,917:right,958:right,1000:enter,1083:left,1125:esc,1250:a,1292:z,1333:left:58,1583:backspace,'
              '1750:esc,1875:enter,2083:up:250,2417:esc,2500:down',
         frames=2533, at=[167, 375, 542, 708, 792, 875, 1042, 1117, 1208, 1375, 1500, 1667, 1792, 2000, 2458, 2517],
         other={'OS_CORE_START': None}),
    dict(name='s1-robot', what='a race begun by the frontend and driven by the robot to its finish, its laps kept as records', game=1,
         env={'OS_CORE_START': 'build/dec/MAP1 1', 'OS_DRIVE_DEMO': '100000', 'OS_NOTIMER': '1', 'OS_LAPS': '1', 'OS_RECORDTEST': '1'},
         keys='3000:c', frames=3250, at=[167, 500, 1250, 2083, 2500, 2667, 2833, 2958, 3083, 3208],
         other={'OS_CORE_START': 'build/dec/MAP5 5'}),
    dict(name='s1-high', what='640 x 400: the menu, a race, the menu', game=1, opt='openscreamer_resolution=640x400',
         other_size='openscreamer_resolution=320x200',
         keys=S1_ROUND, frames=2000, at=[333, 792, 1083, 1417, 1625, 1917],
         other={'OS_CORE_START': 'build/dec/MAP3 3'}),
    dict(name='s1-pad', what='a controller: the menu, a race with the stick and the buttons, PLAY AGAIN? no', game=1,
         pad='83-87:3,250-253:3,417-420:3,583-587:3,750-753:3,958-1667:0,1083-1167:100:0:-20000,1250-1333:100:0:15000,1417-1421:9,1500-1583:8,1750-1753:2,1875-1878:5,1917-1920:3',
         frames=2167, at=[333, 792, 1000, 1125, 1292, 1458, 1542, 1708, 1792, 1900, 2000, 2125],
         other={'OS_CORE_START': 'build/dec/MAP3 3'}),
]

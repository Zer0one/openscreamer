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

S2_ROOM = '125:enter:4,345:enter:4,390:enter:4'      # Screamer 2's menu: past the logos, the team, the name -- the room with the games
S2_ROBOT = {'OS_S2ROBOT': '99999', 'OS_S2MENU3D': '1', 'OS_S2MTESTLAPS': '1'}      # ... its races driven by the robot, a lap each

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
    # Screamer 2 (its races; ten states a case at most: what the check keeps of each is 71 MB)
    dict(name='s2-race-keys', what='a race begun by the frontend, the robot driving: the views, the mirror, the pause screen and its CD player, the end', game=2, short=1,
         env={'OS_CORE_START': 'build/dec/MAP1 1', 'OS_S2ROBOT': '100000', 'OS_LAPS': '1'},
         keys='250:c,333:f2,417:f4,500:m,583:esc,625:down,650:down,700:enter,760:enter,850:right,875:right,900:right,925:enter,1000:esc,1100:f3',
         frames=5000, at=[100, 300, 450, 600, 740, 960, 1050, 1500, 2500, 4500],
         other={'OS_CORE_START': 'build/dec/MAP3 3'}),
    dict(name='s2-race-end', what='a race at night to its end, the best times, its replay with the cameras changed and stopped, RACE AGAIN', game=2,
         env={'OS_CORE_START': 'build/dec/MAP1 1', 'OS_S2ROBOT': '100000', 'OS_LAPS': '1', 'OS_COND': '1', 'OS_DIFF': '0'},
         keys='4300:enter,4700:f9,5000:f11,5400:esc,5700:right,5750:enter',
         frames=6300, at=[3000, 3950, 4150, 4280, 4500, 4800, 5100, 5450, 5720, 6100],
         other={'OS_CORE_START': 'build/dec/MAP5 5'}),
    dict(name='s2-two', what='two players on one screen: the view keys of both, the pause screen, both cars home, RACE AGAIN', game=2,
         env={'OS_CORE_START': 'build/dec/MAP3 3', 'OS_S2ROBOT': '100000', 'OS_LAPS': '1', 'OS_S2GAME': '64'},
         keys='300:f3,400:f7,500:f4,600:f8,700:m,800:esc,900:esc,5200:enter',
         frames=5600, at=[100, 350, 650, 850, 1000, 3000, 4300, 4700, 5300, 5500],
         other={'OS_CORE_START': 'build/dec/MAP1 1'}),
    dict(name='s2-attack', what='time attack: three laps, the best times, RACE AGAIN against the ghost the first run left', game=2,
         env={'OS_CORE_START': 'build/dec/MAP2 2', 'OS_S2ROBOT': '100000', 'OS_S2GAME': '4'},
         keys='11600:enter',
         frames=12600, at=[200, 5000, 11150, 11300, 11500, 11650, 11800, 12000, 12300, 12550],
         other={'OS_CORE_START': 'build/dec/MAP6 6'}),
    dict(name='s2-league-high', what="640 x 400 in 65 thousand colours: a league's race in fog, to its end", game=2,
         opt='openscreamer_resolution=640x400,openscreamer_colors=65k', other_size='openscreamer_resolution=320x200,openscreamer_colors=65k',
         env={'OS_CORE_START': 'build/dec/MAP4 4', 'OS_S2ROBOT': '100000', 'OS_LAPS': '1', 'OS_S2GAME': '2', 'OS_COND': '2'},
         keys='500:f3,1500:m,2500:c',
         frames=5600, at=[100, 1000, 2000, 3000, 4000, 5000, 5300, 5450, 5550],
         other={'OS_CORE_START': 'build/dec/MAP7 7'}),
    # ... and its own menu, by steps: the pages, the races begun from it and the way back to it
    dict(name='s2-menu', what="the game's own menu: the logos, team and name, the rooms, every setting, the best times, back to the teams", game=2, short=1,
         keys=S2_ROOM + ',610:right:4,680:right:4,750:right:4,820:right:4,890:enter:4,1060:right:4,1105:down:4,1125:right:4,1170:down:4,1190:right:4,1235:down:4,'
              '1255:right:4,1300:down:4,1320:right:4,1365:down:4,1385:right:4,1430:down:4,1450:right:4,1495:down:4,1565:enter:4,1735:right:4,1780:down:4,'
              '1825:right:4,1870:down:4,1915:right:4,1960:down:4,2005:enter:4,2175:esc:4,2245:esc:4,2315:esc:4',
         frames=2485, at=[60, 200, 370, 450, 700, 960, 1500, 1650, 2100, 2300],
         other={'OS_CORE_START': 'build/dec/MAP3 3'}),
    dict(name='s2-menu-race', what='an arcade race from the menu: its pages, the race by the robot, the end, back in the menu it left, the settings, the best times', game=2,
         env=S2_ROBOT,
         keys=S2_ROOM + ',610:enter:4,780:enter:4,900:enter:4,1020:enter:4,1140:enter:4,1260:enter:4,1380:enter:4,5800:right:4,5845:right:4,5890:enter:4,6060:enter:4,'
              '6330:esc:4,6550:right:4,6620:right:4,6690:right:4,6760:right:4,6830:enter:4,7000:down:4,7045:down:4,7090:down:4,7135:down:4,7180:down:4,7225:down:4,'
              '7270:down:4,7315:down:4,7385:enter:4,7555:right:4,7600:right:4,7645:right:4,7690:right:4,7760:enter:4',
         frames=8000, at=[700, 1000, 1340, 1450, 4000, 5700, 6100, 6600, 7400, 7850],
         other={'OS_CORE_START': 'build/dec/MAP5 5'}),
    dict(name='s2-menu-league-high', what="640 x 400 in 65 thousand colours: a league from the menu, its race, the results, the report, the next race's pages", game=2,
         opt='openscreamer_resolution=640x400,openscreamer_colors=65k', other_size='openscreamer_resolution=320x200,openscreamer_colors=65k',
         env=S2_ROBOT,
         keys=S2_ROOM + ',610:right:4,680:enter:4,850:enter:4,1020:enter:4,1190:enter:4,1260:enter:4,1430:enter:4,1600:enter:4,6000:right:4,6050:enter:4,6300:enter:4,'
              '6600:enter:4,6800:esc:4',
         frames=7100, at=[650, 950, 1230, 1500, 3000, 5990, 6200, 6450, 6650, 7000],
         other={'OS_CORE_START': 'build/dec/MAP2 2'}),
    dict(name='s2-menu-two', what='two players from the menu: the pages in two halves, the race on one screen, its end, back to the teams', game=2,
         env=S2_ROBOT,
         keys=S2_ROOM + ',610:right:4,680:right:4,750:right:4,820:enter:4,990:enter:4,1160:up:4,1230:w:4,1300:up:4,1370:w:4,1640:up:4,1710:w:4,1780:up:4,1850:w:4,'
              '2220:enter:4,7000:right:4,7050:enter:4',
         frames=7500, at=[900, 1100, 1450, 1760, 2100, 2600, 4000, 6250, 6900, 7300],
         other={'OS_CORE_START': 'build/dec/MAP6 6'}),
    dict(name='s2-menu-attract', what='the logos, the titles and the attract race left alone, ENTER, the menu', game=2,
         keys='3600:enter:4,3900:enter:4', frames=4200, at=[100, 250, 500, 1500, 2500, 3500, 3650, 3800, 4000],
         other={'OS_CORE_START': 'build/dec/MAP2 2'}),
    dict(name='s2-menu-multi', what='MULTIPLAYER: what the network game and the serial link say, and the way back', game=2,
         keys=S2_ROOM + ',610:right:4,680:right:4,750:right:4,820:enter:4,990:down:4,1060:enter:4,1330:esc:4,1400:down:4,1445:enter:4,1715:enter:4,1885:enter:4,'
              '1955:enter:4,2025:enter:4',
         frames=2295, at=[900, 1200, 1330, 1500, 1800, 2100],
         other={'OS_CORE_START': 'build/dec/MAP1 1'}),
]

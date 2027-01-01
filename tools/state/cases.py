"""
cases.py - the cases of tools/state_check.py.

  name, what    the case, and what it is in words
  game          1 Screamer, 2 Screamer 2, 3 Screamer Rally
  keys          the frontend's keys, "picture:key[:pictures held],..." (the core's pictures: fifty a second)
  env           switches of the program for the run (OS_...), and of the core (OS_CORE_START); the frontend writes them where the core reads them
  other         switches more, for the process that loads a state: it begins somewhere else
  frames        the last picture
  at            the pictures N a state is kept after
  opt           Core Options, "key=value,..." (else the core's own)
  other_size    Core Options of the game's other size: a state made so is of another edition
                and must be refused
  short         1: in the short check too
  home          a folder of the game's own files (profile, kept replays) the run begins with, in
                place of an empty Save folder; private, and the case is passed over where it is
                not there
"""

S1_ROUND = "83:enter,250:enter,417:enter,583:enter,750:enter,917:up:583,1250:left:33,1583:esc,1708:down,1750:enter,2083:enter,2250:enter,2417:enter,2583:enter,2750:up:417,3250:esc,3375:down,3417:enter"
S1_TO_RACE = "83:enter,250:enter,417:enter,583:enter,750:enter"

S2_ROOM = '125:enter:4,345:enter:4,390:enter:4'      # Screamer 2's menu: past the logos, the team, the name -- the room with the games
# Rally: past the opening race and the name, ARCADE with what the pages offer first, the car driven, the pause and out of it
SR_DRIVE = ('125:enter:4,345:enter:4,465:enter:4,585:enter:4,705:enter:4,825:enter:4,945:enter:4,1065:enter:4,1185:enter:4,1305:up:840,1625:left:50,'
            '1675:right:50,1725:f1:4,1795:f2:4,1865:f3:4,1935:f4:4,2005:c:4,2075:m:4,2165:esc:4,2235:down:4,2280:down:4,2325:enter:4,2395:right:4,'
            '2415:right:4,2485:esc:4,2555:esc:4,2625:esc:4,2695:down:4,2740:enter:4,3110:up:300,3410:esc:4,3480:up:4,3525:enter:4')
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
    dict(name='s2-menu-multi', what='MULTIPLAYER: what the network game says without a network, the end of the list, and the way back', game=2,
         keys=S2_ROOM + ',610:right:4,680:right:4,750:right:4,820:enter:4,990:down:4,1060:enter:4,1330:esc:4,1400:down:4,1445:enter:4,1715:enter:4,1885:enter:4,'
              '1955:enter:4,2025:enter:4',
         frames=2295, at=[900, 1200, 1330, 1500, 1800, 2100],
         other={'OS_CORE_START': 'build/dec/MAP1 1'}),
    # Screamer Rally
    dict(name='sr-race', short=1, what='a race begun by the frontend and driven by the autopilot: the views, the mirror', game=3,
         env={'OS_CORE_START': 'build/dec/MAP1 1', 'OS_RALLY_AUTOPILOT': '1', 'OS_RALLY_LAPS': '1'},
         keys='300:c,450:c,600:m,750:f1,900:f4',
         frames=1500, at=[50, 200, 350, 500, 700, 800, 1000, 1400],
         other={'OS_CORE_START': 'build/dec/MAP3 3'}),
    dict(name='sr-menu', short=1, what="the menu: the opening race, the name, the page with the games, the settings, the best times", game=3,
         keys='125:enter:4,370:enter:4,465:right:4,535:right:4,605:right:4,675:right:4,745:right:4,815:left:4,885:left:4,955:left:4,1025:left:4,1095:left:4,'
              '1165:left:4,1335:enter:4,1405:right:4,1450:down:4,1470:right:4,1515:down:4,1535:right:4,1580:down:4,1600:right:4,1645:down:4,1665:right:4,'
              '1710:down:4,1730:right:4,1775:down:4,1795:right:4,1840:down:4,1860:right:4,1905:down:4,1975:enter:4,2045:right:4,2090:down:4,2135:right:4,'
              '2180:down:4,2225:right:4,2270:down:4,2340:esc:4,2410:esc:4',
         frames=2480, at=[60, 130, 200, 372, 420, 640, 900, 1250, 1337, 1400, 1700, 1977, 2040, 2200, 2342, 2380, 2450],
         other={'OS_CORE_START': 'build/dec/MAP1 1'}),
    dict(name='sr-menu-detail', what="the settings: DETAIL turned through its five values, each told to the frontend, then an arcade race at the last", game=3,
         keys='125:enter:4,370:enter:4,465:right:4,535:right:4,605:right:4,675:right:4,745:enter:4,860:down:4,930:enter:4,1000:enter:4,1070:enter:4,1140:esc:4,'
              '1220:left:4,1290:left:4,1360:left:4,1430:left:4,1500:enter:4,1620:enter:4,1740:enter:4,1860:enter:4,1980:enter:4,2100:enter:4,2220:enter:4',
         frames=2700, at=[840, 900, 960, 1030, 1100, 1250, 1700, 2300, 2600],
         other={'OS_CORE_START': 'build/dec/MAP1 1'}),
    dict(name='sr-drive', what='ARCADE from the menu, driven by keys: the four views, the mirror, the pause and its CD player, the way back to the menu', game=3,
         keys=SR_DRIVE,
         frames=3795, at=[500, 740, 830, 862, 900, 980, 1215, 1500, 1730, 1900, 2080, 2170, 2300, 2360, 2450, 2520, 2660, 2720, 2780, 3200, 3450, 3530, 3560, 3700],
         other={'OS_CORE_START': 'build/dec/MAP1 1'}),
    dict(name='sr-arcade', what='the laps set to one in the settings; ARCADE whole with the autopilot: the finish, the results, the race seen again, the page of results, the circuits of TIME ATTACK', game=3,
         env={'OS_RALLY_AUTOPILOT': '1'},
         keys='125:enter:4,370:enter:4,465:left:4,535:enter:4,605:down:4,650:down:4,695:enter:4,740:enter:4,785:enter:4,830:esc:4,900:right:4,970:enter:4,'
              '1090:enter:4,1210:enter:4,1330:enter:4,7000:enter:4,8100:esc:4,8300:right:4,8345:right:4,8390:enter:4',
         frames=8900, at=[790, 1340, 1380, 1500, 3000, 5000, 6400, 6560, 6700, 6800, 6990, 7002, 7030, 7100, 7400, 8090, 8102, 8130, 8290, 8350, 8400, 8450, 8600, 8800],
         other={'OS_CORE_START': 'build/dec/MAP1 1'}),
    dict(name='sr-battle', what="MULTIPLAYER, the battle of two on one screen: both names, both cars, the race in two halves, the pause, the way out", game=3,
         keys='125:enter:4,370:enter:4,465:right:4,535:right:4,605:right:4,675:enter:4,845:down:4,915:up:4,985:enter:4,1155:enter:4,1225:enter:4,'
              '1295:enter:4,1365:enter:4,1435:enter:4,1505:enter:4,1575:enter:4,1645:up:640,1665:w:620,1985:left:50,2035:a:50,2325:esc:4,2395:down:4,'
              '2440:down:4,2485:down:4,2530:enter:4',
         frames=2700, at=[700, 860, 1000, 1100, 1170, 1240, 1310, 1380, 1450, 1520, 1590, 1620, 1660, 1700, 1900, 2100, 2330, 2420, 2500, 2560, 2650],
         other={'OS_CORE_START': 'build/dec/MAP1 1'}),
    dict(name='sr-champ', what="CHAMPIONSHIP with the autopilot: the leagues, the garage, a race of three laps, its points, the league's table, the next circuit", game=3,
         env={'OS_RALLY_AUTOPILOT': '1'},
         keys='125:enter:4,370:enter:4,465:right:4,535:enter:4,705:enter:4,775:enter:4,845:enter:4,915:enter:4,985:enter:4,1155:enter:4,1225:enter:4,'
              '17895:right:4,17940:enter:4,18110:enter:4,18280:enter:4',
         frames=18550, at=[550, 720, 790, 860, 1000, 1170, 1240, 1300, 1400, 5000, 10000, 16000, 17000, 17500, 17800, 17900, 17950, 18000, 18200, 18300, 18400],
         other={'OS_CORE_START': 'build/dec/MAP1 1'}),
    dict(name='sr-attack', what="TIME ATTACK with the autopilot: three laps, the times, PLAY AGAIN against the ghost the first run left, the pause, the way out", game=3,
         env={'OS_RALLY_AUTOPILOT': '1'},
         keys='125:enter:4,370:enter:4,465:right:4,535:right:4,605:enter:4,775:enter:4,845:enter:4,915:enter:4,985:enter:4,1055:enter:4,1125:enter:4,'
              '16200:enter:4,17900:esc:4,17970:down:4,18015:down:4,18060:down:4,18105:enter:4',
         frames=18400, at=[1300, 6000, 11000, 15350, 15450, 15600, 16000, 16190, 16202, 16230, 16300, 16500, 16800, 17200, 17600, 17890, 17910, 18070, 18110, 18130, 18200, 18300],
         other={'OS_CORE_START': 'build/dec/MAP1 1'}),
    dict(name='sr-pad', what='a controller: the menu, a race with the trigger and the stick, its rumble, the pause', game=3,
         pad='125-129:3,345-349:3,465-469:3,585-589:3,705-709:3,825-829:3,1200-2100:13:0:32767,1500-1600:100:0:-20000,1650-1750:100:0:15000,'
             '2150-2154:3,2220-2224:5,2265-2269:5,2310-2314:5,2355-2359:8,2450-2454:0,2550-2554:3',
         frames=2700, at=[400, 740, 862, 1000, 1330, 1560, 1700, 1900, 2100, 2160, 2280, 2365, 2500, 2560, 2650],
         other={'OS_CORE_START': 'build/dec/MAP1 1'}),
    dict(name='sr-low', what='320 x 200: the menu, ARCADE by keys with the pause and its CD player, the menu', game=3,
         opt='openscreamer_resolution=320x200', other_size='openscreamer_resolution=640x400',
         keys=SR_DRIVE, frames=3795, at=[300, 500, 740, 862, 980, 1500, 1900, 2170, 2360, 2520, 2780, 3200, 3530, 3700],
         other={'OS_CORE_START': 'build/dec/MAP1 1'}),
    dict(name='sr-high65', what='640 x 400 in 65 thousand colours: the menu, ARCADE by keys with the pause and its CD player, the menu', game=3,
         opt='openscreamer_resolution=640x400,openscreamer_colors=65k', other_size='openscreamer_resolution=320x200,openscreamer_colors=65k',
         keys=SR_DRIVE, frames=3795, at=[300, 500, 740, 862, 980, 1500, 1900, 2170, 2360, 2520, 2780, 3200, 3530, 3700],
         other={'OS_CORE_START': 'build/dec/MAP1 1'}),
    dict(name='sr-ranked', what="a kept replay seen from the best times: a race a person drove, by the game's own record of its controls; ESC back to the table", game=3,
         home='build/identity/races/rally4/home',
         keys='125:enter:4,370:enter:4,465:right:4,535:right:4,605:right:4,675:right:4,745:enter:4,815:down:4,860:down:4,905:down:4,950:down:4,'
              '995:down:4,1040:down:4,1085:down:4,1130:down:4,1195:enter:4,1320:right:4,1390:right:4,1460:right:4,1530:enter:4,1600:right:4,'
              '1670:enter:4,3300:esc:4',
         frames=3600, at=[1300, 1590, 1672, 1690, 1720, 1800, 1900, 2000, 2400, 2800, 3200, 3298, 3310, 3400, 3500],
         other={'OS_CORE_START': 'build/dec/MAP1 1'}),
]

# Render Mode 3Dfx: the same runs, through the program's own 3Dfx drawing (macOS), by OpenGL; two of them by the CPU too.  A software
# state at the nearest size is another edition's.  Rally's first ENTER is shorter: the opening race's two
# black pictures are the 256-colour program's alone, and a key held over them picks on the next page too.
_3DFX = dict(opt='openscreamer_render_mode=3dfx,openscreamer_3dfx_backend=opengl', other_size='openscreamer_resolution=640x400,openscreamer_colors=65k')
CASES += [
    dict(c, **_3DFX, name=c['name'] + '-3dfx', what='3Dfx: ' + c['what'], keys=c['keys'].replace('125:enter:4', '125:enter:2') if c['game'] == 3 and 'keys' in c else c.get('keys', ''),
         short=c['name'] in ('s2-race-keys', 'sr-menu'))
    for c in CASES if c['name'] in ('s2-race-keys', 's2-race-end', 's2-two', 's2-league-high', 's2-menu', 's2-menu-race', 's2-menu-two', 's2-menu-attract',
                                    'sr-race', 'sr-menu', 'sr-drive', 'sr-arcade', 'sr-battle', 'sr-champ')
]
CASES += [dict(name='sr-logo-3dfx', short=1, what='3Dfx: the 3dfx logo before the game, and the first screen after it', game=3, **_3DFX,
               system='build/assessment/series/rally-cd/HOTCGL/VOODOO.OVL', frames=220, at=[1, 40, 100, 123, 125, 150])]
CASES += [dict(c, opt=c['opt'].replace('=opengl', '=cpu'), name=c['name'] + '-cpu', what=c['what'].replace('3Dfx:', '3Dfx by the CPU:'))
          for c in CASES if c['name'] in ('s2-race-keys-3dfx', 'sr-menu-3dfx')]
# ... and a case that does not say is the software's 256 colours, as the three games' own programs start
for c in CASES:
    said = c.get('opt', '')
    if 'render_mode' not in said: said += ',openscreamer_render_mode=software'
    if 'colors' not in said: said += ',openscreamer_colors=256'
    c['opt'] = said.strip(',')
    if c.get('other_size') and 'render_mode' not in c['other_size']: c['other_size'] += ',openscreamer_render_mode=software'
    if c.get('other_size') and 'colors' not in c['other_size']: c['other_size'] += ',openscreamer_colors=256'

"""The scenarios of tools/identity_set.py: a table, one entry a run.

  name, about   what it is; the name begins with the game (s1, s2, rally, start)
  game          1, 2, 3; 0 = no -data, the program's own first page
  script        the keys and pads (identity_set.script_lines), every time on the run's own clock
  args, env     added to the command line and the environment (<out> = the run's folder)
  home          start from what the scenario that `gives` this name left when the reference was
                recorded: a later build must read the files the reference build wrote
  files         the same from a folder on disk
  step          microseconds from one picture to the next (33333: 30 pictures a second)
  short         also in the short version

The runs that drive by themselves use the program's own test drivers (OS_DRIVE_DEMO, OS_S2ROBOT,
OS_RALLY_AUTOPILOT); no scenario changes how the program computes or draws.
"""

SOFTWARE = {
    '256-low': ['-colors', '256', '-res', 'low'],
    '256-high': ['-colors', '256', '-res', 'high'],
    '65k-low': ['-colors', '65k', '-res', 'low'],
    '65k-high': ['-colors', '65k', '-res', 'high'],
}
GPU = {
    '3dfx-metal': ['-renderer', '3dfx', '-res', 'high', '-backend', 'metal'],
    '3dfx-opengl': ['-renderer', '3dfx', '-res', 'high', '-backend', 'opengl'],
}
PROFILES = {**SOFTWARE, **GPU}


def race(n, reverse=False):
    """Straight into a race on track n."""
    return [f"build/dec/MAP{n}{'I' if reverse else ''}", str(n)]


def pad(*buttons, n=0):
    """Buttons pressed on the first pad (or pad n), half a second each."""
    return ''.join(f'{{button {n} {b} 1}}.{{button {n} {b} 0}}.' for b in buttons)


# full throttle and the wheel held over again and again: walls, grass and the other cars
CRASH = '{wait 6}{+Up}{wait 6}' + '{Left:3}{wait 1}{Right:3}{wait 1}' * 4


# ------------------------------------------------------------------------------- Screamer

def screamer():
    low, high = ['-res', 'low'], ['-res', 'high']
    attack = ',E..DDE..DE..E..E...E..,,'
    yield dict(name='s1-intro', about='the intro and its race, no key', script='{wait 75}', args=low)
    for res, args in (('low', low), ('high', high)):
        yield dict(name=f's1-menu-{res}', about='every option, name, track, car, a short race, the way back', args=args, short=res == 'low',
                   script=',E..DDDDE...R.DR.DRR.DR.R.DR.R.DE..R..R..X..X..UE..,X..UE..D.D.U..X..UE...E...E...E..,,{Up:6},X.D.E,,')
        yield dict(name=f's1-drive-{res}', about='a time attack by keys: views, FPS, radar, CD player, back to the menu', args=args, short=res == 'high',
                   script=attack + '{+Up},,{Left:2}{Right:2}{Left:1}{F1}..{F2}..{F3}..{F4}..{C}..{M}..{F5}..{-Up}{P}...RR.D.LL.X..,X..DE,,')
        for n in range(1, 7):
            for back in (False, True):
                yield dict(name=f"s1-track{n}{'-reversed' if back else ''}-{res}", about='the robot for 24 s', args=args + race(n, back), end=26,
                           env=dict(OS_DRIVE_DEMO=1200, OS_NOTIMER=1), step=20000, short=(n, back, res) in ((2, True, 'low'), (5, False, 'high')))
    yield dict(name='s1-crash', about='into the walls and the other cars', args=low + race(1), end=44, script=CRASH, env=dict(OS_NOTIMER=1), short=True)
    yield dict(name='s1-race', about='a whole race by the robot, its record, its replay', args=low + race(1), end=270, step=20000, gives='s1-race',
               env=dict(OS_DRIVE_DEMO=13000, OS_NOTIMER=1, OS_RECORDTEST=1, OS_REPLAYCHECK=1))
    yield dict(name='s1-saved-replay', about="that record's replay from the records page", args=low, home='s1-race', short=True,
               script='E..DDDDE..DDDDDE..E..E,,{wait 25}X..X..X,')
    yield dict(name='s1-old-replay', about='the same file with the mark of an older driving: refused, said on the page', args=low, home='s1-race',
               patch=[('openscreamer.replays/replay11.rpl', 0, b'OSRPL01')], script='E..DDDDE..DDDDDE..E..E,,,U,E,X..X..X,')
    yield dict(name='s1-lost', about='an arcade race until the time is over, play again?', args=high,
               script=',E..E..E,E..E..E,,{Up:95}D.E..E..E,')
    yield dict(name='s1-championship', about='a league: welcome, race, time over, the standings', args=low, gives='s1-championship',
               script='E..DE..,E..E..E..E..E..E..{wait 25}DE..,,E..,E..,E..')
    yield dict(name='s1-championship-resumed', about='the league kept by the run before', args=low, home='s1-championship',
               script='E..DE..,DE..,E..E..E..E..{wait 12}')
    for name, down in (('cones', ''), ('slalom', 'D')):
        yield dict(name=f's1-{name}', about='the special mode by keys', args=low, script=f',E..DDE..D.{down}E..E..E..E..,,,{{Up:15}}X..DE,')
    yield dict(name='s1-pad', about='a race on a game controller, its rumble', args=low,
               script='{pad 1}' + attack + '{axis 0 5 32767},,,{axis 0 0 20000},{axis 0 0 0},' + pad(3, 0) + '{axis 0 4 32767},{axis 0 4 0}' + pad(6) + ',')
    yield dict(name='s1-threads', about="the robot with the triangles' second thread on", args=high + race(3), end=22, step=20000,
               env=dict(OS_DRIVE_DEMO=1000, OS_NOTIMER=1, OS_ONETHREAD=None))
    for extra, env in (('night', dict(OS_DETAIL=3)), ('low-detail', dict(OS_DETAIL=0)), ('cockpit', dict(OS_VIEW=2)), ('mirror', dict(OS_CHEAT=16, OS_VIEW=1)), ('upside-down', dict(OS_CHEAT=32, OS_VIEW=2))):
        yield dict(name=f's1-{extra}', about='the robot with ' + ' '.join(f'{k}={v}' for k, v in env.items()), args=low + race(4), end=16, step=20000,
                   env=dict(OS_DRIVE_DEMO=700, OS_NOTIMER=1, **env))


# ----------------------------------------------------------------------------- Screamer 2

def screamer2():
    room = ',.E,,E.E,,'                         # team and name, the room with the games
    arcade = room + 'E..,E,E,E,E,E,E,'
    robot = dict(OS_S2ROBOT=99999, OS_S2MENU3D=1)
    settings = 'R..R..R..R..E..,'
    def driven(p, seconds):
        """The robot's race and the wait for its end: three laps once, one lap in the other editions."""
        return (robot, f'{{wait {seconds}}}') if p == '256-low' else (dict(robot, OS_S2MTESTLAPS=1), f'{{wait {seconds - 146}}}')
    for p, args in PROFILES.items():
        env, finish = driven(p, 232)
        yield dict(name=f's2-menu-{p}', about='the rooms, every setting, the best times', args=args, short=p in ('65k-high', '3dfx-metal'),
                   script=room + settings + 'R.DR.DR.DR.DR.DR.DR.D..E..,R.D.R.D.R.D.E..,X..X..X..,')
        yield dict(name=f's2-drive-{p}', about='an arcade race by keys: views, mirror, pause, CD player, restart, back', args=args, short=p == '256-low',
                   script=arcade + '{+Up},,{Left:1}{Right:1}{F1}..{F2}..{F3}..{F4}..{C}..{M}..{-Up}X..D.D.E..RR..X..X..X..D.E..,,,{Up:4}X..U.E..,,')
        yield dict(name=f's2-race-{p}', about='a whole arcade race by the robot, results, the best times, its replay', args=args, env=env,
                   gives='s2-race' if p == '256-low' else None,
                   script=arcade + finish + 'R.R.E..,E..,,X,,R..R..R..R..E..,D.D.D.D.D.D.D.D..E..,R.R.R.R..E..,,{wait 20}X..X..')
        for n in range(1, 8):
            yield dict(name=f's2-track{n}-{p}', about=f"the robot for 30 s, {('day', 'night', 'fog')[n % 3]}", args=args + race(n), end=33,
                       env=dict(OS_S2ROBOT=99999, OS_COND=n % 3, OS_VIEW=n % 4), short=(n, p) in ((1, '65k-low'), (2, '256-high'), (4, '3dfx-metal'), (7, '3dfx-opengl')))
    yield dict(name='s2-crash', about='into the walls and the other cars', args=SOFTWARE['256-low'] + race(1), end=44, script=CRASH, short=True)
    for name, switch in (('mirror', 'OS_MIRROR'), ('upside-down', 'OS_UPDOWN')):
        for p in ('256-low', '3dfx-metal'):
            yield dict(name=f's2-{name}-{p}', about=f'the robot for 20 s with {switch}=1', args=PROFILES[p] + race(4), end=22, env={'OS_S2ROBOT': 99999, switch: 1})
    yield dict(name='s2-attract', about='logos, titles and the attract race, no key', script='{wait 80}', args=SOFTWARE['256-low'])
    yield dict(name='s2-saved-replay', about='the replay the reference race left, from the best times', args=SOFTWARE['65k-high'], home='s2-race', short=True,
               script=room + settings + 'D.D.D.D.D.D.D.D..E..,R.R.R.R..E..,,{wait 20}')
    for p in ('256-low', '65k-high', '3dfx-metal'):
        env, finish = driven(p, 230)
        yield dict(name=f's2-championship-{p}', about='a league race by the robot, results, the report', args=PROFILES[p], env=env,
                   gives='s2-championship' if p == '256-low' else None,
                   script=room + 'R..E..,E..,E..,E..E..,E..,E..' + finish + 'R.E..,E..,,E..,X..,')
        yield dict(name=f's2-attack-{p}', about='a time attack by the robot', args=PROFILES[p], env=env, gives='s2-attack' if p == '256-low' else None,
                   script=room + 'R..R..E..,E..E..E..,E..E,,' + finish + 'R.E..,X..,')
    yield dict(name='s2-attack-ghost', about='another against the ghost the reference left', args=SOFTWARE['256-low'], env=robot, home='s2-attack',
               script=room + 'R..R..E..,E..E..E..,E..E,,{wait 40}')
    yield dict(name='s2-championship-resumed', about='the league the reference left', args=SOFTWARE['256-low'], home='s2-championship',
               script=room + 'R..E..,E..,E..,E..E..,E..,,')
    yield dict(name='s2-multiplayer', about='what the network, the serial link and Battle say', args=SOFTWARE['256-low'],
               script=room + 'R..R..R..E..,D..E..,,X..D.E..,,E..,E..E..E..,,')
    # two players on one machine (NOTES2 S2-12): MULTIPLAYER's first row; in the pages of the two halves each
    # player's accelerate chooses -- Up and W, or button 0 of his pad
    two = room + 'R..R..R..E..,E..,'
    for p, args in PROFILES.items():
        yield dict(name=f's2-two-race-{p}', about='two players: a lap by the robot, the end, RACE AGAIN (256-low), EXIT to the teams', args=args,
                   env=dict(robot, OS_S2MTESTLAPS=1), short=p == '3dfx-metal',
                   script=two + '{Up}..{W}..{Up}..{W}..,,{Up}..{W}..{Up}..{W}..,,,E..,,,,{wait 100}' + ('E..,,,,{wait 100}' if p == '256-low' else '') + 'R..E..,,,X..,')
    for p in ('256-low', '256-high'):
        yield dict(name=f's2-two-keys-{p}', about="two players by keys: every page's choices, the race, both players' view keys, pause, EXIT", args=PROFILES[p],
                   short=p == '256-low',
                   script=two + '{Right}..{D}..{D}..{Up}..{W}..,{Up}..{W}..,,{Right}..{A}..{Up}..{W}..,{Right}..{Up}..{D}..{W}..,,,R..E..,,,,'
                   + '{+Up}{+W},,{A:1}{Right:1}{F3}..{F7}..{F4}..{F8}..{F1}..{F5}..{F2}{F6}{C}..{M}..{-Up}{-W}X..,D.D.D.E..,,,X..,')
    yield dict(name='s2-two-pads', about='two players on two game controllers: the pages, the race, START on each, the rumble', args=SOFTWARE['256-low'],
               script='{pad 2}' + two + pad(14) + pad(13, n=1) + pad(0) + pad(0, n=1) + ',' + pad(0) + pad(0, n=1) + ',,' + pad(14, n=1) + pad(0) + pad(0, n=1) + ','
               + pad(0) + pad(0, n=1) + ',,,' + pad(0) + ',,,,{axis 0 5 32767}{axis 1 5 32767},,,{axis 0 0 20000}{axis 1 0 -20000}.{axis 0 0 0}{axis 1 0 0},'
               + pad(6, n=1) + ',' + pad(6) + ',' + pad(0) + ',,{axis 0 5 0}{axis 1 5 0}' + pad(6) + 'D.D.D.E..,,,X..,')
    yield dict(name='s2-pad', about='menu and race on a game controller, its rumble', args=SOFTWARE['256-low'], short=True,
               script='{pad 1},.' + pad(0) + ',' + pad(0, 0) + ',' + pad(0) + ',' + (pad(0) + '.') * 6 + '{axis 0 5 32767},,,,{axis 0 0 20000}{axis 0 0 -9000}{wait 5}' + pad(6) + ',')
    yield dict(name='s2-threads', about="the robot with the triangles' second thread on", args=SOFTWARE['65k-high'] + race(3), end=20,
               env=dict(OS_S2ROBOT=99999, OS_ONETHREAD=None))


# -------------------------------------------------------------------------- Screamer Rally

def rally(root):
    main = ',.E,,.E...'                         # the name, the page with the games
    arcade = ',.E,,E,E,E,E,E,E,E,E,'
    auto = dict(OS_RALLY_AUTOPILOT=1)
    settings = 'L..,E..'
    scores = 'D.D.D.D.D.D.D.D..E..'
    for p, args in PROFILES.items():
        yield dict(name=f'rally-menu-{p}', about='the games, every setting, the best times', args=args, short=p in ('256-high', '3dfx-opengl'),
                   script=main + 'R..R..R..R..R..L..L..L..L..L..' + settings + 'R.DR.DR.DR.DR.DR.DR.DR.D..E..R.D.R.D.R.D..X..X..')
        yield dict(name=f'rally-drive-{p}', about='an arcade race by keys: views, mirror, pause, CD player, restart, back', args=args, short=p == '65k-low',
                   script=arcade + '{+Up},,,{Left:1}{Right:1}{F1}..{F2}..{F3}..{F4}..{C}..{M}..{-Up}X..D.D.E..RR..X..X..X..D.E..,,,{Up:6}X..U.E..,,')
        if p in ('256-low', '65k-high', '3dfx-metal'):
            yield dict(name=f'rally-race-{p}', about='a whole arcade race by the driver, results, its replay', args=args, env=auto,
                       script=arcade + '{wait 278}L.L.E..,,{wait 20}X..,R.R.E..,,')
        for n in range(1, 8):
            yield dict(name=f'rally-track{n}-{p}', about='the driver for 30 s', args=args + race(n), end=33, env=dict(OS_RALLY_VIEW=(2, 3, 4, 6)[n % 4], **auto),
                       short=(n, p) in ((1, '256-low'), (3, '65k-high'), (5, '3dfx-metal'), (6, '3dfx-opengl')))
        yield dict(name=f'rally-battle-{p}', about='two players on one keyboard, the screen in two', args=args, short=p == '65k-high',
                   script=main + 'R..R..R..E..,D..U..E..,E..E..E..E..E..E..E..{+Up}{+W},,,{Left:1}{A:1},,{-Up}{-W}X..D.D.D.E..,')
    yield dict(name='rally-crash', about='into the walls and the other cars, its contact sounds named', args=SOFTWARE['256-low'] + race(1), end=44, script=CRASH,
               env=dict(OS_RALLY_CONTACT_TRACE=1), short=True)
    yield dict(name='rally-attract', about='logos, titles and the attract races, no key', script='{wait 120}', args=SOFTWARE['256-low'])
    for p in ('256-low', '3dfx-metal'):
        yield dict(name=f'rally-championship-{p}', about='a league race by the driver, the points, its replay', args=PROFILES[p], env=auto,
                   gives='rally-championship' if p == '256-low' else None,
                   script=main + 'R..E..,E..E..E..E..E..,E..E..,{wait 330}R.E..,E..,E..,,')
    for p in ('256-low', '65k-high'):
        yield dict(name=f'rally-attack-{p}', about='a time attack by the driver', args=PROFILES[p], env=auto, gives='rally-attack' if p == '256-low' else None,
                   script=main + 'R..R..E..,E..E..E..E..E..E..{wait 330}R.E..,,')
    yield dict(name='rally-attack-ghost', about='another against the ghost the reference left', args=SOFTWARE['256-low'], env=auto, home='rally-attack',
               script=main + 'R..R..E..,E..E..E..E..E..E..{wait 40}')
    yield dict(name='rally-championship-resumed', about='the league the reference left', args=SOFTWARE['256-low'], home='rally-championship',
               script=main + 'R..E..,E..E..E..E..E..,E..E..,,')
    yield dict(name='rally-pad', about='menu and race on a game controller, its rumble', args=SOFTWARE['256-low'], short=True,
               script='{pad 1},.' + pad(0) + ',' + (pad(0) + ',') * 8 + '{axis 0 5 32767},,,,{axis 0 0 20000}{axis 0 0 -9000}{wait 5}' + pad(6) + ',')
    yield dict(name='rally-threads', about="the driver with the triangles' second thread on", args=SOFTWARE['65k-high'] + race(2), end=20,
               env=dict(OS_ONETHREAD=None, **auto))
    # Races driven to the finish beforehand, their controls a line a step: private, where they are
    # present.  They run without pictures, every car's numbers of every step in session.csv.
    races = root / 'build/identity/races'
    for n in range(1, 8):
        folder = races / f'rally{n}'
        if not (folder / 'inputs.csv').is_file():
            continue
        yield dict(name=f'rally-recorded{n}', about='a recorded race run again without pictures: the numbers of every step', files=folder / 'home', end=100, short=n in (1, 5),
                   env=dict(OS_NOINTRO=1, OS_RALLY_MENU_SCRIPT='EEEERREQ', OS_RALLY_FAST_RACE=1, OS_RALLY_REPLAY=folder / 'inputs.csv', OS_RALLY_SESSION_TRACE='<out>/session.csv'))
        yield dict(name=f'rally-saved-replay{n}', about='its file from the best times', files=folder / 'home', short=n == 4,
                   args=list(PROFILES.values())[n % 6], script=main + settings + scores + 'R.R.R.' + 'E.' * (3, 4, 5, 6, 2, 1, 7).index(n) + 'R.E.,,{wait 25}')


# ------------------------------------------------------------------- the program's own pages

def start():
    yield dict(name='start-options', about='the first page and its options, then Screamer 2 with them', game=0, short=True,
               script=',...D.D.D.D.E..R..D.R..D.R..D.D.D.D.D.D.D.D.R..X..,U.U.U.E,,,,')
    for n, down in ((1, ''), (3, 'D.D.')):
        yield dict(name=f'start-game{n}', about='the first page into a game', game=0, script=f',...{down}E,,,E..,E..,')


def scenarios(root):
    found = []
    for game, cases in ((1, screamer()), (2, screamer2()), (3, rally(root)), (0, start())):
        for c in cases:
            c.setdefault('game', game)
            c.setdefault('script', '')
            found.append({k: v for k, v in c.items() if v is not None})
    names = [c['name'] for c in found]
    assert len(names) == len(set(names))
    return found

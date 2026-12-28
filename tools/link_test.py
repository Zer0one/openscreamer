#!/usr/bin/env python3
"""link_test.py - a game on linked machines, tried with several isolated RetroArch on this one.

    tools/link_test.py --retroarch <program> --core <openscreamer_libretro> --content <file>
        --out <folder> [--players 2] [--seconds 60] [--video null|gl] [--option key=value ...]
        [--setting key=value ...] [--switch [n[.t]:]NAME=VALUE ...] [--at SECOND:n:COMMAND ...] [--delay MS]

Player 0 hosts and the others join it on 127.0.0.1.  Each has its own folder under --out/<n>:
configuration, Core Options, saves, screenshots, log.  A switch is one of the program's test
switches (they reach the core in openscreamer/check.txt, host/libretro/libretro.c), for all or for
player n (from its start number t on, 0 the first); %d in its value is that player's folder.  An
option or a setting too may be one player's: n:key=value.  A command is RetroArch's own (SCREENSHOT,
MENU_TOGGLE, RESET, QUIT ...); two are this script's: KILL stops the process at once, START starts
that player again.  With --video null there is no window, and the game goes as fast as it can: at
its own speed with --setting vrr_runloop_enable=true.  --delay keeps every byte between the host
and the others back by so many thousandths of a second each way.

Nobody's own RetroArch is touched: no preference is written, no window brought forward, only the
processes started here are stopped, and nothing starts while another RetroArch is open.  Sound,
controllers and rumble are off.

The way of launching linked instances (host first, -H and -C, one configuration each by
--appendconfig, only its own processes stopped) is that of sm2-emu-libretro's
scripts/test-retroarch-netpacket.py, by the same maintainer.
"""
import argparse
import os
import pathlib
import socket
import subprocess
import queue
import sys
import threading
import time

FOLDERS = ("system", "save", "states", "shots", "cores", "assets", "downloads", "cache", "config", "remaps",
           "playlists", "logs", "thumbnails", "info", "autoconfig")


def relay(near, far, delay):
    """a line to port `far` by way of port `near`, everything on it late by `delay` seconds"""
    def pump(source, target):
        late = queue.Queue()

        def send():
            while True:
                when, data = late.get()
                time.sleep(max(0, when - time.time()))
                try:
                    if not data:
                        target.shutdown(socket.SHUT_WR)
                        return
                    target.sendall(data)
                except OSError:
                    return
        threading.Thread(target=send, daemon=True).start()
        while True:
            try:
                data = source.recv(65536)
            except OSError:
                data = b""
            late.put((time.time() + delay, data))
            if not data:
                return

    def serve():
        while True:
            here, _ = door.accept()
            there = socket.create_connection(("127.0.0.1", far))
            for s in (here, there):
                s.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
            threading.Thread(target=pump, args=(here, there), daemon=True).start()
            threading.Thread(target=pump, args=(there, here), daemon=True).start()
    door = socket.create_server(("127.0.0.1", near))
    threading.Thread(target=serve, daemon=True).start()


def own(values, player):
    """those of `values` that are for every player or for this one ("n:key=value")"""
    for x in values:
        who, colon, rest = x.partition(":")
        if not (colon and who.isdigit()):
            yield x
        elif int(who) == player:
            yield rest


def write(player, a, turn=0):
    root = a.out / str(player)
    for name in FOLDERS:
        (root / name).mkdir(parents=True, exist_ok=True)
    (root / "system/openscreamer").mkdir(exist_ok=True)
    lines = []
    for s in a.switch:
        who, colon, rest = s.partition(":")
        if colon and who.replace(".", "", 1).isdigit():
            n, _, t = who.partition(".")
            if int(n) == player and int(t or 0) <= turn:
                lines = [x for x in lines if x.split("=")[0] != rest.split("=")[0]] + [rest]
        else:
            lines.append(s)
    (root / "system/openscreamer/check.txt").write_text("".join(x.replace("%d", str(root)) + "\n" for x in lines))
    options = dict(x.split("=", 1) for x in ["openscreamer_rumble=disabled"] + list(own(a.option, player)))
    text = "".join(f'{k} = "{v}"\n' for k, v in options.items())
    (root / "config/core-options.cfg").write_text(text)
    values = {
        "config_save_on_exit": "false", "quit_press_twice": "false", "bundle_assets_extract_enable": "false",
        "system_directory": root / "system", "savefile_directory": root / "save", "savestate_directory": root / "states",
        "screenshot_directory": root / "shots", "libretro_directory": root / "cores", "assets_directory": root / "assets",
        "core_assets_directory": root / "downloads", "cache_directory": root / "cache",
        "rgui_config_directory": root / "config", "input_remapping_directory": root / "remaps",
        "playlist_directory": root / "playlists", "runtime_log_directory": root / "logs", "log_dir": root / "logs",
        "thumbnails_directory": root / "thumbnails", "libretro_info_path": root / "info",
        "joypad_autoconfig_dir": root / "autoconfig", "core_options_path": root / "config/core-options.cfg",
        "global_core_options": "true", "content_history_size": "0", "history_list_enable": "false",
        "video_driver": a.video, "video_fullscreen": "false", "video_windowed_fullscreen": "false",
        "video_window_custom_size_enable": "true", "video_window_save_positions": "false",
        "video_windowed_position_width": "320", "video_windowed_position_height": "240",
        "menu_driver": "rgui", "menu_enable_widgets": "false", "video_font_enable": "false",
        "audio_driver": "null", "audio_enable": "false", "audio_mute_enable": "true", "audio_sync": "false",
        "input_driver": "cocoa", "input_joypad_driver": "null",      # (with "null" a mouse over its window stops RetroArch)
        "input_autodetect_enable": "false", "input_rumble_gain": "0", "camera_driver": "null", "location_driver": "null",
        "microphone_driver": "null", "pause_nonactive": "false", "notification_show_screenshot": "false",
        "network_on_demand_thumbnails": "false", "ui_companion_enable": "false",
        "netplay_ip_port": a.port + 20 if player and a.delay else a.port, "netplay_max_connections": "16", "netplay_public_announce": "false",
        "netplay_use_mitm_server": "false", "netplay_nat_traversal": "false", "netplay_check_frames": "0",
        "netplay_nickname": f"player{player}", "network_cmd_enable": "true", "network_cmd_port": a.port + 1 + player,
    }
    values.update(x.split("=", 1) for x in own(a.setting, player))
    (root / "retroarch.cfg").write_text("".join(f'{k} = "{v}"\n' for k, v in values.items()))
    return root


def start(player, a, turn):
    root = a.out / str(player)
    env = dict(os.environ, SDL_JOYSTICK_HIDAPI="0", SDL_JOYSTICK_MFI="0",
               SDL_GAMECONTROLLER_IGNORE_DEVICES_EXCEPT="0xffff/0xffff")
    return subprocess.Popen(
        [a.retroarch, "--config", root / "retroarch.cfg", "-L", a.core, "--verbose",
         "--log-file", root / f"logs/run{turn or ''}.log"] + (["-C", "127.0.0.1"] if player else ["-H"]) + [a.content],
        stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, stdin=subprocess.DEVNULL, env=env)


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("--retroarch", required=True)
    p.add_argument("--core", type=pathlib.Path, required=True)
    p.add_argument("--content", required=True)
    p.add_argument("--out", type=pathlib.Path, required=True)
    p.add_argument("--players", type=int, default=2)
    p.add_argument("--seconds", type=float, default=60)
    p.add_argument("--video", default="null")
    p.add_argument("--port", type=int, default=55435)
    p.add_argument("--option", action="append", default=[])
    p.add_argument("--setting", action="append", default=[], help="key=value of RetroArch's configuration, for all")
    p.add_argument("--switch", action="append", default=[])
    p.add_argument("--together", action="store_true", help="several of these runs at once, each with its own --port")
    p.add_argument("--at", action="append", default=[])
    p.add_argument("--delay", type=float, default=0)
    a = p.parse_args()
    if not a.together and subprocess.run(["pgrep", "-x", "RetroArch"], capture_output=True).returncode == 0:
        sys.exit("A RetroArch is open: nothing is started.")
    a.out = a.out.resolve()
    line = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    say = lambda n, text: line.sendto(text.encode(), ("127.0.0.1", a.port + 1 + n))
    if a.delay:
        relay(a.port + 20, a.port, a.delay / 1000)
    runs, turns = {}, {n: 0 for n in range(a.players)}
    began = time.time()
    try:
        for n in range(a.players):
            write(n, a)
            runs[n] = start(n, a, 0)
            time.sleep(1.5 if n == 0 else .3)
        todo = sorted((float(x.split(":", 2)[0]), int(x.split(":", 2)[1]), x.split(":", 2)[2]) for x in a.at)
        while time.time() - began < a.seconds and any(r.poll() is None for r in runs.values()):
            while todo and time.time() - began >= todo[0][0]:
                _, n, text = todo.pop(0)
                if text == "KILL":
                    runs[n].kill()
                    runs[n].wait()
                elif text == "START":
                    turns[n] += 1
                    write(n, a, turns[n])
                    runs[n] = start(n, a, turns[n])
                else:
                    say(n, text)
            time.sleep(.05)
    finally:
        for n, r in runs.items():
            if r.poll() is None:
                say(n, "QUIT")
                say(n, "QUIT")
        until = time.time() + 5
        for n, r in runs.items():
            try:
                code = r.wait(max(.1, until - time.time()))
            except subprocess.TimeoutExpired:
                r.kill()
                code = f"stopped ({r.wait()})"
            print(f"player {n}: ended {code}, {time.time() - began:.0f} s")


if __name__ == "__main__":
    main()

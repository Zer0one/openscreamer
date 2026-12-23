"""Verify the original Create Team and Load Team paths in separate ARM64 runs."""

import argparse
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import tempfile


def copy_content(source, target):
    # macOS cp -c requests a copy-on-write clone when the volume permits it.
    subprocess.run(["cp", "-c", source, target], check=True)
    return target


def check_menu(host, game, output, route, page):
    output.mkdir()
    env = {key: value for key, value in os.environ.items()
           if not key.startswith("S4X4_")}
    env.update(SDL_VIDEODRIVER="cocoa", SDL_AUDIODRIVER="dummy", HLE_FILETRACE="1",
               S4X4_CAPTURE_LIMIT="0", S4X4_INTRO_TEST_FRAMES="32",
               S4X4_CAPTURE_DIR=str(output), S4X4_MENU_INPUT=route,
               S4X4_CLOSE_AT_CHECKPOINT="1")
    with (output / "trace.log").open("w") as log:
        subprocess.run([host, game / "Screamer4x4_gl.exe", "trace"], cwd=game,
                       env=env, stdout=log, stderr=subprocess.STDOUT, timeout=45, check=True)
    trace = (output / "trace.log").read_text(errors="replace")
    if f"menu checkpoint page={page} " not in trace or not (output / "checkpoint.ppm").is_file():
        raise RuntimeError(f"Expected page {page} in {output}")
    if "[win32hle] ExitProcess(0)" not in trace:
        raise RuntimeError(f"Original window shutdown did not finish in {output}")
    return trace


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("host", "content", "output"):
        parser.add_argument(name, type=lambda value: Path(value).resolve())
    args = parser.parse_args()
    args.output.mkdir(parents=True, exist_ok=False)
    with tempfile.TemporaryDirectory(dir=args.output) as scratch:
        game = Path(scratch) / "game"
        shutil.copytree(args.content, game, copy_function=copy_content,
                        ignore=shutil.ignore_patterns("*.sav", "*.SAV", "Restart.Cfg"))
        save = game / "Saved" / "PLAYER TEAM.sav"
        restart = game / "Cfg" / "Restart.Cfg"
        if save.exists() or restart.exists():
            raise RuntimeError("Test copy contains pre-existing team or restart data")
        create_route = "320:173,320:150,500:438,320:173,320:40,500:438,320:259"
        check_menu(args.host, game, args.output / "create", create_route, 8)
        data = save.read_bytes()
        if not data:
            raise RuntimeError("The game wrote an empty team file")
        restart_size = restart.stat().st_size
        restart.unlink()  # Require explicit team selection on the second launch.
        trace = check_menu(args.host, game, args.output / "load",
                           "320:173,320:195,226:164,220:332", 2)
        after_click = trace.rsplit("menu mouse 220,332 ", 1)
        if len(after_click) != 2 or "-> Saved/PLAYER TEAM.sav ok" not in after_click[1]:
            raise RuntimeError("The original Load button did not open the created team")
        result = {"verified_team_reload": True, "team_bytes": len(data),
                  "team_sha256": hashlib.sha256(data).hexdigest(), "restart_bytes": restart_size,
                  "executable_sha256": hashlib.sha256((game / "Screamer4x4_gl.exe").read_bytes()).hexdigest(),
                  "create_page": 8, "reload_page": 2}
        (args.output / "result.json").write_text(json.dumps(result, indent=2) + "\n")
        print(json.dumps(result))


if __name__ == "__main__":
    main()

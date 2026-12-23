"""Measure a real CD track ending and restarting during original Rally gameplay."""
import json
from pathlib import Path
import tempfile
import wave

from capture_rally_attract_reference import arguments
from capture_rally_ranked_reference import SITES
from capture_rally_spring_reference import capture
from rally_f0_page_routes import decode, profiles, read


def main():
    args = arguments().parse_args()
    args.fresh_profile = False
    args.pro_track = None
    args.cycles = 'max'
    edition = {'STARTL': 'rally', 'STRT3FX': 'rally-3dfx'}.get(args.exe, args.exe)
    entry = int(read('cd-repeat')[edition]['entry'], 16)
    image = Path(profiles[edition]['image']).read_bytes()
    ops = list(decode.disasm(image[entry:entry + 125], entry))
    query, replay = [i.address for i in ops if i.mnemonic == 'call']
    clock_load = next(i for i in ops if i.op_str.startswith('eax, dword ptr'))
    drive_play = next(i.operands[0].imm for i in ops if i.address == replay)
    play_ops = list(decode.disasm(image[drive_play:entry], drive_play))
    packet_site, = [i.address for i in play_ops if i.mnemonic == 'call']
    status = next(i.address for i in ops if i.op_str == 'ax, 9')

    def observe(out, tmp, base, cmd, arm, wait, read_bytes, word, key, active):
        cmd('BREAK')
        clock = word(base + clock_load.address + clock_load.size - 4)
        def reg(name):
            return int(cmd('EXEC EV ' + name).strip().splitlines()[-1], 16)
        events = []
        last = None
        for _ in range(50):
            arm(query)
            wait([query], 75)
            tick = word(clock)
            arm(status)
            wait([status])
            busy = bool(reg('AX') & 0x200)
            events.append(dict(tick=tick, busy=busy))
            if last is not None:
                assert (tick - last) & 0xffffffff >= 40
            last = tick
            if not busy:
                arm(replay, query)
                hit = wait([replay, query])
                if hit == replay:
                    assert reg('EDX') and 2 <= reg('EAX') <= 10
                    events[-1]['restart'] = reg('EAX')
                    arm(packet_site)
                    wait([packet_site])
                    packet = reg('EDI')
                    events[-1]['start_sector'] = word(packet + 14)
                    events[-1]['sectors'] = word(packet + 18)
                    if any(e['busy'] for e in events):
                        arm(status)
                        wait([status])
                        events[-1]['busy_after_restart'] = bool(reg('AX') & 0x200)
                        assert events[-1]['busy_after_restart']
                        break
                else:
                    # At the next poll now; allow this iteration to finish.
                    arm(status)
                    wait([status])
        assert events[-1].get('restart') and any(e['busy'] for e in events), events
        (out / 'cd-repeat.json').write_text(json.dumps(events, indent=2) + '\n')
        print(args.exe, events, flush=True)

    with tempfile.TemporaryDirectory() as tmp:
        track = Path(tmp) / 'short.wav'
        with wave.open(str(track), 'wb') as audio:
            audio.setparams((2, 2, 44100, 0, 'NONE', 'not compressed'))
            audio.writeframes(b'\x00' * (44100 * 4 * 3))
        cue = Path(tmp) / 'rally.cue'
        lines = [f'FILE "{args.cd.resolve()}" BINARY', ' TRACK 01 MODE1/2048', ' INDEX 01 00:00:00']
        for number in range(2, 11):
            audio_file = Path(tmp) / f'track_{number:02}.wav'
            audio_file.hardlink_to(track)
            lines.extend([f'FILE "{audio_file}" WAVE', f' TRACK {number:02} AUDIO', ' INDEX 01 00:00:00'])
        cue.write_text('\n'.join(lines) + '\n')
        args.cd = cue
        demo, name, menu, active, _, _, reader = SITES[args.exe]
        capture(args, main_probe=observe, menu_sites=(demo, name, menu, active, reader + 0x52))


if __name__ == '__main__':
    main()

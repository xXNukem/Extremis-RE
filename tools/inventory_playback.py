#!/usr/bin/env python3
"""Build a test-only AppSession with deterministic SDL inputs, native levels and framebuffer readback.

Requires a macOS Release build (Unix Makefiles, CMAKE_EXPORT_COMPILE_COMMANDS=ON,
VORTEX_ENABLE_GPU=ON) and an original installation. Writes the driver and captures
below <build>/playback or the chosen output directory.
"""

import argparse
import csv
from itertools import groupby
import json
import os
from pathlib import Path
import shlex
import subprocess

ROOT = Path(__file__).resolve().parents[1]
PROFILES = [(960, 720), (1280, 720), (1260, 540), (960, 600), (1280, 720), (960, 720)]


def replace_once(source, old, new):
    if source.count(old) != 1:
        raise ValueError(f'Update playback hook for {old!r}')
    return source.replace(old, new)


def instrument(path):
    source = '#include "inventory_playback.h"\n' + path.read_text()
    if path.name == 'session_events.cpp':
        marker = '    const auto menu=showPortMenu('
        return replace_once(source, marker, '    playback::menu(window, canResume);\n' + marker)
    if path.name == 'session_death.cpp':
        source = replace_once(source, 'if(SDL_GetKeyboardFocus()==window)',
                              'if((SDL_GetWindowFlags(window) & SDL_WINDOW_HIDDEN) || SDL_GetKeyboardFocus()==window)')
        return replace_once(source, '        return presenter.drawFrame(death.pixels());', """
        if (!presenter.drawFrame(death.pixels())) return false;
        if (death.stage() == player::DeathPresentation::Stage::Wait) playback::gameOver(renderer);
        return true;""")
    if path.name == 'session_frame.cpp':
        marker = '        if (trial_ && trial_->capture)'
        return replace_once(source, marker,
                            '        playback::record(renderer, hudState, survival, items, data->level);\n' + marker)
    # This hidden window has no system keyboard focus. Only the test copy accepts
    # injected events in this state. Movement and enemy AI stay outside the scenario.
    hooks = [
        ('        const bool wasItemModal =', '''        events.activeEnemies = nullptr;
        if (!checkpoint && !terminalMenu && !(deathPresentation && deathPresentation->active()))
            playback::input(window, data->level, *camera, items, survival,
                            events.restartRequested, events.checkpoint);
        const bool wasItemModal ='''),
        ('const double elapsedSeconds = double(sessionTime.sample(SDL_GetTicks())) / 1000.0;',
         'constexpr double elapsedSeconds = 0.1;'),
        ('!debugPaused && SDL_GetKeyboardFocus() == window;', '!debugPaused;'),
        ('auto travel=items.takeTravel();', '''auto travel=items.takeTravel();
        if (playback::travel) travel = std::exchange(playback::travel, std::nullopt);'''),
        ('        if (!presentFrame(renderer,*view,hudState,activeEnemies,',
         '''        playback::simulation = simulationActive;
        if (!presentFrame(renderer,*view,hudState,activeEnemies,'''),
    ]
    for old, new in hooks:
        source = replace_once(source, old, new)
    return source


def compile_driver(build, output, source):
    directory = build / 'src/app'
    target = 'CMakeFiles/InExtremisPort.dir/'
    link = shlex.split((directory / target / 'link.txt').read_text())
    commands = json.loads((build / 'compile_commands.json').read_text())
    for name in ('main.cpp', 'session/app_session.cpp', 'session/session_frame.cpp',
                 'session/session_events.cpp', 'session/session_death.cpp'):
        entry = next(c for c in commands if Path(c['file']) == ROOT / 'src/app' / name)
        flags = shlex.split(entry['command'])
        flags = flags[:flags.index('-o')]
        original = source / 'src/app' / name
        if name == 'main.cpp':
            test = ROOT / 'tests/inventory_playback.cpp'
        else:
            test = output / ('instrumented_' + original.name)
            test.write_text(instrument(original))
        obj = output / (test.name + '.o')
        includes = ['-I' + str(d) for d in (source / 'include', original.parent, ROOT / 'tests')]
        if source != ROOT:
            includes.append('-DEXTREMIS_PLAYBACK_LEGACY_HUD')
        subprocess.run([flags[0], *includes, *flags[1:], '-c', test, '-o', obj],
                       cwd=entry['directory'], check=True)
        link[link.index(target + name + '.o')] = str(obj)
    driver = output / 'inventory_playback'
    link[link.index('-o') + 1] = str(driver)
    subprocess.run(link, cwd=directory, check=True)
    return driver


def keypad(action, label, letters):
    sequence = [f'{action} {label}-keypad']
    previous = 0
    for letter in letters + '!':
        key = 13 if letter == '!' else ord(letter) - ord('A') + int(letter >= 'G')
        if key // 7 != previous // 7:
            sequence.append('Up -' if key < previous else 'Down -')
        delta = key % 7 - previous % 7
        sequence.extend(['Left -' if delta < 0 else 'Right -'] * abs(delta))
        sequence.append(f'E {label}' if letter == '!' else 'E -')
        previous = key
    return '\n'.join(sequence)


def scenario(before, profile):
    # One event per ready frame. Film and transition frames are drained in the driver.
    steps = '''wait 00-start
I -
Down 01-reserve
I -
X 02-swapped
X 03-denied
L9 -
oxygen 04-full
E 05-exchange
'''
    if before:
        steps += '''Backspace -
L10 -
'''
    else:
        steps += '''cancel 06-cancel
E -
E -
click 07-taken
I -
Down 08-reserve
I -
E 09-partial
E 10-keep
Left 11-return
E 12-restored
L10 -
L9 -
oxygen 13-backtrack
Backspace -
L10 -
'''
    steps += '''Z 14-used
Z 15-rejected
I -
Down -
Down 16-injectors
I -
damage 17-damage
I -
Down -
Down -
E 18-use
E 19-healed
I -
injector 20-refill
E 21-refilled
'''
    if not before:
        steps += '''mine 22-mine
E 23-collected
E 24-deposit
wheel 25-selected
click 26-deposited
L9 -
L10 -
mine 27-backtrack
E 28-recovered
gun 29-gun
E 30-gun-taken
E 31-old-gun
cancel -
L11 -
cell 32-cell
E 33-replace
E 34-installed
E 35-old-cell
cancel -
eCard 35a-lift-card
E 35b-third
L13 -
cCard 35c-door-card
E 35d-choose
Down 35e-return-card
E 35f-swapped
cCard 35g-left-card
cancel -
'''
        if profile == 0:
            # Inject destinations only. Each resident level is loaded, updated
            # and presented by the ordinary session for one active interval.
            steps += ''.join(f'L{i} -\nwait -\n' for i in range(1, 31))
            steps += 'L13 -\ncCard 35h-sweep\ncancel -\ndeath -\n'
            steps = steps.replace('Backspace -\nL10 -', 'Backspace -\nEscape 13a-resumed\nL10 -')
        else:
            steps += 'continue -\n'
            steps = steps.replace('E 05-exchange\n', 'E 05-exchange\noutside -\n')
            steps = steps.replace('E 18-use\nE 19-healed', 'injectors 18-use\nrow2 19-healed')
            steps = steps.replace('E 35f-swapped', 'row2 35f-swapped')
        steps += '''wait 36-checkpoint
mine 37-pristine
cancel -
new -
wait 38-new
'''
    if profile >= 4:
        first_visits = [('oxygen', '04-full', 'HDGJAE'), ('injector', '20-refill', 'IBGJAF')]
        if not before:
            first_visits += [('cell', '32-cell', 'AFBJDH'), ('cCard', '35c-door-card', 'ABFEKI'),
                             ('mine', '37-pristine', 'IBGJAF')]
        for action, label, code in first_visits:
            steps = steps.replace(f'{action} {label}', keypad(action, label, code))
    return steps


def bomb_scenario(profile):
    inspect = 'I -\n' + 'Down -\n' * 3 + 'Down '
    steps = 'new -\nwait 00-new\n' + inspect + '01-absent\nE -\nI -\n'
    steps += 'zendor -\nwait 02-zendor\n' + inspect + '03-carried\n'
    steps += 'E 04-use\nDown 05-decline\nE 06-cancelled\nI 07-retained\n'
    steps += 'continue -\nwait 08-cartoon\nmine 09-locker\nE 10-taken\n'
    steps += 'L11 -\neCard -\nE 11-full\nL10 -\nwait 12-backtrack\n'
    steps += 'mine -\n' + 'Down -\n' * 7 + 'Left 13-deposit\nE 14-deposited\n'
    steps += 'L11 -\nL10 -\nmine 15-return\nE 16-recovered\n'
    steps += inspect + '17-bomb\nE -\ninvalid 18-rejected\nI 19-still-held\n'
    steps += 'mine -\ncancel -\n' + inspect + '20-ready\nE -\nE 21-placed\n'
    steps += inspect + '22-spent\nI -\nzendor -\nwait 23-continued\n'
    if profile == 0:
        steps += 'death -\nwait 24-after-death\n'
    return steps + 'new -\nwait 25-restarted\n'


def verify_bomb(directory, frames, captures, profile):
    previous = None
    for row in frames:
        # A transfer changes both sides on the same confirmation, before the closing animation.
        if row['level'] == '10':
            held, stored = int(row['mine']), int(row['mine_locker'])
            if (held, stored) not in ((-1, 0x6064), (100, 0xffff), (-1, 0xffff)):
                raise RuntimeError(f"Invalid DAM10 transaction in frame {row['frame']}")
            if previous and previous['level'] == '10' and previous['mine'] != row['mine']:
                if row['input'] != 'E' or (stored == 0xffff and held < 0 and row['capture'] != '21-placed'):
                    raise RuntimeError(f"Unexpected DAM10 change in frame {row['frame']}")
        previous = row
    for line in bomb_scenario(profile).splitlines():
        label = line.split()[1]
        if label == '-':
            continue
        row = captures[label]
        number = int(label[:2])
        inventory = number in (1, 3, 4, 5, 6, 17, 18, 20, 22)
        screen = 7 if inventory else 1 if number in (9, 13, 15) else -1
        if int(row['screen']) != screen or (inventory and row['selection'] != '4'):
            raise RuntimeError(f'{label}: unexpected screen or DAM10 selection')
        carried = 2 <= number <= 7 or 10 <= number <= 13 or 16 <= number <= 20 or number == 23
        level = 1 if number in (0, 1, 25) else 5 if 2 <= number <= 7 or number == 23 else (
            11 if number == 11 else 10)
        if (int(row['mine']) != (100 if carried else -1) or int(row['level']) != level or
                not (directory / (label + '.png')).is_file()):
            raise RuntimeError(f'{directory.name} {label}: unexpected level, bomb or missing capture')
        if level == 10:
            stored = 0x6064 if number in (8, 9, 14, 15, 24) else 0xffff
            if int(row['mine_locker']) != stored:
                raise RuntimeError(f'{label}: inventory and locker disagree')
        if 11 <= number <= 22 and (any(int(row[key]) < 0 for key in
                ('battery', 'reserve', 'card1', 'card2', 'card3')) or row['icons'] != '2'):
            raise RuntimeError(f'{label}: missing equipment')
    if not profile and not (directory / '35i-game-over.png').is_file():
        raise RuntimeError('Missing game over')
    print(f'{directory.name}: {len(frames)} gameplay frames, {len(captures)} checkpoints')


def verify(directory, before, profile, bomb=False):
    with (directory / 'trace.csv').open() as stream:
        frames = list(csv.DictReader(stream))
    captures = {r['capture']: r for r in frames if r['capture']}

    def expect(name, **values):
        for key, value in values.items():
            got = captures[name][key]
            if str(value) != got:
                raise RuntimeError(f'{directory.name} {name} {key} expected {value}, got {got}')

    for row in frames:
        if row['screen'] != '-1' and row['simulation'] != '0':
            raise RuntimeError('Active simulation during modal')
    if bomb:
        return verify_bomb(directory, frames, captures, profile)
    movies = [movie for movie, _ in groupby(row['movie'] for row in frames) if movie != '-1']
    if movies != ['1', '0', '0']:
        raise RuntimeError(f'Unexpected oxygen / injector movies: {movies}')
    for line in scenario(before, profile).splitlines():
        label = line.split()[1]
        if label != '-' and (label not in captures or not (directory / (label + '.png')).is_file()):
            raise RuntimeError(f'Failed to capture {label}')
    for label in captures:
        if label.endswith('-keypad'):
            expect(label, screen=0)
    expect('00-start', hp=900, active=72000, reserve=288000, slot1=100, slot2=100)
    expect('02-swapped-film', movie=1)
    expect('02-swapped', active=288000, reserve=72000)
    expect('03-denied', screen=-1, reserve=72000)
    expect('05-exchange', level=9, reserve=72000, oxygen_locker=0x1708, replacing=int(not before))
    expect('14-used-film', movie=0)
    expect('14-used', hp=1000, slot1=0, slot2=100)
    expect('15-rejected', hp=1000, slot1=0, slot2=100)
    expect('17-damage', hp=999)
    expect('19-healed-film', movie=0)
    expect('19-healed', hp=1000, slot1=0, slot2=0)
    expect('21-refilled', slot1=100, slot2=0, injector_locker=0x2000)
    if not before:
        if profile:
            prompt = captures['05-exchange']
            outside = frames[int(prompt['frame']) + 1]
            if outside['input'] != 'outside' or any(outside[key] != prompt[key] for key in prompt
                                                     if key not in ('frame', 'input', 'capture')):
                raise RuntimeError('Off-target click changed the prompt or inventory')
        expect('06-cancel', screen=-1, active=288000, reserve=72000, oxygen_locker=0x1708)
        expect('07-taken', screen=-1, active=288000, reserve=288000, oxygen_locker=0x11c2)
        expect('09-partial', active=288000, reserve=288000, oxygen_locker=0x11c2)
        expect('10-keep', selection=1)
        expect('11-return', selection=0)
        expect('12-restored', screen=-1, active=288000, reserve=72000, oxygen_locker=0x1708)
        expect('13-backtrack', level=9, active=288000, reserve=72000, oxygen_locker=0x1708)
        expect('23-collected', mine=100, mine_locker=0xffff)
        expect('26-deposited', reserve=-1, mine_locker=0x11c2)
        expect('27-backtrack', level=10, reserve=-1, mine_locker=0x11c2)
        expect('28-recovered', reserve=72000, mine_locker=0xffff)
        expect('30-gun-taken', weapon=3, ammo=500, gun_locker=0x315e)
        expect('34-installed', battery=144000, cell_locker=315)
        expect('35b-third', card1=4, card2=0x1003, card3=5, e_locker=0xffff)
        expect('35e-return-card', selection=1, screen=3)
        expect('35g-left-card', card1=4, card2=0x1004, card3=5, c_locker=0x4003)
        if profile == 0:
            expect('13a-resumed', screen=-1, reserve=72000, oxygen_locker=0x1708)
            if ('Playback: reached GAME OVER' not in (directory / 'app.log').read_text() or
                    not (directory / '35i-game-over.png').is_file()):
                raise RuntimeError('Missing GAME OVER before CARTOON0 reload')
            visits = [row for row in frames if row['input'] == 'wait']
            levels = [int(row['level']) for row in visits[1:31]]
            if levels != list(range(1, 31)):
                raise RuntimeError(f'Incomplete travel: {levels}')
            expect('35h-sweep', card2=0x1004, c_locker=0x4003, slot1=100, slot2=0, mine=100, ammo=500,
                   reserve=72000, battery=144000, active=288000 - 29 * 16)
        expect('36-checkpoint', level=10, hp=900, active=72000, reserve=288000, slot1=100, slot2=100,
               mine=-1, mine_locker=0x6064, injector_locker=0x2064, gun_locker=0x31f4)
        expect('38-new', level=1, hp=1000, active=288000, reserve=-1, battery=-1, slot1=-1, slot2=-1)
    total = len(captures) + int(not before and profile == 0)
    print(f'{directory.name}: {len(frames)} gameplay frames, {total} captures')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('build', type=Path)
    parser.add_argument('lab', type=Path)
    parser.add_argument('--before', type=Path, help='reference sources matching a build predating the DAM10 HUD')
    parser.add_argument('--output', type=Path, help='separate output directory for a reference run')
    parser.add_argument('--bomb', action='store_true', help='Run the DAM10 scenarios in 36 display profiles')
    parser.add_argument('--profile', type=int)
    parser.add_argument('--backend', choices=['cpu', 'gpu'])
    args = parser.parse_args()
    build = args.build.resolve()
    profiles = PROFILES[:4] * 9 if args.bomb else PROFILES
    if args.profile is not None and args.profile not in range(len(profiles)):
        parser.error('Invalid profile')
    output = args.output.resolve() if args.output else build / ('bomb-playback' if args.bomb else 'playback')
    output.mkdir(exist_ok=True)
    source = args.before.resolve() if args.before else ROOT
    driver = compile_driver(build, output, source)
    for profile, (width, height) in enumerate(profiles):
        if args.profile is not None and profile != args.profile:
            continue
        for backend in ('cpu', 'gpu'):
            if args.backend and backend != args.backend:
                continue
            directory = output / f'{backend}-{profile}'
            directory.mkdir(exist_ok=True)
            env = dict(os.environ, EXTREMIS_RENDER_BACKEND=backend, SDL_AUDIO_DRIVER='dummy')
            log = directory / 'app.log'
            with log.open('w') as stream:
                command = [driver, args.lab.resolve(), str(profile), str(width), str(height)]
                if args.bomb:
                    command.append('--bomb')
                steps = bomb_scenario(profile) if args.bomb else scenario(bool(args.before), profile)
                subprocess.run(command, input=steps, text=True, cwd=directory, env=env,
                               stdout=stream, stderr=subprocess.STDOUT, timeout=100, check=True)
            if ('API=Metal' if backend == 'gpu' else 'API=CPU') not in log.read_text():
                raise RuntimeError('Unexpected renderer, see ' + str(log))
            verify(directory, bool(args.before), profile, args.bomb)
        if not args.backend:
            cpu = (output / f'cpu-{profile}/trace.csv').read_bytes()
            gpu = (output / f'gpu-{profile}/trace.csv').read_bytes()
            if cpu != gpu:
                raise RuntimeError(f'CPU and Metal gameplay traces differ for profile {profile}')


if __name__ == '__main__':
    main()

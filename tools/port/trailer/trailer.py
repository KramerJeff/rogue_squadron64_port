import argparse
import hashlib
import shutil
import sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

import check
import record
import shots
import takes
from shots import FPS, Mistake

HERE = Path(__file__).resolve().parent
LISTS = HERE / 'trailers'
FILTERS = 'blackdetect=d=0.25:pic_th=0.985:pix_th=0.05,freezedetect=n=-55dB:d=0.6'


def read_list(name):
    path = LISTS / f'{name}.txt'
    if not path.exists():
        raise Mistake(f'there is no trailer "{name}"; there are: {", ".join(sorted(p.stem for p in LISTS.glob("*.txt")))}')
    return shots.parse(path.read_text(encoding='utf-8'))


def read_flight(name):
    path = record.FLIGHTS / f'{name}.txt'
    if name and not path.exists():
        raise Mistake(f'there is no flight "{name}"; fly one with: trailer fly "{name}" --level <level>')
    return path.read_text() if name else ''


def draw_art(shot, folder, shared):
    import captions
    art = dict(shared)

    def make(kind, draw, *words):
        path = folder / f'{hashlib.sha256(repr((kind, words)).encode()).hexdigest()[:16]}_{kind}.png'
        draw(path, *words)
        art[kind] = path

    def both(words):
        return (*words, '')[:2]

    if shot.card:
        make('card', captions.card, *both(shot.card), shot.card[2:], tuple(shot.notes))
    elif shot.compare == 'side by side':
        make('sides', captions.side_by_side, shot.name, *(shot.labels or ('OLD', 'NEW')))
    elif shot.bottom:
        make('device', captions.device)
        if shot.caption:
            make('beside', captions.two_screens, *both(shot.caption))
    else:
        if shot.labels:
            for kind, word, colour, right in (('label_old', shot.labels[0], captions.GREY, False),
                                              ('label_new', shot.labels[1], captions.WHITE, True)):
                make(kind, captions.label, word, colour, right)
        if shot.before:
            make('before', captions.before, shot.before)
        if shot.place:
            make('place', captions.place, shot.place)
        if shot.title:
            make('title', captions.title, *both(shot.title))
        if shot.caption:
            make('caption', captions.caption, *both(shot.caption))
    return art


def go_on_captions(found):
    for before, shot in zip(found, found[1:]):
        if shot.caption_goes_on:
            shot.caption = before.caption


def build_segments(trailer, frames, files, studio, folder):
    import captions
    import edit
    shared = {'line': folder / 'line.png', 'shade': folder / 'shade.png'}
    captions.line(shared['line'])
    captions.shade(shared['shade'])
    jobs = []
    for i, (shot, count) in enumerate(zip(trailer.shots, frames)):
        goes_on = i + 1 < len(trailer.shots) and trailer.shots[i + 1].caption_goes_on
        art = {k: p.name for k, p in draw_art(shot, folder, shared).items()}
        near = {k: record.os.path.relpath(p, folder) for k, p in files[i].items()}
        out = f'{i:02d}.mp4'
        command = edit.segment(shot, count, near, art, goes_on, i == 0, [*studio.encoder, '14'], out)
        jobs.append((shot.id, [record.tool('ffmpeg'), '-loglevel', 'error', '-nostdin', '-y', *command]))

    def run(job):
        done = record.quiet(job[1], cwd=folder)
        if done.returncode:
            raise Mistake(f'"{job[0]}" could not be edited:\n{done.stderr[-1500:]}')

    with ThreadPoolExecutor(4) as pool:
        list(pool.map(run, jobs))
    (folder / 'list.txt').write_text(''.join(f"file '{i:02d}.mp4'\n" for i in range(len(jobs))))


def find_music(trailer, studio):
    if trailer.music == 'none':
        return None
    path = studio.record_music() if trailer.music == 'main theme' else record.ROOT / trailer.music
    if not path.exists():
        raise Mistake(f'there is no music file {trailer.music}')
    return path


def build_sound(trailer, frames, files, path, folder):
    import sound
    music = None
    seconds = sum(frames) / FPS
    if path:
        samples, rate = sound.read(path)
        start = sound.first_sound(samples, rate) + trailer.music_start
        if start + seconds > len(samples) / rate + 0.5:
            raise Mistake(f'the music is too short: it has {len(samples) / rate - start:.0f} s after its start, '
                          f'and the trailer is {seconds:.0f} s')
        music = sound.cut(samples, rate, start, seconds)
    clips = []
    at = 0
    for shot, count, found in zip(trailer.shots, frames, files):
        if 'sound' in found:
            samples, rate = sound.read(found['sound'].with_name('sound.wav'))
            first = int(found['sound'].with_name('take.log').read_text().split('\n', 1)[0].split()[3])
            clips.append((at / FPS, sound.cut(samples, rate, first / 4 / rate, count / FPS + takes.SOUND_TAIL)))
        at += count
    sound.write(folder / 'mix.wav', sound.mix(seconds, music, clips, trailer.music_volume, trailer.sound_volume))


def join(name, studio, folder):
    ffmpeg = record.tool('ffmpeg')
    best = ['-c:v', 'h264_nvenc', '-preset', 'p7', '-rc', 'vbr', '-cq', '23', '-b:v', '0', '-maxrate', '28M',
            '-bufsize', '60M'] if 'h264_nvenc' in studio.encoder else ['-c:v', 'libx264', '-preset', 'medium', '-crf', '19']
    full, small = f'{name}.mp4', f'{name}_720p.mp4'
    heard = record.quiet([ffmpeg, '-nostdin', '-hide_banner', '-nostats', '-i', 'mix.wav', '-af', 'ebur128=framelog=quiet',
                          '-f', 'null', '-'], cwd=folder).stderr
    for command in (
        ['-f', 'concat', '-i', 'list.txt', '-i', 'mix.wav', '-map', '0:v', '-map', '1:a', *best, '-pix_fmt', 'yuv420p',
         '-af', check.level(heard), '-ar', '48000', '-c:a', 'aac', '-b:a', '256k', '-movflags', '+faststart', full],
        ['-i', full, '-vf', 'scale=1280:720:flags=lanczos', '-c:v', 'libx264', '-preset', 'medium', '-b:v', '3400k',
         '-maxrate', '5M', '-bufsize', '10M', '-pix_fmt', 'yuv420p', '-c:a', 'aac', '-b:a', '160k', '-movflags', '+faststart', small],
    ):
        done = record.quiet([ffmpeg, '-loglevel', 'error', '-nostdin', '-y', *command], cwd=folder)
        if done.returncode:
            raise Mistake(f'the video could not be joined:\n{done.stderr[-1500:]}')
    return folder / full, folder / small


def look_over(trailer, frames, folder, full):
    import captions
    ffmpeg = record.tool('ffmpeg')
    seen = record.quiet([ffmpeg, '-nostdin', '-hide_banner', '-nostats', '-i', full.name, '-vf', FILTERS, '-af',
                         'ebur128=peak=true:framelog=quiet', '-f', 'null', '-'], cwd=folder).stderr
    hours, minutes, seconds = check.re.search(r'Duration: (\d+):(\d+):([\d.]+)', seen).groups()
    length = int(hours) * 3600 + int(minutes) * 60 + float(seconds)
    found = check.problems(seen, trailer.shots, frames, FPS, length)
    stills = []
    for i, (shot, count) in enumerate(zip(trailer.shots, frames)):
        for part in ((0.2, 0.8) if shot.compare and shot.compare != 'side by side' else (0.6,)):
            still = f'still_{len(stills):02d}.png'
            record.quiet([ffmpeg, '-loglevel', 'error', '-nostdin', '-y', '-ss', f'{count / FPS * part:.3f}', '-i',
                          f'{i:02d}.mp4', '-frames:v', '1', still], cwd=folder)
            if not (folder / still).exists():
                raise Mistake(f'"{shot.id}" has no picture')
            stills.append((folder / still, shot.id))
    captions.sheet(folder / 'stills.jpg', stills)
    return found, length


def find_pack(given):
    if given:
        path = Path(given).resolve()
        if not path.exists():
            raise Mistake(f'there is no HD pack {given}')
        return path
    usual = record.WORK / 'hd_pack.zip'
    return usual if usual.exists() else None


def make(options):
    trailer = read_list(options.name)
    frames = shots.frame_counts(trailer.shots)
    print(f'{options.name}: {len(trailer.shots)} shots, {sum(frames) / FPS:.1f} s', flush=True)
    go_on_captions(trailer.shots)
    plans = [takes.for_shot(shot, count, read_flight(shot.flight)) for shot, count in zip(trailer.shots, frames)]
    if options.check:
        return 0
    studio = open_studio(options)
    with ThreadPoolExecutor(1) as beside:
        music = beside.submit(find_music, trailer, studio)
        studio.record_all([(f'{shot.id} ({side})', take) for shot, plan in zip(trailer.shots, plans)
                           for side, take in plan.items()])
        music = music.result()
    files = [{side: studio.folder(take) / 'video.mp4' for side, take in plan.items()} for plan in plans]
    for found in files:
        found['bottom'] = found['new'].with_name('bottom.mp4')
    folder = record.WORK / options.name
    if folder.exists():
        shutil.rmtree(folder)
    folder.mkdir(parents=True)
    print('editing', flush=True)
    build_segments(trailer, frames, files, studio, folder)
    build_sound(trailer, frames, files, music, folder)
    full, small = join(options.name, studio, folder)
    found, length = look_over(trailer, frames, folder, full)
    print(f'{full}  ({length:.1f} s, {full.stat().st_size / 1e6:.0f} MB)')
    print(f'{small}  ({small.stat().st_size / 1e6:.0f} MB)')
    print(f'{folder / "stills.jpg"}  (look these over)')
    for problem in found:
        print(f'PROBLEM: {problem}')
    print('checks: ' + ('failed' if found else 'passed'))
    return 1 if found else 0


def open_studio(options):
    game = Path(options.game).resolve() if options.game else record.WINDOWS / 'rs64.exe'
    if not options.game and not options.no_build:
        if not (record.WINDOWS / 'build.ninja').exists():
            raise Mistake('build/windows is not set up; see "Windows build" in docs/port/building.md')
        print('building the game', flush=True)
        record.build(record.WINDOWS)
    if not game.exists():
        raise Mistake(f'there is no game at {game}')
    rom = record.ROOT / 'rogue_squadron.z64'
    if not rom.exists():
        raise Mistake('there is no rogue_squadron.z64 in the top folder')
    return record.Studio(game, find_pack(options.hd_pack), rom, options.at_once)


def fly(options):
    level = shots.LEVELS[shots.one_of(options.level, shots.LEVELS, 'level')]
    craft = shots.SHIPS[shots.one_of(options.ship, shots.SHIPS, 'ship')][0]
    path = record.FLIGHTS / f'{options.name}.txt'
    if path.exists() and not options.again:
        raise Mistake(f'there is a flight "{options.name}" already; add --again to fly it over')
    studio = open_studio(options)
    folder = record.WORK / 'fly'
    (folder / 'save').mkdir(parents=True, exist_ok=True)
    settings = takes.settings_for(shots.Look())
    if not studio.pack:
        settings['hd_textures'] = 'off'
    (folder / 'save' / 'settings.ini').write_text(''.join(f'{k}={v}\n' for k, v in settings.items()))
    command = [studio.game, '--rom', record.os.path.relpath(studio.rom, folder), '--save-dir', 'save', '--window', '--one-screen', '--mission',
               level, '--craft', craft, '--save-input', 'flight.txt']
    if craft == takes.NABOO:
        command += takes.CHEATS
    if studio.pack:
        command += ['--hd-pack', record.os.path.relpath(studio.pack, folder)]
    print('fly, then close the window to keep the flight', flush=True)
    (folder / 'flight.txt').unlink(missing_ok=True)
    record.quiet(command, cwd=folder)
    flown = folder / 'flight.txt'
    if not flown.exists() or len(flown.read_text().splitlines()) < 2:
        raise Mistake('nothing was flown, so nothing was kept')
    seconds = sum(int(row.split()[-1]) for row in flown.read_text().splitlines()[1:]) / FPS
    path.parent.mkdir(exist_ok=True)
    shutil.copy(flown, path)
    print(f'kept {seconds:.0f} s in {path}')
    print(f'use it with: level: {options.level} / ship: {options.ship} / flight: {options.name} / skip: <seconds in>')
    return 0


def new(options):
    path = LISTS / f'{options.name}.txt'
    if path.exists():
        raise Mistake(f'there is a trailer "{options.name}" already')
    shutil.copy(LISTS / f'{options.start}.txt', path)
    print(f'edit {path}, then: trailer make {options.name}')
    return 0


def main():
    top = argparse.ArgumentParser(prog='trailer')
    commands = top.add_subparsers(required=True)
    game = argparse.ArgumentParser(add_help=False)
    game.add_argument('--game', help='a built game to use instead of build/windows/rs64.exe')
    game.add_argument('--hd-pack', help='the HD texture pack (default build/trailers/hd_pack.zip)')
    game.add_argument('--no-build', action='store_true', help='use the game as it was last built')
    game.add_argument('--at-once', type=int, default=record.AT_ONCE, help='how many recordings run together')
    one = commands.add_parser('make', parents=[game], help='record, edit and check a trailer')
    one.add_argument('name')
    one.add_argument('--check', action='store_true', help='only check the shot list')
    one.set_defaults(run=make)
    one = commands.add_parser('fly', parents=[game], help='fly a level yourself and keep the flight')
    one.add_argument('name')
    one.add_argument('--level', required=True)
    one.add_argument('--ship', default='X-wing')
    one.add_argument('--again', action='store_true', help='replace a flight that is there')
    one.set_defaults(run=fly)
    one = commands.add_parser('new', help='start a trailer from another one')
    one.add_argument('name')
    one.add_argument('--start', default='patch')
    one.set_defaults(run=new)
    options = top.parse_args()
    try:
        return options.run(options)
    except Mistake as mistake:
        print(f'trailer: {mistake}', file=sys.stderr)
        return 2


if __name__ == '__main__':
    sys.exit(main())

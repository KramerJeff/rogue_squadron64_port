import hashlib
import os
import shutil
import subprocess
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

import takes
from shots import Mistake

ROOT = Path(__file__).resolve().parents[3]
WORK = ROOT / 'build' / 'trailers'
FLIGHTS = Path(__file__).resolve().parent / 'flights'
WINDOWS = ROOT / 'build' / 'windows'
OLD_GAMES = Path.home() / 'rs64_work' / 'old_games'
RAW = '-loglevel error -y -f rawvideo -pix_fmt rgba -s {size} -r 60 -i -'
LONGEST = 500
SLOW = 4
AT_ONCE = 4


def tool(name):
    found = shutil.which(name) or shutil.which(name + '.exe')
    if not found:
        raise Mistake(f'{name} is not installed')
    return found


def digest(path):
    with open(path, 'rb') as f:
        return hashlib.file_digest(f, 'sha256').hexdigest()


def quiet(command, **options):
    return subprocess.run([str(c) for c in command], stdin=subprocess.DEVNULL, capture_output=True, text=True,
                          errors='replace', **options)


def encoder():
    fast = ['-c:v', 'h264_nvenc', '-preset', 'p5', '-rc', 'constqp', '-qp']
    works = quiet([tool('ffmpeg'), '-loglevel', 'error', '-f', 'lavfi', '-i', 'color=black:s=640x360:d=0.1', *fast, '17',
                   '-f', 'null', '-'])
    return fast if works.returncode == 0 else ['-c:v', 'libx264', '-preset', 'veryfast', '-crf']


def build(folder):
    done = quiet(['cmake', '--build', folder, '--target', 'rs64'])
    if done.returncode:
        raise Mistake('the game did not build:\n' + done.stdout[-2500:])


def windows_git():
    return tool('git.exe') if shutil.which('git.exe') else tool('git')


def old_game(version):
    found = quiet([windows_git(), 'rev-parse', '--verify', f'{version}^{{commit}}'], cwd=ROOT)
    if found.returncode:
        raise Mistake(f'there is no version "{version}" in git')
    commit = found.stdout.strip()
    folder = OLD_GAMES / commit
    game = WINDOWS.parent / 'trailers' / 'old_games' / commit / 'rs64.exe'
    if game.exists():
        return game
    print(f'building the game at {version} ({commit[:8]})', flush=True)
    folder.mkdir(parents=True, exist_ok=True)
    pack = WORK / 'old_source.tar'
    if quiet([windows_git(), 'archive', '-o', os.path.relpath(pack, ROOT), commit, 'port', 'src', 'include', 'tools', 'docs',
              'symbol_files'], cwd=ROOT).returncode:
        raise Mistake(f'could not read the files of version "{version}"')
    subprocess.run(['tar', '-xf', pack, '-C', folder], check=True)
    pack.unlink()
    if not (folder / 'port' / 'src' / 'debug' / 'film.c').exists():
        raise Mistake(f'version "{version}" is older than the trailer tool, so it cannot be filmed')
    shutil.copytree(ROOT / 'ultralib', folder / 'ultralib', dirs_exist_ok=True, ignore=shutil.ignore_patterns('.git'))
    (folder / 'build').mkdir(exist_ok=True)
    if not (folder / 'build' / 'sdl2').exists():
        (folder / 'build' / 'sdl2').symlink_to(ROOT / 'build' / 'sdl2')
    made = quiet(['cmake', '-S', folder / 'port', '-B', folder / 'build' / 'windows', '-G', 'Ninja',
                  f'-DCMAKE_TOOLCHAIN_FILE={folder}/port/cmake/windows.toolchain.cmake', f'-DRS64_ANGLE_DIR={WINDOWS}'])
    if made.returncode:
        raise Mistake('the old game did not configure:\n' + made.stderr[-2500:])
    build(folder / 'build' / 'windows')
    game.parent.mkdir(parents=True, exist_ok=True)
    for name in ('libEGL.dll', 'libGLESv2.dll', 'rs64.exe'):
        shutil.copy(folder / 'build' / 'windows' / name, game.parent / name)
    return game


class Stalled(Mistake):
    pass


class Studio:
    def __init__(self, game, pack, rom, at_once=AT_ONCE):
        self.game, self.pack, self.rom, self.at_once = game, pack, rom, at_once
        self.encoder = encoder()
        self.games = {}
        self.packed = f'{pack.stat().st_size} {pack.stat().st_mtime_ns}' if pack else ''

    def game_for(self, version):
        if version not in self.games:
            path = old_game(version) if version else self.game
            self.games[version] = (path, digest(path))
        return self.games[version]

    def folder(self, take):
        name = self.game_for(take.look.version)[1] + (self.packed if take.settings['hd_textures'] == 'on' else '')
        return WORK / 'takes' / takes.key(take, name)

    def ready(self, take):
        done = self.folder(take) / 'frames.txt'
        return done.exists() and int(done.read_text()) >= take.frames

    def command(self, take, folder):
        def near(path):
            return os.path.relpath(path, folder)

        command = [self.game_for(take.look.version)[0], '--rom', near(self.rom), '--save-dir', 'save', '--film', 'film.txt',
                   '--render-size', '{}x{}'.format(*take.size), '--screenshot', 'unused.png', '--timeout', LONGEST,
                   *take.args]
        if take.look.base == 'n64' and not take.bottom and not take.moves:
            command.append('--one-screen')
        else:
            command += ['--screenshot-bottom', 'unused_bottom.png']
        if take.settings['hd_textures'] == 'on':
            command += ['--hd-pack', near(self.pack)]
        if take.flight:
            command += ['--input', 'flight.txt']
        if take.sound:
            command += ['--audio-dump', 'sound.wav']
        return [str(c) for c in command]

    def record(self, take, name, slow=SLOW):
        folder = self.folder(take)
        if folder.exists():
            shutil.rmtree(folder)
        (folder / 'save').mkdir(parents=True)
        (folder / 'save' / 'settings.ini').write_text(takes.settings_file(take))
        if take.flight:
            (folder / 'flight.txt').write_text(take.flight)
        small = take.size[1] < 400 and not take.sound
        coded = ' '.join([*self.encoder, '8' if small else '17', '-pix_fmt', 'yuv420p'])
        program = 'ffmpeg'
        video = f'{program} {RAW} -vf vflip {coded} video.mp4'
        bottom = f'{program} {RAW} {coded} bottom.mp4'
        (folder / 'film.txt').write_text(takes.film_file(take, video, bottom, 1 if take.sound else slow))
        done = quiet(self.command(take, folder), cwd=folder, timeout=LONGEST + 30)
        (folder / 'game.log').write_text(done.stdout + done.stderr)
        if done.returncode or f'film: {take.frames} frames' not in done.stdout:
            raise Mistake(f'{name}: the game stopped with {done.returncode}; see {folder / "game.log"}')
        rows = [tuple(map(int, row.split())) for row in (folder / 'take.log').read_text().splitlines()]
        if not take.sound and not takes.steady(rows, take.each):
            raise Stalled(f'{name}: the recording skipped frames twice; close other programs or add --at-once 1')
        (folder / 'frames.txt').write_text(str(take.frames))
        print(f'  recorded {name}', flush=True)

    def record_all(self, wanted):
        jobs = {}
        for name, take in wanted:
            if take.settings['hd_textures'] == 'on' and not self.pack:
                raise Mistake('no HD texture pack; give one with --hd-pack, or add "new: hd textures off"')
            folder = self.folder(take)
            if not self.ready(take) and (folder not in jobs or jobs[folder][1].frames < take.frames):
                jobs[folder] = (name, take)
        print(f'{len(jobs)} of {len(wanted)} recordings to make', flush=True)
        with ThreadPoolExecutor(self.at_once) as pool:
            running = [(name, take, pool.submit(self.record, take, name)) for name, take in jobs.values()]
        for name, take, job in running:
            try:
                job.result()
            except Stalled:
                print(f'  {name} skipped frames; recording it again, slower', flush=True)
                self.record(take, name, 3 * SLOW)

    def record_music(self):
        name = self.game_for('')[1][:16]
        path = WORK / 'music' / name / 'theme.wav'
        if path.exists():
            return path
        print('  recording the main theme', flush=True)
        path.parent.mkdir(parents=True, exist_ok=True)
        (path.parent / 'save').mkdir(exist_ok=True)
        done = quiet([self.game, '--rom', os.path.relpath(self.rom, path.parent), '--save-dir', 'save', '--no-settings',
                      '--screen', 'crawl', '--headless', '--audio-dump', 'part.wav', '--exit-at', 'screen_shown+95', '--timeout',
                      '200'], cwd=path.parent)
        if done.returncode or not (path.parent / 'part.wav').exists():
            raise Mistake(f'the theme was not recorded (exit {done.returncode}):\n{done.stderr[-800:]}')
        return (path.parent / 'part.wav').rename(path)

import hashlib
import json
from dataclasses import dataclass, field

from shots import FPS, GAME_FPS

CHEATS = ('--cheat', 'HALIFAX?', '--cheat', '!YNGWIE!')
NABOO = 8
LOOKS = {
    'remaster': {
        'resolution': 'full', 'anti_aliasing': '4x', 'supersampling': 'on', 'widescreen': '16:9', 'frame_rate': '60',
        'draw_distance': 'max', 'ship_detail': 'high', 'hd_textures': 'on', 'frame_times': 'off',
        'performance_log': 'off', 'menu_art': 'wide', 'texture_filter': 'sharp', 'medal_page': 'on',
        'bottom_logo': 'off', 'look': 'custom', 'look_glow': 'soft', 'look_hdr': 'on', 'look_grading': 'on',
        'look_fog': 'on', 'look_water': 'real', 'look_shine': 'medium', 'look_sun': 'all', 'look_sky': 'real',
        'look_land': 'detail', 'look_buildings': 'on', 'look_ships': 'on',
    },
    'n64': {
        'resolution': 'n64', 'anti_aliasing': 'off', 'supersampling': 'off', 'widescreen': 'off', 'frame_rate': '60',
        'draw_distance': 'n64', 'hd_textures': 'off', 'texture_filter': 'n64', 'look': 'n64', 'medal_page': 'on',
        'bottom_logo': 'off',
    },
}
FULL = (1920, 1080)
N64_WIDE = (426, 240)
N64 = (320, 240)
QUICK = (640, 360)
SOUND_TAIL = 0.35
SETTLED = 10
WINDOW = 15


@dataclass
class Take:
    look: object
    settings: dict
    args: tuple
    film: tuple
    size: tuple
    frames: int
    flight: str = ''
    bottom: bool = False
    sound: bool = False
    each: bool = True

    @property
    def moves(self):
        return any(line.startswith('camera') for line in self.film)


def settings_for(look):
    found = dict(LOOKS[look.base])
    if look.base == 'n64' and any(k.startswith('look_') for k in look.settings):
        found['look'] = 'custom'
    found.update(look.settings)
    return found


def picture_size(settings):
    if settings['resolution'] == 'full':
        return FULL
    return N64 if settings['widescreen'] == 'off' else N64_WIDE


def game_args(shot):
    if shot.demo >= 0:
        return ('--demo', str(shot.demo))
    args = ['--mission', str(shot.level), '--craft', str(shot.craft), '--fixed-step']
    if shot.cutscene:
        args.append('--cutscene')
    if shot.craft == NABOO:
        args += CHEATS
    return tuple(args)


def film_lines(shot, frames):
    if shot.cutscene:
        return (f'start milestone level_cutscene {shot.skip:g}', *(f'switch {round(at * FPS)}' for at in shot.switches))
    lines = [f'start mission {1 + round(shot.skip * GAME_FPS)}']
    if shot.camera:
        c = shot.camera
        lines.append(f'camera {c.kind}{c.target} {c.distance:g} {c.turn[0]:g} {c.turn[1]:g} '
                     f'{c.tilt[0]:g} {c.tilt[1]:g} {frames} {c.lift:g}')
        framing = (c.end_distance, *c.roll, *c.across, *c.above, c.bank, c.loose, c.ahead)
        if c.first or framing != (c.distance, *[0] * 9):
            lines.append(f'framing {" ".join(f"{v:g}" for v in framing)} {c.first or "-"}')
    lines += [f'switch {round(at * FPS)}' for at in shot.switches]
    return tuple(lines)


def take(shot, look, frames, flight, sound=False):
    settings = settings_for(look)
    if sound:
        frames += round(SOUND_TAIL * FPS)
        settings = {**settings, 'resolution': 'n64', 'supersampling': 'off', 'anti_aliasing': 'off', 'hd_textures': 'off'}
    return Take(look, settings, game_args(shot), film_lines(shot, frames), QUICK if sound else picture_size(settings),
                frames, flight, shot.bottom and not sound, sound,
                not shot.cutscene and shot.demo < 0 and settings['frame_rate'] == '60')


def for_shot(shot, frames, flight=''):
    found = {'new': take(shot, shot.new, frames, flight)}
    if shot.compare:
        found['old'] = take(shot, shot.old, frames, flight)
    if shot.sound and shot.compare != 'side by side':
        found['sound'] = take(shot, shot.new, frames, flight, sound=True)
    return found


def key(take, game):
    what = [game, take.settings, take.args, take.film, take.size, take.flight, take.bottom, take.sound,
            take.frames if take.moves else 0, take.look.base]
    return hashlib.sha256(json.dumps(what, sort_keys=True).encode()).hexdigest()[:16]


def film_file(take, video, bottom, slow):
    lines = [f'video {video}', 'log take.log', f'frames {take.frames}', 'fast 16', f'slow {slow}', *take.film, 'quiet']
    if take.bottom:
        lines.append(f'bottom {bottom}')
    if take.each:
        lines.append('each')
    return '\n'.join(lines) + '\n'


def settings_file(take):
    return ''.join(f'{k}={v}\n' for k, v in take.settings.items())


def steady(rows, each):
    ticks = [row[0] for row in rows]
    if ticks != sorted(ticks) or not ticks:
        return False
    if not each or len(rows) <= SETTLED:
        return max((b - a for a, b in zip(ticks, ticks[1:])), default=0) <= 4
    behind = [row[2] - i for i, row in enumerate(rows)][SETTLED:]
    windows = [min(behind[i:i + WINDOW]) for i in range(0, max(1, len(behind) - WINDOW + 1), WINDOW)]
    windows.append(min(behind[-WINDOW:], default=0))
    return max(windows) <= windows[0]

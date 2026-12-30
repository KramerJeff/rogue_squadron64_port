import re
from dataclasses import dataclass, field

FPS = 60
GAME_FPS = 30
LEVELS = {
    'mos eisley': 0, 'barkhesh': 1, 'nonnah': 2, 'corellia': 3, 'gerrard v': 4, 'jade moon': 5, 'construction yards': 6,
    'kile ii': 7, 'kessel rescue': 8, 'kessel prison': 9, 'taloraan': 10, 'fest': 11, 'chandrila': 12, 'sullust': 13,
    'thyferra': 14, 'calamari': 15, "beggar's canyon": 16, 'trench run': 17, 'hoth': 18, 'at-st': 20,
}
SHIPS = {
    'x-wing': (0, 0.58), 'y-wing': (1, 0.64), 'a-wing': (2, 0.40), 'v-wing': (3, 0.48), 'snowspeeder': (4, 0.42),
    'millennium falcon': (5, 2.05), 'tie interceptor': (6, 0.52), 't-16 skyhopper': (7, 1.10),
    'naboo starfighter': (8, 0.44),
}
OTHERS = {
    'tie bomber': ('tie_bomber', 0.72), 'tie fighter': ('tie_fighter', 0.64), 'tie interceptor': ('tie_inter', 0.52),
    'at-at': ('atat', 3.0), 'at-st': ('atst', 1.0), 'shuttle': ('imp_shuttle', 1.6), 'x-wing': ('wmxwng', 0.58),
    'y-wing': ('wmywng', 0.64), 'a-wing': ('wmawng', 0.40), 'snowspeeder': ('wmspdr', 0.42),
}
MOVES = {
    'circle': {'turn': (-5, 91), 'tilt': (-22, -12), 'distance': (1.0, 1.0)},
    'follow': {'turn': (215, 147), 'tilt': (-10, -5), 'distance': (1.1, 1.1)},
    'fly past': {'kind': '!', 'turn': (172, 172), 'tilt': (-10, -10), 'distance': (1.9, 1.9)},
    'chase': {'turn': (180, 180), 'tilt': (12, 8), 'distance': (3.2, 3.2), 'across': (0.18, -0.14), 'above': (-0.1, 0.06),
              'bank': 0.5, 'loose': 14, 'ahead': 1},
    'beside': {'turn': (95, 80), 'tilt': (4, 2), 'distance': (1.5, 1.5), 'across': (0.12, -0.1), 'bank': 0.3},
    'close pass': {'kind': '=', 'turn': (90, 90), 'tilt': (-12, -12), 'distance': (0.9, 0.9), 'ahead': 4.5},
    'ride': {'kind': '^', 'turn': (160, 160), 'tilt': (14, 14), 'distance': (0.8, 0.8), 'ahead': 40},
}
FRAMING = {'roll': (0, 0), 'across': (0, 0), 'above': (0, 0), 'bank': 0, 'loose': 0, 'ahead': 0}
PAIRS = ('turn', 'tilt', 'distance', 'roll', 'across', 'above')
FLASHES = {'white': 'white', 'fire': '0xFFB040'}
SETTINGS = {
    'ships': 'look_ships', 'buildings': 'look_buildings', 'sky': 'look_sky', 'water': 'look_water',
    'terrain': 'look_land', 'shadows': 'look_sun', 'glow': 'look_glow', 'shine': 'look_shine',
    'colours': 'look_grading', 'fog': 'look_fog', 'hd textures': 'hd_textures', 'widescreen': 'widescreen',
    'draw distance': 'draw_distance', 'frame rate': 'frame_rate', 'ship detail': 'ship_detail',
}
WORDS = {'look_ships': ('off', 'on'), 'look_buildings': ('off', 'on'), 'look_sky': ('n64', 'real'),
         'look_water': ('n64', 'real'), 'look_land': ('n64', 'detail'), 'look_sun': ('off', 'all'),
         'look_glow': ('off', 'soft'), 'look_grading': ('off', 'on'), 'look_fog': ('off', 'on'),
         'hd_textures': ('off', 'on'), 'widescreen': ('off', '16:9')}
COMPARES = ('wipe', 'reveal', 'side by side')
TRAILER_KEYS = ('music', 'music start', 'music volume', 'sound volume')
SHOT_KEYS = ('level', 'demo', 'cutscene', 'ship', 'camera', 'flight', 'skip', 'seconds', 'compare', 'old', 'new',
             'labels', 'caption', 'before', 'title', 'name', 'card', 'note', 'bottom screen', 'sound', 'crop', 'flash',
             'place', 'switch')


class Mistake(Exception):
    pass


@dataclass
class Look:
    base: str = 'remaster'
    settings: dict = field(default_factory=dict)
    version: str = ''


@dataclass
class Camera:
    target: str
    distance: float
    turn: tuple
    tilt: tuple
    lift: float
    kind: str
    end_distance: float
    roll: tuple
    across: tuple
    above: tuple
    bank: float
    loose: float
    ahead: float
    first: str = ''


@dataclass
class Shot:
    id: str
    line: int
    seconds: float = 0.0
    level: int = -1
    demo: int = -1
    cutscene: bool = False
    craft: int = 0
    camera: Camera = None
    flight: str = ''
    skip: float = 0.0
    compare: str = ''
    old: Look = None
    new: Look = field(default_factory=Look)
    labels: tuple = ()
    caption: tuple = ()
    caption_goes_on: bool = False
    before: str = ''
    title: tuple = ()
    name: str = ''
    card: tuple = ()
    notes: list = field(default_factory=list)
    bottom: bool = False
    sound: bool = True
    crop: int = 0
    flash: str = ''
    place: str = ''
    switches: tuple = ()


@dataclass
class Trailer:
    shots: list
    music: str = 'main theme'
    music_start: float = 0.0
    music_volume: float = 1.0
    sound_volume: float = 0.6


def number(text, least=0.0, most=10000.0):
    try:
        value = float(text)
    except ValueError:
        raise Mistake(f'"{text}" is not a number')
    if not least <= value <= most:
        raise Mistake(f'{text} is not between {least:g} and {most:g}')
    return value


def one_of(text, names, what):
    key = text.lower()
    if key not in names:
        raise Mistake(f'there is no {what} "{text}"; choose from: {", ".join(names)}')
    return key


def yes_no(text):
    return one_of(text, ('yes', 'no'), 'answer') == 'yes'


def halves(text):
    return tuple(part.strip() for part in text.split('|'))


def look(text):
    result = Look()
    for part in filter(None, (p.strip() for p in text.split(','))):
        low = part.lower()
        if low in ('n64', 'remaster'):
            result.base = low
        elif low.startswith('version '):
            result.version = part[8:].strip()
        else:
            named = [n for n in SETTINGS if low.startswith(n + ' ')]
            if not named:
                raise Mistake(f'"{part}" is not n64, remaster, version <commit>, or a setting: {", ".join(SETTINGS)}')
            key = SETTINGS[named[0]]
            value = low[len(named[0]):].strip()
            if value in ('old', 'new') and key in WORDS:
                value = WORDS[key][value == 'new']
            result.settings[key] = value
    return result


def pair(text):
    ends = [number(p, -1000, 1000) for p in text.split(' to ')]
    if len(ends) > 2:
        raise Mistake(f'"{text}" should be one number or two with "to" between')
    return ends[0], ends[-1]


def craft(text):
    name, _, which = text.rpartition(' ')
    if not which.isdigit():
        name, which = text, ''
    target, size = OTHERS[one_of(name, OTHERS, 'craft to film')]
    return target + (f':{which}' if which else ''), size


def camera(text, ship):
    parts = [p.strip() for p in text.split(',')]
    first = parts[0].lower()
    if first == 'game':
        if len(parts) > 1:
            raise Mistake('the game camera takes no changes')
        return None
    around = re.match(r'(.*?) (?:around|behind|past) the (.*)$', first)
    target, size = 'player', ship[1]
    if around:
        first = around.group(1)
        target, size = craft(around.group(2))
    move = {'kind': '', 'lift': 0, 'first': '', **FRAMING, **MOVES[one_of(first, MOVES, 'camera move')]}
    for part in parts[1:]:
        key, _, value = part.partition(' ')
        key = one_of(key, ('turn', 'tilt', 'distance', 'lift', *FRAMING, 'from'), 'camera change')
        if key == 'from':
            move['first'] = craft(value.lower().removeprefix('the '))[0]
        elif key in PAIRS:
            move[key] = pair(value)
        else:
            move[key] = number(value, 0 if key == 'loose' else -500, 500)
    if min(move['distance']) < 0.05:
        raise Mistake('the distance must be at least 0.05')
    near, far = (round(d * size, 4) for d in move['distance'])
    return Camera(target, near, tuple(move['turn']), tuple(move['tilt']), move['lift'], move['kind'], far,
                  tuple(move['roll']), tuple(move['across']), tuple(move['above']), move['bank'], move['loose'],
                  round(move['ahead'] * size, 4), move['first'])


def set_trailer(trailer, key, value):
    if key == 'music':
        trailer.music = value
    else:
        setattr(trailer, key.replace(' ', '_'), number(value))


def build_shot(name, line, rows):
    shot = Shot(name, line)
    given = {}
    for at, key, value in rows:
        if key == 'note':
            shot.notes.append(value)
        elif key in given:
            raise Mistake(f'line {at}: "{key}" is there twice')
        given[key] = (at, value)
    ship = SHIPS['x-wing']
    for key in SHOT_KEYS:
        if key not in given or key == 'note':
            continue
        at, value = given[key]
        try:
            if key == 'level':
                shot.level = LEVELS[one_of(value, LEVELS, 'level')]
            elif key == 'demo':
                shot.demo = int(number(value, 0, 5))
            elif key == 'ship':
                ship = SHIPS[one_of(value, SHIPS, 'ship')]
                shot.craft = ship[0]
            elif key == 'camera':
                shot.camera = camera(value, ship)
            elif key == 'cutscene':
                shot.cutscene = yes_no(value)
            elif key == 'bottom screen':
                shot.bottom = yes_no(value)
            elif key == 'sound':
                shot.sound = yes_no(value)
            elif key == 'skip':
                shot.skip = number(value)
            elif key == 'seconds':
                shot.seconds = number(value, 0.5, 120)
            elif key == 'crop':
                shot.crop = int(number(value, -480, 480))
            elif key == 'compare':
                shot.compare = one_of(value, COMPARES, 'way to compare')
            elif key == 'flash':
                shot.flash = one_of(value, FLASHES, 'flash')
            elif key == 'switch':
                shot.switches = tuple(number(part.strip(), 0.1, 120) for part in value.split(','))
            elif key in ('old', 'new'):
                setattr(shot, key, look(value))
            elif key == 'caption' and value.lower() == 'same':
                shot.caption_goes_on = True
            elif key in ('labels', 'caption', 'title', 'card'):
                setattr(shot, key, halves(value))
            else:
                setattr(shot, key, value)
        except Mistake as mistake:
            raise Mistake(f'line {at}: {mistake}')
    check_shot(shot)
    return shot


def check_shot(shot):
    wrong = None
    if shot.seconds == 0:
        wrong = 'needs "seconds"'
    elif (shot.level < 0) == (shot.demo < 0):
        wrong = 'needs either "level" or "demo"'
    elif shot.compare and shot.old is None:
        wrong = 'needs "old" to compare with'
    elif shot.old is not None and not shot.compare:
        wrong = 'has "old" but no "compare"'
    elif shot.labels and len(shot.labels) != 2:
        wrong = 'needs two labels with | between'
    elif shot.cutscene and (shot.flight or shot.camera or shot.demo >= 0):
        wrong = 'is a cutscene, so it cannot have a flight, a camera or a demo'
    elif shot.demo >= 0 and shot.flight:
        wrong = 'is a demo, so it cannot have a flight'
    elif shot.bottom and shot.compare:
        wrong = 'cannot compare and show the bottom screen'
    elif shot.compare and shot.switches:
        wrong = 'cannot compare and switch'
    elif shot.switches and max(shot.switches) >= shot.seconds:
        wrong = 'has a switch after its end'
    if wrong:
        raise Mistake(f'line {shot.line}: shot "{shot.id}" {wrong}')


def parse(text):
    trailer = Trailer([])
    blocks = []
    for at, raw in enumerate(text.splitlines(), 1):
        row = raw.strip()
        if not row or row.startswith('#'):
            continue
        key, colon, value = row.partition(':')
        key, value = key.strip().lower(), value.strip()
        if not colon or not value:
            raise Mistake(f'line {at}: write it as "name: value"')
        if key == 'shot':
            if value in [b[0] for b in blocks]:
                raise Mistake(f'line {at}: there are two shots called "{value}"')
            blocks.append((value, at, []))
        elif blocks:
            if key not in SHOT_KEYS:
                raise Mistake(f'line {at}: a shot has no "{key}"; choose from: {", ".join(SHOT_KEYS)}')
            blocks[-1][2].append((at, key, value))
        else:
            if key not in TRAILER_KEYS:
                raise Mistake(f'line {at}: a trailer has no "{key}"; choose from: {", ".join(TRAILER_KEYS)}')
            try:
                set_trailer(trailer, key, value)
            except Mistake as mistake:
                raise Mistake(f'line {at}: {mistake}')
    if not blocks:
        raise Mistake('there are no shots')
    trailer.shots = [build_shot(*block) for block in blocks]
    if trailer.shots[0].caption_goes_on:
        raise Mistake(f'line {trailer.shots[0].line}: the first shot has no caption to go on with')
    return trailer


def frame_counts(shots):
    ends = [0]
    total = 0.0
    for shot in shots:
        total += shot.seconds
        ends.append(round(total * FPS))
    return [b - a for a, b in zip(ends, ends[1:])]

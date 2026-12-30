from shots import FLASHES, FPS

SCREEN = '1920x1080'
FADE = 0.35


def eased(start, length):
    part = f'((t-{start:.4f})/{length:.4f})'
    return f'({part})*({part})*(3-2*({part}))'


def reveal(start, length):
    return f'1960-2000*(if(lt(t,{start:.4f}),0,if(gt(t,{start + length:.4f}),1,{eased(start, length)})))'


def wipe_times(seconds):
    if seconds > 4:
        return 0.55, 0.45, seconds * 0.52
    move = min(0.35, seconds * 0.16)
    return move, move, seconds * 0.5


def wipe(seconds):
    start, move, hold = wipe_times(seconds)
    held = start + move
    drift = max(hold - held, 0.01)
    return (f'1960-if(lt(t,{start:.4f}),0,if(lt(t,{held:.4f}),960*{eased(start, move)},'
            f'if(lt(t,{hold:.4f}),960+80*(t-{held:.4f})/{drift:.4f},'
            f'if(lt(t,{hold + move:.4f}),1040+960*{eased(hold, move)},2000))))')


class Graph:
    def __init__(self):
        self.inputs = []
        self.steps = []
        self.made = 0

    def add(self, *args):
        self.inputs.append(list(args))
        return f'{len(self.inputs) - 1}:v'

    def video(self, path):
        return self.add('-i', path)

    def picture(self, path):
        return self.step(f'loop=-1:1:0,setpts=N/({FPS}*TB)', self.add('-r', str(FPS), '-i', path))

    def colour(self, name, size=SCREEN):
        return self.add('-f', 'lavfi', '-i', f'color={name}:s={size}:r={FPS}')

    def step(self, filters, *sources):
        self.made += 1
        self.steps.append(''.join(f'[{s}]' for s in sources) + filters + f'[v{self.made}]')
        return f'v{self.made}'

    def over(self, under, path, fades=()):
        layer = self.step(','.join(('format=rgba', *fades)), self.picture(path))
        return self.step('overlay', under, layer)

    def command(self, last, frames, encoder, out):
        inputs = [word for given in self.inputs for word in given]
        return [*inputs, '-filter_complex', ';'.join(self.steps), '-map', f'[{last}]', '-frames:v', str(frames),
                *encoder, '-pix_fmt', 'yuv420p', '-r', str(FPS), out]


def fade_in(at, length=FADE):
    return f'fade=in:st={at:.4f}:d={length}:alpha=1'


def fade_out(at, length=0.3):
    return f'fade=out:st={max(0.0, at):.4f}:d={length}:alpha=1'


def filled(graph, source, narrow):
    if not narrow:
        return graph.step('setpts=PTS-STARTPTS,scale=1920:1080:flags=neighbor,setsar=1,format=yuv420p', source)
    edge = ',drawbox=x=iw-1:w=1:h=ih:color=black:t=fill'
    return graph.step(f'setpts=PTS-STARTPTS{edge},scale=1920:1080:force_original_aspect_ratio=decrease:flags=neighbor,'
                      f'pad=1920:1080:(ow-iw)/2:(oh-ih)/2,setsar=1,format=yuv420p', source)


def spans(switches, seconds, shown):
    ends = [0, *switches, seconds]
    return '+'.join(f'between(t,{a:.4f},{b:.4f})' for a, b in list(zip(ends, ends[1:]))[shown::2])


def plain(graph, source):
    return graph.step('setpts=PTS-STARTPTS', source)


def swept(graph, new, old, edge, line):
    mask = graph.step(f"overlay=x='{edge}-2200':eval=frame,format=gray", graph.colour('black'),
                      graph.colour('white', '2200x1080'))
    cut = graph.step('alphamerge', old, mask)
    both = graph.step('overlay=format=auto', new, cut)
    bar = graph.step('format=rgba', graph.picture(line))
    return graph.step(f"overlay=x='{edge}-20':eval=frame", both, bar)


def caption_fades(shot, seconds, goes_on):
    fades = [] if shot.caption_goes_on else [fade_in(0.1)]
    if not goes_on:
        fades.append(fade_out(seconds - FADE))
    return fades


def segment(shot, frames, takes, art, goes_on, first, encoder, out):
    graph = Graph()
    seconds = frames / FPS
    if shot.card:
        last = graph.step('setpts=PTS-STARTPTS,gblur=sigma=10,eq=brightness=-0.30:saturation=0.75',
                          graph.video(takes['new']))
        last = graph.over(last, art['card'], [fade_in(0.25, 0.6)])
        last = graph.step(f'fade=in:st=0:d=0.35,fade=out:st={max(0.0, seconds - 1.3):.4f}:d=1.2', last)
        return graph.command(last, frames, encoder, out)
    if shot.bottom:
        last = two_screens(graph, takes, art)
    elif shot.compare == 'side by side':
        halves = [graph.step(f'setpts=PTS-STARTPTS,scale=1920:1080,crop=960:1080:{480 + shot.crop}:0,setsar=1',
                             graph.video(takes[side])) for side in ('old', 'new')]
        last = graph.step('hstack', *halves)
        last = graph.step('overlay=940:0', last, graph.picture(art['line']))
        last = graph.over(last, art['sides'])
    elif shot.compare:
        new = plain(graph, graph.video(takes['new']))
        old = filled(graph, graph.video(takes['old']), shot.old.base == 'n64' and 'widescreen' not in shot.old.settings)
        start, move, hold = wipe_times(seconds)
        edge = wipe(seconds) if shot.compare == 'wipe' else reveal(seconds * 0.375, 0.8)
        last = swept(graph, new, old, edge, art['line'])
        if 'label_old' in art:
            swap = start + move / 2 if shot.compare == 'wipe' else seconds * 0.375 + 0.4
            gone = hold if shot.compare == 'wipe' else swap
            last = graph.over(last, art['label_old'], [fade_out(gone, 0.2)])
            last = graph.over(last, art['label_new'], [fade_in(swap, 0.2)])
        if 'before' in art:
            last = graph.over(last, art['before'], [fade_in(0.5, 0.4), fade_out(seconds * 0.375 - 0.4)])
    else:
        last = graph.video(takes['new'])
        last = filled(graph, last, 'widescreen' not in shot.new.settings) if shot.new.base == 'n64' else plain(graph, last)
        if shot.switches and 'label_old' in art:
            for kind, shown in (('label_new', 0), ('label_old', 1)):
                last = graph.step(f"overlay=enable='{spans(shot.switches, seconds, shown)}'", last,
                                  graph.step('format=rgba', graph.picture(art[kind])))
        if 'before' in art:
            last = graph.over(last, art['before'], [fade_in(0.5, 0.4), fade_out(seconds - 0.4)])
    if 'place' in art:
        last = graph.over(last, art['place'], [fade_in(0.2, 0.4), fade_out(seconds - 0.4)])
    if 'title' in art:
        at = seconds * 0.375 + 0.9 if shot.compare else 0.4
        for path in (art['shade'], art['title']):
            last = graph.over(last, path, [fade_in(at, 0.4), fade_out(seconds - 0.4)])
    if 'caption' in art:
        for path in (art['shade'], art['caption']):
            last = graph.over(last, path, caption_fades(shot, seconds, goes_on))
    if shot.flash:
        last = graph.step(f'fade=in:st=0:d=0.5:color={FLASHES[shot.flash]}', last)
    if first:
        last = graph.step('fade=in:st=0:d=0.5', last)
    return graph.command(last, frames, encoder, out)


def two_screens(graph, takes, art):
    screens = graph.video(takes['new'])
    top = graph.step('setpts=PTS-STARTPTS,split', screens)
    graph.steps[-1] += f'[{top}b]'
    back = graph.step('scale=480:270,gblur=sigma=14,scale=1920:1080,eq=brightness=-0.16:saturation=0.8', f'{top}b')
    back = graph.step('overlay', back, graph.picture(art['device']))
    upper = graph.step('scale=864:486:flags=lanczos', top)
    lower = graph.step('setpts=PTS-STARTPTS,scale=544:474:flags=lanczos', graph.video(takes['bottom']))
    last = graph.step('overlay=906:39', back, upper)
    last = graph.step('overlay=1066:572', last, lower)
    return graph.over(last, art['beside'], [fade_in(0.15, 0.4)]) if 'beside' in art else last

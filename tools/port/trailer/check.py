import re

LOUDNESS = -15
LOUD_ROOM = 2.0
PEAK = -1.0
LIMIT = 0.79


def level(log):
    loud = re.findall(r'I:\s*(-?[\d.]+|-inf) LUFS', log)
    if not loud or float(loud[-1]) < -69:
        return 'anull'
    return f'volume={LOUDNESS - float(loud[-1]):.2f}dB,alimiter=limit={LIMIT}:level=false'


def spans(log, start, end):
    begins = [float(v) for v in re.findall(start + r'[:=]\s*(-?[\d.]+)', log)]
    ends = [float(v) for v in re.findall(end + r'[:=]\s*(-?[\d.]+)', log)]
    return list(zip(begins, ends + [float('inf')] * (len(begins) - len(ends))))


def shot_at(at, shots, frames, fps):
    for shot, count in zip(shots, frames):
        if at < count / fps:
            return shot
        at -= count / fps
    return shots[-1]


def problems(log, shots, frames, fps, length):
    whole = sum(frames) / fps
    found = []
    if abs(length - whole) > 0.1:
        found.append(f'the video is {length:.2f} s, not {whole:.2f} s')
    for name, start, end in (('black', 'black_start', 'black_end'), ('frozen', 'freeze_start', 'freeze_end')):
        for a, b in spans(log, start, end):
            shot = shot_at(a, shots, frames, fps)
            if shot.card or a < 0.5:
                continue
            found.append(f'"{shot.id}" is {name} from {a:.1f} s to {min(b, whole):.1f} s')
    loud = re.findall(r'I:\s*(-?[\d.]+|-inf) LUFS', log)
    peak = re.findall(r'Peak:\s*(-?[\d.]+|-inf) dBFS', log)
    if not loud or not peak or loud[-1] == '-inf':
        found.append('there is no sound')
    else:
        if abs(float(loud[-1]) - LOUDNESS) > LOUD_ROOM:
            found.append(f'the loudness is {loud[-1]} LUFS, not about {LOUDNESS}')
        if float(peak[-1]) > PEAK:
            found.append(f'the sound peaks at {peak[-1]} dBFS, above {PEAK:g}')
    return found

import wave

import numpy as np

RATE = 48000
SILENT = 0.004


def read(path):
    with wave.open(str(path)) as f:
        data = np.frombuffer(f.readframes(f.getnframes()), '<i2').reshape(-1, f.getnchannels())
        return data[:, :2].astype(np.float64) / 32768, f.getframerate()


def write(path, samples):
    with wave.open(str(path), 'wb') as f:
        f.setnchannels(2)
        f.setsampwidth(2)
        f.setframerate(RATE)
        f.writeframes((np.clip(samples, -1, 1) * 32767).astype('<i2').tobytes())


def resampled(samples, rate):
    if rate == RATE or len(samples) == 0:
        return samples
    edge = rate // 10
    padded = np.concatenate([np.zeros((edge, 2)), samples, np.zeros((edge, 2))])
    size = round(len(padded) * RATE / rate)
    bins = np.fft.rfft(padded, axis=0)
    out = np.zeros((size // 2 + 1, 2), complex)
    keep = min(len(bins), len(out))
    out[:keep] = bins[:keep]
    return np.fft.irfft(out, size, axis=0)[round(edge * RATE / rate):][:round(len(samples) * RATE / rate)] * size / len(padded)


def first_sound(samples, rate):
    loud = np.flatnonzero(np.abs(samples).max(axis=1) > SILENT)
    return loud[0] / rate if len(loud) else 0.0


def cut(samples, rate, start, seconds):
    a = max(0, round(start * rate))
    return resampled(samples[a:a + round(seconds * rate)], rate)


def edges(samples, fade_in, fade_out):
    n = len(samples)
    shape = np.ones(n)
    a, b = min(n, round(fade_in * RATE)), min(n, round(fade_out * RATE))
    shape[:a] *= np.linspace(0, 1, a)
    if b:
        shape[-b:] *= np.linspace(1, 0, b)
    return samples * shape[:, None]


def mix(seconds, music, clips, music_volume, sound_volume):
    size = round(seconds * RATE)
    total = np.zeros((size, 2))
    if music is not None:
        part = edges(music[:size], 1.5, 2.5)
        total[:len(part)] += part * music_volume
    for at, samples in clips:
        a = round(at * RATE)
        part = edges(samples, 0.01, 0.35)[:max(0, size - a)]
        total[a:a + len(part)] += part * sound_volume
    peak = np.abs(total).max(initial=0)
    return total if peak == 0 else np.tanh(total / peak * 1.6) / np.tanh(1.6) * 0.9

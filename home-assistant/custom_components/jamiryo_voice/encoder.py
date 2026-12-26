"""16 kHz PCM -> Resemblyzer 0.1.4 embedding. No torch or audio files at runtime."""
from pathlib import Path
import numpy as np


def unit(x):
    return x / max(float(np.linalg.norm(x)), 1e-8)


def mel_bank():
    # Slaney 40-channel triangular bank, area normalized, 0-8000 Hz.
    log_step = np.log(6.4) / 27
    m = np.linspace(0, 15 + np.log(8) / log_step, 42)
    f = np.where(m < 15, m * 200 / 3, 1000 * np.exp((m - 15) * log_step))
    hz = np.linspace(0, 8000, 201)[:, None]
    up = (hz - f[:-2]) / (f[1:-1] - f[:-2])
    down = (f[2:] - hz) / (f[2:] - f[1:-1])
    return (np.maximum(0, np.minimum(up, down)) * (2 / (f[2:] - f[:-2]))).astype('f')


BANK = mel_bank()
WINDOW = np.hanning(401)[:-1].astype('f')


def features(raw, enrolling=False):
    if len(raw) % 2 or len(raw) < 16000 or len(raw) > 192000:
        return None
    pcm = np.frombuffer(raw, dtype='<i2').astype('f') / 32768
    pcm -= pcm.mean()
    blocks = pcm[:pcm.size // 320 * 320].reshape(-1, 320)
    rms = np.sqrt(np.mean(blocks ** 2, axis=1))
    high = np.percentile(rms, 95)
    if high < .002 or high < 1.7 * np.percentile(rms, 10):
        return None
    active = rms > max(.0015, high * .12)
    if int(active.sum()) < (85 if enrolling else 24):
        return None
    blocks = blocks[np.convolve(active.astype(int), np.ones(7), mode='same') > 0]
    x = blocks.flatten()
    x *= max(1., .03162278 / max(.0001, np.sqrt(np.mean(x*x))))
    frames = np.lib.stride_tricks.sliding_window_view(np.pad(x, 200), 400)[::160]
    power = abs(np.fft.rfft(frames * WINDOW, axis=1)) ** 2
    mel = np.einsum('ij,jk->ik', power, BANK)
    if len(mel) < 160:
        mel = np.tile(mel, (3, 1))[:160]
    return np.stack([mel[j:j+160] for j in np.linspace(0, len(mel)-160,
                     min(3, (len(mel)+159)//160), dtype=int)]).astype('f')


class Encoder:
    def __init__(self):
        with np.load(Path(__file__).with_name("encoder.npz"), allow_pickle=False) as data:
            self.w = dict(data)

    def run(self, x):
        for layer in range(3):
            name = f'lstm.{{}}_l{layer}'
            ih, hh, bi, bh = (self.w[name.format(k)] for k in
                              ('weight_ih', 'weight_hh', 'bias_ih', 'bias_hh'))
            # Small fixed batches. Avoid creating a BLAS thread pool per recurrent step.
            z = np.einsum('tbi,ji->tbj', x.transpose(1,0,2), ih) + (bi+bh)
            h = np.zeros((len(x),256), 'f')
            c = h.copy()
            y = np.empty((len(x),160,256), 'f')
            for t, u in enumerate(z):
                gates = (u + np.einsum('bi,ji->bj', h, hh)).reshape(len(x),4,256)
                candidate = np.tanh(gates[:,2,:])
                g = 1 / (1 + np.exp(-np.clip(gates,-60,60)))
                c = g[:,1,:] * c + g[:,0,:] * candidate
                h = g[:,3,:] * np.tanh(c)
                y[:,t,:] = h
            x = y
        out = np.maximum(0, np.einsum('bi,ji->bj', h, self.w['linear.weight']) + self.w['linear.bias'])
        return np.stack([unit(row) for row in out])

    def extract(self, data, enroll):
        f = features(data, enroll)
        if f is None:
            return None
        vectors = self.run(f)
        if float((vectors @ vectors.T).min()) < .57:
            return None
        return unit(vectors.mean(axis=0))


def identify(v, profiles, home):
    if v is None:
        return None
    scores = sorted(((float(v @ np.asarray(row['vector'], 'f')), key)
                     for key, row in profiles.items() if row['home'] == home), reverse=True)
    if not scores or scores[0][0] < .80 or (len(scores)>1 and scores[0][0]-scores[1][0] < .09):
        return None
    return scores[0][1]

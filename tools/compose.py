"""幻月谭原创配乐与音效。可选重制工具，需 Python 3.10+、NumPy 和带 libmp3lame 的 FFmpeg。

运行 python tools/compose.py 会覆盖 assets/audio 中的同名文件。正常构建、运行游戏无需这些工具。
乐谱单位为八分音符。- 表示延长上一音，. 表示休止。所有声音由振荡器和固定种子的噪声合成。
"""
from functools import lru_cache
from pathlib import Path
import subprocess
import wave

import numpy as np

ROOT = Path(__file__).resolve().parents[1] / 'assets' / 'audio'
SR = 44100
TAU = np.pi * 2
RNG = np.random.default_rng(1750)
NOTES = 'C C# D D# E F F# G G# A A# B'.split()

# 雾渡参道。三拍子，木管与琴音交替回答。
MENU = [
    ('E3m', 'B4 - E5 - F#5 G5'), ('C3', 'E5 - - - D5 B4'),
    ('A2m', 'C5 - E5 G5 A5 -'), ('B2', 'F#5 - - D#5 E5 F#5'),
    ('E3m', 'G5 - B5 - A5 G5'), ('D3', 'F#5 - - A5 F#5 E5'),
    ('C3', 'D5 E5 G5 - E5 -'), ('B2', 'D#5 - - - B4 -'),
    ('C3', 'E5 G5 C6 - B5 A5'), ('D3', 'A5 - F#5 - E5 D5'),
    ('B2m', 'D5 F#5 B5 - A5 F#5'), ('E3m', 'G5 - - - B4 -'),
    ('A2m', 'C5 - E5 - A5 G5'), ('E3m', 'E5 - B4 - E5 F#5'),
    ('B2', 'F#5 - D#5 - B4 -'), ('E3m', 'E5 - - - . .'),
]

# 风铃逐夜。第一段用短句应答，第二段在同一节奏上拉高音区。
STAGE = [
    ('A2m', '. E5 A5 - G5 E5 D5 C5'), ('F2', 'C5 - A4 C5 E5 F5 G5 A5'),
    ('G2', 'B5 - A5 G5 D5 - E5 G5'), ('E3m', 'B4 - - . B4 D5 E5 G5'),
    ('F2', 'A5 - G5 A5 C6 - A5 G5'), ('G2', 'B5 - G5 D5 G5 - A5 B5'),
    ('E3', 'G#5 - E5 B4 E5 F5 E5 D5'), ('A2m', 'C5 - - A4 C5 E5 G5 A5'),
    ('D3m', 'F5 - A5 - C6 - D6 C6'), ('G2', 'B5 - G5 A5 B5 A5 G5 D5'),
    ('C3', 'E5 - G5 - C6 - B5 G5'), ('A2m', 'A5 - - . C5 D5 E5 G5'),
    ('F2', 'A5 - C6 B5 A5 G5 F5 E5'), ('D3m', 'D5 F5 A5 - D6 C6 A5 F5'),
    ('E3', 'G#5 - B5 - G#5 E5 D5 B4'), ('A2m', 'A4 - - . A4 C5 D5 E5'),
]

# 盈月星祀。和声小调、切分与快速鼓点，长音铜管和高八度琴声叠奏。
BOSS = [
    ('D3m', 'A4 D5 - F5 E5 D5 A5 -'), ('A2', 'C#5 E5 - A5 - G5 E5 C#5'),
    ('A#2', 'D5 F5 - A#5 A5 F5 D5 C5'), ('C3', 'E5 - G5 - - A5 G5 E5'),
    ('D3m', 'F5 A5 - D6 C6 A5 F5 E5'), ('F2', 'A5 C6 - A5 - G5 E5 F5'),
    ('G2m', 'D5 G5 - A#5 A5 G5 F5 D5'), ('A2', 'C#5 - E5 A5 - . E5 C#5'),
    ('A#2', 'D5 - A5 A#5 - A5 F5 D5'), ('C3', 'E5 - G5 C6 - A#5 G5 E5'),
    ('A2m', 'C5 - E5 A5 - G5 E5 C5'), ('D3m', 'D5 - F5 A5 - - D6 C6'),
    ('G2m', 'A#5 - A5 G5 - F5 D5 G5'), ('D3m', 'A5 - F5 D5 - E5 F5 A5'),
    ('A2', 'C#6 - A5 E5 C#5 E5 G5 A5'), ('A2', 'E5 - C#5 - A4 . C#5 E5'),
]


def midi(token):
    return (int(token[-1]) + 1) * 12 + NOTES.index(token[:-1])


def timebase(seconds):
    return np.arange(round(seconds * SR)) / SR


def fade(t, attack, release):
    return np.minimum(t / attack, 1) * np.clip((t[-1] - t) / release, 0, 1)


@lru_cache(maxsize=640)
def voice(kind, note, duration):
    """每个乐器使用不同的泛音与起落音包络。缓存相同音高和时值。"""
    hz = 440 * 2 ** ((note - 69) / 12)
    t = timebase(duration + (0.36 if kind in ('piano', 'bell') else 0.08))
    p = TAU * hz * t
    if kind == 'piano':
        x = np.sin(p) + .39*np.sin(2.002*p) + .21*np.sin(3.005*p) + .12*np.sin(4.017*p)*np.exp(-8*t)
        return x * np.exp(-3.8*t) * fade(t, .003, .34)
    if kind == 'bell':
        x = np.sin(p) + .17*np.sin(2.014*p) + .14*np.sin(3.53*p)*np.exp(-7*t)
        return x * np.exp(-3*t) * fade(t, .003, .35)
    if kind == 'bass':
        x = np.sin(p) + .35*np.sin(2*p) + .13*np.sin(3*p)*np.exp(-9*t)
        return x * np.exp(-1.5*t) * fade(t, .004, .085)
    # 逐渐起振的颤音，避免短音听起来像连续警报。
    p += .12*(hz/440)*np.sin(TAU*5.4*t) * np.minimum(1, 4*t)
    if kind == 'flute':
        x = np.sin(p) + .22*np.sin(2*p+.8) + .08*np.sin(3*p)
        return x * (1 + .05*np.sin(30*t)) * fade(t, .047, .092)
    if kind == 'brass':
        p -= 0.2*(hz/440)*(1-np.exp(-55*t))
        x = np.sin(p) + .51*np.sin(2*p) + .26*np.sin(3*p) + .14*np.sin(4*p) + .10*np.sin(5*p)
        return (x + .33*np.sin(1.003*p)) * (.75+.34*np.exp(-16*t)) * fade(t, .019, .084)
    if kind == 'strings':
        x = np.sin(.997*p) + np.sin(1.003*p) + .42*np.sin(2*p) + .18*np.sin(3.002*p)
        return x * fade(t, min(duration*.45, .28), .21)
    raise ValueError(kind)


def drum(kind):
    """合成低鼓、军鼓和开闭镲。"""
    t = timebase({'kick': .36, 'snare': .23, 'hat': .061, 'open': .26, 'crash': 1.4}[kind])
    n = RNG.normal(size=len(t))
    hp = np.diff(n, prepend=0) * .45
    if kind == 'kick':
        x = np.sin(TAU*(49*t + 2.6*(1-np.exp(-49*t)))) + .16*n*np.exp(-150*t)
        return x * np.exp(-10*t) * fade(t, .001, .05)
    if kind == 'snare':
        x = .43*n + .53*np.sin(TAU*186*t)*np.exp(-12*t)
        return x * np.exp(-17*t) * fade(t, .001, .038)
    return hp * np.exp(-4*t/t[-1]) * fade(t, .001, .022)


def render(name, score, tempo, beats):
    """左右声道分别混音。越过末尾的音符和混响折回开头，减少循环时尾音断裂。"""
    unit = 30 / tempo
    samples = round(len(score)*2*beats*unit*SR)
    mix = np.zeros((samples, 2))
    drums = {k: drum(k) for k in ['kick', 'snare', 'hat', 'open', 'crash']}

    def put(sound, when, gain, pan=0):
        start = round(when*unit*SR) % samples
        count = min(len(sound), samples-start)
        stereo = sound[:, None] * gain * np.sqrt([1-pan, 1+pan])
        mix[start:start+count] += stereo[:count]
        if count < len(sound):
            mix[:len(sound)-count] += stereo[count:]

    menu = name == 'menu'
    boss = name == 'boss'
    for i, (chord, scoreline) in enumerate(score * 2):
        start = i*beats
        lift = i >= len(score)
        root = midi(chord.rstrip('m'))
        notes = [root, root+(3 if chord.endswith('m') else 4), root+7, root+12, root+19]
        # 和声铺底与琶音的声像分开，给主旋律和低音留出中间位置。
        for j, pitch in enumerate(notes[:3]):
            put(voice('strings', pitch+12, beats*unit), start, .055, [-.44, .55, -.18][j])
        arp = [0, 2, 3, 1, 2, 3] if menu else [0, 2, 1, 3, 4, 2, 3, 1]
        for j, index in enumerate(arp):
            put(voice('piano', notes[index]+12, unit*1.8), start+j, .14 if j%2==0 else .11, -.37)
        if lift or i%4 == 3:
            put(voice('bell', notes[3]+24, unit*3), start, .075, .46)
            put(voice('bell', notes[2]+24, unit*2), start+beats-2, .061, .46)
        for j in range(0, beats, 2 if not menu else 6):
            pitch = root if j != 4 else root + 7
            put(voice('bass', pitch-12, unit*(4 if menu else 1.75)), start+j, .24)
            if boss or (not menu and lift):
                put(voice('bass', pitch, unit*.67), start+j+1, .10, .09)

        line = scoreline.split()
        assert len(line) == beats, scoreline
        for j, key in enumerate(line):
            if key in ('-', '.'):
                continue
            length = 1
            while j+length < beats and line[j+length] == '-':
                length += 1
            instrument = 'flute' if menu or (not boss and i < 8) else 'brass'
            main = voice(instrument, midi(key), unit*length*.90)
            put(main, start+j, .235 if instrument=='brass' else .28, .09)
            put(main, start+j+1.5, .042, -.65)
            put(main, start+j+3, .022, .68)
            if lift:
                put(voice('piano', midi(key)-12, unit*length), start+j, .18, .27)
            if boss and i%4 >= 2:
                put(voice('bell', midi(key)+12, unit*length), start+j, .045, .25)

        if menu:
            if lift:
                put(drums['kick'], start, .23)
                put(drums['open'], start+4, .069, .45)
            continue
        for j in ([0, 2, 3.5, 4, 6.5] if boss else [0, 3, 4, 7]):
            put(drums['kick'], start+j, .41 if j == 0 else .34)
        for j in [2, 6]:
            put(drums['snare'], start+j, .30)
        for j in range(8):
            kind = 'open' if j in (3, 7) else 'hat'
            put(drums[kind], start+j, .097 if j%2 else .07, .4)
            if lift and (j%2 or boss):
                put(drums['hat'], start+j+.5, .048, -.28)
        if i%8 == 7:
            for j in range(4):
                put(drums['snare'], start+6+j*.5, .105+j*.032, -.25)
        if i%8 == 0:
            put(drums['crash'], start, .165, -.42)

    # 轻微房间反射和软限幅，控制混音峰值。FFmpeg 仅作为离线编码工具。
    for delay, level in [(0.043, .077), (.071, .047), (.106, .037), (.155, .03), (.207, .02)]:
        mix += level*np.roll(mix[:, ::-1], round(SR*delay), axis=0)
    mix = np.tanh(mix * .93) * (.59 if menu else .51)
    target = ROOT / 'bgm' / (name + '.mp3')
    subprocess.run(['ffmpeg', '-v', 'error', '-y', '-f', 'f32le', '-ar', str(SR), '-ac', '2',
                    '-i', 'pipe:0', '-c:a', 'libmp3lame', '-b:a', '112k', str(target)],
                   input=mix.astype('<f4').tobytes(), check=True)
    print(name, round(samples/SR, 2), 'seconds', flush=True)


def effects():
    """音效保留不同的峰值。频繁出现的射击、命中和擦弹刻意比确认声更轻。"""
    def write(name, x):
        with wave.open(str(ROOT / 'sfx' / (name+'.wav')), 'wb') as out:
            out.setparams((1, 2, SR, 0, 'NONE', 'not compressed'))
            out.writeframes((np.tanh(x) * 32760).astype('<i2').tobytes())

    def sweep(duration, low, high, decay):
        t = timebase(duration)
        phase = TAU * (low*t + (high-low)*t*t/(2*duration))
        return np.sin(phase) * np.exp(-decay*t) * fade(t, .002, min(.08, duration/2))

    def noise(duration, decay):
        t = timebase(duration)
        n = np.convolve(RNG.normal(size=len(t)), np.ones(5)/3, 'same')
        return n * np.exp(-decay*t) * fade(t, .004, min(.1, duration/3))

    def chime(seq, delay, tail, gain):
        out = np.zeros(round((len(seq)*delay+tail+.42)*SR))
        for i, note in enumerate(seq):
            sound = voice('bell', midi(note), tail)
            start = round(i*delay*SR)
            out[start:start+len(sound)] += gain * sound
        return out

    write('select', .21*sweep(.086, 994, 1180, 32))
    write('confirm', chime(['E5', 'B5', 'E6'], .043, .081, .19))
    write('shot', .091*sweep(.066, 1210, 340, 36) + .031*noise(.066, 69))
    write('hit', .107*sweep(.079, 630, 109, 52) + .083*noise(.079, 34))
    write('kill', .31*sweep(.32, 178, 34, 11) + .3*noise(.32, 15))
    write('hurt', .45*sweep(.54, 380, 52, 6) + .32*sweep(.54, 157, 54, 8) + .24*noise(.54, 12))
    write('graze', .086*sweep(.116, 1460, 2280, 23))
    spell = chime(['D5', 'F5', 'A5', 'D6', 'E6', 'A6'], .053, .43, .19)
    spell[:SR] += .16*noise(1, 3) + .19*sweep(1, 225, 43, 4)
    write('spell', spell)
    write('phase', chime(['D6', 'A5', 'F5', 'E5', 'A5', 'D6'], .108, .42, .239))
    write('clear', chime(['D5', 'F#5', 'A5', 'B5', 'A5', 'D6'], .137, .74, .245))


if __name__ == '__main__':
    (ROOT/'bgm').mkdir(exist_ok=True, parents=True)
    (ROOT/'sfx').mkdir(exist_ok=True, parents=True)
    effects()
    render('menu', MENU, 94, 6)
    render('stage', STAGE, 152, 8)
    render('boss', BOSS, 176, 8)

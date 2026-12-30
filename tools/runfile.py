"""Read, write and encode run files. Format: docs/run-format.md"""
import itertools, re

KEYS = ['', 'Q', 'W', 'O', 'P', 'Q+O', 'Q+P', 'W+O', 'W+P']
B62 = '0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz'

# Categories that end at a distance, in metres. Every other category runs to the win screen.
GOALS = {'10m': 10, '10m-no-pause': 10, 'mouse-only-10m': 10, 'minus-3m': -3, 'minus-3m-no-pause': -3, 'backwards-100m': -100}


def goal(path):
    return GOALS.get(path.split('/')[-2], 0) if '/' in path else 0


def read(path):
    """-> (pre, [(action, pause_ticks_before_this_step), ...])"""
    _, pre, seq = open(path).read().split()
    steps, n = [], 0
    for m in re.finditer(r'\((\d+)\)|(\d)', seq):
        if m[1]:
            n += int(m[1])
        else:
            steps.append((int(m[2]), n))
            n = 0
    return int(pre), steps


def b62(x):
    out = ''
    while x:
        out, x = B62[x % 62] + out, x // 62
    return out or '0'


def encode(path):
    """Compact form used by the browser scripts: run-length keys, base-62 pauses, checksum."""
    pre, steps = read(path)
    rle = ''
    for a, group in itertools.groupby(a for a, _ in steps):
        n = len(list(group))
        while n > 0:
            d = min(n, 26)
            rle += str(a) + (chr(96 + d) if d > 1 else '')
            n -= d
    pauses, last = [], 0
    for i, (_, n) in enumerate(steps):
        if n:
            pauses.append(f'{b62(i - last)}.{b62(n)}')
            last = i
    h = 0
    for c in rle + '|' + ' '.join(pauses):
        h = (h * 31 + ord(c)) % 1000000007
    return dict(pre=pre, steps=len(steps), rle=rle, pauses=pauses, sum=h, ticks=sum(n for _, n in steps))

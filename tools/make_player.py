"""Builds the paste-into-DevTools scripts for a run.
usage: make_player.py run.txt out.js [player|recorder]   or   make_player.py --all"""
import glob, os, sys
sys.path.insert(0, os.path.dirname(__file__))
import runfile

HERE = os.path.dirname(os.path.abspath(__file__))


def build(src, out, kind):
    e = runfile.encode(src)
    wrap = lambda l, k: '\n'.join(' '.join(l[i:i + k]) for i in range(0, len(l), k))
    keys = [e['rle'][i:i + 10] for i in range(0, len(e['rle']), 10)]
    minutes = max(1, round(e['ticks'] * .2 / 60000 + e['steps'] / 1800 + .5))
    text = open(f'{HERE}/templates/{kind}.js').read()
    for k, v in dict(RUN=src, NAME=os.path.basename(src)[:-4], PRE=e['pre'], GOAL=runfile.goal(src), SUM=e['sum'], RLE=wrap(keys, 10),
                     PAUSES=wrap(e['pauses'], 20), TICKS=f"{e['ticks']:,}", MIN=minutes).items():
        text = text.replace(f'__{k}__', str(v))
    open(out, 'w').write(text)
    print(out)


if sys.argv[1] == '--all':
    for f in sorted(glob.glob('runs/*/*.txt')):
        cat, name = f.split('/')[1], os.path.basename(f)[:-4]
        for kind in ('player', 'recorder'):
            build(f, f'players/{cat}-{name}.{kind}.js', kind)
else:
    build(sys.argv[1], sys.argv[2], sys.argv[3] if len(sys.argv) > 3 else 'player')

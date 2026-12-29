"""Shared by evolve.py, starts.py and extend.py. Run everything from the repo root after `make search`."""
import glob, os, re, subprocess

SEARCH, LEAD = 'build/search', 'build/lead'


def header(f):
    """(steps, pre) of a run file, or None. Steps are negative for an unfinished run."""
    try:
        t, p, _ = open(f).read().split()
        return int(t), int(p)
    except Exception:
        return None


def expand(patterns):
    return [f for p in patterns for f in sorted(glob.glob(p)) if header(f) and header(f)[0] > 0]


def leads(files):
    """step -> [(metres + 0.5 s of speed, pause ticks so far, file)], best first."""
    table = {}
    for i in range(0, len(files), 200):
        out = subprocess.run([LEAD] + files[i:i + 200], capture_output=True, text=True).stdout
        for line in out.split('\n'):
            q = line.split()
            if len(q) == 4:
                table.setdefault(int(q[0]), []).append((float(q[1]), int(q[2]), q[3]))
    return {t: sorted(v, reverse=True) for t, v in table.items()}


def search(out, timeout, **options):
    """Runs one beam search. -> (steps, pause ticks) if it reached the goal, else None."""
    os.makedirs(os.path.dirname(out), exist_ok=True)
    args = [SEARCH, f'out={out}'] + [f'{k}={v}' for k, v in options.items()]
    try:
        text = subprocess.run(args, capture_output=True, text=True, timeout=timeout).stdout
    except subprocess.TimeoutExpired:
        return None
    m = re.search(r'GOAL t=(\d+).*?ticks(\d+)', text)
    return (int(m[1]), int(m[2])) if m else None

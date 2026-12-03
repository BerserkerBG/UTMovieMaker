"""Summarises a present test result folder. Per run: the presentation mode,
and over the measured part (the last <seconds> before the game quit):
frame times, the time between frames on the screen, the time from a
frame's start to the screen, and the graphics card's share; plus
MMOpenGL's own lines from the game log.

PresentMon counts a frame's start from the moment the previous frame was
handed over. MMOpenGL then waits for the graphics card (MaxFramesQueued)
before the game reads input, so "input to screen" is start to screen minus
that wait (means, from the log's "waits for the graphics card" line).

    python analyze.py <results folder> [seconds measured, default 30]
"""
import csv, glob, os, re, statistics, sys

def num(x):
    try:
        v = float(x)
        return v if v == v else None
    except (TypeError, ValueError):
        return None

def pct(v, p):
    v = sorted(v)
    return v[min(len(v) - 1, int(len(v) * p / 100))] if v else float('nan')

def line(label, v):
    if v:
        print(f'  {label:<22} mean {statistics.mean(v):7.3f}  50% {pct(v,50):7.3f}  99% {pct(v,99):7.3f}  max {max(v):7.3f} ms')

def main(folder, secs):
    for path in sorted(glob.glob(os.path.join(folder, 'q*.csv'))):
        name = os.path.splitext(os.path.basename(path))[0]
        with open(path, newline='', encoding='utf-8-sig', errors='replace') as f:
            rows = [r for r in csv.DictReader(f) if not r.get('Application', '').lower().startswith('dwm')]
        rows = [r for r in rows if num(r.get('TimeInMs')) is not None]
        if not rows:
            print(f'{name}: no frames recorded')
            continue
        end = max(num(r['TimeInMs']) for r in rows)
        rows = [r for r in rows if end - (secs - 0.5) * 1000 <= num(r['TimeInMs']) <= end - 500]
        modes = {}
        for r in rows:
            modes[r.get('PresentMode', '?')] = modes.get(r.get('PresentMode', '?'), 0) + 1
        ft = [x for x in (num(r.get('MsBetweenPresents')) for r in rows) if x is not None]
        # a frame's start (its game work) to the screen
        lat = []
        for r in rows:
            t, shown, start = num(r.get('TimeInMs')), num(r.get('MsUntilDisplayed')), num(r.get('CPUStartTimeInMs'))
            if None not in (t, shown, start):
                lat.append(t + shown - start)
        gpu = [x for x in (num(r.get('MsGPULatency')) for r in rows) if x is not None]
        shown_n = sum(1 for r in rows if num(r.get('MsUntilDisplayed')) is not None)
        print(f'{name}: {len(rows)} frames measured, {shown_n} shown; ' + ', '.join(f'{k} {v}' for k, v in modes.items()))
        disp = [x for x in (num(r.get('MsBetweenDisplayChange')) for r in rows) if x is not None]
        line('frame time', ft)
        line('on screen', disp)
        line('start to screen', lat)
        line('GPU latency', gpu)
        log = os.path.join(folder, f'PresentTest-{name}.log')
        wait = 0.0
        if os.path.exists(log):
            with open(log, encoding='utf-8-sig', errors='replace') as f:
                for l in f:
                    m = re.search(r'MMOpenGL: (last \d+ frames.*|waits for the graphics card.*|frames reach the screen through.*|DXGI presentation.*|DXGI present steps.*)', l)
                    if m:
                        print('  ' + m.group(1).strip())
                    w = re.search(r'waits for the graphics card .*?: mean ([0-9.]+) ms', l)
                    if w:
                        wait = float(w.group(1))
        if lat:
            print(f'  input to screen        about {statistics.mean(lat) - wait:.3f} ms (start to screen {statistics.mean(lat):.3f} - wait {wait:.3f})')

if __name__ == '__main__':
    main(sys.argv[1], float(sys.argv[2]) if len(sys.argv) > 2 else 30.0)

#!/usr/bin/env python3
# Compares two dumps (reference vs C port, tests/lockstep.sh) line by line: state lines field by
# field (dl= is the frame's draw-log hash), event lines as text. With --draws, a frame whose dl
# differs also shows its first differing draw lines from the two draw logs. Prints the first
# differing frame with what differs, a few following differences, and a one-line verdict.
# Exit 0 when identical over the common frames.
# Usage: lockdiff.py REF_DUMP C_DUMP [--draws REF_DRAWS C_DRAWS] [--max N]
import sys


def load(path):
    states, events = {}, {}
    with open(path) as f:
        for line in f:
            line = line.rstrip('\n')
            head, _, rest = line.partition(' ')
            if not head.isdigit():
                continue
            n = int(head)
            if rest.startswith('events: '):
                events[n] = rest[8:]
                continue
            fields = []
            i = 0
            # "key=value" items; values may be quoted strings with spaces, or [lists]
            while i < len(rest):
                j = rest.index('=', i)
                key = rest[i:j]
                k = j + 1
                if k < len(rest) and rest[k] == '"':
                    e = rest.index('"', k + 1) + 1
                elif k < len(rest) and rest[k] == '[':
                    e = rest.index(']', k) + 1
                else:
                    e = rest.find(' ', k)
                    if e < 0:
                        e = len(rest)
                    if key == 'music':
                        pass
                fields.append((key, rest[k:e]))
                i = e + 1
            states[n] = [(k, v) for k, v in fields if k != 'draw']
    return states, events


def load_draws(path):
    frames, cur = {}, None
    with open(path, encoding='utf-8', errors='replace') as f:
        for line in f:
            line = line.rstrip('\n')
            if line.startswith('F '):
                cur = frames.setdefault(int(line[2:]), [])
            elif cur is not None:
                cur.append(line)
    return frames


def draw_diffs(a, b, n=3):
    out = []
    for i in range(max(len(a), len(b))):
        x = a[i] if i < len(a) else '(none)'
        y = b[i] if i < len(b) else '(none)'
        if x != y:
            out.append(f'draw {i}: ref {x}\n               c   {y}')
            if len(out) == n:
                break
    if len(a) != len(b):
        out.append(f'draw count: ref {len(a)} c {len(b)}')
    return out


def main():
    args = sys.argv[1:]
    limit, draws = 5, None
    if '--max' in args:
        i = args.index('--max'); limit = int(args[i + 1]); del args[i:i + 2]
    if '--draws' in args:
        i = args.index('--draws'); draws = (load_draws(args[i + 1]), load_draws(args[i + 2])); del args[i:i + 3]
    ref_s, ref_e = load(args[0])
    c_s, c_e = load(args[1])
    frames = sorted(set(ref_s) & set(c_s))
    reports = 0
    first = None
    for n in frames:
        a, b = ref_s[n], c_s[n]
        diffs = []
        da, db = dict(a), dict(b)
        for k, v in a:
            if db.get(k) != v:
                diffs.append(f'{k}: ref={v} c={db.get(k)}')
        for k, v in b:
            if k not in da:
                diffs.append(f'{k}: ref=- c={v}')
        if draws and da.get('dl') != db.get('dl'):
            diffs += draw_diffs(draws[0].get(n, []), draws[1].get(n, []))
        if ref_e.get(n, '') != c_e.get(n, ''):
            diffs.append(f'events: ref="{ref_e.get(n, "")}" c="{c_e.get(n, "")}"')
        if diffs:
            if first is None:
                first = n
            if reports < limit:
                print(f'frame {n}:')
                for d in diffs:
                    print('   ', d)
            reports += 1
    if not frames:
        print('no common frames')
        return 2
    if first is None:
        print(f'identical: frames {frames[0]}-{frames[-1]} ({len(frames)} frames)')
        return 0
    print(f'first difference at frame {first}; {reports} of {len(frames)} frames differ '
          f'(identical: frames {frames[0]}-{first - 1})')
    return 1


if __name__ == '__main__':
    sys.exit(main())

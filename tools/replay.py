#!/usr/bin/env python3
"""Parse SOCCER2V2-REPLAY 2 text: timeline of kicks/goals, per-player kick stats.

Usage:
  python3 replay.py <replay.txt>

The replay format is the official contestant-kit text format (CFG/PLAYER/S/EV/END lines).
This script needs only the Python standard library.
"""
import sys, re, math, collections

def parse(path):
    cfg = {}; players = {}; states = {}; acts = {}; evs = []; end = None
    with open(path, encoding='utf-8', errors='replace') as f:
        for line in f:
            line = line.rstrip('\n')
            if line.startswith('CFG '):
                for tok in line[4:].split():
                    if '=' in tok:
                        k, v = tok.split('=', 1); cfg[k] = v
            elif line.startswith('PLAYER '):
                _, idx, team, num, name = line.split(' ', 4)
                players[int(idx)] = (team, int(num), name)
            elif line.startswith('S '):
                p = line.split()
                t = int(p[1])
                states[t] = dict(score=(int(p[2]), int(p[3])), ball=tuple(map(int, p[4:8])),
                                 pl=[tuple(map(int, p[8+5*i:13+5*i])) for i in range(4)])
            elif line.startswith('EV '):
                p = line.split(); evs.append((int(p[1]), p[2], p[3:]))
            elif line.startswith('END '): end = line
    return cfg, players, states, evs, end

def main():
    if len(sys.argv) != 2:
        print("usage: python3 replay.py <replay.txt>", file=sys.stderr)
        raise SystemExit(2)
    cfg, players, states, evs, end = parse(sys.argv[1])
    print("players:", players)
    print("END:", end)
    goals = [e for e in evs if e[1] == 'goal']
    kickoffs = [e for e in evs if e[1] == 'kickoff']
    kicks = [e for e in evs if e[1] == 'kick']
    print(f"steps={len(states)} goals={len(goals)} kickoffs={len(kickoffs)} kicks={len(kicks)}")
    # goal times
    print("goal times:", [(t, e[2][0], states[t]['score']) for t, k, e in goals][:40])
    # kick stats per player
    per = collections.defaultdict(lambda: dict(n=0, fwd=0, back=0, lateral=0, speed=[], near_goal=0))
    for t, k, e in kicks:
        p = int(e[0]); kx, ky = int(e[1]), int(e[2])
        st = states.get(t)
        if not st: continue
        d = per[p]
        d['n'] += 1
        sp = math.hypot(kx, ky); d['speed'].append(sp)
        # field coords: player 0,1 attack +x; 2,3 attack -x
        forward = kx if p < 2 else -kx
        if forward > 0.35*sp: d['fwd'] += 1
        elif forward < -0.35*sp: d['back'] += 1
        else: d['lateral'] += 1
        goal_x = 12000 if p < 2 else 0
        if abs(goal_x - st['ball'][0]) < 3500: d['near_goal'] += 1
    for p in sorted(per):
        d = per[p]
        print(f"p{p} {players.get(p)}: kicks={d['n']} fwd={d['fwd']} back={d['back']} lat={d['lateral']} "
              f"avg_speed={sum(d['speed'])/max(1,len(d['speed'])):.0f} near_goal={d['near_goal']}")
    # first 30 kick events with context
    print("\nfirst 30 kicks: t player vec speed ball_from goal_dist")
    for t, k, e in kicks[:30]:
        p = int(e[0]); kx, ky = int(e[1]), int(e[2]); st = states.get(t)
        if not st: continue
        goal_x = 12000 if p < 2 else 0
        b = st['ball']
        print(f"  t={t:4d} p{p} vec=({kx:5d},{ky:5d}) sp={math.hypot(kx,ky):5.0f} ball=({b[0]},{b[1]}) dist_goal={abs(goal_x-b[0])}")

if __name__ == '__main__':
    main()

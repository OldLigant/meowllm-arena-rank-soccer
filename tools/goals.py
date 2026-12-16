#!/usr/bin/env python3
"""Print goal context from a replay: last N kicks before each goal, and positions at the goal.

Usage:
  python3 goals.py <replay.txt> [nctx]

nctx defaults to 3. Depends only on replay.py (Python standard library).
"""
import os, sys, math
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from replay import parse

def main(path, nctx=3):
    cfg, players, states, evs, end = parse(path)
    print("players:", {k:v[2] for k,v in players.items()}, "END:", end)
    kicks = [(t,e) for t,k,e in evs if k=='kick']
    goals = [(t,e) for t,k,e in evs if k=='goal']
    # map: EV goal <team> <last_touch> <scoreA> <scoreB> <mask>
    print(f"goals={len(goals)}")
    for gt, ge in goals:
        team = ge[0]; scorer = ge[1]; sc = (ge[2], ge[3])
        prev = [ (t,e) for (t,e) in kicks if t <= gt ][-nctx:]
        print(f"\nGOAL t={gt} team={team} last_touch={scorer} score={sc}")
        for t,e in prev:
            p=int(e[0]); kx,ky=int(e[1]),int(e[2])
            st=states.get(t)
            b=st['ball'] if st else (0,0,0,0)
            pp=st['pl'][p] if st else (0,0,0,0,0)
            print(f"   kick t={t} p{p} ({players.get(p,(0,0,'?'))[2][:8]}) from=({pp[0]},{pp[1]}) ball=({b[0]},{b[1]}) vec=({kx},{ky}) |v|={math.hypot(kx,ky):.0f}")
        st=states.get(gt)
        if st: print("   at goal: ball", st['ball'][:2], "pl", [p[:2] for p in st['pl']])

if __name__=='__main__':
    if len(sys.argv) < 2:
        print("usage: python3 goals.py <replay.txt> [nctx]", file=sys.stderr)
        raise SystemExit(2)
    main(sys.argv[1], int(sys.argv[2]) if len(sys.argv)>2 else 3)

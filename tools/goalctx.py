#!/usr/bin/env python3
"""Goal context vs keeper: projected crossing y and keeper distance at each goal.

For each goal, take the last kick before it, project the ball to the goal line, and report
the defending keeper's distance to the projected crossing point. Intended for quick
forensics ("was the keeper near the shot line?").

Usage:
  python3 goalctx.py <replay.txt>

Depends only on replay.py (Python standard library).
"""
import os, sys, math
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from replay import parse

def main(path):
    cfg, players, states, evs, end = parse(path)
    kills=[(t,e) for t,k,e in evs if k=='kick']
    goals=[(t,e) for t,k,e in evs if k=='goal']
    print("END",end,"goals",len(goals))
    rows=[]
    for gt,ge in goals:
        team=int(ge[0])
        prev=[x for x in kills if x[0]<gt]
        if not prev: continue
        t,e=prev[-1]
        p=int(e[0]); kx,ky=int(e[1]),int(e[2])
        st=states.get(t)
        if not st: continue
        b=st['ball']
        gx = 12000 if team==0 else 0
        # crossing y at goal line
        if abs(kx)<1: continue
        tt=(gx-b[0])/kx
        if tt<0: continue
        cy=b[1]+ky*tt
        # defending keeper: deeper player of other team
        other=[2,3] if team==0 else [1,0]
        # 防守方门将 = 更靠近本方球门的人（team0 攻 12000，team1 攻 0）
        if team==0:
            dk = other[0] if st['pl'][other[0]][0] > st['pl'][other[1]][0] else other[1]
        else:
            dk = other[0] if st['pl'][other[0]][0] < st['pl'][other[1]][0] else other[1]
        kp=st['pl'][dk]
        d_keeper_to_cross=math.hypot(kp[0]-gx, kp[1]-cy)
        d_ball_to_goal=abs(gx-b[0])
        flight=abs(gx-b[0])/max(1,abs(kx))
        rows.append((d_ball_to_goal, flight, d_keeper_to_cross, cy, kp[0], kp[1]))
    rows.sort(key=lambda r:r[0])
    for r in rows:
        print(f"dist={r[0]:5.0f} flight={r[1]:4.1f} keeper_to_cross={r[2]:5.0f} cross_y={r[3]:5.0f} keeper=({r[4]:.0f},{r[5]:.0f})")
    if rows:
        import statistics
        print("median dist",statistics.median(x[0] for x in rows),
              "median keeper_to_cross",statistics.median(x[2] for x in rows),
              "median flight",statistics.median(x[1] for x in rows))
        open_net=sum(1 for x in rows if x[2]>900)
        print(f"keeper >900 from crossing: {open_net}/{len(rows)}")

if __name__=='__main__':
    if len(sys.argv) != 2:
        print("usage: python3 goalctx.py <replay.txt>", file=sys.stderr)
        raise SystemExit(2)
    main(sys.argv[1])

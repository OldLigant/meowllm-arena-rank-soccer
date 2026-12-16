#!/usr/bin/env python3
"""Restart-conversion analyzer: the match as a two-state Markov chain.

Every goal is followed by a kickoff for the conceding team (KICKOFF=conceder), so a match
can be viewed as the sequence of goals g1..gn; after g_i the conceder restarts. Define
    p_A = P(next goal is A | previous goal was B)   (A's "response after conceding")
    p_B = P(next goal is B | previous goal was A)
Then the stationary score ratio is p_A / p_B (validated on ladder replays: the median
|log(pred/actual)| is small, ~0.03-0.09 depending on the sample). So p is a key skill
statistic: "can you score the next goal after you concede?". We call it restart
conversion (own kickoff -> next goal).

Usage:
  python3 conv.py --dir replays/                  # analyze all *.txt replays in ./replays
  python3 conv.py --dir replays/ --quiet
  python3 conv.py --dir replays/ --meta-dir matches/ --by-bot   # per-bot aggregation

Inputs are SOCCER2V2-REPLAY 2 text files (e.g. saved by the official contestant-kit's
play.py --replay or rank_cli.py replay). No replays are bundled: point --dir at your own.
For --by-bot, --meta-dir must contain *.jsonl match metadata with fields match_id,
seats[].bot_id, and optionally score. When match scores are available (via metadata),
the script also prints the median |log(pred/actual)| error of the score-ratio identity.
"""
import argparse, glob, json, math, os, sys, collections, statistics

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from replay import parse  # noqa: E402


def load_meta(meta_dir):
    meta = {}
    for f in glob.glob(os.path.join(meta_dir, "*.jsonl")):
        for line in open(f, encoding="utf-8"):
            line = line.strip()
            if not line:
                continue
            m = json.loads(line)
            if "match_id" in m:
                meta[m["match_id"]] = m
    return meta


def match_stats(path, meta=None):
    cfg, players, states, evs, end = parse(path)
    goals = [(t, int(e[0])) for t, k, e in evs if k == "goal"]
    kos = [(t, int(e[0])) for t, k, e in evs if k == "kickoff"]
    # transition counts: trans[prev_scorer][next_scorer]
    trans = [[0, 0], [0, 0]]
    earlier = None
    for t, team in goals:
        if earlier is not None:
            trans[earlier][team] += 1
        earlier = team
    # row r = previous goal scored by r ; col c = next goal scored by c
    n0 = sum(trans[0]); n1 = sum(trans[1])
    pA = trans[1][0] / n1 if n1 else None   # next goal A given previous B (A responds after conceding)
    pB = trans[0][1] / n0 if n0 else None   # next goal B given previous A
    names = {0: players.get(0, (0, 0, "?"))[2], 1: players.get(2, (0, 0, "?"))[2]}
    mid = os.path.basename(path)
    if mid.endswith(".txt"):
        mid = mid[:-4]
    score = None
    if meta and mid in meta:
        score = meta[mid].get("score")
    return dict(mid=mid, pA=pA, pB=pB, nA=n1, nB=n0, trans=trans, names=names, score=score,
                goals=len(goals), kos=len(kos), end=end)


def main():
    ap = argparse.ArgumentParser(description="Restart-conversion (two-state Markov chain) analyzer for 2v2 soccer replays")
    ap.add_argument("--dir", default="replays", help="directory of *.txt replays (default: ./replays)")
    ap.add_argument("--meta-dir", default=None, help="optional directory of *.jsonl match metadata (for scores / --by-bot)")
    ap.add_argument("--by-bot", action="store_true", help="aggregate restart conversion per bot (requires --meta-dir)")
    ap.add_argument("--quiet", action="store_true", help="only print the summary")
    a = ap.parse_args()
    if a.by_bot and not a.meta_dir:
        ap.error("--by-bot requires --meta-dir")
    meta = load_meta(a.meta_dir) if a.meta_dir else {}
    paths = sorted(glob.glob(os.path.join(a.dir, "*.txt")))
    if not paths:
        raise SystemExit(f"no *.txt replays found in {a.dir!r} (pass --dir; see --help)")

    rows = []
    for path in paths:
        st = match_stats(path, meta)
        rows.append(st)
        if a.quiet:
            continue
        def fmt(x):
            return "  -  " if x is None else f"{x:.2f}"
        line = f"{st['mid']} pA={fmt(st['pA'])}(n{st['nA']}) pB={fmt(st['pB'])}(n{st['nB']}) goals={st['goals']}"
        if st["score"] and st["pA"] is not None and st["pB"] and st["score"][1] > 0:
            pred = st["pA"] / st["pB"]
            actual = st["score"][0] / st["score"][1]
            line += f" pred={pred:.2f} actual={actual:.2f} score={st['score']}"
        line += f" {st['names'][0][:14]} vs {st['names'][1][:14]}"
        print(line)

    errs = []
    for st in rows:
        if st["score"] and st["pA"] is not None and st["pB"] and st["score"][1] > 0:
            errs.append(abs(math.log(max(1e-3, st["pA"] / st["pB"])) - math.log(st["score"][0] / st["score"][1])))
    if errs:
        print(f"\nmatches={len(rows)}  median |log(pred/actual)| = {statistics.median(errs):.3f}  (0 = exact)")
    else:
        print(f"\nmatches={len(rows)}  (no match scores available; pass --meta-dir with a 'score' field to compute score-ratio error)")

    if a.by_bot:
        pool = collections.defaultdict(lambda: [0, 0])  # bot -> [converted, restarts]
        for path in paths:
            st = match_stats(path)
            if st["mid"] not in meta:
                continue
            seats = meta[st["mid"]].get("seats", [])
            if len(seats) != 2:
                continue
            tr = st["trans"]
            # seat0 bot responds after B scores: trans[1][0] of sum(trans[1])
            b0 = seats[0].get("bot_id"); b1 = seats[1].get("bot_id")
            if b0:
                pool[b0][0] += tr[1][0]; pool[b0][1] += sum(tr[1])
            if b1:
                pool[b1][0] += tr[0][1]; pool[b1][1] += sum(tr[0])
        for b, (num, den) in sorted(pool.items(), key=lambda kv: -kv[1][0] / max(1, kv[1][1])):
            if den < 3:
                continue
            print(f"{b} restarts={den:4d} conv={num/den:.2f}")


if __name__ == "__main__":
    main()

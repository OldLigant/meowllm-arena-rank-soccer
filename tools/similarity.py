#!/usr/bin/env python3
"""Behavioral similarity check against the official sparring bot.

Compiles a bot source (or uses a prebuilt binary), plays two fixed fixtures against the
kit's baseline bot, and compares the 6-D positions (ball + the two "our" players) frame by
frame with the official sparring bot on the same seeds/steps. Reports the fraction of
"similar frames" (sum of absolute coordinate differences < 1200). The ladder's
anti-plagiarism red line is 90% similar behavior frames; this is a lightweight local
self-check, not the official check.

Usage:
  python3 similarity.py <bot.cpp|bot_binary> [--kit PATH]
  SOCCER_KIT=/path/to/contestant-kit python3 similarity.py mainline-1/releases/1.10.0/source.cpp

Requires the official contestant-kit to be initialized first:
  python3 <kit>/build.py --init
It writes temporary replays/binaries in a temp directory and cleans them up.
"""
import argparse, os, subprocess, sys, tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
from replay import parse  # noqa: E402


def find_kit(explicit=None):
    candidates = []
    if explicit:
        candidates.append(Path(explicit))
    env = os.environ.get("SOCCER_KIT")
    if env:
        candidates.append(Path(env))
    candidates += [HERE.parent.parent / "contestant-kit", Path.cwd() / "contestant-kit",
                   Path.cwd().parent / "contestant-kit", HERE.parent / "contestant-kit"]
    for c in candidates:
        if (c / "soccer.hpp").is_file() and (c / "build.py").is_file():
            return c.resolve()
    raise SystemExit("找不到 official contestant-kit：请把它放在 opensource/ 的同级目录（../contestant-kit）、"
                     "设置 SOCCER_KIT，或传 --kit。")


def preflight_replay(kit, bot, seed, steps, out):
    arena = kit / "build" / "arena_soccer"
    baseline = kit / "build" / "baseline"
    for p in (arena, baseline):
        if not p.is_file():
            raise SystemExit(f"找不到 {p}；请先运行：python3 {kit}/build.py --init")
    cmd = [str(arena), "--seed", str(seed), "--steps", str(steps),
           "--bot", str(bot), "--name", "me", "--bot", str(bot), "--name", "me",
           "--bot", str(baseline), "--name", "base", "--bot", str(baseline), "--name", "base",
           "--team-name", "me", "--team-name", "base", "--replay", str(out)]
    r = subprocess.run(cmd, capture_output=True, text=True)
    if r.returncode != 0:
        raise SystemExit(f"arena 运行失败（seed={seed}）：{r.stderr[:500]}")


def positions(path):
    cfg, players, states, evs, end = parse(path)
    out = []
    for t in sorted(states):
        st = states[t]
        out.append((st['ball'][0], st['ball'][1]) + tuple(v for p in st['pl'][:2] for v in p[:2]))
    return out


def main():
    ap = argparse.ArgumentParser(description="Behavioral similarity self-check vs the official sparring bot")
    ap.add_argument("bot", help="bot source (.cpp) or executable")
    ap.add_argument("--kit", default=None, help="path to contestant-kit (default: $SOCCER_KIT or ../contestant-kit)")
    ap.add_argument("--seeds", default="11011:200,17171:200", help="comma-separated seed:steps fixtures")
    a = ap.parse_args()
    kit = find_kit(a.kit)
    sparring = kit / "build" / "sparring"
    if not sparring.is_file():
        raise SystemExit(f"找不到 {sparring}；请先运行：python3 {kit}/build.py --init")
    bot = Path(a.bot)
    if not bot.is_file():
        raise SystemExit(f"找不到 bot：{a.bot}")
    fixtures = []
    for part in a.seeds.split(","):
        try:
            seed, steps = part.split(":")
            fixtures.append((int(seed), int(steps)))
        except ValueError:
            ap.error("--seeds 格式应为 seed:steps,seed:steps")

    with tempfile.TemporaryDirectory(prefix="sim-") as td:
        td = Path(td)
        botbin = bot
        if bot.suffix == ".cpp":
            out = td / "bot_under_test"
            r = subprocess.run([sys.executable, str(kit / "build.py"), str(bot.resolve()), "-o", str(out)],
                               capture_output=True, text=True)
            if r.returncode != 0 or not out.exists():
                print("compile failed:", r.stdout[-500:], r.stderr[-500:], file=sys.stderr)
                raise SystemExit(3)
            botbin = out
        for seed, steps in fixtures:
            a_txt = td / f"ours_{seed}.txt"
            b_txt = td / f"spar_{seed}.txt"
            preflight_replay(kit, botbin, seed, steps, a_txt)
            preflight_replay(kit, sparring, seed, steps, b_txt)
            A = positions(a_txt); B = positions(b_txt)
            n = min(len(A), len(B))
            if n == 0:
                print(f"seed={seed} steps=0 (empty replay?)")
                continue
            close = 0
            for i in range(n):
                d = sum(abs(A[i][j] - B[i][j]) for j in range(6))
                if d < 1200:
                    close += 1
            print(f"seed={seed} steps={n} 相似帧(6维坐标差和<1200)={100*close/n:.1f}%")
    print("说明：这是自检启发式（相似帧占比），不是官方反抄袭判定；红线参考值 90%。")


if __name__ == "__main__":
    main()

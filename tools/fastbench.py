#!/usr/bin/env python3
"""Fast in-process bench against the three official kit sparring levels.

Compiles a bot source together with eval_inproc.cpp and the kit's train/bots.hpp
(no arena, no IPC), then runs each opponent alias for N seeds with mirror seats.

Usage:
  python3 fastbench.py ../mainline-1/releases/1.10.0/source.cpp --seeds 8
  python3 fastbench.py a.cpp b.cpp --seeds 64 --jobs 6
  python3 fastbench.py bot.cpp --seeds 64 --base 20000 --json-out /tmp/fb.json

Opponent aliases (from contestant-kit/train/bots.hpp):
  baseline -> plan16   (weight 0.25)
  midfield -> plan32_b1.5 (weight 0.35)
  sparring -> pro_b0_n128 (weight 0.40)
SCORE = 0.25*wr(baseline) + 0.35*wr(midfield) + 0.40*wr(sparring)
        + 0.02 * mean(goal difference)
This is a fast local gate, NOT a ladder predictor (G1 history: local metrics misled on
behavior-level changes; only ladder submissions are decisive).

Requirements:
  - g++ (C++17)
  - official contestant-kit unpacked (soccer.hpp and train/bots.hpp); find it via --kit,
    $SOCCER_KIT, or a sibling ../contestant-kit. Run "python3 <kit>/build.py --init" is
    NOT required for fastbench (eval_inproc compiles only train/bots.hpp), but the kit
    sources must be present.
Build cache: tools/fb_bin/ (override with $SOCCER_FB_BIN); safe to delete.
"""
import argparse, hashlib, json, os, subprocess, sys
from pathlib import Path
import concurrent.futures as cf

HERE = Path(__file__).resolve().parent
INPROC = HERE / "eval_inproc.cpp"
ALIAS = {"baseline": "plan16", "midfield": "plan32_b1.5", "sparring": "pro_b0_n128"}
WEIGHTS = {"baseline": 0.25, "midfield": 0.35, "sparring": 0.40}
CXX = os.environ.get("CXX", "g++")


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
        if (c / "soccer.hpp").is_file() and (c / "train" / "bots.hpp").is_file():
            return c.resolve()
    raise SystemExit("找不到 official contestant-kit（需要 soccer.hpp 与 train/bots.hpp）：请把它放在 "
                     "opensource/ 的同级目录（../contestant-kit）、设置 SOCCER_KIT，或传 --kit。")


def build(bot: Path, kit: Path, out_dir: Path) -> Path:
    if not bot.is_file():
        raise SystemExit(f"找不到 bot 源码：{bot}")
    out_dir.mkdir(parents=True, exist_ok=True)
    digest = hashlib.sha256(str(bot.resolve()).encode("utf-8")).hexdigest()[:10]
    out = out_dir / (bot.stem + "_" + digest)
    cmd = [CXX, "-std=c++17", "-O2", "-I" + str(HERE), "-I" + str(kit),
           '-DBOT_SRC="' + str(bot.resolve()) + '"', str(INPROC), "-o", str(out)]
    r = subprocess.run(cmd, capture_output=True, text=True)
    if r.returncode != 0:
        print(r.stderr[:1200], file=sys.stderr)
        raise SystemExit("compile failed: " + str(bot))
    return out


def run(exe: Path, opp: str, seed_base: int, count: int):
    r = subprocess.run([str(exe), opp, "1200", str(seed_base), str(count), "1"],
                       capture_output=True, text=True, timeout=1800)
    if r.returncode != 0:
        raise SystemExit(f"eval_inproc failed for {opp}: {r.stderr[:500]}")
    rows = []
    for line in r.stdout.strip().splitlines():
        p = line.split()
        if len(p) < 5:
            continue
        try:
            rows.append((int(p[2]), int(p[3])))
        except ValueError:
            pass
    return rows


def bench(bot: Path, kit: Path, seeds: int, jobs: int, base: int, out_dir: Path):
    exe = build(bot, kit, out_dir)
    results = {}
    if jobs > 1:
        with cf.ThreadPoolExecutor(max_workers=min(jobs, len(ALIAS))) as pool:
            futs = {name: pool.submit(run, exe, alias, base, seeds) for name, alias in ALIAS.items()}
            for name in ALIAS:
                results[name] = futs[name].result()
    else:
        for name, alias in ALIAS.items():
            results[name] = run(exe, alias, base, seeds)

    out = {}
    score = 0.0
    gd = 0.0
    for name in ALIAS:
        rows = results[name]
        n = len(rows) or 1
        w = sum(1 for a, b in rows if a > b)
        d = sum(1 for a, b in rows if a == b)
        l = sum(1 for a, b in rows if a < b)
        gf = sum(a for a, b in rows) / n
        ga = sum(b for a, b in rows) / n
        wr = (w + 0.5 * d) / n
        out[name] = {"n": len(rows), "w": w, "d": d, "l": l, "wr": round(wr, 3),
                     "gf": round(gf, 2), "ga": round(ga, 2)}
        score += WEIGHTS[name] * wr
        gd += gf - ga
        print(f"  {name:9s} n={len(rows):3d} W={w:2d} D={d:2d} L={l:2d} wr={wr:.3f} GF={gf:5.2f} GA={ga:5.2f}")
    score += 0.02 * gd / len(ALIAS)
    return score, out


def main():
    ap = argparse.ArgumentParser(description="Fast in-process bench vs the three official kit sparring levels")
    ap.add_argument("bots", nargs="+", help="bot source file(s) (.cpp)")
    ap.add_argument("--seeds", type=int, default=64, help="seeds per opponent; each seed is played mirrored (2 games), default 64")
    ap.add_argument("--jobs", type=int, default=6, help="parallel opponent runs (1 = sequential); default 6")
    ap.add_argument("--json-out", default=None, help="write results JSON to this path")
    ap.add_argument("--base", type=int, default=20000, help="first seed (default 20000)")
    ap.add_argument("--kit", default=None, help="path to contestant-kit (default: $SOCCER_KIT or ../contestant-kit)")
    a = ap.parse_args()
    kit = find_kit(a.kit)
    out_dir = Path(os.environ.get("SOCCER_FB_BIN", str(HERE / "fb_bin")))
    results = {}
    for b in a.bots:
        print(f"== {b} (seeds={a.seeds}) ==")
        s, o = bench(Path(b), kit, a.seeds, a.jobs, a.base, out_dir)
        print(f"SCORE={s:.4f}")
        results[b] = {"score": round(s, 4), "opps": o}
    if a.json_out:
        Path(a.json_out).write_text(json.dumps(results, indent=1), encoding="utf-8")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

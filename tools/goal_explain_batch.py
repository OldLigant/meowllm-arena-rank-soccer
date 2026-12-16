"""Verify and aggregate goal_explain reports from explicitly sided replays.

Standalone usage (Python standard library only):
  python3 goal_explain_batch.py --binary /tmp/goal_explain \\
      --replay A game-left.txt --replay B game-right.txt.gz \\
      --output /tmp/goals.json --window 60 --stride 8

Optional --league-manifest accepts a JSON manifest with schema_version=1 and games[]
(the private league tool that produces it is not part of this package).
"""

import argparse
from collections import Counter
from dataclasses import dataclass
import gzip
import hashlib
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import zlib


@dataclass(frozen=True)
class ReplayInput:
    path: Path
    side: str
    opponent: str | None = None
    seed: int | None = None
    digest: str | None = None
    goals_against: int | None = None


def league_replays(path):
    manifest = json.loads(path.read_text(encoding="utf-8"))
    if not isinstance(manifest, dict) or manifest.get("schema_version") != 1 or not isinstance(manifest.get("games"), list):
        raise ValueError("联赛回放清单应使用 schema_version=1 和 games 数组")
    inputs = []
    skipped = 0
    for index, game in enumerate(manifest["games"]):
        if not isinstance(game, dict) or type(game.get("faulty")) is not bool or type(game.get("swap")) is not bool:
            raise ValueError(f"games[{index}] 缺少布尔型 faulty / swap")
        if game["faulty"]:
            skipped += 1
            continue
        name = game.get("replay")
        if not isinstance(name, str) or not name or Path(name).name != name or name in {".", ".."}:
            raise ValueError(f"games[{index}] 缺少同目录下的回放文件名")
        inputs.append(ReplayInput(
            path.parent / name, "B" if game["swap"] else "A", game.get("opp"), game.get("seed"),
            game.get("digest"), game.get("ga"),
        ))
    return inputs, skipped


def explain(replay, args):
    row = {"path": str(replay.path.absolute()), "our_team": replay.side, "opponent": replay.opponent}
    with tempfile.TemporaryDirectory(prefix="goal-explain-") as tmp:
        output = Path(tmp) / "goals.json"
        command = [
            str(args.binary), "-", "--our", replay.side, "--our-mode", args.our_mode,
            "--opp-mode", args.opp_mode, "--window", str(args.window), "--stride", str(args.stride),
            "--extra", str(args.extra), "--top", str(args.top), "--json", str(output), "--quiet",
        ]
        try:
            raw = replay.path.read_bytes()
            if replay.path.suffix == ".gz":
                raw = gzip.decompress(raw)
            row["replay_sha256"] = hashlib.sha256(raw).hexdigest()
            process = subprocess.run(command, input=raw, capture_output=True, timeout=args.timeout)
            if process.returncode:
                error = process.stderr.decode("utf-8", errors="replace").strip()
                raise ValueError(f"goal_explain 退出码 {process.returncode}：{error}")
            report = json.loads(output.read_text(encoding="utf-8"))
            if (report.get("schema_version") != 1 or not report.get("replay_verified")
                    or report.get("our_team") != replay.side or report.get("our_mode") != args.our_mode):
                raise ValueError("goal_explain 报告的版本、校验状态或座位与请求不一致")
            for field, expected in (("seed", replay.seed), ("digest", replay.digest)):
                if expected is not None and report[field] != expected:
                    raise ValueError(f"回放的 {field} 与联赛清单不一致")
            if replay.goals_against is not None and len(report["goals"]) != replay.goals_against:
                raise ValueError("回放失球数与联赛清单不一致")
            row["status"] = "policy_mismatch" if report["policy_action_mismatches"] else "ok"
            row["report"] = report
        except (OSError, EOFError, ValueError, KeyError, subprocess.TimeoutExpired, zlib.error) as error:
            row.update(status="failed", error=str(error))
    return row


def summarize(rows, skipped):
    statuses = Counter(row["status"] for row in rows)
    categories = Counter()
    goal_statuses = Counter()
    for row in rows:
        if "report" not in row:
            continue
        for goal in row["report"]["goals"]:
            goal_statuses[goal["status"]] += 1
            if goal["status"] != "prevented":
                continue
            evidence = goal["at_star"]
            for item in evidence["opportunities"]:
                categories[evidence["ball_third"], item["seat"], item["kind"]] += 1
    tested = goal_statuses["prevented"] + goal_statuses["no_prevention"]
    return {
        "replays_requested": len(rows),
        "replays_accepted": statuses["ok"],
        "replays_failed": statuses["failed"],
        "replays_policy_mismatch": statuses["policy_mismatch"],
        "league_faulty_skipped": skipped,
        "goals_observed": sum(goal_statuses.values()),
        "goals_with_usable_scan": tested,
        "goals_with_prevention": goal_statuses["prevented"],
        "prevention_rate_among_usable_scans": goal_statuses["prevented"] / tested if tested else None,
        "goal_statuses": dict(sorted(goal_statuses.items())),
        "opportunities_at_star": [
            {"ball_third": third, "seat": seat, "kind": kind, "goals": count}
            for (third, seat, kind), count in sorted(categories.items())
        ],
    }


def write_report(path, report):
    path.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.NamedTemporaryFile(mode="w", encoding="utf-8", dir=path.parent, delete=False) as stream:
        tmp = Path(stream.name)
        try:
            json.dump(report, stream, ensure_ascii=False, indent=2)
            stream.write("\n")
            stream.close()
            tmp.replace(path)
        finally:
            tmp.unlink(missing_ok=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--binary", type=Path, required=True, help="compiled goal_explain executable")
    parser.add_argument("--replay", action="append", nargs=2, metavar=("SIDE", "PATH"), default=[])
    parser.add_argument("--league-manifest", type=Path, help="manifest.json written by league.py --replay-dir")
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--our-mode", choices=("recorded", "policy"), default="recorded")
    parser.add_argument("--opp-mode", choices=("replay", "greedy"), default="replay")
    parser.add_argument("--window", type=int, default=150)
    parser.add_argument("--stride", type=int, default=4)
    parser.add_argument("--extra", type=int, default=40)
    parser.add_argument("--top", type=int, default=3)
    parser.add_argument("--timeout", type=int, default=600, help="seconds allowed per replay")
    args = parser.parse_args()
    if not args.replay and args.league_manifest is None:
        parser.error("provide --replay SIDE PATH or --league-manifest")
    if min(args.window, args.extra) < 0 or min(args.stride, args.top, args.timeout) < 1:
        parser.error("stride, top and timeout must be positive; window and extra must be nonnegative")
    if any(side not in ("A", "B") for side, _ in args.replay):
        parser.error("replay side must be A or B")

    try:
        args.binary = args.binary.resolve(strict=True)
        inputs = [ReplayInput(Path(path), side) for side, path in args.replay]
        skipped = 0
        input_paths = {args.binary}
        if args.league_manifest is not None:
            manifest = args.league_manifest.resolve(strict=True)
            input_paths.add(manifest)
            league_inputs, skipped = league_replays(manifest)
            inputs.extend(league_inputs)
        seen = set()
        for replay in inputs:
            path = replay.path.resolve()
            key = (path, replay.side)
            if key in seen:
                raise ValueError(f"重复输入：{replay.side} {replay.path}")
            seen.add(key)
            input_paths.add(path)
        if args.output.resolve() in input_paths:
            raise ValueError("输出文件应与输入文件使用不同路径")

        binary_hash = hashlib.sha256(args.binary.read_bytes()).hexdigest()
        rows = [explain(replay, args) for replay in inputs]
        summary = summarize(rows, skipped)
        write_report(args.output, {
            "schema_version": 1,
            "binary": str(args.binary),
            "binary_sha256": binary_hash,
            "league_manifest": str(args.league_manifest) if args.league_manifest else None,
            "parameters": {key: getattr(args, key) for key in (
                "our_mode", "opp_mode", "window", "stride", "extra", "top", "timeout",
            )},
            "summary": summary,
            "replays": rows,
        })
    except (OSError, ValueError) as error:
        parser.error(str(error))

    print(f"已写入 {args.output}，失球 {summary['goals_observed']}，"
          f"有效扫描 {summary['goals_with_usable_scan']}，发现可化解 {summary['goals_with_prevention']}")
    for row in rows:
        if row["status"] != "ok":
            detail = row.get("error", "闭环策略动作与回放不一致")
            print(f"{row['our_team']} {row['path']}：{detail}", file=sys.stderr)
    return int(not rows or summary["replays_failed"] > 0 or summary["replays_policy_mismatch"] > 0
               or summary["goal_statuses"].get("control_failed", 0) > 0)


if __name__ == "__main__":
    sys.exit(main())

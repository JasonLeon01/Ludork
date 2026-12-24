"""Audit selected maps and uniformly sampled passing maps from requests.jsonl."""

import argparse
import json
from collections import Counter
from pathlib import Path
from statistics import mean

from extract import write_json
from mapml.playthrough import pickup_values, simulate
from mapml.presentation import _stats

SOURCES = ("selected", "sample")


def summarize(records):
    counts = Counter(r["status"] for r in records)
    maps = len(records) - counts["no_map"]
    solved = [r for r in records if r["status"] == "solved"]
    return dict(
        requests=len(records),
        maps=maps,
        no_map=counts["no_map"],
        solved=len(solved),
        unsolved=counts["unsolved"],
        exhausted=counts["exhausted"],
        solve_rate=len(solved) / maps if maps else None,
        mean_damage=mean(r["damage"] for r in solved) if solved else None,
        mean_remaining_hp=mean(r["remaining_hp"] for r in solved) if solved else None,
    )


def audit(source, project, budget):
    examples = Path(__file__).resolve().parent / "examples"
    hero = _stats(json.loads((examples / "reference.json").read_bytes()), "hp", "Reference player")
    enemies = json.loads((examples / "enemies.json").read_bytes())
    values = pickup_values(project)
    details = []
    seen = set()
    with source.open(encoding="utf-8-sig") as stream:
        for line_number, line in enumerate(stream, 1):
            case = json.loads(line)
            if case["id"] in seen:
                raise ValueError(f"Duplicate request at line {line_number}")
            seen.add(case["id"])
            row = {key: case[key] for key in ("id", "seed", "scenario", "blocker", "passed")}
            for key in SOURCES:
                if (case[key] is not None) != (case["passed"] > 0):
                    raise ValueError(f"Inconsistent {key} and pass count at line {line_number}")
                row[key] = simulate(case[key], case, hero, enemies, values, budget)
            details.append(row)
    if not details:
        raise ValueError("Expected a nonempty benchmark request log")
    return dict(
        budget=budget,
        reference=hero,
        enemies=enemies,
        pickup_values=values,
        summary={key: summarize([row[key] for row in details]) for key in SOURCES},
        details=details,
    )


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--input", type=Path, required=True, help="One benchmark requests.jsonl")
    parser.add_argument("--project", type=Path, required=True, help="Reference project with items.js and data.js")
    parser.add_argument("--output", type=Path, required=True, help="JSON report with routes and summaries")
    parser.add_argument("--budget", type=int, default=4000, help="Maximum expanded states per map")
    args = parser.parse_args()
    if args.budget < 1:
        parser.error("--budget must be positive")
    if args.input.resolve() == args.output.resolve():
        parser.error("Choose an output separate from the request log")
    try:
        report = audit(args.input, args.project, args.budget)
        write_json(args.output, report)
    except (OSError, ValueError, KeyError, IndexError, TypeError) as exc:
        parser.error(str(exc))
    print(json.dumps(report["summary"], allow_nan=False))


if __name__ == "__main__":
    main()

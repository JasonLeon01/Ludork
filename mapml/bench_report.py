"""Fixed benchmark summaries and stratified, paired request comparisons."""

import json
from collections import Counter, defaultdict

import numpy as np

from extract import output_file, write_json
from .bench_metrics import CANDIDATES

# Direction of deterioration, maximum tolerable increase in risk.
LIMITS = {"failure": (1, 0.02)}
for side in ("candidate", "selected"):
    for feature, direction in (("multi_corridor", 1), ("duplicate", 1), ("guarded_reward", -1)):
        LIMITS[f"{side}_{feature}"] = (direction, 0.05)


def _strata(rows):
    result = defaultdict(list)
    for index, row in enumerate(rows):
        result[f"{row['scenario']}/{int(row['blocker'])}"].append(index)
    return result


def _metrics(rows):
    keys = Counter(row["selected_terrain"] for row in rows if row["passed"])
    for row in rows:
        passing = row["passed"]
        metrics = dict(
            unique_rate=row["unique"] / CANDIDATES,
            pass_rate=passing / CANDIDATES,
            failure=float(not passing),
        )
        if passing:
            metrics["candidate_duplicate"] = 1 - row["unique"] / passing
            # Split a repeated terrain's excess count equally across its occurrences.
            metrics["selected_duplicate"] = 1 - 1 / keys[row["selected_terrain"]]
            for side in ("candidate", "selected"):
                values = row[side + "_metrics"]
                metrics.update({f"{side}_{k}": v for k, v in values.items()})
            if row.get("nearest") is not None:
                distance = row["nearest"]["distance"]
                metrics.update(
                    exact_copy=float(distance == 0),
                    near_copy=float(0 < distance <= 0.05),
                    similarity=1 - distance,
                )
        yield metrics


def _summary(rows):
    metrics = defaultdict(list)
    failures = Counter()
    for row, values in zip(rows, _metrics(rows), strict=True):
        failures.update(row["failures"])
        for key, value in values.items():
            metrics[key].append(value)
    return dict(
        requests=len(rows),
        successful=sum(bool(row["passed"]) for row in rows),
        candidates=CANDIDATES * len(rows),
        passed=sum(row["passed"] for row in rows),
        unique=sum(row["unique"] for row in rows),
        failures=dict(failures),
        averages={key: float(np.mean(values)) for key, values in metrics.items()},
    )


def summarize(rows):
    return dict(
        overall=_summary(rows),
        strata={k: _summary([rows[i] for i in ids]) for k, ids in _strata(rows).items()},
    )


def _compare(base, new):
    # Whole requests, including all failures, are the independent sampling units.
    rng = np.random.default_rng(43218)
    strata = _strata(base)
    draws = np.column_stack([rng.choice(ids, size=(4000, len(ids))) for ids in strata.values()])
    paired = [i for i, (a, b) in enumerate(zip(base, new, strict=True)) if a["passed"] and b["passed"]]
    left, right = list(_metrics(base)), list(_metrics(new))
    # Only common successes contribute to both sides of the selected-layout comparison.
    for rows, values in ((base, left), (new, right)):
        keys = Counter(rows[i]["selected_terrain"] for i in paired)
        for i in paired:
            values[i]["selected_duplicate"] = 1 - 1 / keys[rows[i]["selected_terrain"]]
    differences = {}
    can_estimate = all(len(ids) >= 2 for ids in strata.values())
    for key in ("unique_rate", "pass_rate", *LIMITS):
        a, b = (np.array([v.get(key, np.nan) for v in values]) for values in (left, right))
        valid = np.isfinite(a) & np.isfinite(b)
        if not valid.any():
            differences[key] = dict(n=0, decision="inconclusive")
            continue
        delta = b[valid] - a[valid]
        samples = (b - a)[draws]
        counts = np.isfinite(samples).sum(axis=1)
        boot = np.nansum(samples, axis=1)[counts > 0] / counts[counts > 0]
        lo, hi = np.quantile(boot, [0.025, 0.975])
        decision = "diagnostic"
        if key in LIMITS:
            direction, limit = LIMITS[key]
            min_risk, max_risk = (lo, hi) if direction == 1 else (-hi, -lo)
            decision = "pass" if max_risk <= limit else "fail" if min_risk > limit else "inconclusive"
        if key == "unique_rate":
            decision = "pass" if delta.mean() >= 0.01 and lo > 0 else "fail" if hi < 0 else "inconclusive"
        if not can_estimate and decision != "diagnostic":
            decision = "inconclusive"
        differences[key] = dict(
            n=int(valid.sum()),
            base=float(a[valid].mean()),
            new=float(b[valid].mean()),
            delta=float(delta.mean()),
            ci95=[float(lo), float(hi)],
            decision=decision,
        )
    checks = [differences[k]["decision"] for k in ("unique_rate", *LIMITS)]
    decision = "regressed" if "fail" in checks else "inconclusive" if "inconclusive" in checks else "improved"
    return dict(
        decision=decision,
        requests=len(base),
        both_success=len(paired),
        base_only=sum(bool(a["passed"]) and not b["passed"] for a, b in zip(base, new)),
        new_only=sum(bool(b["passed"]) and not a["passed"] for a, b in zip(base, new)),
        metrics=differences,
    )


def _read(folder):
    config = json.loads((folder / "config.json").read_bytes())
    with (folder / "requests.jsonl").open(encoding="utf-8") as stream:
        rows = [json.loads(line) for line in stream]
    if len(rows) != config["requests"]:
        raise ValueError(f"Incomplete run in {folder}")
    return config, rows


def compare_runs(output, groups, base, new):
    report = {}
    for group in groups:
        ca, a = _read(output / base / group)
        cb, b = _read(output / new / group)
        for field in ("protocol", "cases_sha256", "environment", "candidates", "gallery_sha256", "group"):
            if ca[field] != cb[field]:
                raise ValueError(f"{group} has mismatched {field}")
        if [row["id"] for row in a] != [row["id"] for row in b]:
            raise ValueError(f"{group} has different request IDs")
        report[group] = dict(
            base=ca,
            new=cb,
            overall=_compare(a, b),
            strata={
                key: _compare([a[i] for i in ids], [b[i] for i in ids])
                for key, ids in _strata(a).items()
            },
        )
        print(group, report[group]["overall"]["decision"])
    suffix = groups[0] if len(groups) == 1 else "all"
    name = f"{base}-vs-{new}-{suffix}"
    write_json(output / f"{name}.json", report)
    with output_file(output / f"{name}.md") as out:
        out.write(f"# {base} vs {new}\n\n")
        out.write("Differences and paired 95% intervals are in percentage points (new minus baseline).\n")
        out.write("A duplicate is an excess copy of the same wall geometry after rotation or reflection. "
                  "Candidate duplicates are counted within each passing batch. Selected duplicates are "
                  "counted across all jointly successful requests in the group.\n")
        out.write("An improvement requires at least +1 point in unique rate and a positive lower bound. "
                  "The failure rate may rise by at most 2 points. Corridor and duplicate rates may rise "
                  "by at most 5 points and guarded reward rates may fall by at most 5. "
                  "An interval spanning a limit is inconclusive.\n")
        for group, result in report.items():
            stats = result["overall"]
            out.write(f"\n## {group} · {stats['decision']}\n\n")
            out.write(f"Out of {stats['requests']} requests, both succeeded on {stats['both_success']}, "
                      f"only the baseline on {stats['base_only']} and only the new model on {stats['new_only']}.\n\n")
            out.write("| Metric | Pairs | Baseline | New | Difference | 95% interval | Result |\n")
            out.write("| --- | ---: | ---: | ---: | ---: | ---: | --- |\n")
            for key, row in stats["metrics"].items():
                if not row["n"]:
                    out.write(f"| {key} | 0 | — | — | — | — | inconclusive |\n")
                    continue
                lo, hi = row["ci95"]
                out.write(f"| {key} | {row['n']} | {row['base']:.2%} | {row['new']:.2%} | "
                          f"{100*row['delta']:+.2f} | [{100*lo:+.2f}, {100*hi:+.2f}] | {row['decision']} |\n")

"""Reserve unseen works before training and evaluate labelled hidden cells by work."""

import argparse
import json
from collections import defaultdict
from concurrent.futures import ThreadPoolExecutor
from hashlib import sha256
from pathlib import Path

import numpy as np

from extract import output_file, write_json
from mapml import labels as L
from mapml.bench_cases import GROUPS
from mapml.dataset import _project
from mapml.workers import available_workers


def fingerprint(board):
    # Ignore object substitutions, exit style, rotations and reflections.
    walls = board == L.WALL
    return min(np.packbits(np.rot90(view, k)).tobytes() for view in (walls, walls[::-1]) for k in range(4))


def prepare(args):
    previous = {f.stem.casefold() for f in (args.previous / "reports").glob("*.json")}
    if not previous:
        raise ValueError("Missing previous extraction reports")
    data = {}
    owners = defaultdict(set)
    for group in GROUPS:
        kind, side = group.split("_")
        past = args.baseline / group
        split = json.loads((past / "split.json").read_bytes())
        previous.update(r["project"].casefold() for r in split["records"])
        if split.get("style"):
            previous.add(split["style"]["work"].casefold())
        for board in np.load(past / "grids.npy", allow_pickle=False)[:, 0]:
            owners[fingerprint(board)].add(None)
        root = args.data / kind / side
        projects = sorted(p for p in root.iterdir() if p.is_dir())
        work = {}
        with ThreadPoolExecutor(min(available_workers(), len(projects))) as pool:
            tasks = {p.name: pool.submit(_project, p, kind, int(side)) for p in projects}
            for name, task in tasks.items():
                for path, grid in task.result():
                    owners[fingerprint(grid[0])].add(name)
                    if name.casefold() not in previous:
                        work.setdefault(name, []).append((path.name, grid))
        data[group] = work

    # Do not reserve a work with even one terrain shared with a different work.
    shared = set().union(*(names for names in owners.values() if len(names) > 1))
    selected = set()
    for group in sorted(GROUPS, key=lambda key: len(data[key])):
        names = data[group].keys() - shared
        target = max(1, round(len(names) / 5))
        order = sorted(names, key=lambda name: (name not in selected, sha256(name.encode()).digest()))
        selected.update(order[:target])
    for group, work in data.items():
        entries = [(name, path, grid) for name in sorted(selected & work.keys()) for path, grid in work[name]]
        names = [name for name, _, _ in entries]
        summary = dict(
            new_works=len(work), shared_terrain=len(work.keys() & shared),
            works=sorted(set(names)), maps=len(entries),
            records=[dict(project=name, file=file) for name, file, _ in entries],
        )
        write_json(args.output / group / "test.json", summary)
        if entries:
            with output_file(args.output / group / "test.npy", binary=True) as stream:
                np.save(stream, np.stack([grid for _, _, grid in entries]), allow_pickle=False)
        print(f"{group}: {len(work)} new works, {len(set(names))} reserved, {len(entries)} test maps")
    write_json(args.output / "holdout.json", sorted(selected))


def score_group(test, runs, group, seed):
    import torch
    from torch.nn import functional as F
    from mapml.model import MASK, OPEN, MapModel

    source = test / group
    metadata = json.loads((source / "test.json").read_bytes())
    if not metadata["maps"]:
        return dict(works=0, maps=0, reason="No eligible independent work")
    filename = runs / group / "best.pt"
    state = torch.load(filename, map_location="cpu", weights_only=True)
    config = state["network"]
    if f"{state['kind']}_{config['size']}" != group:
        raise ValueError(f"Checkpoint mismatch: {group}")
    model = MapModel(**config).eval()
    model.load_state_dict(state["weights"])
    grids = torch.from_numpy(np.load(source / "test.npy", allow_pickle=False)).long()
    names = np.array([r["project"] for r in metadata["records"]])
    if len(grids) != len(names):
        raise ValueError("Incomplete holdout data")
    parts = ("terrain", "content", "enemy_rank", "pickup_rank")
    results = dict(works=len(metadata["works"]), maps=len(names), seed=seed,
                   checkpoint=sha256(filename.read_bytes()).hexdigest())
    with torch.inference_mode():
        for mode in ("full", "partial"):
            rng = torch.Generator().manual_seed(seed)
            totals = {key: defaultdict(lambda: np.zeros(3)) for key in parts}
            for start in range(0, len(names), 64):
                chunk = grids[start:start + 64]
                cells, monsters, items = chunk.unbind(1)
                strong = (cells == L.BLOCKER).flatten(1).any(1)
                for rep in range(1 if mode == "full" else 4):
                    hidden = (cells >= 0) & (cells < L.UP)
                    if mode == "partial":
                        hidden &= torch.rand(cells.shape, generator=rng) < 0.5
                    tokens = cells.masked_fill(hidden | (cells < 0), MASK)
                    if rep % 2:
                        tokens[hidden & (cells == L.WALL)] = L.WALL
                        tokens[hidden & (cells != L.WALL)] = OPEN
                    targets = (
                        (cells == L.WALL).long().masked_fill(~hidden | (tokens != MASK), -1),
                        (cells - 1).clamp_min(0).masked_fill(~hidden | (cells == L.WALL), -1),
                        monsters.masked_fill(~hidden | (cells != L.ENEMY), -1),
                        items.masked_fill(~hidden | (cells < L.ATK) | (cells > L.HP), -1),
                    )
                    outputs = model(tokens, strong, model.densities[1].expand(len(chunk), -1), monsters, items)
                    for key, logits, target in zip(parts, outputs, targets, strict=True):
                        ce = F.cross_entropy(logits.movedim(-1, 1), target, ignore_index=-1, reduction="none")
                        correct = logits.argmax(-1) == target
                        row = torch.stack([v.sum((1, 2)) for v in (ce, correct, target >= 0)], dim=1)
                        for name, stats in zip(names[start:start + len(chunk)], row.numpy(), strict=True):
                            if stats[2]:
                                totals[key][name] += stats
            result = {}
            for key, by_work in totals.items():
                stats = np.array(list(by_work.values()))
                result[key] = dict(
                    works=len(stats), observations=int(stats[:, 2].sum()) if len(stats) else 0,
                    loss=float((stats[:, 0] / stats[:, 2]).mean()) if len(stats) else None,
                    accuracy=float((stats[:, 1] / stats[:, 2]).mean()) if len(stats) else None,
                )
            results[mode] = result
    return results


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    commands = parser.add_subparsers(dest="command", required=True)
    split = commands.add_parser("prepare")
    for flag in ("data", "previous", "baseline", "output"):
        split.add_argument("--" + flag, type=Path, required=True)
    score = commands.add_parser("score")
    for flag in ("test", "runs", "output"):
        score.add_argument("--" + flag, type=Path, required=True)
    score.add_argument("--seed", type=int, default=240173)
    args = parser.parse_args()
    if args.command == "prepare":
        prepare(args)
    else:
        import torch

        torch.set_num_threads(min(4, available_workers()))
        result = {group: score_group(args.test, args.runs, group, args.seed) for group in GROUPS}
        write_json(args.output, result)


if __name__ == "__main__":
    main()

"""Generate one reproducible semantic map and two previews from a selected model."""

import argparse
import json
import random
from pathlib import Path

import numpy as np
import torch

from mapml.presentation import export
from mapml.quality import Evaluator
from mapml.sampling import anchors, sample
from mapml.screening import generated_layout
from mapml.training import load_checkpoint
from train import GROUPS


def point(value):
    try:
        x, y = map(int, value.split(","))
    except ValueError as exc:
        raise argparse.ArgumentTypeError("Specify a coordinate as x,y") from exc
    return x, y


def generate(args):
    folder = args.runs / args.group
    model_path = folder / f"{args.weights}.pt"
    model, info = load_checkpoint(model_path)
    kind = info["kind"]
    size = model.size
    if f"{kind}_{size}" != args.group:
        raise ValueError("Checkpoint and requested group do not match")
    manifest = json.loads((folder / "split.json").read_bytes())
    train = np.array([r["split"] == "train" for r in manifest["records"]])
    data = np.load(folder / "grids.npy", allow_pickle=False)
    evaluator = Evaluator(data[train, 0], kind, info["style"])
    rng = random.Random(args.seed)
    condition = anchors(kind, size, rng, args.up, args.down, args.portals)
    inputs = np.repeat(condition[None], args.candidates, axis=0)
    flags = np.full(len(inputs), args.blocker is not None)
    candidates = sample(model, inputs, flags, args.seed, args.temperature)
    stats, scores = evaluator.evaluate(candidates[:, 0], inputs, flags, info["loss"])
    slot = int(np.argmax(scores))
    if scores[slot] < 0:
        raise ValueError(
            "No candidate satisfied all constraints. Increase --candidates or change --seed."
        )
    selected = candidates[slot]
    metadata = dict(
        kind=kind,
        size=size,
        seed=args.seed,
        checkpoint=model_path.relative_to(args.runs).as_posix(),
        epoch=info["epoch"],
        checkpoint_score=info["score"],
        candidate_index=slot,
        candidates=len(scores),
        raw_passed=stats["raw_passed"],
        style_work=info["style"]["work"] if info["style"] else None,
        clean_passed=int((scores >= 0).sum()),
        layout=generated_layout(selected[0]),
        rating=float(scores[slot]),
        nearest_training_similarity=stats["nearest_similarity"][slot],
        temperature=args.temperature,
        blocker_request=args.blocker,
        input=dict(up=args.up, down=args.down, portals=args.portals),
    )
    output = args.output / args.group
    export(
        selected,
        output,
        metadata,
        args.enemies,
        args.reference,
        args.project,
        None if args.blocker == "auto" else args.blocker,
    )
    print(
        f"{args.group} epoch {info['epoch']}, {metadata['clean_passed']}/{len(scores)} passed; "
        f"candidate {slot}, similarity {metadata['nearest_training_similarity']:.3f} -> {output}"
    )


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--group", choices=GROUPS, required=True)
    parser.add_argument("--runs", type=Path, default=Path("Runs"))
    parser.add_argument("--weights", choices=("best", "last"), default="best")
    parser.add_argument("--output", type=Path, default=Path("Generated"))
    parser.add_argument("--seed", type=int, default=2026)
    parser.add_argument("--candidates", type=int, default=256)
    parser.add_argument("--temperature", type=float, default=1.0)
    parser.add_argument("--up", nargs="+", type=point, default=[], metavar="X,Y")
    parser.add_argument("--down", nargs="+", type=point, default=[], metavar="X,Y")
    parser.add_argument("--portals", nargs="+", type=point, default=[], metavar="X,Y")
    parser.add_argument(
        "--blocker", nargs="?", const="auto", metavar="ID", help="Allow one blocker, optionally by ID"
    )
    parser.add_argument("--enemies", type=Path, default=Path("examples/enemies.json"))
    parser.add_argument("--reference", type=Path, default=Path("examples/reference.json"))
    parser.add_argument(
        "--project",
        type=Path,
        required=True,
        help="Local H5 project directory for reference sprites and item effects",
    )
    args = parser.parse_args()
    if not 0 < args.temperature <= 3 or args.candidates < 1:
        parser.error("Use a positive candidate count and a temperature in (0,3].")
    torch.set_num_threads(1)
    try:
        generate(args)
    except (ValueError, FileNotFoundError) as exc:
        parser.error(str(exc))


if __name__ == "__main__":
    main()

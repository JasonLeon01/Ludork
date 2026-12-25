"""Prepare and train one independent model per map category and size."""

import argparse
import json
from pathlib import Path

import numpy as np

from extract import available_workers, output_file, write_json
from mapml.dataset import load_group, reference_profile

GROUPS = ("regular_11", "regular_13", "bigmap_11", "bigmap_13")


def prepare(data, group, run_dir, style=None, holdout=()):
    kind, raw_size = group.split("_")
    threads = available_workers()
    grids, manifest = load_group(
        data, kind, int(raw_size), threads, style["work"] if style else None, holdout=holdout
    )
    manifest["style"] = style
    if not manifest["val_projects"] or not manifest["train_projects"]:
        raise ValueError(f"{group} needs at least 10 project directories for the requested split")
    manifest["io_workers"] = threads
    write_json(run_dir / "split.json", manifest)
    with output_file(run_dir / "grids.npy", binary=True) as out:
        np.save(out, grids, allow_pickle=False)
    info = manifest["coverage"]
    print(
        f"{group}: {info['train']['maps']} training, {info['val']['maps']} validation; {threads} I/O workers",
        flush=True,
    )
    return grids, manifest


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--group", choices=(*GROUPS, "all"), default="all")
    parser.add_argument("--data", type=Path, default=Path("MapDataset"))
    parser.add_argument("--runs", type=Path, default=Path("Runs"))
    parser.add_argument("--seed", type=int, default=1729)
    parser.add_argument(
        "--style-work", help="Extracted work name providing layout statistics for every group"
    )
    parser.add_argument("--epochs", type=int, help="Override the per-group maximum epochs")
    parser.add_argument("--batch", type=int, help="Override batch-size benchmarking")
    parser.add_argument(
        "--arch", choices=("hybrid_v2", "cnn_v1"), default="hybrid_v2",
        help="Network backbone architecture"
    )
    parser.add_argument(
        "--pretrain-epochs", type=int, default=35,
        help="Unified Stage 1 pretraining epochs across all four groups (0 disables pretraining)"
    )
    parser.add_argument(
        "--pretrain-weights", type=Path,
        help="Reuse an existing Stage 1 pretrain.pt checkpoint"
    )
    parser.add_argument(
        "--item-scale", type=float, default=0.80,
        help="Scale factor applied to target pickup ratio (default 0.80 to prevent item bloat)"
    )
    parser.add_argument("--rank-context", action="store_true", help="Condition on visible enemy and item ranks")
    parser.add_argument("--fixed-epochs", action="store_true", help="Train the full epoch budget without early stopping")
    parser.add_argument("--holdout", type=Path, help="UTF-8 JSON array of work names excluded from training and validation")
    parser.add_argument(
        "--prepare-only", action="store_true", help="Write split and grids without training"
    )
    args = parser.parse_args()
    if (args.epochs is not None and args.epochs < 1) or (args.batch is not None and args.batch < 1):
        parser.error("Batch size and epoch limit must be positive.")
    if not 0.3 <= args.item_scale <= 1.5:
        parser.error("--item-scale must be in [0.3, 1.5].")
    holdout = []
    if args.holdout:
        try:
            holdout = json.loads(args.holdout.read_text(encoding="utf-8-sig"))
        except (OSError, ValueError) as exc:
            parser.error(f"Could not read --holdout: {exc}")
        if not isinstance(holdout, list) or not all(isinstance(w, str) and w.strip() for w in holdout):
            parser.error("--holdout must contain a JSON array of non-empty work names")
        if args.style_work and any(w.casefold() == args.style_work.casefold() for w in holdout):
            parser.error("--style-work cannot be a held-out work")

    style = reference_profile(args.data, args.style_work) if args.style_work else None
    if style:
        print(f"Style: {style['work']} ({style['examples']} full-size floors)", flush=True)

    target_groups = GROUPS if args.group == "all" else (args.group,)
    need_all_for_pretrain = (
        not args.prepare_only
        and args.arch == "hybrid_v2"
        and args.pretrain_epochs > 0
        and args.pretrain_weights is None
    )
    prep_groups = GROUPS if need_all_for_pretrain else target_groups
    prepared = {}
    for group in prep_groups:
        run_dir = args.runs / group
        prepared[group] = prepare(args.data, group, run_dir, style, holdout)

    if args.prepare_only:
        return

    from mapml.training import pretrain_unified, train

    pretrain_path = args.pretrain_weights
    if need_all_for_pretrain:
        pretrain_path = pretrain_unified(
            prepared,
            args.runs / "pretrain.pt",
            args.seed,
            epochs=args.pretrain_epochs,
            batch=args.batch or 128,
        )

    for group in target_groups:
        grids, manifest = prepared[group]
        run_dir = args.runs / group
        train(
            grids,
            manifest,
            run_dir,
            args.seed,
            args.epochs,
            args.batch,
            rank_context=True if args.arch == "hybrid_v2" else args.rank_context,
            fixed_epochs=args.fixed_epochs,
            arch=args.arch,
            pretrain_path=pretrain_path,
            item_scale=args.item_scale,
        )


if __name__ == "__main__":
    main()

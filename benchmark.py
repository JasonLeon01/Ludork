"""Evaluate fixed editor requests and compare checkpoints by paired request, not by tile."""

import argparse
import json
from collections import deque
from concurrent.futures import ProcessPoolExecutor
from contextlib import nullcontext
from hashlib import sha256
from multiprocessing import get_context
from pathlib import Path
from time import perf_counter

import numpy as np

from extract import available_workers, write_json
from mapml import quality, style
from mapml.bench_cases import GROUPS, cases, inputs
from mapml.bench_metrics import CANDIDATES, evaluate, nearest


def _hash(value):
    return sha256(json.dumps(value, separators=(",", ":"), sort_keys=True).encode()).hexdigest()


def _gallery(root, group):
    if root is None:
        return None, None
    folder = root / group
    records = json.loads((folder / "split.json").read_bytes())["records"]
    rows = np.load(folder / "grids.npy", allow_pickle=False)
    if len(records) != len(rows) or rows.shape[2:] != (int(group[-2:]),) * 2:
        raise ValueError(f"Invalid reference gallery for {group}")
    boards = rows[[r["split"] == "train" for r in records], 0]
    if not len(boards):
        raise ValueError(f"Empty reference gallery for {group}")
    return quality._pack(boards), sha256(boards.tobytes()).hexdigest()


def _load(path, group, device):
    import torch
    from mapml.model import build_model

    state = torch.load(path, map_location="cpu", weights_only=True)
    net = state["network"]
    if f"{state['kind']}_{net['size']}" != group:
        raise ValueError(f"Wrong model group in {path}")
    profile = state.get("style")
    if not profile or not set(profile["fields"]).issubset(set(style.FIELDS)):
        raise ValueError(f"Editor scoring requires compatible style statistics in {path}")
    n_fields = len(profile["fields"])
    for field in ("target", "scale"):
        vector = np.asarray(profile[field], dtype=float)
        if vector.shape != (n_fields,) or not np.isfinite(vector).all():
            raise ValueError(f"Invalid {field} in {path}")
    if min(profile["scale"]) <= 0:
        raise ValueError(f"Non-positive scale in {path}")
    model = build_model(net)
    if getattr(model, "arch", "cnn_v1") == "hybrid_v2":
        model = model.to(device)
    else:
        model = model.to(device, memory_format=torch.channels_last)
    model.load_state_dict(state["weights"], strict=True)
    return model.eval(), profile, net


def _resume(folder, config, requests):
    manifest = folder / "config.json"
    log = folder / "requests.jsonl"
    if manifest.exists():
        if json.loads(manifest.read_bytes()) != config:
            raise ValueError(f"Benchmark inputs changed. Use another output directory: {folder}")
    else:
        if log.exists():
            raise ValueError(f"Found a request log without configuration: {folder}")
        write_json(folder / "cases.json", requests)
        write_json(manifest, config)
    rows = []
    if log.exists():
        with log.open("rb+") as stream:
            while line := stream.readline():
                if not line.endswith(b"\n"):
                    stream.truncate(stream.tell() - len(line))
                    break
                row = json.loads(line)
                if len(rows) >= len(requests) or row["id"] != requests[len(rows)]["id"]:
                    raise ValueError(f"Out-of-order record in {log}")
                rows.append(row)
    return rows


def _measure(model, profile, requests, contextual, workers):
    from mapml.sampling import sample

    queue = deque()
    pool = ProcessPoolExecutor(workers, mp_context=get_context("spawn")) if workers > 1 else nullcontext()
    with pool as executor:
        for case, anchors, template in requests:
            grids = sample(
                model,
                np.broadcast_to(anchors, (CANDIDATES, *anchors.shape)),
                np.full(CANDIDATES, case["blocker"]),
                case["seed"],
                template=template,
                contextual=contextual,
            )
            args = case, anchors, grids, profile
            if executor is None:
                yield evaluate(*args)
            else:
                queue.append(executor.submit(evaluate, *args))
                if len(queue) >= 2 * workers:
                    yield queue.popleft().result()
        for pending in queue:
            yield pending.result()


def run(args, group):
    import torch
    from mapml.bench_report import summarize

    device = args.device or ("cuda" if torch.cuda.is_available() else "cpu")
    torch.set_num_threads(args.threads)
    checkpoint = args.runs / group / "best.pt"
    model, profile, network = _load(checkpoint, group, device)
    reference, gallery_hash = _gallery(args.reference, group)
    folder = args.output / args.variant / group
    if args.cases:
        path = args.cases / group / "cases.json" if args.cases.is_dir() else args.cases
        requests = json.loads(path.read_bytes())
    else:
        requests = list(cases(group, args.seeds, args.suite))
    if not requests or len({r["id"] for r in requests}) != len(requests):
        raise ValueError("Cases must be nonempty and have unique IDs")
    resolved = [(case, *inputs(group, case)) for case in requests]
    config = dict(
        protocol=1,
        variant=args.variant,
        group=group,
        network=network,
        contextual=args.contextual,
        candidates=CANDIDATES,
        requests=len(requests),
        cases_sha256=_hash(requests),
        weight_sha256=sha256(checkpoint.read_bytes()).hexdigest(),
        gallery_sha256=gallery_hash,
        environment=dict(
            torch=str(torch.__version__),
            numpy=np.__version__,
            device=device,
            threads=args.threads,
            gpu=torch.cuda.get_device_name() if device == "cuda" else None,
        ),
    )
    rows = _resume(folder, config, requests)
    start, offset = perf_counter(), len(rows)
    pending = resolved[offset:]
    workers = min(available_workers(), args.workers, len(pending)) or 1
    print(f"{args.variant} {group} on {device}: {offset}/{len(requests)} complete", flush=True)
    with (folder / "requests.jsonl").open("ab") as log:
        for row in _measure(model, profile, pending, args.contextual, workers):
            if reference is not None and row["selected"] is not None:
                row["nearest"] = nearest(np.asarray(row["selected"][0]), reference)
            log.write(json.dumps(row, allow_nan=False, separators=(",", ":")).encode() + b"\n")
            log.flush()
            rows.append(row)
            if len(rows) % 16 == 0 or len(rows) == len(requests):
                print(
                    f"{group} {len(rows)}/{len(requests)} "
                    f"{(perf_counter() - start) / (len(rows) - offset):.3f}s/request",
                    flush=True,
                )
    write_json(folder / "summary.json", summarize(rows))


def _variant(value):
    if not value or any(not (c.isalnum() or c in "_-.") for c in value) or value in (".", ".."):
        raise argparse.ArgumentTypeError("Expected a single variant name")
    return value


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    commands = parser.add_subparsers(dest="action", required=True)
    generate = commands.add_parser("run", help="Resume or evaluate one checkpoint per group")
    compare = commands.add_parser("compare", help="Compare two completed runs on matching requests")
    for command in (generate, compare):
        command.add_argument("--group", choices=(*GROUPS, "all"), default="all")
        command.add_argument("--output", type=Path, required=True)
    generate.add_argument("--variant", required=True, type=_variant)
    generate.add_argument("--runs", required=True, type=Path)
    generate.add_argument("--device", choices=("cpu", "cuda"))
    generate.add_argument("--reference", type=Path, help="Shared Runs directory for selected-map copy checks")
    generate.add_argument("--workers", type=int, default=3, help="CPU layout scoring processes")
    generate.add_argument("--threads", type=int, default=1, help="Torch CPU threads")
    source = generate.add_mutually_exclusive_group()
    source.add_argument("--cases", type=Path, help="One cases.json or a variant directory")
    source.add_argument("--seeds", type=int, default=32, help="Requests per scenario and blocker flag")
    generate.add_argument("--suite", default="benchmark-v1", help="Separate development and final seeds")
    generate.add_argument("--contextual", action="store_true", help="Use later door and blocker scores")
    compare.add_argument("--base", type=_variant, required=True)
    compare.add_argument("--new", type=_variant, required=True)
    args = parser.parse_args()
    groups = GROUPS if args.group == "all" else [args.group]
    if args.action == "compare":
        from mapml.bench_report import compare_runs

        compare_runs(args.output, groups, args.base, args.new)
    else:
        if min(args.seeds, args.workers, args.threads) <= 0:
            parser.error("Seed counts, workers and threads must be positive")
        if args.group == "all" and args.cases and args.cases.is_file():
            parser.error("A single cases file requires --group")
        for group in groups:
            run(args, group)


if __name__ == "__main__":
    main()

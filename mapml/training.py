"""GPU training, reproducible validation and checkpoint selection."""

import json
import math
import time
from pathlib import Path

import numpy as np
import torch

from extract import output_file, write_json

from . import style
from .labels import UP
from .model import MASK, WEIGHTS, MapModel, augment, losses, masked_batch
from .quality import Evaluator
from .sampling import evaluation_conditions, sample

# Residual blocks, hidden channels, batch candidates, maximum epochs.
SETTINGS = {
    "regular_11": (6, 64, [64, 128, 256], 180),
    "regular_13": (6, 64, [64, 128, 256], 180),
    "bigmap_11": (4, 32, [16, 32], 240),
    "bigmap_13": (6, 64, [32, 64, 128], 180),
}


def _model(config):
    device = "cuda" if torch.cuda.is_available() else "cpu"
    return MapModel(**config).to(device, memory_format=torch.channels_last)


def load_checkpoint(path):
    state = torch.load(path, map_location="cpu", weights_only=True)
    net = _model(state["network"])
    net.load_state_dict(state.pop("weights"))
    return net.eval(), state


def _generator(seed):
    return torch.Generator(device="cuda").manual_seed(seed)


def _step(net, batch, density, rng, opt, bf16, weights):
    opt.zero_grad(set_to_none=True)
    batch = augment(batch, rng)
    tokens, strong = masked_batch(batch, rng)
    with torch.autocast("cuda", dtype=torch.bfloat16, enabled=bf16):
        terms = losses(net, batch, tokens, strong, density)
        loss = (terms * weights).sum(1).mean()
    loss.backward()
    torch.nn.utils.clip_grad_norm_(net.parameters(), 1.0)
    opt.step()
    return loss.detach()


def _benchmark(data, density, config, sizes, seed, bf16, weights):
    results = []
    for size in sizes:
        try:
            torch.manual_seed(seed)
            rng = _generator(seed)
            torch.cuda.reset_peak_memory_stats()
            net = _model(config)
            opt = torch.optim.AdamW(net.parameters(), lr=3e-4, fused=True)
            for i in range(20):
                if i == 5:
                    torch.cuda.synchronize()
                    start = time.perf_counter()
                idx = torch.randint(len(data), (size,), device="cuda", generator=rng)
                loss = _step(net, data[idx], density[idx], rng, opt, bf16, weights)
            torch.cuda.synchronize()
            rate = 15 * size / (time.perf_counter() - start)
            if not math.isfinite(loss.item()):
                raise FloatingPointError("Non-finite benchmark loss")
            results.append(
                dict(
                    batch=size,
                    maps_per_second=round(rate, 1),
                    peak_mib=round(torch.cuda.max_memory_allocated() / 2**20, 1),
                )
            )
            del net, opt
        except torch.cuda.OutOfMemoryError:
            torch.cuda.empty_cache()
            break
    if not results:
        raise RuntimeError("No batch fit the GPU")
    # Prefer more updates if two candidates are effectively tied.
    peak = max(r["maps_per_second"] for r in results)
    best = next(r for r in results if r["maps_per_second"] >= 0.93 * peak)
    return best["batch"], results


@torch.inference_mode()
def _validate(net, grids, names, density, seed, bf16):
    # Frozen views include full masking even on a very small validation set.
    rng = torch.Generator(device=grids.device).manual_seed(seed)
    all_losses = []
    for chunk, actual in zip(grids.split(128), density.split(128), strict=True):
        local = []
        repeats = 16 if len(grids) < 10 else 4
        for i in range(repeats):
            tokens, strong = masked_batch(chunk, rng)
            if not i:
                tokens = chunk[:, 0].masked_fill(chunk[:, 0] < UP, MASK)
            with torch.autocast(grids.device.type, dtype=torch.bfloat16, enabled=bf16):
                # Use the very same masks for the fixed-profile selection metric
                # and the diagnostic conditioned on the held-out map itself.
                fixed = losses(net, chunk, tokens, strong)
                conditioned = losses(net, chunk, tokens, strong, actual)
                local.append(torch.stack((fixed, conditioned), dim=1))
        all_losses.append(torch.stack(local).mean(0))
    parts = torch.cat(all_losses).cpu().numpy()
    terms = np.stack([parts[names == name].mean(0) for name in np.unique(names)]).mean(0)
    fixed_loss, conditioned_loss = terms @ np.array(WEIGHTS)
    return dict(
        val_loss=float(fixed_loss),
        val_terms=terms[0].tolist(),
        conditioned_val_loss=float(conditioned_loss),
        conditioned_val_terms=terms[1].tolist(),
    )


@torch.inference_mode()
def evaluate_model(net, evaluator, kind, loss, seed):
    anchors, flags = evaluation_conditions(kind, net.size, seed)
    # Score the first draw, without retries, path repair or cherry-picking.
    samples = sample(net, anchors, flags, seed)
    stats, ratings = evaluator.evaluate(samples[:, 0], anchors, flags, loss)
    stats["passed"] = int((ratings >= 0).sum())
    stats["candidates"] = len(samples)
    stats["pass_without_blocker"] = int((ratings[~flags] >= 0).sum())
    stats["pass_with_blocker"] = int((ratings[flags] >= 0).sum())
    return stats


def _save(path, net, config, epoch, metrics):
    weights = net.state_dict()
    for name, tensor in weights.items():
        weights[name] = tensor.cpu()
    with output_file(path, binary=True) as stream:
        torch.save(
            dict(
                weights=weights,
                network=config["network"],
                style=config["style"],
                kind=config["kind"],
                seed=config["seed"],
                epoch=epoch,
                score=float(metrics["score"]),
                loss=metrics["val_loss"],
            ),
            stream,
        )


def train(
    grids, manifest, run_dir: Path, seed, epochs=None, batch=None, *,
    rank_context=False, fixed_epochs=False,
):
    if not torch.cuda.is_available():
        raise RuntimeError("CUDA is required. Check the PyTorch wheel and NVIDIA driver.")
    torch.set_num_threads(1)
    torch.set_float32_matmul_precision("high")
    kind, size = manifest["kind"], manifest["size"]
    group = f"{kind}_{size}"
    blocks, width, sizes, limit = SETTINGS[group]
    network = dict(size=size, blocks=blocks, width=width)
    if rank_context:
        network["rank_context"] = True
    epochs = epochs or limit
    bf16 = torch.cuda.is_bf16_supported()
    weights = torch.tensor(WEIGHTS, device="cuda")
    val_mask = np.array([r["split"] == "val" for r in manifest["records"]])
    val_names = np.array([r["project"] for r in manifest["records"]])[val_mask]
    x = torch.as_tensor(grids[~val_mask], device="cuda", dtype=torch.long)
    v = torch.as_tensor(grids[val_mask], device="cuda", dtype=torch.long)
    reference = manifest["style"]
    boards = grids[~val_mask, 0]
    evaluator = Evaluator(boards, kind, reference)
    metrics = style.features(boards)
    density = torch.as_tensor(metrics[:, : style.CONDITIONS], device="cuda", dtype=torch.float32)
    val_density = torch.as_tensor(
        style.features(grids[val_mask, 0])[:, : style.CONDITIONS], device="cuda", dtype=torch.float32
    )
    sampling_weights = None
    if reference:
        network["densities"] = reference["densities"]
        # Retain broad coverage but favor layouts close to the chosen work.
        quality = (boards >= 0).mean((1, 2)) ** 2
        priority = quality * (0.15 + 3 * np.exp(-2 * style.distance(metrics, reference)))
        sampling_weights = torch.as_tensor(priority, device="cuda", dtype=torch.float32)
    else:
        network["densities"] = style.conditions(style.features(evaluator.style))
    start = time.perf_counter()
    batch, bench = _benchmark(x, density, network, [batch] if batch else sizes, seed, bf16, weights)
    torch.manual_seed(seed)
    rng = _generator(seed)
    model = _model(network)
    opt = torch.optim.AdamW(model.parameters(), lr=3e-4, weight_decay=0.01, fused=True)
    steps = math.ceil(len(x) / batch) * epochs
    warmup = max(1, round(steps * 0.05))

    def factor(step):
        if step < warmup:
            return (step + 1) / warmup
        return 0.5 * (1 + math.cos(math.pi * (step - warmup) / max(1, steps - warmup)))

    schedule = torch.optim.lr_scheduler.LambdaLR(opt, factor)
    config = dict(
        kind=kind,
        network=network,
        seed=seed,
        epochs=epochs,
        fixed_epochs=fixed_epochs,
        planned_updates=steps,
        batch=batch,
        benchmarks=bench,
        torch=str(torch.__version__),
        cuda=torch.version.cuda,
        gpu=torch.cuda.get_device_name(),
        bf16=bf16,
        parameters=sum(p.numel() for p in model.parameters()),
        training=len(x),
        style_examples=len(evaluator.style),
        style=reference,
        validation=len(v),
        weights=WEIGHTS,
    )
    write_json(run_dir / "config.json", config)
    print(f"{group} {config['gpu']} BF16={bf16}, {bench}, selected {batch}", flush=True)
    best = -math.inf
    best_epoch = stale = 0
    torch.cuda.reset_peak_memory_stats()
    with (run_dir / "history.jsonl").open("w", encoding="utf-8") as log:
        for epoch in range(1, epochs + 1):
            model.train()
            total = torch.zeros((), device="cuda")
            order = (
                torch.randperm(len(x), device="cuda", generator=rng)
                if sampling_weights is None
                else torch.multinomial(sampling_weights, len(x), replacement=True, generator=rng)
            )
            for ids in order.split(batch):
                total += _step(model, x[ids], density[ids], rng, opt, bf16, weights) * len(ids)
                schedule.step()
            row = dict(epoch=epoch, train_loss=total.item() / len(x), lr=schedule.get_last_lr()[0])
            if epoch % 5 == 0 or epoch == epochs:
                model.eval()
                validation = _validate(model, v, val_names, val_density, seed + 7, bf16)
                loss = validation["val_loss"]
                metrics = evaluate_model(model, evaluator, kind, loss, seed + 31)
                row.update(**validation, **metrics)
                score = metrics["score"]
                if score >= 0 and score > best:
                    best, best_epoch, stale = score, epoch, 0
                    _save(run_dir / "best.pt", model, config, epoch, row)
                else:
                    stale += 1
                print(
                    f"{group} epoch {epoch:3} loss {row['train_loss']:.3f} val {loss:.3f} "
                    f"pass {row['passed']}/64 score {score:.4f} best {best_epoch}",
                    flush=True,
                )
            row["seconds"] = round(time.perf_counter() - start, 3)
            print(json.dumps(row, allow_nan=False), file=log, flush=True)
            if not fixed_epochs and best_epoch and epoch >= 80 and stale >= 10:
                break
    _save(run_dir / "last.pt", model, config, epoch, row)
    if not best_epoch:
        raise RuntimeError(f"{group}: zero valid validation candidates, no checkpoint selected")
    restored, meta = load_checkpoint(run_dir / "best.pt")
    heldout = evaluate_model(restored, evaluator, kind, meta["loss"], seed + 991)
    audit_seed = seed + 903572
    write_json(
        run_dir / "audit.json",
        dict(
            seed=audit_seed, results=evaluate_model(restored, evaluator, kind, meta["loss"], audit_seed)
        ),
    )
    write_json(
        run_dir / "result.json",
        dict(
            best_epoch=best_epoch,
            best_score=best,
            last_epoch=epoch,
            updates=schedule.last_epoch,
            seconds=round(time.perf_counter() - start, 2),
            peak_mib=round(torch.cuda.max_memory_allocated() / 2**20, 1),
            evaluation_seed=seed + 31,
            check_seed=seed + 991,
            check=heldout,
        ),
    )
    print(f"{group} reloaded epoch {best_epoch}, fresh seeds passed {heldout['passed']}/64", flush=True)

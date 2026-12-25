"""GPU training, unified pretraining, EMA, reproducible validation and checkpoint selection."""

import copy
import json
import math
import time
from pathlib import Path

import numpy as np
import torch

from extract import output_file, write_json

from . import style
from .labels import UP
from .model import MASK, WEIGHTS, build_model, augment, losses, masked_batch
from .quality import Evaluator, full_size
from .sampling import evaluation_conditions, sample

# Legacy CNN settings (kept for --arch cnn_v1 baseline reproducibility).
CNN_SETTINGS = {
    "regular_11": (6, 64, [64, 128, 256], 180),
    "regular_13": (6, 64, [64, 128, 256], 180),
    "bigmap_11": (4, 32, [16, 32], 240),
    "bigmap_13": (6, 64, [32, 64, 128], 180),
}

# Hybrid Conv + 2D Self-Attention + AdaLN-Zero settings (~4.15M parameters).
HYBRID_SETTINGS = {
    "regular_11": (6, 160, 5, [64, 128], 100),
    "regular_13": (6, 160, 5, [64, 128], 100),
    "bigmap_11": (6, 160, 5, [32, 64], 80),
    "bigmap_13": (6, 160, 5, [64, 128], 100),
}


def _model(config):
    device = "cuda" if torch.cuda.is_available() else "cpu"
    net = build_model(config)
    if getattr(net, "arch", "cnn_v1") == "hybrid_v2":
        return net.to(device)
    return net.to(device, memory_format=torch.channels_last)


def load_checkpoint(path):
    state = torch.load(path, map_location="cpu", weights_only=True)
    net = _model(state["network"])
    net.load_state_dict(state.pop("weights"))
    return net.eval(), state


def _generator(seed):
    return torch.Generator(device="cuda").manual_seed(seed)


class _EMA:
    def __init__(self, model, decay=0.998):
        self.decay = decay
        self.steps = 0
        self.shadow = copy.deepcopy(model).eval()
        for p in self.shadow.parameters():
            p.requires_grad_(False)

    @torch.no_grad()
    def update(self, model):
        self.steps += 1
        d = min(self.decay, (1.0 + self.steps) / (10.0 + self.steps))
        for sp, mp in zip(self.shadow.parameters(), model.parameters(), strict=True):
            sp.lerp_(mp.detach(), 1.0 - d)
        for sb, mb in zip(self.shadow.buffers(), model.buffers(), strict=True):
            sb.copy_(mb)


def _step(net, batch, density, rng, opt, bf16, weights, *, cfg_drop=0.0, kind_id=None):
    opt.zero_grad(set_to_none=True)
    batch = augment(batch, rng)
    tokens, strong = masked_batch(batch, rng)
    with torch.autocast("cuda", dtype=torch.bfloat16, enabled=bf16):
        terms = losses(
            net, batch, tokens, strong, density, cfg_drop=cfg_drop, rng=rng, kind_id=kind_id
        )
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
            for i in range(16):
                if i == 4:
                    torch.cuda.synchronize()
                    start = time.perf_counter()
                idx = torch.randint(len(data), (size,), device="cuda", generator=rng)
                loss = _step(net, data[idx], density[idx], rng, opt, bf16, weights)
            torch.cuda.synchronize()
            rate = 12 * size / (time.perf_counter() - start)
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
    peak = max(r["maps_per_second"] for r in results)
    best = next(r for r in results if r["maps_per_second"] >= 0.93 * peak)
    return best["batch"], results


@torch.inference_mode()
def _validate(net, grids, names, density, seed, bf16):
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
    samples = sample(net, anchors, flags, seed)
    stats, ratings = evaluator.evaluate(samples[:, 0], anchors, flags, loss)
    stats["passed"] = int((ratings >= 0).sum())
    stats["candidates"] = len(samples)
    stats["pass_without_blocker"] = int((ratings[~flags] >= 0).sum())
    stats["pass_with_blocker"] = int((ratings[flags] >= 0).sum())
    return stats


def _save(path, net, config, epoch, metrics):
    weights = {name: tensor.detach().cpu() for name, tensor in net.state_dict().items()}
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


def pretrain_unified(datasets, out_path: Path, seed, *, epochs=35, batch=128):
    """Stage 1: jointly pretrain one shared HybridMapModel across all four groups."""
    if not torch.cuda.is_available():
        raise RuntimeError("CUDA is required for pretraining.")
    torch.set_num_threads(1)
    torch.set_float32_matmul_precision("high")
    bf16 = torch.cuda.is_bf16_supported()
    weights = torch.tensor(WEIGHTS, device="cuda")

    # Exclude any work held out in ANY group's validation split to prevent cross-group leakage.
    all_val_works = {
        w.casefold() for _, manifest in datasets.values() for w in manifest["val_projects"]
    }
    pools = []
    for group, (grids, manifest) in sorted(datasets.items()):
        kind, size = manifest["kind"], manifest["size"]
        keep = np.array(
            [
                r["split"] == "train" and r["project"].casefold() not in all_val_works
                for r in manifest["records"]
            ]
        )
        if not keep.any():
            continue
        boards = grids[keep, 0]
        feat = style.features(boards)[:, : style.CONDITIONS]
        pools.append(
            dict(
                group=group,
                kind_id=1 if kind == "bigmap" else 0,
                size=size,
                x=torch.as_tensor(grids[keep], device="cuda", dtype=torch.long),
                density=torch.as_tensor(feat, device="cuda", dtype=torch.float32),
            )
        )
    if not pools:
        raise RuntimeError("No training data available for unified pretraining")

    blocks, width, heads, _, _ = HYBRID_SETTINGS["regular_13"]
    network = dict(
        arch="hybrid_v2",
        size=13,
        max_size=13,
        width=width,
        blocks=blocks,
        heads=heads,
        kind="regular",
        rank_context=True,
        drop_path=0.15,
        dropout=0.10,
        densities=[[0.5] * style.CONDITIONS] * 3,
    )
    torch.manual_seed(seed)
    rng = _generator(seed)
    model = _model(network)
    ema = _EMA(model, decay=0.996)
    opt = torch.optim.AdamW(model.parameters(), lr=4e-4, weight_decay=0.04, fused=True)

    # Give small pools (like bigmap_11) at least 2 mini-batches per epoch without memorizing them.
    batches_per_epoch = sum(max(2, math.ceil(len(p["x"]) / batch)) for p in pools)
    total_steps = batches_per_epoch * epochs
    warmup = max(1, round(total_steps * 0.08))

    def factor(step):
        if step < warmup:
            return (step + 1) / warmup
        return 0.5 * (1 + math.cos(math.pi * (step - warmup) / max(1, total_steps - warmup)))

    schedule = torch.optim.lr_scheduler.LambdaLR(opt, factor)
    total_maps = sum(len(p["x"]) for p in pools)
    n_params = sum(p.numel() for p in model.parameters())
    print(
        f"Pretrain unified hybrid_v2 ({n_params:,} params) on {total_maps} maps "
        f"({', '.join(f'{p['group']}={len(p['x'])}' for p in pools)}), epochs={epochs}, batch={batch}",
        flush=True,
    )
    start = time.perf_counter()
    for epoch in range(1, epochs + 1):
        model.train()
        running = torch.zeros((), device="cuda")
        steps_done = 0
        queue = []
        for pi, p in enumerate(pools):
            n = len(p["x"])
            n_batches = max(2, math.ceil(n / batch))
            if n_batches * batch <= n:
                order = torch.randperm(n, device="cuda", generator=rng)
                chunks = list(order.split(batch))
            else:
                idx = torch.randint(n, (n_batches * min(batch, n),), device="cuda", generator=rng)
                chunks = list(idx.split(min(batch, n)))
            for ch in chunks:
                queue.append((pi, ch))
        perm = torch.randperm(len(queue), device="cuda", generator=rng).tolist()
        for qi in perm:
            pi, ids = queue[qi]
            p = pools[pi]
            loss = _step(
                model,
                p["x"][ids],
                p["density"][ids],
                rng,
                opt,
                bf16,
                weights,
                cfg_drop=0.10,
                kind_id=p["kind_id"],
            )
            schedule.step()
            ema.update(model)
            running += loss
            steps_done += 1
        if epoch % 10 == 0 or epoch == epochs:
            elapsed = time.perf_counter() - start
            print(
                f"pretrain epoch {epoch:3}/{epochs} loss {(running / max(1, steps_done)).item():.3f} "
                f"lr {schedule.get_last_lr()[0]:.2e} ({elapsed:.1f}s)",
                flush=True,
            )

    state = {name: tensor.detach().cpu() for name, tensor in ema.shadow.state_dict().items()}
    with output_file(out_path, binary=True) as stream:
        torch.save(dict(weights=state, network=network, seed=seed, epochs=epochs), stream)
    print(f"Saved unified pretrain weights -> {out_path}", flush=True)
    return out_path


def train(
    grids,
    manifest,
    run_dir: Path,
    seed,
    epochs=None,
    batch=None,
    *,
    rank_context=True,
    fixed_epochs=False,
    arch="hybrid_v2",
    pretrain_path: Path | None = None,
    item_scale=0.80,
):
    if not torch.cuda.is_available():
        raise RuntimeError("CUDA is required. Check the PyTorch wheel and NVIDIA driver.")
    torch.set_num_threads(1)
    torch.set_float32_matmul_precision("high")
    kind, size = manifest["kind"], manifest["size"]
    group = f"{kind}_{size}"
    if arch == "hybrid_v2":
        blocks, width, heads, sizes, limit = HYBRID_SETTINGS[group]
        network = dict(
            arch="hybrid_v2",
            size=size,
            max_size=13,
            width=width,
            blocks=blocks,
            heads=heads,
            kind=kind,
            rank_context=True,
            drop_path=0.15,
            dropout=0.10,
        )
    else:
        blocks, width, sizes, limit = CNN_SETTINGS[group]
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
    boards = grids[~val_mask, 0]

    # Adapt style profile to group board size & calibrated item/corridor targets.
    raw_reference = manifest["style"]
    full_boards = boards[full_size(boards)]
    style_boards = full_boards if len(full_boards) else boards
    reference = style.adapt_profile(raw_reference, style_boards, size, item_scale=item_scale)
    evaluator = Evaluator(boards, kind, reference)

    cond_dim = style.CONDITIONS
    metrics = style.features(boards)
    density = torch.as_tensor(metrics[:, :cond_dim], device="cuda", dtype=torch.float32)
    val_density = torch.as_tensor(
        style.features(grids[val_mask, 0])[:, :cond_dim], device="cuda", dtype=torch.float32
    )
    sampling_weights = None
    if reference:
        network["densities"] = reference["densities"]
        quality_w = (boards >= 0).mean((1, 2)) ** 2
        # Mildly downweight boards with severe corridor enemy stacking during sampling.
        corr_penalty = np.exp(-15.0 * metrics[:, 7])
        priority = quality_w * corr_penalty * (0.15 + 3.0 * np.exp(-2.0 * style.distance(metrics, reference)))
        sampling_weights = torch.as_tensor(priority, device="cuda", dtype=torch.float32)
    else:
        network["densities"] = style.conditions(style.features(evaluator.style), item_scale=item_scale)

    start = time.perf_counter()
    batch, bench = _benchmark(x, density, network, [batch] if batch else sizes, seed, bf16, weights)
    torch.manual_seed(seed)
    rng = _generator(seed)
    model = _model(network)

    pretrained = False
    if pretrain_path is not None and arch == "hybrid_v2":
        pre = torch.load(pretrain_path, map_location="cpu", weights_only=True)
        model.load_state_dict(pre["weights"], strict=True)
        pretrained = True

    use_ema = arch == "hybrid_v2"
    ema = _EMA(model, decay=0.996) if use_ema else None
    peak_lr = (8e-5 if group == "bigmap_11" else 1.5e-4) if pretrained else 3e-4
    wd = 0.04 if arch == "hybrid_v2" else 0.01
    cfg_drop = 0.08 if arch == "hybrid_v2" else 0.0
    opt = torch.optim.AdamW(model.parameters(), lr=peak_lr, weight_decay=wd, fused=True)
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
        pretrained=pretrained,
        item_scale=item_scale,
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
    print(
        f"{group} {arch} ({config['parameters']:,} params, pretrained={pretrained}) "
        f"{config['gpu']} BF16={bf16}, selected batch={batch}",
        flush=True,
    )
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
                total += (
                    _step(model, x[ids], density[ids], rng, opt, bf16, weights, cfg_drop=cfg_drop)
                    * len(ids)
                )
                schedule.step()
                if ema is not None:
                    ema.update(model)
            row = dict(epoch=epoch, train_loss=total.item() / len(x), lr=schedule.get_last_lr()[0])
            if epoch % 5 == 0 or epoch == epochs:
                eval_net = ema.shadow if ema is not None else model
                eval_net.eval()
                validation = _validate(eval_net, v, val_names, val_density, seed + 7, bf16)
                loss = validation["val_loss"]
                eval_metrics = evaluate_model(eval_net, evaluator, kind, loss, seed + 31)
                row.update(**validation, **eval_metrics)
                score = eval_metrics["score"]
                if score >= 0 and score > best:
                    best, best_epoch, stale = score, epoch, 0
                    _save(run_dir / "best.pt", eval_net, config, epoch, row)
                else:
                    stale += 1
                print(
                    f"{group} epoch {epoch:3} loss {row['train_loss']:.3f} val {loss:.3f} "
                    f"pass {row['passed']}/64 score {score:.4f} best {best_epoch}",
                    flush=True,
                )
            row["seconds"] = round(time.perf_counter() - start, 3)
            print(json.dumps(row, allow_nan=False), file=log, flush=True)
            if not fixed_epochs and best_epoch and epoch >= 60 and stale >= 10:
                break
    final_net = ema.shadow if ema is not None else model
    _save(run_dir / "last.pt", final_net, config, epoch, row)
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

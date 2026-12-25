"""Read a single UTF-8 request from the editor and return one JSON response."""

import contextlib
import importlib.util
import inspect
import json
import sys
from pathlib import Path


def run(request):
    if not isinstance(request, dict) or request.get("operation") not in (
        "probe", "validate", "generate"
    ):
        raise ValueError("Expected a probe, validate or generate request.")
    missing = [name for name in ("torch", "numpy") if importlib.util.find_spec(name) is None]
    if missing:
        return dict(success=False, error="Missing packages: " + ", ".join(missing), missing=missing)

    import numpy as np
    import torch

    if request["operation"] != "generate":
        torch.set_num_threads(1)
    if request["operation"] == "probe":
        if "weights_only" not in inspect.signature(torch.load).parameters:
            raise RuntimeError("PyTorch must support weights-only loading.")
        from mapml.model import MASK, HybridMapModel, MapModel

        tokens = torch.from_numpy(np.full((1, 11, 11), MASK, dtype=np.int64))
        with torch.inference_mode():
            for model in (
                MapModel(size=11, width=32, blocks=4, densities=[[0.5] * 7]),
                HybridMapModel(size=11, width=32, blocks=1, heads=2, densities=[[0.5] * 8]),
            ):
                scores = model.eval()(tokens, torch.tensor([False]), model.densities)
                if not all(np.isfinite(head.numpy()).all() for head in scores):
                    raise RuntimeError("PyTorch failed the inference check.")
        return dict(
            success=True, python=sys.version.split()[0], torch=str(torch.__version__),
            numpy=np.__version__, executable=sys.executable,
        )

    from mapml.generate import GROUPS, generate, load

    runs = Path(request.get("runs", ""))
    if not runs.is_absolute() or not runs.is_dir():
        raise ValueError("Expected an absolute path to an existing weights directory.")
    if request["operation"] == "validate":
        for group in GROUPS:
            load(runs, group)
        return dict(success=True, groups=GROUPS)
    return generate(runs, request)


if __name__ == "__main__":
    try:
        with contextlib.redirect_stdout(sys.stderr):
            result = run(json.loads(sys.stdin.buffer.readline()))
    except Exception as error:
        result = dict(success=False, error=str(error) or type(error).__name__)
    print(json.dumps(result, allow_nan=False, separators=(",", ":")))

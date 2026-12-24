import os
from pathlib import Path
import re
import subprocess


MINIMUM = (27, 1)
VERSION = r"(\d+\.\d+(?:\.\d+)?)"


def version_tuple(text: str) -> tuple[int, ...]:
    return tuple(map(int, text.split(".")))


def select_xcode(applications: Path) -> None:
    bundles = {app.resolve() for app in applications.glob("Xcode*.app")}
    candidates = []
    for bundle in bundles:
        match = re.fullmatch(rf"Xcode_{VERSION}\.app", bundle.name)
        if match:
            candidates.append((version_tuple(match[1]), bundle))

    for version, bundle in sorted(candidates, reverse=True):
        if version < MINIMUM:
            break
        developer = bundle / "Contents/Developer"
        result = subprocess.run(["xcodebuild", "-version"], env={**os.environ, "DEVELOPER_DIR": str(developer)},
                                capture_output=True, text=True)
        print(f"{developer}\n{result.stdout}{result.stderr}", flush=True)
        actual = re.match(rf"Xcode {VERSION}$", result.stdout, re.MULTILINE)
        if result.returncode or not actual or version_tuple(actual[1]) < MINIMUM:
            continue
        with open(os.environ["GITHUB_ENV"], "a", encoding="utf-8") as output:
            print(f"DEVELOPER_DIR={developer}", file=output)
        return
    raise SystemExit(f"No stable Xcode {'.'.join(map(str, MINIMUM))} or newer found in {applications}.")


if __name__ == "__main__":
    select_xcode(Path("/Applications"))

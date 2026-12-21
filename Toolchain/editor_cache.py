import pathlib

from .packaging_constants import EDITOR_CACHE_DIRECTORY


PREVIEW_MANIFEST = "Preview.json"
PREVIEW_REGISTRY = "UiPreview.registry.json"
PREVIEW_BUILDING = "Preview.building"
PREVIEW_FILES = (PREVIEW_MANIFEST, PREVIEW_REGISTRY)


def native_build_paths(project: pathlib.Path, configuration: str) -> tuple[pathlib.Path, pathlib.Path]:
    directory = project / EDITOR_CACHE_DIRECTORY
    return (
        directory / f"NativeBuild-{configuration}.json",
        directory / f"NativeBuild-{configuration}.pending.json",
    )

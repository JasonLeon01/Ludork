from __future__ import annotations

import errno
import os
import time
from collections.abc import Iterator
from contextlib import contextmanager
from pathlib import Path

from .packaging_constants import EDITOR_CACHE_DIRECTORY
from .path_utils import is_link


def _wait(deadline: float) -> None:
    remaining = deadline - time.monotonic()
    if remaining <= 0:
        raise TimeoutError("Timed out waiting to update Main.proj. Retry when the other save has finished.")
    time.sleep(min(0.05, remaining))


@contextmanager
def project_config_lock(project: Path) -> Iterator[None]:
    directory = project / EDITOR_CACHE_DIRECTORY
    path = directory / "ProjectConfig.lock"
    if is_link(directory) or is_link(path):
        raise OSError("The project configuration lock cannot be a link.")
    directory.mkdir(exist_ok=True)
    deadline = time.monotonic() + 10
    if os.name == "nt":
        import _winapi

        open_always = 4
        while True:
            try:
                handle = _winapi.CreateFile(str(path), _winapi.GENERIC_READ | _winapi.GENERIC_WRITE,
                                            0, _winapi.NULL, open_always, 0, _winapi.NULL)
                break
            except OSError as error:
                if error.winerror not in (32, 33):
                    raise
                _wait(deadline)
        try:
            yield
        finally:
            _winapi.CloseHandle(handle)
    else:
        import fcntl

        with path.open("a+b") as lock:
            while True:
                try:
                    fcntl.flock(lock.fileno(), fcntl.LOCK_EX | fcntl.LOCK_NB)
                    break
                except OSError as error:
                    if error.errno not in (errno.EAGAIN, errno.EACCES):
                        raise
                    _wait(deadline)
            yield

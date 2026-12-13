from __future__ import annotations


class DataCodecError(RuntimeError):
    pass


class PackError(RuntimeError):
    def __init__(self, message: str, exit_code: int = 1) -> None:
        super().__init__(message)
        self.exit_code = exit_code

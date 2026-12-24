import os
import sys


def available_workers():
    cpus = getattr(os, "process_cpu_count", os.cpu_count)() or 1
    if sys.platform == "win32":
        import ctypes

        mask, system = ctypes.c_size_t(), ctypes.c_size_t()
        if (
            ctypes.windll.kernel32.GetProcessAffinityMask(
                ctypes.c_void_p(-1), ctypes.byref(mask), ctypes.byref(system)
            )
            and mask.value
            and mask.value != system.value
        ):
            return min(cpus, mask.value.bit_count())
    elif hasattr(os, "sched_getaffinity"):
        return min(cpus, len(os.sched_getaffinity(0)) or 1)
    return cpus

"""CPU / RAM / NVIDIA GPU kullanımı."""
import shutil
import subprocess

import psutil

CREATE_NO_WINDOW = 0x08000000
_nvsmi = shutil.which("nvidia-smi")
psutil.cpu_percent(None)  # ilk çağrı 0 döner, ısındır


def _gpu():
    global _nvsmi
    if not _nvsmi:
        return -1, -1
    try:
        out = subprocess.run(
            [_nvsmi, "--query-gpu=utilization.gpu,temperature.gpu", "--format=csv,noheader,nounits"],
            capture_output=True, text=True, timeout=2, creationflags=CREATE_NO_WINDOW,
        ).stdout.strip().splitlines()[0]
        util, temp = (int(x.strip()) for x in out.split(","))
        return util, temp
    except Exception:
        return -1, -1


def snapshot():
    """(cpu%, ram%, gpu%, gpu°C) - olmayanlar -1"""
    gpu, temp = _gpu()
    return round(psutil.cpu_percent(None)), round(psutil.virtual_memory().percent), gpu, temp

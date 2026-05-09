# PlatformIO pre-hook: ensure LVGL config header exists (see scripts/ensure_lvgl_internal.py).
Import("env")  # noqa: N999

import os
import subprocess
import sys
from pathlib import Path


def _run() -> None:
    root = Path(env["PROJECT_DIR"])
    script = root / "scripts" / "ensure_lvgl_internal.py"
    if not script.is_file():
        return
    os.environ["PROJECT_DIR"] = str(root)
    subprocess.call([sys.executable, str(script)], cwd=str(root))


_run()

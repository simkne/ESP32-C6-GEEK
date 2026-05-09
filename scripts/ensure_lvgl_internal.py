#!/usr/bin/env python3
"""
Some Component Registry tarballs for lvgl/lvgl 8.4.x omit src/lv_conf_internal.h.
If the LVGL tree exists but that file is missing or tiny, fetch it from upstream.
Run from PlatformIO pre:extra_scripts (needs network once).
"""
from __future__ import annotations

import os
import sys
import urllib.error
import urllib.request
from pathlib import Path


def main() -> int:
    if "IDF_PATH" not in os.environ and "PROJECT_DIR" not in os.environ:
        # Allow manual: python3 scripts/ensure_lvgl_internal.py /path/to/project
        root = Path(sys.argv[1]) if len(sys.argv) > 1 else Path(__file__).resolve().parents[1]
    else:
        root = Path(os.environ.get("PROJECT_DIR", Path(__file__).resolve().parents[1]))

    dest = root / "managed_components" / "lvgl__lvgl" / "src" / "lv_conf_internal.h"
    marker = dest.parent / "misc" / "lv_log.h"
    if not marker.is_file():
        return 0
    if dest.is_file() and dest.stat().st_size > 20000:
        return 0
    dest.parent.mkdir(parents=True, exist_ok=True)
    url = "https://raw.githubusercontent.com/lvgl/lvgl/v8.4.0/src/lv_conf_internal.h"
    print(f"ensure_lvgl_internal: fetching missing {dest.name} from {url}")
    try:
        urllib.request.urlretrieve(url, dest)
    except urllib.error.URLError as e:
        print(f"ensure_lvgl_internal: download failed ({e}); build may still fail", file=sys.stderr)
        return 0
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

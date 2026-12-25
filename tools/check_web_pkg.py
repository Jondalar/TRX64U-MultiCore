#!/usr/bin/env python3
"""T360 D8: host/app/lib/webui_pkg.inc is what host/web/build.py makes of the files of host/web/ (unpacked bytes and version), within 16 files and 32 KB packed."""
import os
import subprocess
import sys

root = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
sys.exit(subprocess.call([sys.executable, "-I", os.path.join(root, "host", "web", "build.py"), "--check"]))

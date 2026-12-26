"""Started by PongoCAD; runs one script or looks for commands in several files."""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

from pongocad import _engine  # noqa: E402

if __name__ == "__main__":
    _engine.main()

# SPDX-License-Identifier: GPL-3.0-only
"""Build AE Animation Manager 0.6.0 for Windows x64 from the distributed sources.

Use a clean CPython 3.14 x64 environment with requirements-build.txt installed.
Call freeze(root, work, output) with the source root and two build directories.
The builder neither starts the resulting application nor requires a game directory.
"""

from importlib.metadata import version
import os
from pathlib import Path
import subprocess
import sys


APP = "AE-Animation-Manager"


def freeze(root, work, output):
    """Create output/AE-Animation-Manager.exe and return its absolute Path."""
    if (sys.platform != "win32" or sys.implementation.name != "cpython"
            or sys.version_info[:2] != (3, 14) or sys.maxsize <= 2**32):
        raise RuntimeError("Use CPython 3.14 x64 on Windows.")
    root = Path(root).resolve(strict=True)
    source = root / "tools" / "library"
    entry = source / "main.py"
    notices = root / "THIRD_PARTY.txt"
    for path in (entry, source / "_ae_profiles.py", notices):
        if not path.is_file():
            raise FileNotFoundError(path)
    for line in (root / "requirements-build.txt").read_text(encoding="utf-8").splitlines():
        if not line.strip() or line.lstrip().startswith("#"):
            continue
        package, pin = line.strip().split("==")
        if version(package) != pin:
            raise RuntimeError(f"Use {package}=={pin} from requirements-build.txt.")

    work = Path(work).resolve()
    output = Path(output).resolve()
    target = output / (APP + ".exe")
    if os.path.lexists(target):
        raise FileExistsError(target)
    scratch = work / "freezer"
    scratch.mkdir(parents=True, exist_ok=False)
    output.mkdir(parents=True, exist_ok=True)
    env = {k: v for k, v in os.environ.items() if not k.upper().startswith("PYTHON")}
    env.update(PYTHONHASHSEED="0", PYTHONNOUSERSITE="1", PYTHONDONTWRITEBYTECODE="1",
               PYTHONSAFEPATH="1", PYINSTALLER_CONFIG_DIR=str(scratch / "cache"),
               SOURCE_DATE_EPOCH="1797984000", TEMP=str(scratch), TMP=str(scratch),
               TMPDIR=str(scratch))
    subprocess.run([
        sys.executable, "-B", "-s", "-P", "-m", "PyInstaller",
        "--onefile", "--name", APP, "--console", "--hide-console", "hide-early",
        "--noupx", "--log-level", "WARN", "--paths", source,
        "--workpath", scratch / "work", "--specpath", scratch, "--distpath", output,
        "--add-data", f"{notices}{os.pathsep}.", "--hidden-import", "tkinter",
        "--hidden-import", "PIL.ImageTk", "--exclude-module", "pytest",
        "--exclude-module", "matplotlib", "--exclude-module", "IPython", entry,
    ], check=True, cwd=scratch, env=env, stdin=subprocess.DEVNULL)
    if not target.is_file() or target.stat().st_size == 0:
        raise RuntimeError("The animation manager was not built.")
    return target


if __name__ == "__main__":
    import argparse
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--work", type=Path, required=True, help="New build workspace")
    parser.add_argument("--output", type=Path, required=True, help="Destination directory")
    args = parser.parse_args()
    print(freeze(Path(__file__).resolve().parent, args.work, args.output))

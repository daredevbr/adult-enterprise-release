# SPDX-License-Identifier: GPL-3.0-only
"""One entry point for the window, command line and frozen conversion workers."""
import multiprocessing
import os
from pathlib import Path
import sys

# Set before loading NumPy, including in worker processes.
for variable in ("OPENBLAS_NUM_THREADS", "MKL_NUM_THREADS", "OMP_NUM_THREADS"):
    os.environ[variable] = "1"


def cli():
    import argparse
    import json
    from game import VERSION
    from library import execute

    parser = argparse.ArgumentParser(description=f"Build or check your local AE {VERSION} animation library. "
                                     "Select your LARP installation or its bin folder. "
                                     "The manager reads plugins_dir from vise.ini.")
    ops = parser.add_mutually_exclusive_group(required=True)
    for name in ("inspect", "verify", "apply", "restore", "recover"):
        ops.add_argument("--" + name, metavar="LARP_FOLDER")
    ops.add_argument("--version", action="store_true")
    ops.add_argument("--license", action="store_true")
    parser.add_argument("--base", type=Path, help="OStim Standalone ZIP or unpacked folder")
    parser.add_argument("--add", type=Path, action="append", default=[], help="Add-on ZIP or unpacked folder")
    parser.add_argument("--remove", action="append", default=[], metavar="SOURCE_ID")
    parser.add_argument("--replace-unmanaged", action="store_true", help="Back up and replace an existing library")
    parser.add_argument("--rebuild", action="store_true")
    parser.add_argument("--yes", action="store_true", help="Confirm this change. Use only with trusted inputs.")
    args = parser.parse_args()
    opts = dict(base=args.base, add=args.add, remove=args.remove, replace=args.replace_unmanaged,
                rebuild=args.rebuild)
    if not args.apply and any(opts.values()):
        parser.error("Pack options require --apply.")
    if args.version:
        print(json.dumps(dict(tool="AE Animation Manager", version=VERSION, platform="windows-x64"),
                         separators=(",", ":")))
        return 0
    if args.license:
        print(notices())
        return 0
    action = next(k for k in ("inspect", "verify", "apply", "restore", "recover") if getattr(args, k))
    if action in ("apply", "restore", "recover") and not args.yes:
        parser.error("Read the change first. Confirm with --yes.")
    try:
        result = execute(action, getattr(args, action), **opts)
        print(json.dumps(result, sort_keys=True))
        return 0
    except (Exception, SystemExit) as exc:
        print(json.dumps({"error": describe(exc)}))
        return 1


def describe(exc):
    from packs import Problem
    if isinstance(exc, FileNotFoundError):
        return "Missing file or folder. Check the LARP runtime, VISE plugins folder and animation packs."
    if isinstance(exc, PermissionError):
        return "Access denied. Close the game and check folder permissions."
    if isinstance(exc, Problem):
        return str(exc)
    if isinstance(exc, OSError):
        return "File operation failed (system error %s). Check free space, path length and open files." % (
            getattr(exc, "winerror", None) or exc.errno or 0)
    return type(exc).__name__ + " • Check the installation, configuration and source packs."


def notices():
    path = Path(__file__).with_name("THIRD_PARTY.txt")
    if path.is_file():
        return path.read_text(encoding="utf-8")
    return "GPL-3.0-only. See LICENSE, NOTICE.md and the dependency notices in the release."


if __name__ == "__main__":
    multiprocessing.freeze_support()
    if sys.stdout:
        sys.stdout.reconfigure(encoding="utf-8", errors="replace")
    if len(sys.argv) > 1:
        raise SystemExit(cli())
    from window import run
    run(describe, notices)

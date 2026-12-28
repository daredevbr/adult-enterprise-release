# SPDX-License-Identifier: GPL-3.0-only
"""Rebuild the selected set from local sources. Do not splice two generated graphs."""
import os
from pathlib import Path
import shutil
import threading

import packs
from tools.ae_addons import assembly, mixed as inputs
from game import VERSION, installation, locked, verify_catalog, exists
from packs import Problem, clean_name, require, checked
from storage import Store, validate_packs, receipt, verify_unchanged, clear_scratch

STEPS = {"bind_pose": "Checking the base skeleton", "discover": "Finding scenes",
         "convert": "Converting motion", "anims": "Converting motion",
         "verify": "Reading clips back", "scenes": "Linking scenes", "icons": "Preparing base icons",
         "assets": "Preparing support files", "crosscheck": "Checking track references",
         "done": "Motion converted"}


def no_progress(*args):
    pass


def verify(store, progress=no_progress):
    require(not exists(store.pending), "Recover the interrupted update first.")
    verify_unchanged(receipt(store.base), store.base)
    result = verify_catalog(store.base, progress)
    return dict(status="verified", **result)


def copy_credits(items, roots, stage):
    credit_root = stage / "pack-credits"
    credit_root.mkdir()
    for item, root in zip(items, roots):
        dest = credit_root / item["label"]
        dest.mkdir()
        if (root / "_notices").is_dir():
            for f in (root / "_notices").iterdir():
                shutil.copyfile(f, dest / f.name)
        if assembly.write_credits(item, root, dest, packs):
            continue
        (dest / "CONVERSION.txt").write_text(
            f"Converted locally by AE Animation Manager {VERSION}.\n"
            "Motion retargeted from HKX to OANM v2. Compatible scenes normalized.\n"
            "Add-on artwork is excluded. Original icon choices are not reassigned.\n"
            "Keep the original pack, credits, notices and terms. No right to redistribute is granted here.\n"
            "For Open Animations Romance and Erotica, credit acenetizen (AcePleiades) and Frolique.\n"
            "https://github.com/acepleiades/OARE-for-OStim-SA/blob/main/LICENSE\n"
            "Source ID " + item["id"] + "\n", encoding="utf-8")


def assemble(store, stage, items, progress, cancel, workers):
    import convert_ostim as convert
    from bake_contacts import bake_dist

    validate_packs(items)
    if items[0].get("adopted"):
        return inputs.assemble(store, stage, items, progress, cancel, workers)
    paths = [store.cache(item) for item in items]
    legacy, extras = assembly.partition(items, paths, packs)
    convert.GENERIC_PACKS.clear()
    convert.PACK_ORDER[:] = ["OStim"]
    convert._spawn_variant_cache.clear()
    for item in legacy[1:]:
        convert.register_generic_pack(item["label"], item["id"])
    require("[" not in str(store.root) and "]" not in str(store.root),
            "Use an installation folder without square brackets for this build.")
    try:
        info = convert.run_conversion_offline(
            str(paths[0]), str(store.sources), str(stage),
            enabled_packs=[s["label"] for s in legacy], workers=workers, force=True,
            progress_cb=lambda tag, i, n, msg: progress(STEPS.get(tag, "Building the library"), i, n),
            log_cb=no_progress, cancel_event=cancel)
    except convert.ConversionCancelled as exc:
        raise Problem("Cancelled. Your active library is unchanged.") from exc
    assembly.combine(stage, extras, info, packs, progress)
    counts = {label: detail["total"] for label, detail in info["pack_stats"].items()}
    for item in items:
        require(counts.get(item["label"], 0) > 0,
                "No playable scenes from " + item["name"] + ". Check compatibility and duplicates.")
    progress("Building contact tracks", 0, info["total_playable"])
    output = bake_dist(str(stage), workers=workers, log=no_progress, cancel=cancel,
                       progress=lambda i, n: progress("Building contact tracks", i, n))
    require(output and not cancel.is_set(), "Cancelled. Your active library is unchanged.")
    copy_credits(items, paths, stage)
    results = verify_catalog(stage, progress)
    require(results["scenes"] == info["total_playable"] and results["clips"] == info["verified_files"],
            "The converted catalog does not match the pack inventory.")
    for item, path in zip(items, paths):
        require(store.cache(item) == path, "Source pack changed.")
    return {**results, "packScenes": counts}


def apply(store, *, base=None, add=(), remove=(), replace=False, rebuild=False,
          expected=None, progress=no_progress, cancel=None, workers=None):
    cancel = cancel or threading.Event()
    workers = max(1, min(workers or 4, 6, max(1, (os.cpu_count() or 4) - 1)))

    def check(stage, i, n):
        require(not cancel.is_set(), "Cancelled. Your active library is unchanged.")
        progress(stage, i, n)

    def source(path, primary):
        folder = Path(path)
        checked(folder, folder.is_dir())
        folder = folder.resolve(strict=True)
        game = installation(store.root)
        require(not folder.is_relative_to(game) and not game.is_relative_to(folder),
                "Select a ZIP or extracted pack outside the game folder.")
        incoming = tx / "pack"
        check("Checking source files", 0, 0)
        uid = inputs.import_source(folder, incoming, base=primary, progress=check, packs=packs)
        store.archive_source(incoming, uid)
        return dict(id=uid, name=clean_name(folder.name), label="OStim" if primary else "Pack_" + uid[:12])

    require(base or add or remove or rebuild, "Choose a pack or select Rebuild.")
    require(shutil.disk_usage(store.root).free >= 2 * 1024**3,
            "Free at least 2 GB on the game drive. Larger sets may need more.")
    tx, current, old = store.begin(replace)
    try:
        if expected is not None:
            require((current or {}).get("id", "") == expected, "Library changed. Check the folder again.")
        items = list((current or {}).get("packs", []))
        require(base or items, "Choose the complete base ZIP or folder first.")
        require(len(set(remove)) == len(remove) and set(remove) <= {s["id"] for s in items[1:]},
                "Remove add-ons by their full source IDs. The base cannot be removed separately.")
        items = [s for s in items if s["id"] not in remove]
        if base:
            items = [source(base, True)] + items[1:]
        for pack in add:
            items.append(source(pack, False))
        require(rebuild or items != (current or {}).get("packs"), "That selection is already installed.")
        check("Verifying source packs", 0, 0)
        summary = assemble(store, tx / "new", items, check, cancel, workers)
        check("Saving previous library", 0, 0)
        import storage
        from tools.ae_addons import voice_library
        voice_library.preserve(store, tx / 'new', current, summary, storage=storage, packs=packs)
        inputs.before_commit(store, items)
        store.commit(tx, old, items, summary)
        return store.status()
    except BaseException:
        # After operation.json exists, never clear this history. It may hold the only backup.
        if not exists(tx / "operation.json"):
            clear_scratch(tx)
        raise


def execute(action, folder, progress=no_progress, **options):
    with locked(folder) as root:
        store = Store(root)
        if action == "inspect":
            return store.status()
        if action == "verify":
            return verify(store, progress)
        if action in ("restore", "recover"):
            expected = options.get("expected")
            if expected is not None:
                require(store.status().get("id", "") == expected, "Refresh the folder before restoring.")
            return store.restore(recovery=action == "recover")
        require(action == "apply", "Unknown action.")
        return apply(store, progress=progress, **options)

# From a ZIP to a ready library

The mod downloads don't contain animations. **AE-Animation-Manager.exe** converts your local Skyrim Special Edition OStim Standalone material into AE's motion format. It's a separate Windows tool, so your setup EXE can stay in the drawer.

Use packs you trust, with permission for this use. Keep the original ZIPs, work files, licenses and credits. This tool grants no rights over anyone's assets.

## Get the base first

Start at [OStim Standalone by VersuchDrei and contributors](https://github.com/VersuchDrei/OStimNG). We tested [this revision](https://github.com/VersuchDrei/OStimNG/tree/7741d7d5e58d939aab128d28ae200de1f2716b4c). Use **Code → Download ZIP** there or [get that exact ZIP from the authors' repository](https://github.com/VersuchDrei/OStimNG/archive/7741d7d5e58d939aab128d28ae200de1f2716b4c.zip). See the [project license](https://github.com/VersuchDrei/OStimNG/blob/7741d7d5e58d939aab128d28ae200de1f2716b4c/LICENSE) and [credits](https://github.com/VersuchDrei/OStimNG/blob/7741d7d5e58d939aab128d28ae200de1f2716b4c/README.md). The repository is published under GPLv3. Check any separate asset terms before use.

The complete `data` tree supplies the reference poses, motion, scene definitions and actions. A DLL, loose poses, Skyrim game files or a behavior installer won't do that job. Keep the download outside the game folder. **Do not run any of its scripts or copy its files into the runner.**

## Build once

1. Install AE 0.5.1 using either method in the [setup guide](README.md). Close LARP and the launcher. Allow several GB of free space for conversion and history.
2. Open `AE-Animation-Manager.exe`. Choose the same LARP folder as in Setup. The runtime folder contains `vise_core.dll` and `larp.exe` or the supported LARP variant. On More Better it is typically `bin`. The tool follows `[vise] plugins_dir`. Check that the folder was recognized.
3. Pick **ZIP file → Choose base…** and select the full OStim Standalone archive. For an already extracted copy, choose **Folder** first and select its data folder. Pick only one copy of each file.
4. Click **Build library** and confirm. Leave the game closed until the tool finishes. It reads local files, converts motion to OANM v2, links playable scenes, calculates contact data and verifies the result before activating it.
5. Click **Verify**. Both **hug** and **kiss** and at least one compatible two-person floor scene must be available. A green check describes the files. In-game eligibility still depends on the situation.

## Add or remove a pack

One optional example with explicit cross-game retargeting permission is [Open Animations Romance and Erotica](https://github.com/acepleiades/OARE-for-OStim-SA) by **acenetizen (AcePleiades) and Frolique**. Read [the author's actual license](https://github.com/acepleiades/OARE-for-OStim-SA/blob/001be464c1abdc57e6e44f97874648d92ada1825/LICENSE) before downloading. [This is the revision we tested](https://github.com/acepleiades/OARE-for-OStim-SA/tree/001be464c1abdc57e6e44f97874648d92ada1825).

That permission comes with conditions. Keep the notices and credit the authors. The manager retargets motion and normalizes scene data locally. It skips add-on artwork and never substitutes different icon references. The author restricts icon changes and some types of reuse. Sharing or displaying modified material carries additional conditions including source and work-file disclosure. Keep conversions private unless you've reviewed and met all applicable terms. A public download alone says nothing about permission to port it.

- **Add pack…** queues an optional ZIP or folder. **Build library** applies the new set. A pack should contain its own HKX motions and OStim scene JSON. For other archive formats, extract a single authorized variant outside LARP first. The manager doesn't run FOMOD or scripts.
- **Remove** marks the selected add-on for exclusion. **Keep** cancels that mark. **Reset list** discards pending edits. Choose **Build library** to commit the list. Cached inputs and backups stay outside the live library. The base is required.
- **Rebuild** recalculates the current set from the cached inputs. If you change the base, check the add-ons again. Unsupported or incomplete scenes can be skipped. A pack contributing no playable scenes is rejected.
- **Verify** checks the current install, even if a different selection is pending. It checks file identities, motion data, speeds, actor tracks, the named gestures, compatible floor entries and the contact table.

### Reference check

These counts are from local conversion of the two revisions above. No pack is included. Other revisions can produce different totals.

| Selection | Playable scene files | Clips | Compatible floor entries | Directed gestures |
|---|---:|---:|---:|---|
| Base only | 278 | 981 | 112 | Both |
| Base plus OARE | 567 | 2,699 | 185 | Both |

## Restore a previous selection

Open the same folder in the manager and use **Restore previous**. You can step back through successive builds. Restoring the first build returns to an empty library if there wasn't one before. Restore an earlier library with compatible gestures or build a new one before playing with Work Issues.

The manager keeps cached sources and previous sets in `AdultEnterprise.Library` beside `vise_core.dll`. Keep that folder. Each build needs space for a full additional library. In `plugins/AdultEnterprise` (or its counterpart in your configured plugin directory), it manages `animations`, `data`, `icons`, `sounds`, `translations`, `pack-credits` and `ae-library.json`. Existing folders from another library require explicit backup and replacement. It leaves saves, INI settings, appearance presets and alignment files alone.

If the process stops mid-swap, keep the game closed, reopen the manager and click **Recover**. If it reports modified files, make a separate copy of your edits before investigating. It will not silently overwrite them. Use **Restore previous** for packs and **Restore** in AE Setup for the mod itself.

## Command line

The same tool supports local checks and scripted changes. Check the full pack IDs from `--inspect` before using `--remove`. Review every change before adding `--yes`.

```powershell
$root = 'C:\Games\LARP'
.\AE-Animation-Manager.exe --inspect $root
.\AE-Animation-Manager.exe --apply $root --base 'C:\Packs\base.zip' --yes
.\AE-Animation-Manager.exe --verify $root
.\AE-Animation-Manager.exe --apply $root --add 'C:\Packs\addon.zip' --yes
.\AE-Animation-Manager.exe --inspect $root
```

Use `--help` for all options or `--license` for included notices. Source and build instructions are on the [release page](https://github.com/daredevbr/adult-enterprise-release/releases/tag/v0.5.1).

# Adult Enterprise 0.5.1 for LARP

> [!IMPORTANT]
> **Your game files stay yours.** We do not publish, host, distribute or link to Rockstar Games or Take-Two game files or assets. These mods and their installers do not edit or replace the official game executable or asset archives on disk. We don't know where you got your files and can't tell you where or how to get them. You must supply your own lawfully obtained copy.
>
> The mods change behavior while the game runs. They write mod files and settings. Work Issues can also record progress through VISE and affect in-game earnings. Back up your saves before playing. Our own contributions are original. Adult Enterprise builds on OStimGTA, and licensed code and components remain credited to their authors. We're independent, with no official affiliation or endorsement. We don't support piracy or intellectual property infringement.

**One scene engine. One inbox. Your call.** Take the camera for a spin, find a scene that works with the space you're in, or let a companion mod handle the invitation. Adult Enterprise (AE) looks after playback, alignment and control. Onlygram keeps messages from compatible mods in one place.

[Download for Windows x64](https://github.com/daredevbr/adult-enterprise-release/releases/tag/v0.5.1) · [Animation guide](ANIMATIONS.md) · [Controls](CONTROLS.md) · [Work Issues](https://github.com/daredevbr/work-issues-release/releases/tag/v0.5.1)

For adults 18+ only. Use in offline story mode with adult participants.

## What's fixed in 0.5.1

AE Setup, AE Animation Manager and the manual archives now use the plugin folder loaded by VISE. **On LARP More Better the default is `bin/plugins`.** The plugin and its manifest are the same 0.5.0 files, so seeing that number in the manifest is expected. Already playing with one working copy there? Keep it. Use the new animation manager for LARP.

Use [0.5.0 for legacy VODKA installations](https://github.com/daredevbr/adult-enterprise-release/releases/tag/v0.5.0). Keep each runner's backups and tools together.

## First install

You need Windows x64, a working LARP runner with your lawful game build **1.0.2.1**, .NET Framework 4.8 and a backup of your saves and settings. The two tools work without Python, a compiler or a Skyrim installation.

1. **Check VISE.** Close the game and launcher. Follow the [VISE 0.9.10 Windows Runner Bundle instructions](https://github.com/letilav0/VISE/releases/tag/v0.9.10) for your runner. Keep the included ViceHook 0.30.0. The tools check the exact bundle files, including `profiles/1.0.2.1.json`. Another bridge with the same version can have different contents.
2. **Install AE.** Download [AdultEnterprise-0.5.1-Setup.exe](https://github.com/daredevbr/adult-enterprise-release/releases/download/v0.5.1/AdultEnterprise-0.5.1-Setup.exe) and [AE-Animation-Manager.exe](https://github.com/daredevbr/adult-enterprise-release/releases/download/v0.5.1/AE-Animation-Manager.exe) outside the runner. In Setup choose the LARP folder or its `bin` folder, then **Check folder** and **Install**. Keep `AdultEnterprise.backup`. A missing library at this stage is expected.
3. **Give it something to play.** Follow the [animation guide](ANIMATIONS.md) to get the base from its authors. Open **AE Animation Manager**, choose the same LARP folder, pick **Choose base…**, select the downloaded ZIP and click **Build library**. When it finishes, click **Verify**. Look for both gestures and at least one floor scene. Come back to this tool whenever you want to change packs.
4. **Optional side job.** Install [Work Issues 0.5.1](https://github.com/daredevbr/work-issues-release/releases/tag/v0.5.1) in the same runner after verification. You can also use AE on its own. Onlygram needs an eligible message or section from an installed client. It won't give you an empty app just for installing AE.
5. **Try it out.** In free roam, tap the semicolon key on a US keyboard. Find a suitable scene, try the camera, then press **End**. On first use the mod creates `plugins/AdultEnterprise.ini`. See [the keys and controller prompts](CONTROLS.md).

Install one scene provider at a time. Close the game before making changes. If setup sees OStimGTA, stop unless you recognize the module and can verify its exact SHA-256 from a trusted source. Back up its settings and library first. You can remove it using its original installer or use AE's explicit backup and replacement option. Never rename a second provider to keep it loaded.

## If the plugins were put in `mods`

Back up your settings and library with the game and launcher closed. Check the folder that contains `vise_core.dll`. On More Better, look inside `bin`. On a flat layout, start next to `larp.exe`. The plugin directory must already exist. A relative `plugins_dir` under `[vise]` in `vise.ini` overrides the default `plugins` folder. The launcher by itself is insufficient.

- Look for **one copy** of each ASI. Keep `AdultEnterprise.manifest.json`, `AdultEnterprise.ini` if present and the `AdultEnterprise` library beside the AE plugin. Keep `WorkIssues` with its plugin. A previous move may have left these files behind.
- If a tool owns the installation, use its recovery or restore option before switching installers. Never discard a receipt. For a misplaced manual install, check it with the new Setup first. It can move a recognized AE module or descriptor from `mods` together with its adjacent settings and library when the destination is free. If you already moved the ASI, leave the remaining files where they are for the check. If it reports a conflict, compare the files against your original archives and backups. Resolve duplicates before installing. Never overwrite a customized directory or merge two libraries blindly.
- Verify the library after moving. Install or check WI last. When both ASIs are registered, VISE should load each one once.

## Prefer to install by hand?

Use [AdultEnterprise-0.5.1-Manual.zip](https://github.com/daredevbr/adult-enterprise-release/releases/download/v0.5.1/AdultEnterprise-0.5.1-Manual.zip) for AE alone or [AE-WI-0.5.1-Manual.zip](https://github.com/daredevbr/adult-enterprise-release/releases/download/v0.5.1/AE-WI-0.5.1-Manual.zip) for both. Pick one method per mod. Extract the archive outside LARP. Copy the **contents** of its `plugins` folder into the VISE plugin directory. Stop if anything would be overwritten. For the combined archive, follow `START-HERE.md`.

```text
LARP More Better/
  bin/
    larp.exe
    vise_core.dll
    vise.ini
    plugins/
      AdultEnterprise.asi
      AdultEnterprise.manifest.json
```

On a flat layout, omit `bin/`. Follow steps 3–5 above. The animation manager creates `AdultEnterprise/` in that same plugin directory. A manual install has no setup receipt. Keep a record of the files you copied.

## Changing your mind is allowed

- **Remove an add-on** in the animation manager. Select its row, choose **Remove**, then **Build library**. **Restore previous** returns to the prior pack selection. **Recover** finishes an interrupted library change.
- **Remove the module** after removing dependent mods with their own installers. For a managed install, open the same AE Setup, check the folder and choose **Restore**. For a manual install, remove only the two matching files you copied. Keep your library and INI if you plan to return.
- **Keep the histories separate.** `AdultEnterprise.backup` belongs to Setup. `AdultEnterprise.Library` stores the animation manager's cached inputs and previous libraries. Keep both while you might need a rollback. Never delete a pending record. Back up game saves separately.

## Quick fixes

| What happened | What to check |
|---|---|
| Setup won't install | Check the folder with `vise_core.dll` and the LARP runtime, the exact VISE bundle, its `vise.ini` and `profiles/1.0.2.1.json`. Close the game and launcher. Use a short local path without links or junctions. |
| The menu doesn't open | Verify the library, check your keyboard layout and give the game focus. Close text entry and the phone. A client activity can own the controls. |
| A gesture is missing | Rebuild with the documented base by itself. Use **Verify** in the animation manager before adding packs one by one. |
| Setup won't restore | Finish library recovery first. Remove dependent mods with their own tools. Keep the backups and don't overwrite a file the installer reports as modified. |

The Windows executables are unsigned. Compare downloads with `SHA256SUMS.txt`. If your protection software objects, stop and check the source or report the detection. Leave security protections enabled.

## Code, credits and fair play

Adult Enterprise is an unofficial, free community project. We don't distribute Rockstar Games or Take-Two files, game assets, animation packs, or other people's copyrighted material without permission. We don't encourage piracy or infringement of anyone's intellectual property. Bring your own legitimate files. No affiliation with or endorsement by Rockstar Games, Take-Two, the runner developers or the animation authors is implied.

Our code and tools are distributed under [GPL-3.0-only](LICENSE), without warranty. Copyright stays with the respective authors. See [credits and third-party terms](NOTICE.md), [build instructions](https://github.com/daredevbr/adult-enterprise-release/blob/v0.5.1/BUILD.md) and the corresponding source ZIP on the same release page. Please leave game files, saves and other people's assets out of issue reports.

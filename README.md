# Adult Enterprise 0.5.0

> [!IMPORTANT]
> **Your game files stay yours.** We do not publish, host, distribute or link to Rockstar Games or Take-Two game files or assets. These mods and their installers do not edit or replace the official game executable or asset archives on disk. We don't know where you got your files and can't tell you where or how to get them. You must supply your own lawfully obtained copy.
>
> The mods change behavior while the game runs. They write mod files and settings. Work Issues can also record progress through VISE and affect in-game earnings. Back up your saves before playing. Our own contributions are original. Adult Enterprise builds on OStimGTA, and licensed code and components remain credited to their authors. We're independent, with no official affiliation or endorsement. We don't support piracy or intellectual property infringement.

Building this exact release? Use the [v0.5.0 source snapshot](https://github.com/daredevbr/adult-enterprise-release/tree/v0.5.0). This front page includes an extra notice for players.

**One scene engine. One inbox. Your call.** Take the camera for a spin, find a scene that works with the space you're in, or let a companion mod handle the invitation. Adult Enterprise (AE) looks after playback, alignment and control. Onlygram keeps messages from compatible mods in one place.

[Download for Windows x64](https://github.com/daredevbr/adult-enterprise-release/releases/tag/v0.5.0) · [Animation guide](ANIMATIONS.md) · [Controls](CONTROLS.md) · [Work Issues](https://github.com/daredevbr/work-issues-release/releases/tag/v0.5.0)

For adults 18+ only. Use in offline story mode with adult participants. Built for the VODKA runner, because everybody loves vodka. Please keep the keyboard dry.

## First time here?

Bring your own lawfully obtained game files, a working Windows x64 VODKA setup for game build **1.0.2.1**, and a backup of your saves and settings. You need .NET Framework 4.8 to run setup. You won't need Python, a compiler or a Skyrim installation to run the two tools.

1. **Start with the host.** Close the game and launcher. Get [VISE 0.9.8](https://github.com/letilav0/VISE/releases/tag/v0.9.8) from the [official VISE repository](https://github.com/letilav0/VISE). Extract `VISE-Runner-Bundle-0.9.8-windows-x64.zip` to a new folder, follow its README and run `Install-VISE.cmd` for your VODKA folder. Keep the included **ViceHook 0.30.0**. A separate ViceHook download can replace it with an incompatible build. The Developer SDK is for building mods.
2. **Install AE.** Get `AdultEnterprise-0.5.0-Setup.exe` and `AE-Animation-Manager.exe` from [Releases](https://github.com/daredevbr/adult-enterprise-release/releases/tag/v0.5.0). Keep them outside the runner. Open Setup, pick the folder containing `vodka.exe` and `mods`, choose **Check folder**, then **Install**. Keep `AdultEnterprise.backup`. A missing library at this stage is expected.
3. **Give it something to play.** Follow the [animation guide](ANIMATIONS.md) to get the base from its authors. Open **AE Animation Manager**, choose the same VODKA folder, pick **Choose base…**, select the downloaded ZIP and click **Build library**. When it finishes, click **Verify**. Look for both gestures and at least one floor scene. Come back to this tool whenever you want to change packs.
4. **Optional side job.** Install [Work Issues 0.5.0](https://github.com/daredevbr/work-issues-release/releases/tag/v0.5.0) in the same runner after verification. You can also use AE on its own. Onlygram needs an eligible message or section from an installed client. It won't give you an empty app just for installing AE.
5. **Try it out.** In free roam, tap the semicolon key on a US keyboard. Find a suitable scene, try the camera, then press **End**. On first use the mod creates `mods/AdultEnterprise.ini`. See [the keys and controller prompts](CONTROLS.md).

Install one scene provider at a time. Close the game before making changes. If setup sees OStimGTA, stop unless you recognize the module and can verify its exact SHA-256 from a trusted source. Back up its settings and library first. You can remove it using its original installer or use AE's explicit backup and replacement option. Never rename a second provider to keep it loaded.

## Prefer to install by hand?

Use `AdultEnterprise-0.5.0-Manual.zip` **instead of the setup EXE**. You still need the host and animation manager. Extract the ZIP outside VODKA and copy the two files inside its `mods` folder to your runner's existing `mods` folder. Stop if either file already exists or another scene provider is active. If you installed with Setup previously, finish recovery or restore with that installer first.

```text
VODKA/
  vodka.exe
  mods/
    AdultEnterprise.asi
    AdultEnterprise.manifest.json
```

Follow steps 3–5 above. The manager creates the library under `mods/AdultEnterprise/`. It works for both installation methods. A manual install has no setup receipt, so the EXE won't take it over.

## Changing your mind is allowed

- **Remove an add-on** in the animation manager. Select its row, choose **Remove**, then **Build library**. **Restore previous** returns to the prior pack selection. **Recover** finishes an interrupted library change.
- **Remove the module** after removing dependent mods with their own installers. For a managed install, open the same AE Setup, check the folder and choose **Restore**. For a manual install, remove only the two matching files you copied. Keep your library and INI if you plan to return.
- **Keep the histories separate.** `AdultEnterprise.backup` belongs to Setup. `AdultEnterprise.Library` stores the animation manager's cached inputs and previous libraries. Keep both while you might need a rollback. Never delete a pending record. Back up game saves separately.

## Quick fixes

| What happened | What to check |
|---|---|
| Setup won't install | Check the folder above `mods`, the exact VISE bundle, its `vise.ini` and `profiles/1.0.2.1.json`. Close the game and launcher. Use a short local path without links or junctions. |
| The menu doesn't open | Verify the library, check your keyboard layout and give the game focus. Close text entry and the phone. A client activity can own the controls. |
| A gesture is missing | Rebuild with the documented base by itself. Use **Verify** in the animation manager before adding packs one by one. |
| Setup won't restore | Finish library recovery first. Remove dependent mods with their own tools. Keep the backups and don't overwrite a file the installer reports as modified. |

The Windows executables are unsigned. Compare downloads with `SHA256SUMS.txt`. If your protection software objects, stop and check the source or report the detection. Leave security protections enabled.

## What's next

The 0.6.0 development build groups actions by position across compatible packs, keeps position changes within reach, and adds editable playlists and independent meter controls. Work Issues is testing longer default gestures and a softer finish. These are previews. Use the matching 0.5.0 pair for this release.

## Code, credits and fair play

Adult Enterprise is an unofficial, free community project. We don't distribute Rockstar Games or Take-Two files, game assets, animation packs, or other people's copyrighted material without permission. We don't encourage piracy or infringement of anyone's intellectual property. Bring your own legitimate files. No affiliation with or endorsement by Rockstar Games, Take-Two, the runner developers or the animation authors is implied.

Our code and tools are distributed under [GPL-3.0-only](LICENSE), without warranty. Copyright stays with the respective authors. See [credits and third-party terms](NOTICE.md), [build instructions](BUILD.md) and the corresponding source ZIP on the same release page. Please leave game files, saves and other people's assets out of issue reports.

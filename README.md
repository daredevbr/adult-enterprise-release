# Adult Enterprise 0.6.0

[Português](LEIA-ME.md) · [Animation Manager](ANIMATIONS.md) · [Controls](CONTROLS.md) · [Credits](NOTICE.md)

Adult Enterprise brings a scene studio and the Onlygram inbox to offline story mode. Change a pose, browse a creator's animations, save favorites and control the camera. Compatible mods such as Work Issues use the same player and library. A fresh install can build the OStimNG base for you.

**Adults 18+ only. Use with adult participants in offline story mode.** You must supply your own lawfully obtained game. We do not provide or link to game files, or advise on obtaining them. Our tools do not replace the game's executable or asset archives. Mods can change gameplay, write settings and, in the case of Work Issues, affect earnings and progress. Back up saves and settings first. This independent project builds on OStimGTA and other credited work. No official affiliation or endorsement is implied. We do not support piracy or infringement.

## Install with Setup

1. Close the game and launcher. Use Windows x64, a working LARP, LARP More Better or VODKA installation for game build 1.0.2.1, and the [VISE Windows Runner Bundle](https://github.com/letilav0/VISE/releases) with its matching ViceHook. **We recommend VISE 1.1.0 or later.** Setup checks for the required files. A different version can pass the file checks and still have runtime differences.
2. Run `AdultEnterprise-0.6.0-Setup.exe` from a separate folder. Choose your runner below and scan it. Check the destination before you confirm. If Setup detects an older provider, compare its entire SHA-256 against a trusted reference before proceeding.
3. Select **Install**. With an empty library, Setup downloads about 110 MB from [VersuchDrei/OStimNG on GitHub](https://github.com/VersuchDrei/OStimNG/tree/6d9cf3b0befdf085740cc41373d646406cbf5107), checks the archive, then converts and verifies it on your PC. Keep the game closed until completion. An existing library stays in place. A partial library needs inspection before you continue.
4. If the download stops after the module was installed, scan again and choose **Install base** or **Retry**. You can also [use a local archive](ANIMATIONS.md). Choose **Verify library** to check the result.
5. Optional packs go through `AE-Animation-Manager.exe`. For the club career, install **Work Issues 0.6.0** last, selecting the same runner. Start the game with mods enabled. The default menu key on a US keyboard is the semicolon.

| Runner | Folder to select | Default VISE plugin folder |
|---|---|---|
| LARP | Folder containing `larp.exe` | `plugins` |
| LARP More Better | Outer folder or the `bin` containing `larp.exe` | `bin/plugins` relative to the outer folder |
| VODKA | Folder containing `vodka.exe` | `plugins` |

Look for `vise_core.dll` and `vise.ini` next to the runtime executable. If `[vise] plugins_dir` specifies another folder, that folder takes precedence. Use just one plugin directory. Avoid duplicate ASIs under `mods`, other plugin folders or a VISE package. Keep each installation's history with that runner.

## Manual install

Extract `AdultEnterprise-0.6.0-Manual.zip` outside the game. Copy **the contents of** `plugins` into the actual VISE plugin folder. Keep `AdultEnterprise.asi` and `AdultEnterprise.manifest.json` together. Avoid an extra `plugins/plugins` level. The ZIP contains the module, descriptor and guides. You still need a library. Use **Install base** in Setup for this recognized pair or build it from an authorized local OStimNG ZIP with the [Animation Manager](ANIMATIONS.md). Keep your INI, favorites and any working library.

If you chose the combined AE + WI archive, follow its `START-HERE.md` instead. Never overlay a managed installation with a manual copy.

## Update or remove

- Keep your previous installers, configuration, library, backups and a pre-update save. Use the previous WI installer to remove managed WI first. Remove any other managed clients before restoring AE with its original installer. Then install the new pair in order. Preserve `AdultEnterprise.backup` and `AdultEnterprise.Library`. Old histories belong to their original installation. Do not copy receipts between runners.
- **Restore** in Setup returns the managed module to its prior state. It keeps local settings and packs. The Animation Manager's **History** handles content changes. Finish any pending recovery before changing releases.
- For an entirely manual install, close the game, remove dependent clients first, then remove just the two AE module files you copied. Retain your library and preferences. Restore your previous files from your own backup when appropriate. Never delete the entire plugin folder.
- Keep a separate save made before upgrading Work Issues. An older version may not read career progress written by 0.6.0.

The matching source is in `AdultEnterprise-0.6.0-source.zip`. See [LICENSE](LICENSE) and [NOTICE.md](NOTICE.md). The game, runners, VISE, animations and voice packs are obtained separately.

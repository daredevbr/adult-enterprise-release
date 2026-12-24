# Adult Enterprise 0.5.1 • Notices and credits

Adult Enterprise is a modified, unofficial fork of [OStimGTA](https://github.com/charleskleinman/OStimGTA) by charleskleinman and contributors. Its original copyright and license notices apply. This build is distributed under the GNU GPL version 3 only, without warranty. See [LICENSE](LICENSE). Corresponding source is available in the same [release](https://github.com/daredevbr/adult-enterprise-release/releases/tag/v0.5.1).

On 24 December 2026, the installer, manual archives and library manager were adapted to the VISE plugin directory on LARP. The native plugin and its descriptor remain at 0.5.0.

Our changes through 23 December 2026 include an independent module and storage layout, actor validation, playback and session control, the native client API, shared phone interface, Windows setup and local pack builder. The motion decoder, contact estimator and graph converter were adapted for offline conversion with validated inputs, local caching, change records and restoration. No service affiliation or upstream endorsement is implied.

## Work Issues 0.4.0 and Onlygram

The conversation icon and input and drawing techniques in `src/ae/game/phone_canvas.hpp` and `src/ae/game/phone.inl` are adapted from Work Issues 0.4.0 (PhoneArt.cpp, PhoneInput.hpp, Phone.cpp, PhoneChrome.cpp and PhoneView.cpp), under GPL version 3 only. On 23 December 2026 we adapted these for an inbox with per-client selection, pagination and focus. The QoS shortcut and its artwork remain with Work Issues.

## VISE

The two Game UI headers under `third_party/vise` come from VISE. The [MIT notice](third_party/vise/LICENSE) is included. This release targets the official Windows Runner Bundle 0.9.10 with the bundled compatibility bridge. Runtime DLLs are not included.

## Upstream notices

**OStimGTA** is licensed under the **GNU General Public License v3.0** (see [LICENSE](LICENSE)).

This project builds upon, interfaces with, or references the following third-party works and community projects. Each retains its own license and copyright.

---

## 1. ViceHook (MIT License)

OStimGTA is a native C++20 plugin built against the **ViceHook** SDK ([https://github.com/0x000NULL/vicehook](https://github.com/0x000NULL/vicehook)).

```text
MIT License

Copyright (c) 2026 Ethan Aldrich

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
```

Per ViceHook's `NOTICE.md`, ViceHook's runtime and SDK incorporate:
- **GTA VI NativeDB** from ScriptHook VI (`modpapi/scripthook-vi`), licensed under **CC BY 4.0**.
- **MinHook** v1.3.3 (Copyright (C) 2009-2017 Tsuda Kageyu) with **Hacker Disassembler Engine** (Copyright (c) 2008-2009 Vyacheslav Patkov), licensed under **BSD 2-Clause**.
- **Lua 5.4.7** (Copyright (C) 1994-2024 Lua.org, PUC-Rio), licensed under the **MIT License**.

---

## 2. GTA VI NativeDB (CC BY 4.0)

Native function names, hashes, and signatures used in `src/natives.h` and via the ViceHook SDK are derived from the **GTA VI NativeDB** ([https://github.com/modpapi/scripthook-vi](https://github.com/modpapi/scripthook-vi)), licensed under **Creative Commons Attribution 4.0 International (CC BY 4.0)** ([https://creativecommons.org/licenses/by/4.0/](https://creativecommons.org/licenses/by/4.0/)).

No source code from ScriptHook VI is included in OStimGTA. The CC BY 4.0 license applies only to the NativeDB database itself and grants no rights over GTA VI or Rockstar Games / Take-Two Interactive material.

---

## 3. Kerosene (MIT License)

**Kerosene** ([https://github.com/ACDevkit/Kerosene](https://github.com/ACDevkit/Kerosene)) was used as a technical reference for GTA VI FreeCam rotation units (`SET_CAM_ROT` radian convention). The ambient model identifiers in `src/ae/game/guests.hpp` are a subset of the MIT-licensed Kerosene model list via VISE's `ped_catalog_data.hpp`. Adult Enterprise selects the profiles independently of the consumer.

```text
MIT License

Copyright (c) 2026 ACDevkit and the Kerosene contributors (https://github.com/ACDevkit/Kerosene, https://kerosene.gg)

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
```

---

## 4. OStim Standalone / OStimNG (GNU GPL v3.0)

OStimGTA implements the **OStim Standalone (OStimNG)** scene graph, action/alignment format, and animation ecosystem ([https://github.com/VersuchDrei/OStimNG](https://github.com/VersuchDrei/OStimNG)), licensed under the **GNU General Public License v3.0**.

**OStim Standalone / OStimNG Authors & Contributors:**
- VersuchDrei
- Sairion350
- Qudix
- Ace
- Moon
- Gus Crow
- Keed

---

## 5. Animation packs supplied separately

No animation files, audio, scene packs or artwork from these packs are redistributed. The AE tool reads authorized local ZIPs and folders. Credit for the OStim Standalone base goes to the OStim team and its contributors listed above. Open Animations Romance and Erotica is by acenetizen (AcePleiades) and Frolique. [Its license](https://github.com/acepleiades/OARE-for-OStim-SA/blob/main/LICENSE) permits retargeting for other games and imposes specific restrictions on icons, credits, disclosure and reuse. No rights to other people's assets are granted by this tool.

---

## Disclaimer

OStimGTA contains no Rockstar Games / Take-Two Interactive code, data, or assets. Grand Theft Auto VI is a trademark of Take-Two Interactive Software, Inc. This project is an independent, non-commercial community modification and is not affiliated with Rockstar Games, Take-Two Interactive, the VODKA / Larp / VIctory / Darner authors, or the ViceHook authors.

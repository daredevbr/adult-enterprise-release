# Adult Enterprise 0.6.0 • Notices and credits

Adult Enterprise is a modified, unofficial fork of [OStimGTA](https://github.com/charleskleinman/OStimGTA) by charleskleinman and contributors. Its original copyright and license notices apply. This build is distributed under the GNU GPL version 3 only, without warranty. See [LICENSE](LICENSE). The matching sources and build scripts accompany this release in `AdultEnterprise-0.6.0-source.zip`.

On 28 December 2026, Adult Enterprise updated the in-scene interface, content and voice management, motion handling, client API, installer and local converter. The installer can download a pinned OStimNG archive from its authors on first use. The archive, converted library and third-party packs are not embedded in the distribution.

Our changes through 23 December 2026 include an independent module and storage layout, actor validation, playback and session control, the native client API, shared phone interface, Windows setup and local pack builder. The motion decoder, contact estimator and graph converter were adapted for offline conversion with validated inputs, local caching, change records and restoration. No service affiliation or upstream endorsement is implied.

## OStimGTA 5.7.0 · Estúdio e Biblioteca

Em 27/12/2026 e 28/12/2026 adaptamos trechos e formatos do [OStimGTA de charleskleinman e colaboradores](https://github.com/charleskleinman/OStimGTA/tree/baf15f5ff29e3acd54bc816749d399c5bdd8aa69) sob [GPL versão 3](LICENSE). Os ajustes alcançam áudio, expressões, câmera, figurino, papéis, ritmo e comandos em `src/`, `src/ae/game/` e `src/ae/runtime/`, e leitura e conversão em `tools/library/inspect_hkx.py`, `tools/library/convert_ostim.py`, `tools/library/tools/ae_convert/` e `tools/library/tools/ae_addons/`. A Biblioteca também preserva as atribuições de [5.6.0.3](https://github.com/charleskleinman/OStimGTA/tree/a5c8b03). Os exemplos de nomes e pacotes nos protótipos são ilustrativos. Os executáveis não incluem gravações de terceiros nem animações de jogos.

## OStimGTA v5.5.0 · Estúdio e figurino

Em 27/12/2026 adaptamos a consulta e o envio de peças de vestuário de `src/undress_metaped.h`, a profundidade de campo de `src/natives.h` e os controles de câmera da [versão 5.5.0 de charleskleinman e colaboradores](https://github.com/charleskleinman/OStimGTA/tree/169461ba1d18dd847af510206cea39a13f55202b), sob [GPL versão 3](LICENSE). Os arquivos modificados incluem `src/vsu_undress.h`, `src/undress_metaped.h`, `src/natives.h`, `src/freecam.h` e `src/ae/game/ensemble*.inl`. O AE mantém a interface própria e verifica a identidade dos participantes a cada troca. O instalador não distribui ativos de jogo nem pacotes de animações de terceiros.

## OStimGTA · estúdio de cena

Em 24/12/2026 adaptamos a partir da [revisão 03e1b38 de charleskleinman e colaboradores](https://github.com/charleskleinman/OStimGTA/tree/03e1b387a262e415c08dcc139de36487759eb103), sob a [GPL versão 3](LICENSE), os controles de câmera e a chamada de luz local em `src/freecam.h` e `src/natives.h`. As rotinas de pausa e iluminação inspiraram a implementação do estúdio em `src/ae/game/`. O AE mantém seu próprio menu, relógio de serviço, vínculo dos atores e política de retorno.

## OStimGTA v5.0.0 · adaptação de movimento

Em 23/12/2026 o Adult Enterprise adaptou partes de [OStimGTA v5.0.0](https://github.com/charleskleinman/OStimGTA/tree/1f9c47da760ad0b5b497f8dba94ea2f7a7d2af8a), de charleskleinman e colaboradores, sob [GPL versão 3](LICENSE). A origem é consultada somente como fonte. Nenhum executável do OStimGTA é necessário. Permanecem os créditos e as licenças abaixo.

A revisão altera `facial_engine.h`, `skeleton_engine.h`, `body_physics.h`, `ppa_engine.h`, `undress_metaped.h`, `ostim_graph.h`, `ostim_thread.h`, `OStimGTA.cpp` e auxiliares em `src/ae/game/`. Ela adapta expressões, olhar, respiração, contato e preservação da forma do corpo ao ciclo de sessão do Adult Enterprise. Ambos os consumidores continuam usando o SDK do AE.

## Work Issues 0.4.0 and Onlygram

The conversation icon and input and drawing techniques in `src/ae/game/phone_canvas.hpp` and `src/ae/game/phone.inl` are adapted from Work Issues 0.4.0 (PhoneArt.cpp, PhoneInput.hpp, Phone.cpp, PhoneChrome.cpp and PhoneView.cpp), under GPL version 3 only. On 23 December 2026 we adapted these for an inbox with per-client selection, pagination and focus. The QoS shortcut and its artwork remain with Work Issues.

## VISE

The two Game UI headers under `third_party/vise` come from VISE. The [MIT notice](third_party/vise/LICENSE) is included. The headers are from VISE 1.1.0. Use the compatibility bridge supplied with VISE. Runtime DLLs are not included.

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

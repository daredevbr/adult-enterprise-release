# Animation Manager 0.6.0

[Player guide](README.md) · [Guia em português](LEIA-ME.md)

## English

If Setup has built the OStimNG base, **you are ready to play**. Avoid adding a second base. Use the manager for optional packs, conversions, verification or a restore. Only convert material you are authorized to use. Keep your original files, notices and credits.

1. Close the game and launcher. Run `AE-Animation-Manager.exe` outside the runner. Choose your language and the **same installation** you selected in Setup. Check the destination banner. Each runner has its own library.
2. With an empty library, use **Install base** in Setup, or choose **Add** and select a complete [OStimNG source ZIP from the original project](https://github.com/VersuchDrei/OStimNG/archive/6d9cf3b0befdf085740cc41373d646406cbf5107.zip). Keep the archive outside the game. The converter needs the skeleton, definitions and clips. Do not run scripts from packs.
3. With the base present, use **Add** for optional packs. Review the changes. Click **Apply changes** and confirm the destination. Let the manager finish and verify the library before you play.
4. Verify and adopt a manual library to make a backup. Adopted contents remain grouped. For an interrupted change, use **History** to recover before editing. Restoring the whole library includes managed voices.

### Supported inputs

- OStim add-ons with compatible clips and definitions. HKX v8 spline or interleaved clips require an original OStim base with source references, a compatible package and the 22 core bones. A loose HKX file or an adopted library without sources is insufficient.
- Compatible WickedWhims `.package` files with per-participant rotation and zero additional XYZ offsets. Virt-A-Mate Timeline `.json`, `.vap`, `.bvh` and `.var` inputs. For SLAL, use a folder with `slal.json` and `clips` containing OANIM v2 files with 52 or 56 bones.
- Prepare supported WW, VaM or SLAL material offline in a new folder outside the game, or import directly. Not every scene will match every actor, room or item of furniture.
- Manage optional voice packs after installing or adopting the library. Review permission and credit before applying. See **Help** for audio formats, limits and recovery.

Keep `AdultEnterprise.Library` next to the runtime and the `AdultEnterprise` folder inside the plugin directory. Leave space for another copy. Changing the runner, plugin directory or module may invalidate confirmation. Scan the destination again. Use the original installation and version to restore its history. Do not move receipts.

## Português

Se o instalador já preparou a base OStimNG, **você já pode jogar**. Evite adicionar a base duas vezes. Use o gerenciador para incluir pacotes, preparar conversões, conferir a biblioteca ou restaurar uma versão anterior. Converta apenas material autorizado. Guarde fontes, avisos e créditos.

1. Feche o jogo e o launcher. Abra `AE-Animation-Manager.exe` fora do runner. Escolha o idioma e a **mesma instalação** usada no instalador. Confira o destino. Cada runner tem a própria biblioteca.
2. Se ela estiver vazia, use **Instalar base** no instalador. Para usar arquivos locais, clique em **Adicionar** e selecione um [ZIP completo do projeto original OStimNG](https://github.com/VersuchDrei/OStimNG/archive/6d9cf3b0befdf085740cc41373d646406cbf5107.zip). Mantenha o ZIP fora do jogo. A conversão usa o esqueleto, as definições e os clipes da base. Não execute scripts de pacotes.
3. Com a base pronta, use **Adicionar** para os complementos. Confira as mudanças, clique em **Aplicar alterações** e confirme o destino. Aguarde a conclusão e verifique a biblioteca antes de jogar.
4. Se a biblioteca foi montada manualmente, verifique e adote para fazer uma cópia de segurança. O conteúdo adotado permanece agrupado. Se uma operação for interrompida, recupere pelo **Histórico** antes de editar. A restauração da biblioteca inteira inclui as vozes gerenciadas.

O gerenciador aceita complementos OStim compatíveis, WickedWhims (`.package`), Virt-A-Mate (`.json`, `.vap`, `.bvh` e `.var` compatíveis) e pastas SLAL com `slal.json` e OANIM v2 de 52 ou 56 ossos em `clips`. No WW, é possível girar cada participante. Os deslocamentos XYZ adicionais devem ser nulos. HKX v8 exige pacote compatível, referências da base OStim original e 22 ossos centrais. Uma biblioteca adotada sem os arquivos de origem não fornece essas referências.

A conversão offline de WW, VaM e SLAL usa uma nova pasta fora do jogo. As opções em cena dependem dos participantes, posição e ambiente. Para as vozes, instale ou adote a biblioteca primeiro e confira créditos e permissões. Veja formatos e limites em **Ajuda e limites**.

Preserve `AdultEnterprise.Library` junto ao executável do runner e `AdultEnterprise` na pasta de plugins. Reserve espaço para uma cópia extra. Se mudar o runner, a pasta de plugins ou o módulo, confira o destino novamente. Use a instalação e a versão originais para recuperar um histórico antigo. Mantenha os recibos no lugar.

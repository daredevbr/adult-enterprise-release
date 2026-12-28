# Adult Enterprise 0.6.0

[English](README.md) · [Gerenciador de Animações](ANIMATIONS.md) · [Controles](CONTROLS.md) · [Créditos](NOTICE.md)

O Adult Enterprise reúne o estúdio de cena e a caixa de mensagens do Onlygram. Você pode escolher poses, navegar pelos pacotes, marcar favoritas e controlar a câmera. Mods compatíveis, como o Work Issues, usam a mesma biblioteca.

**Uso exclusivo por maiores de 18 anos, com participantes adultos no modo história offline.** Use uma cópia legítima do jogo. Não fornecemos os arquivos do jogo, links ou instruções de obtenção. Os instaladores preservam o executável e os arquivos de recursos oficiais. Mods podem mudar a experiência e gravar ajustes. O WI também pode afetar os ganhos e o progresso no jogo. Faça uma cópia dos saves antes de começar. Este projeto independente usa contribuições do OStimGTA e de outros autores creditados. Não há vínculo ou aprovação oficial. Não apoiamos pirataria nem violação de direitos.

## Pelo instalador

1. Feche o jogo e o launcher. No Windows x64, use uma instalação funcional de LARP, LARP More Better ou VODKA para o jogo 1.0.2.1. Instale o [Windows Runner Bundle do VISE](https://github.com/letilav0/VISE/releases) com o ViceHook que vem nele. **Recomendamos VISE 1.1.0 ou mais recente.** Outras versões podem passar pela verificação dos arquivos e apresentar diferenças durante o jogo.
2. Abra `AdultEnterprise-0.6.0-Setup.exe` em uma pasta separada. Escolha o destino abaixo e clique em **Ler pasta**. Se houver um provedor anterior, confira o SHA-256 completo com uma referência de confiança antes de prosseguir.
3. Confirme **Instalar**. Se a biblioteca estiver vazia, o instalador baixa cerca de 110 MB do [repositório de VersuchDrei/OStimNG no GitHub](https://github.com/VersuchDrei/OStimNG/tree/6d9cf3b0befdf085740cc41373d646406cbf5107), confere o ZIP, converte as animações neste computador e verifica a biblioteca. Mantenha o jogo fechado. Se já existir uma biblioteca, ela será preservada. Se houver conteúdo parcial, confira o estado no gerenciador.
4. Se o módulo estiver instalado e faltar a base, leia a pasta novamente e use **Instalar base** ou **Tentar novamente**. Também é possível [usar um ZIP local](ANIMATIONS.md). Confira o resultado em **Verificar biblioteca**.
5. Use `AE-Animation-Manager.exe` para os pacotes opcionais. Para jogar a carreira dos clubes, instale **Work Issues 0.6.0** por último, na mesma instalação. Inicie o jogo com os mods ativados.

| Runner | Pasta a selecionar | Destino padrão do VISE |
|---|---|---|
| LARP | A pasta de `larp.exe` | `plugins` |
| LARP More Better | A pasta externa ou a `bin` que contém `larp.exe` | `bin/plugins` a partir da pasta externa |
| VODKA | A pasta de `vodka.exe` | `plugins` |

Confira se `vise_core.dll` e `vise.ini` estão ao lado do executável do runner. Se você definiu `plugins_dir` na seção `[vise]`, use esse destino. Mantenha só uma cópia de cada ASI. Confira se há duplicatas em `mods`, em outras pastas de plugins ou em pacotes do VISE.

## Instalação manual

Extraia `AdultEnterprise-0.6.0-Manual.zip` fora do jogo. Copie **o conteúdo da pasta** `plugins` para a pasta efetiva do VISE. Mantenha `AdultEnterprise.asi` e `AdultEnterprise.manifest.json` juntos. Evite criar `plugins/plugins`. O ZIP traz o módulo, o manifesto e os guias. A biblioteca é separada. Use **Instalar base** no instalador para esse par reconhecido ou selecione um ZIP local autorizado no [Gerenciador de Animações](ANIMATIONS.md). Preserve seu INI, os favoritos e a biblioteca existente.

Se escolheu o ZIP conjunto de AE e WI, siga o `START-HERE.md` dele. Não coloque uma cópia manual por cima de uma instalação gerenciada.

## Atualização e retorno

- Guarde os instaladores anteriores, os ajustes, os pacotes e um save anterior à atualização. Retire primeiro o WI e os outros clientes pelos instaladores que os instalaram. Restaure o AE com a ferramenta da edição anterior. Depois instale o par novo na ordem acima.
- **Restaurar** no instalador devolve o módulo anterior, se existia, e preserva ajustes e pacotes locais. O **Histórico** do gerenciador cuida da biblioteca. Preserve `AdultEnterprise.backup`, `AdultEnterprise.Library` e os recibos no destino original. Termine qualquer recuperação pendente antes de trocar de versão.
- Em uma instalação inteiramente manual, feche o jogo e retire os clientes antes de retirar os dois arquivos do módulo AE. Mantenha a biblioteca e as preferências. Se for o caso, restaure os arquivos anteriores da sua cópia de segurança. Nunca apague a pasta de plugins inteira.
- Ao voltar para uma versão anterior do WI, use um save de antes da atualização. A versão anterior pode não reconhecer o progresso da carreira gravado pela 0.6.0.

Os fontes estão em `AdultEnterprise-0.6.0-source.zip`. Veja [LICENSE](LICENSE) e [NOTICE.md](NOTICE.md). O jogo, os runners, o VISE, as animações e as vozes são obtidos separadamente.

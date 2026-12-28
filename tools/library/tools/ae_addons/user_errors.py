# SPDX-License-Identifier: GPL-3.0-only
"""Diagnósticos locais da Biblioteca. O backend mantém os códigos e recibos originais."""
import json
import re
from zipfile import BadZipFile


# Só os nomes conhecidos do leitor e os nomes simples de clipes podem chegar
# à janela. Exceções de I/O e de trabalhadores podem conter caminhos completos.
_REFERENCE = re.compile(r"OStim[A-Za-z0-9_]{1,100}\.hkx", re.I)
_BAD_CLIP = re.compile(r"HKX decode failed for \d+ file\(s\): (.+?\.hkx): ", re.I)
_VISE_FILES = ("vise_core.dll", "ViceHook.dll", "xinput1_4.dll", "vise.ini",
               "profiles/1.0.2.1.json", "vise-bundle.json")


def _reference(text, ref, en):
    if not ref:
        return ""
    if text.startswith("Referência ausente"):
        reason = ("Falta um arquivo de referência na base OStim.", "The OStim base is missing a reference file.")
    elif text.startswith("Referência ambígua"):
        reason = ("A base OStim contém mais de uma cópia desta animação.",
                  "The OStim base contains more than one copy of this animation.")
    elif text.startswith("Invalid HKX: spline header"):
        reason = ("Não foi possível ler o formato de compressão desta animação da base OStim.",
                  "The compression format of this OStim base animation could not be read.")
    elif text.startswith(("Esqueleto", "Ossos", "Pose", "Vínculo", "Nomes de ossos")):
        reason = ("O esqueleto desta animação é incompatível com a base OStim.",
                  "This animation's skeleton does not match the OStim base.")
    else:
        reason = ("Não foi possível ler esta animação de referência da base OStim.",
                  "This OStim reference animation could not be read.")
    action = ("Em Adicionar, escolha o ZIP completo do OStim Standalone como base. "
              "Inclua os complementos depois.",
              "Choose the complete OStim Standalone ZIP as the base under Add. Add other packs afterwards.")
    return f"{reason[en]}\n\n{ref}\n\n{action[en]}"


def _hkx(exc, text, en):
    name = getattr(exc, "ostim_reference", "")
    if text.startswith(("Referência ausente na base OStim:", "Referência ambígua na base OStim:",
                        "Esqueleto de referência incompatível com a base OStim:",
                        "Pose incompatível na base OStim:")):
        name = text.rpartition(": ")[2]
    if isinstance(name, str) and _REFERENCE.fullmatch(name):
        return _reference(text, name, en)
    if text.startswith(("HKX decode failed", "Invalid HKX", "Unrecognized HKX",
                        "Classe HKX", "Animação de referência")):
        match = _BAD_CLIP.match(text)
        filename = re.split(r"[\\/]", match[1])[-1] if match else ""
        if not re.fullmatch(r"[\w .()+-]{1,150}\.hkx", filename, re.I):
            filename = ""
        return ("Não foi possível converter uma animação HKX. Confira o pacote original e "
                "se ele é compatível com sua base OStim.",
                "An HKX animation could not be converted. Check the original pack and "
                "its compatibility with your OStim base.")[en] + ("\n\n" + filename if filename else "")
    return ""


# Agrupamos falhas com a mesma ação corretiva. Nunca traduzir texto livre de
# um pacote nem concatenar o diagnóstico técnico depois da mensagem ao jogador.
_GUIDANCE = (
    (("Close the game",),
     "Feche o jogo e o launcher antes de aplicar as alterações.",
     "Close the game and launcher before applying changes."),
    (("A setup tool", "Unable to open the setup lock", "Can't check running", "Can't finish checking",
      "Could not check if the game"),
     "Feche o jogo, o launcher e os outros instaladores. Depois tente de novo.",
     "Close the game, launcher and other installers, then try again."),
    (("Cancelled.", "Operação cancelada."),
     "Operação cancelada. A biblioteca foi preservada.",
     "Cancelled. Your library is unchanged."),
    (("Free at least 2 GB",),
     "Libere pelo menos 2 GB na unidade do jogo. Uma biblioteca grande pode precisar de mais espaço.",
     "Free at least 2 GB on the game drive. Larger libraries may need more space."),
    (("Select the full OStim", "Choose the complete base", "Pack needs both", "External packs cannot",
      "The base needs both", "Seleção sem a base", "No selectable, compatible floor"),
     "Escolha o ZIP completo do OStim Standalone como base. Ele precisa incluir os arquivos HKX "
     "e as cenas em JSON. Adicione os complementos em seguida.",
     "Choose the complete OStim Standalone ZIP as your base. It must include HKX files and "
     "JSON scene definitions. Then add your other packs."),
    (("Um complemento HKX",),
     "Para incluir complementos HKX, crie a biblioteca com a base OStim original. "
     "Uma biblioteca adotada aceita WW, VaM, SLAL com OANIM ou pastas convertidas.",
     "To add HKX packs, build your library from the original OStim base. "
     "An adopted library accepts WW, VaM, SLAL with OANIM or converted folders."),
    (("Choose a pack", "Choose one base", "Escolha uma transação"),
     "Selecione uma base OStim e até 31 complementos.",
     "Select one OStim base and up to 31 add-ons."),
    (("Expected Skyrim", "Expected compatible OANM", "Expected an OANM"),
     "Confira o formato das animações. Use o pacote OStim com HKX ou uma pasta convertida com OANM v2.",
     "Check the animation format. Use an OStim pack with HKX files or a converted folder with OANM v2."),
    (("This archive has too many", "Too many files", "The selected pack exceeds", "The selected add-on",
      "Abnormally compressed", "Unsupported scene size", "Dimensões do ícone", "Quantidade de arquivos"),
     "O pacote excede os limites de importação. Confira o tamanho e a quantidade de arquivos ou escolha outra versão.",
     "This pack exceeds import limits. Check its size and file count or choose a different version."),
    (("Choose a ZIP", "Links, special files", "Invalid directory entry", "Malformed archive", "Truncated archive"),
     "Escolha um ZIP íntegro, sem senha ou links, ou a pasta extraída do pacote.",
     "Choose a complete ZIP without passwords or links, or select the extracted pack folder."),
    (("Source file", "File changed", "Source pack changed", "Prepared source changed", "Source changed",
      "Uma fonte mudou", "A cached source", "The local pack cache"),
     "Uma das fontes mudou ou ficou indisponível. Preserve o histórico e selecione o pacote original novamente.",
     "A source changed or is unavailable. Keep your history and select the original pack again."),
    (("No playable scenes", "A scene references", "Some clips are missing", "Scene animation coverage",
      "Incomplete add-on", "Incomplete combined", "The converted catalog", "A montagem diverge",
      "Round-trip verification", "Invalid prepared catalog", "Invalid contact", "Unexpected base manifest",
      "Duplicate clip name", "Duplicate or oversized", "Invalid motion", "Invalid skeleton", "Invalid actor",
      "Invalid playback", "Unsupported number", "Unexpected clip", "Unexpected manifest"),
     "A biblioteca não passou na verificação de cenas e animações. Confira os pacotes de origem e suas dependências.",
     "Scene and animation checks failed. Check the source packs and their dependencies."),
    (("Cannot convert", "Invalid pack metadata", "Ambiguidade entre fonte", "Choose a folder with one"),
     "Confira o formato do complemento. Selecione apenas uma fonte por pasta.",
     "Check the add-on format. Select a single source per folder."),
    (("Choose a flat SLAL", "Missing SLAL", "SLAL needs"),
     "Escolha a pasta que contém slal.json e a subpasta clips com os arquivos OANIM do mesmo pacote.",
     "Select the folder containing slal.json and its clips subfolder with the matching OANIM files."),
    (("Duplicate pack", "That selection is already", "Duplicate file", "Two sources", "Clip name collision",
      "Scene name collision", "Multiple versions", "Dois pacotes", "Colisão de caminhos", "Pacote ambíguo",
      "Duplicate source"),
     "Há arquivos repetidos ou pacotes em conflito. Mantenha uma única versão de cada pacote na seleção.",
     "The selection contains duplicates or conflicting packs. Keep only one version of each pack."),
    (("Expected an OStim scene", "Non-finite number", "Invalid configuration file", "Expected a UTF-8",
      "Configuration file too large", "Duplicate key"),
     "Confira os arquivos de configuração e os arquivos JSON. Use cópias completas e sem chaves duplicadas.",
     "Check the configuration and JSON files. Use complete copies without duplicate keys."),
    (("The VISE plugins folder changed",),
     "Restaure o valor original de plugins_dir em vise.ini antes de recuperar a biblioteca.",
     "Restore the original plugins_dir setting in vise.ini before recovering the library."),
    (("Set game_tick",),
     "Em vise.ini, defina game_tick=frame e abra a instalação outra vez.",
     "Set game_tick=frame in vise.ini, then reopen the installation."),
    (("Set plugins_dir", "Set scripts_dir", "Check the [vise]", "Use a separate VISE", "Use the full VISE",
      "Use the default VISE", "Enable "),
     "Confira a seção [vise] de vise.ini. Use pastas relativas válidas para plugins e scripts e evite opções duplicadas.",
     "Check the [vise] section in vise.ini. Use valid relative paths for plugins and scripts and avoid duplicate settings."),
    (("Turn off clean launch",),
     "Desative a inicialização limpa no launcher para permitir o carregamento dos mods.",
     "Turn off clean launch in the launcher to enable mods."),
    (("Conflicting modules", "A VISE package", "Review the extra XInput", "Check the plugins list"),
     "Há módulos em conflito. Confira a pasta de plugins do VISE e mantenha uma única cópia do AE.",
     "Conflicting modules were found. Check the VISE plugins folder and keep a single copy of AE."),
    (("Install Adult Enterprise", "O host, o ASI", "Complete a instalação do VISE"),
     "Confira se o AE e o VISE estão instalados nessa pasta. Use o ASI e o manifesto da mesma edição do AE.",
     "Check that AE and VISE are installed in this folder. Use the ASI and manifest from the same AE edition."),
    (("Há duas instalações", "Os destinos se sobrepõem", "Separe o LARP", "Resolve the other installation"),
     "Mantenha o LARP e o VODKA em pastas separadas. Se houver duas instalações, selecione o EXE ou ASI desejado.",
     "Keep LARP and VODKA in separate folders. If there are two installations, select the intended EXE or ASI."),
    (("Select a 64-bit", "An invalid runtime", "Escolha a instalação com vodka", "Escolha a instalação,",
      "Select a LARP", "Select one LARP", "Could not identify", "Confira a pasta do runner"),
     "Escolha a pasta que contém larp.exe ou vodka.exe, ou selecione o executável de 64 bits do jogo.",
     "Choose the folder containing larp.exe or vodka.exe, or select the 64-bit runtime executable."),
    (("O destino ou a biblioteca", "O VISE mudou", "A biblioteca mudou", "Library changed", "Refresh the folder",
      "The configuration changed", "The deployment path changed", "The library changed", "The pending operation",
      "The selected folder changed", "The selected runtime changed", "O destino mudou", "O destino surgiu"),
     "A instalação ou a biblioteca mudou. Abra a instalação de novo e confira o destino antes de confirmar.",
     "The installation or library changed. Reopen the installation and check the destination before confirming."),
    (("A adoção exige", "A adoção requer", "Existing library found", "Arquivo não reconhecido"),
     "Já existe conteúdo nesta pasta. Verifique a biblioteca manual antes de adotá-la com uma cópia de segurança.",
     "This folder already contains files. Verify the manual library before adopting it with a backup."),
    (("A base adotada", "Remove add-ons"),
     "A base está protegida. Para removê-la, use Restaurar biblioteca no Histórico.",
     "The base is protected. To remove it, use Restore library in History."),
    (("Finish or restore", "Finish the pending mod", "Conclua a operação de instalação"),
     "Conclua a operação pendente no instalador do mod antes de alterar a biblioteca.",
     "Finish the pending operation in the mod installer before changing the library."),
    (("Restore the 0.5.0", "This pair is read-only", "Verify the paired", "Recover the pending pair",
      "Confira a instalação com", "Confira a pasta original", "Check the location of the paired"),
     "Use o gerenciador da instalação original para verificar ou restaurar essa edição.",
     "Use the original installer to check or restore this edition."),
    (("Recover the interrupted", "Resolve the interrupted", "Finish recovery first", "Restoration incomplete"),
     "Há uma operação pendente. Mantenha a pasta de histórico e use Recuperar antes de continuar.",
     "An operation is pending. Keep the history folder and use Recover before continuing."),
    (("Library files have changed", "Local edits", "Previous files", "The library or a backup", "Cannot restore",
      "Cannot identify the replacement", "A previous file", "Não foi possível confirmar a cópia", "Staged files",
      "The new library or backup", "Unknown library record", "No matching installed", "Incorrect backup",
      "Inconsistent recovery", "Malformed backup", "Unexpected library record", "Confira se há uma operação",
      "Invalid operation ID", "Invalid source key", "Invalid pack ID", "Aviso de origem", "Créditos já", "Origem sem"),
     "A biblioteca ou o histórico não confere. Preserve os arquivos e verifique a instalação original antes de continuar.",
     "The library or history could not be verified. Keep the files and check the original installation before continuing."),
    (("Select a ZIP or extracted", "Choose a cache", "Mantenha as fontes", "Choose a new folder",
      "Selecione uma pasta nova", "Escolha um destino novo"),
     "Use pastas separadas para o jogo, os pacotes de origem e a conversão offline.",
     "Use separate folders for the game, source packs and offline conversion."),
    (("Use an installation folder without", "O cálculo de contatos"),
     "Use uma pasta de instalação sem colchetes no caminho.",
     "Use an installation path without square brackets."),
    (("Choose a folder on", "Choose a local", "Choose the LARP", "Choose an absolute", "Invalid local",
      "Use a shorter", "Use local LARP", "Invalid path", "Expected a local", "Move the files", "Only ordinary",
      "Unsupported or unsafe", "Absolute paths", "Identificador de arquivo", "Tamanho de caminho", "Caminho de",
      "Caminho com", "Entrada de pacote", "Esperada uma pasta", "Escolha um caminho"),
     "Escolha uma pasta local com caminho curto e sem links. Confira os nomes dos arquivos do pacote.",
     "Choose a local folder with a short path and no links. Check the file names in the pack."),
)


def message(exc, describe, en: bool):
    """A GUI e a CLI recebem o mesmo diagnóstico. Não repassar caminhos ou pilhas."""
    text = str(exc)
    hkx = _hkx(exc, text, en)
    if hkx:
        return hkx
    if isinstance(exc, BadZipFile):
        return ("Não foi possível ler o ZIP. Escolha uma cópia completa ou a pasta extraída do pacote.",
                "The ZIP could not be read. Choose a complete copy or the extracted pack folder.")[en]
    if isinstance(exc, json.JSONDecodeError):
        return ("Um arquivo JSON está incompleto ou inválido. Confira o pacote e os arquivos de configuração.",
                "A JSON file is incomplete or invalid. Check the pack and configuration files.")[en]
    if isinstance(exc, PermissionError):
        return ("O Windows negou acesso. Feche o jogo e os programas que usam os arquivos. "
                "Confira as permissões da pasta e tente de novo.",
                "Windows denied access. Close the game and any programs using these files. "
                "Check folder permissions and try again.")[en]
    if isinstance(exc, FileNotFoundError):
        return ("Falta um arquivo ou uma pasta. Confira o destino e se o pacote original continua disponível.",
                "A file or folder is missing. Check the destination and make sure the original pack is available.")[en]
    if isinstance(exc, OSError):
        code = getattr(exc, "winerror", None) or exc.errno
        detail = f" ({code})" if isinstance(code, int) else ""
        return ("Falha ao acessar arquivos. Confira o espaço livre, as permissões e o tamanho do caminho.",
                "File access failed. Check free space, permissions and path length.")[en] + detail
    if text.startswith("VISE ausente ou incompleto"):
        item = next((name for name in _VISE_FILES if name in text), "VISE")
        return (f"Confira o arquivo {item} na pasta do jogo. Recomendamos VISE 1.1.0 ou mais recente.",
                f"Check {item} in the game folder. We recommend VISE 1.1.0 or later.")[en]
    for prefixes, pt, english in _GUIDANCE:
        if text.startswith(prefixes):
            return english if en else pt
    if isinstance(exc, ValueError):
        return ("Não foi possível validar os dados. Confira se escolheu o pacote completo no formato indicado.",
                "The data could not be validated. Check that you selected the complete pack in the requested format.")[en]
    return ("Não foi possível concluir a operação. Abra a instalação de novo e confira o Histórico antes de tentar novamente.",
            "The operation could not be completed. Reopen the installation and check History before trying again.")[en]

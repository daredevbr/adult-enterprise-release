# SPDX-License-Identifier: GPL-3.0-only
"""Inspeção e preparação explícita de um complemento local, sem iniciar o jogo."""
import ctypes
import os
from pathlib import Path
import stat

from tools.ae_catalog.catalog import encoded
from tools.ae_catalog.clips import Problem, read_json
from tools.ae_convert import convert
from tools.ae_scratch import ScratchDirectory
from . import assembly, inputs


_MESSAGES = {
    "ready": "Formato reconhecido. Preparar vai converter e validar as trilhas em uma pasta nova.",
    "prepared": "Catálogo local preparado e validado. Nenhuma biblioteca foi ativada.",
    "source_missing": "Fonte ausente. Selecione o arquivo original ou a pasta do complemento.",
    "unsafe_path": "Use uma fonte local sem links, junções ou caminhos redirecionados.",
    "unsupported_format": "Sem leitor para este formato. Selecione WW, VaM ou uma pasta SLAL com OANIM.",
    "unmarked_folder": "Selecione o arquivo ou uma pasta com ww.package, vam.var, vam.json, "
                       "vam.vap, vam.bvh ou slal.json na raiz.",
    "ambiguous_source": "Há vários formatos na mesma pasta. Selecione uma fonte por vez.",
    "already_prepared": "Esta pasta contém uma conversão. Para adicionar, selecione Pasta convertida pelo gestor. "
                        "Para converter novamente, escolha a fonte original.",
    "manual_library": "Esta pasta parece ser uma biblioteca já montada. Use Abrir instalação para verificar "
                      "o destino. Uma biblioteca manual válida pode ser adotada com backup.",
    "requires_ostim": "O fluxo OStim usa a base completa e referências de esqueleto HKX. "
                      "Use a montagem da biblioteca com a base OStim e os pacotes originais.",
    "isolated_hkx": "Um HKX avulso não define uma cena. Use o pacote OStim completo e sua base.",
    "isolated_oanim": "Um OANIM avulso não define uma cena. Para SLAL, selecione a pasta com slal.json e clips.",
    "invalid_json": "JSON inválido ou com campos duplicados. Confira o arquivo de origem.",
    "unsupported_json": "Este JSON não contém uma animação Timeline de VaM nem uma definição SLAL reconhecida.",
    "slal_folder_required": "Selecione a pasta com slal.json e a subpasta clips com os OANIM do mesmo pacote.",
    "missing_clips": "Confira as animações da fonte. SLAL exige uma pasta clips não vazia, só com OANIM.",
    "invalid_source": "Dados inválidos para este formato. Confira o arquivo ou a pasta original.",
    "input_limit": "A fonte excede o limite de tamanho desse formato.",
    "invalid_output": "Escolha uma pasta nova, fora da fonte, com pasta pai local já existente e sem links.",
    "output_exists": "O destino já existe. Escolha outro nome para preservar os arquivos atuais.",
    "protected_output": "Escolha um destino fora do jogo, da biblioteca e das pastas do gestor.",
    "unsupported_offset": "Este XML do WickedWhims pede deslocamentos adicionais ainda incompatíveis.",
    "archive_limit": "O arquivo compactado ultrapassa os limites de quantidade ou tamanho de entradas.",
    "incompatible_series": "As partes não conservam os mesmos participantes e papéis.",
    "ambiguous_clip": "Há mais de uma trilha com o mesmo identificador. Confira a fonte.",
    "frame_limit": "O pacote excede o limite de quadros por trilha ou por conjunto.",
    "read_error": "Não foi possível ler a fonte. Verifique as permissões ou selecione outra cópia.",
    "io_error": "Falha ao ler ou gravar a preparação. Confira o acesso e o espaço disponível.",
    "numpy_required": "A conversão WW e VaM requer NumPy no ambiente do gestor.",
    "clip_missing": "A definição aponta para uma trilha ausente. Confira se o pacote está completo.",
    "missing_stage": "Falta uma etapa declarada. Confira a sequência do pacote.",
    "no_scenes": "Não foi encontrada uma cena compatível nos dados selecionados.",
    "invalid_role": "O pacote informa um participante ou papel inválido.",
    "conversion_failed": "Não foi possível validar todas as cenas e trilhas desta fonte.",
}


def _status(report, status, code):
    return dict(report, status=status, code=code, message=_MESSAGES[code])


def _json_kind(path, kind, directory):
    try:
        doc = read_json(path, 16 << 20)
    except (ValueError, RecursionError, OverflowError):
        return "json", "invalid_json"
    if not isinstance(doc, dict):
        return "json", "unsupported_json"
    if "speeds" in doc and "actors" in doc:
        return "ostim", "requires_ostim"
    if isinstance(doc.get("animations"), list):
        if "Clips" in doc or "atoms" in doc:
            return "json", "ambiguous_source"
        if not directory or kind != "slal":
            return "slal", "slal_folder_required"
        return "slal", "ready" if doc["animations"] else "no_scenes"
    if kind == "slal" or not any(key in doc for key in ("Clips", "atoms")):
        return "json", "unsupported_json"
    clips = doc.get("Clips")
    if isinstance(clips, list) and clips:
        return "vam", "ready"
    atoms = doc.get("atoms")
    for atom in atoms if isinstance(atoms, list) else ():
        if isinstance(atom, dict) and atom.get("type") == "Person":
            items = atom.get("storables")
            for item in items if isinstance(items, list) else ():
                if isinstance(item, dict):
                    animation = item.get("Animation", item)
                    if isinstance(animation, dict) and animation.get("Clips"):
                        return "vam", "ready"
    return "vam", "missing_clips"


def _local(path, packs):
    packs.require(path.is_absolute() and path.drive and not path.drive.startswith("\\\\")
                  and ".." not in path.parts, "Invalid local path.")
    for part in path.parts[1:]:
        packs.clean_name(part)
    if os.name == "nt":
        packs.require(ctypes.windll.kernel32.GetDriveTypeW(path.anchor) in (2, 3, 6),
                      "Choose a local drive.")


def _identify(path, packs):
    _local(path, packs)
    packs.checked(path.parent)
    packs.clean_name(path.name)
    directory = stat.S_ISDIR(path.lstat().st_mode)
    packs.checked(path, directory)
    suffix = path.suffix.lower()
    if directory:
        # Apenas nomes da raiz. A inspeção não procura outras fontes ou bibliotecas.
        names = {p.name.casefold() for p in inputs._children(path, packs)}
        if "offline.json" in names:
            return "prepared", "already_prepared", 0
        if {"animations", "data"} <= names:
            return "library", "manual_library", 0
        markers = names.intersection(inputs._MARKERS)
        if not markers:
            if names.intersection({"meshes", "skse", "data"}):
                return "ostim", "requires_ostim", 0
            return "unknown", "unmarked_folder", 0
        if len(markers) > 1:
            return "unknown", "ambiguous_source", 0
        marker = markers.pop()
        if marker == "slal.json" and "clips" not in names:
            return "slal", "missing_clips", 0
        try:
            entries = inputs._folder(path, packs)
        except packs.Problem:
            if marker == "slal.json":
                return "slal", "missing_clips", 0
            raise
        packs.require(entries, "Source changed.")
        path = entries[0][0]
        notices = sum(rel[0] == "_notices" for _, rel, _ in entries)
    else:
        if suffix == ".hkx":
            return "hkx", "isolated_hkx", 0
        if suffix == ".oanim":
            return "oanim", "isolated_oanim", 0
        if suffix == ".zip":
            return "ostim", "requires_ostim", 0
        marker = inputs._DIRECT.get(suffix)
        if not marker:
            return "unknown", "unsupported_format", 0
        notices = 0
    kind, limit = inputs._MARKERS[marker]
    info = packs.checked(path, False)
    if info.st_size > limit << 20:
        return kind, "input_limit", notices
    suffix = path.suffix.lower()
    if suffix in (".json", ".vap"):
        kind, code = _json_kind(path, kind, directory)
        return kind, code, notices
    with path.open("rb") as stream:
        header = stream.read(64)
    if suffix == ".bvh":
        valid = header.lstrip(b"\xef\xbb\xbf \r\t\n").upper().startswith(b"HIERARCHY")
    else:
        valid = header.startswith(b"DBPF" if kind == "ww" else b"PK\x03\x04")
    return kind, "ready" if valid else "invalid_source", notices


def inspect_source(source, packs):
    """Prévia somente de leitura. Os caminhos ficam em campos privados da UI."""
    report = dict(source=str(source or ""), output=None, format="unknown", id=None,
                  scenes=None, clips=None, notices=0, warnings=[])
    if not source:
        return _status(report, "blocked", "source_missing")
    try:
        kind, code, notices = _identify(Path(source), packs)
    except FileNotFoundError:
        return _status(report, "blocked", "source_missing")
    except (packs.Problem, ValueError):
        return _status(report, "blocked", "unsafe_path")
    except OSError:
        return _status(report, "blocked", "read_error")
    report.update(format=kind, notices=notices)
    return _status(report, "ready" if code == "ready" else "blocked", code)


_HOST_MARKERS = ("vise.ini", "vise_core.dll", "vise-bundle.json", "ViceHook.dll",
                 "vodka.exe", "larp.exe", "AdultEnterprise.asi", "AdultEnterprise.manifest.json")
_LIBRARY_MARKERS = ("ae-library.json", "AdultEnterprise.Library", "AdultEnterprise.backup",
                    "AE-WorkIssues-0.5.0", "offline.json")


def _present(path):
    try:
        path.lstat()
    except FileNotFoundError:
        return False
    return True


def _protected(root, packs):
    # Só marcadores de nome fixo nos ancestrais selecionados. Não procurar jogos
    # em outras árvores, abrir binários ou carregar perfis.
    if root.name.casefold() in ("adultenterprise.library", "adultenterprise.backup",
                                "ae-workissues-0.5.0"):
        return True
    if any(_present(root / name) for name in _HOST_MARKERS + _LIBRARY_MARKERS):
        return True
    for sub, markers in (("bin", _HOST_MARKERS), ("animations", ("manifest.json",))):
        folder = root / sub
        if _present(folder) and stat.S_ISDIR(folder.lstat().st_mode):
            packs.regular(folder, True)
            if any(_present(folder / name) for name in markers):
                return True
    return False


def _target(source, output, packs):
    _local(output, packs)
    packs.checked(output.parent)
    if os.path.lexists(output):
        return "output_exists"
    parent = output.parent.resolve(strict=True)
    ancestors = (parent, *parent.parents)
    if source.resolve(strict=True) in ancestors:
        return "invalid_output"
    if any(_protected(folder, packs) for folder in ancestors):
        return "protected_output"
    return None


def _stage(src, stage, report, packs, progress):
    cache = stage.parent / "cache"
    uid = inputs.import_source(src, cache, base=False, packs=packs,
                               progress=lambda _, i, n: progress("Lendo a fonte", i, n))
    origin = inputs.external(cache, packs)
    packs.require(origin and origin[0] == report["format"], "Source changed.")
    kind, source, tracks = origin
    progress("Convertendo complemento", 0, 1)
    # convert só termina após build validar o catálogo completo, sem publicar índice ativo.
    totals = convert(source, stage, "Pack_" + uid[:12], kind, clips=tracks)
    progress("Conferindo catálogo local", 1, 1)
    manifest = read_json(stage / "animations/manifest.json", 128 << 20)
    warnings = []
    if manifest["source"]["license"] == "unknown":
        warnings.append("Confira os termos do autor antes de usar ou compartilhar a conversão.")
    compatible = all(m["version"] == 2 and m["numBones"] in (52, 56) and m["duration"] <= 120
                     and not m["annotations"] and m["flags"] <= 3 for m in manifest["animations"].values())
    if not compatible:
        warnings.append("Esta pasta serve apenas para consulta. Para adicioná-la, use OANIM v2 de 52 ou 56 "
                        "ossos, sem anotações ou opções extras e com duração de até 120 s.")
    notices = cache / "_notices"
    count = 0
    if notices.exists():
        packs.regular(notices, True)
        count = sum(1 for _ in notices.iterdir())
        notices.rename(stage / "_notices")
    assembly.write_credits({"id": uid}, cache, stage, packs)
    catalog = packs.tree_hash([("/".join(key), packs.file_hash(path))
                               for key, _, path in packs.folder_files(stage)])
    receipt = dict(id=uid, format=kind, notices=count, warnings=warnings, catalogSha256=catalog, **totals)
    with (stage / "offline.json").open("xb") as stream:
        stream.write(encoded(dict(schema=1, mode="offline", **receipt)))
    return _status(dict(report, compatibleTracks=compatible, **receipt), "prepared", "prepared")


def prepare(source, output, packs, progress=lambda *_: None):
    """Produz uma raiz de catálogo inédita ao lado da pasta temporária. Não instala."""
    report = inspect_source(source, packs)
    if report["status"] != "ready":
        return report
    report["output"] = str(output or "")
    try:
        src, target = Path(source), Path(output)
        issue = _target(src, target, packs)
    except (OSError, packs.Problem, TypeError, ValueError):
        issue = "invalid_output"
    if issue:
        return _status(report, "blocked", issue)
    try:
        with ScratchDirectory(prefix=".ae-offline-", dir=target.parent) as tmp:
            stage = Path(tmp) / "prepared"
            result = _stage(src, stage, report, packs, progress)
            issue = _target(src, target, packs)
            if issue:
                return _status(report, "blocked", issue)
            stage.rename(target)
            return result
    except Problem as exc:
        code = str(exc)
        return _status(report, "error", code if code in _MESSAGES else "conversion_failed")
    except (packs.Problem, ValueError, RecursionError, OverflowError):
        return _status(report, "error", "invalid_source")
    except OSError:
        return _status(report, "error", "io_error")

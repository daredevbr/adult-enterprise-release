# SPDX-License-Identifier: GPL-3.0-only
"""AE Animation Manager 0.6.0 for Windows."""
import multiprocessing
import os
from pathlib import Path
import sys


# Configurar antes de importar o NumPy, inclusive nos trabalhadores da conversão.
for variable in ("OPENBLAS_NUM_THREADS", "MKL_NUM_THREADS", "OMP_NUM_THREADS"):
    os.environ[variable] = "1"


def notices():
    root = Path(__file__).resolve().parent
    if not getattr(sys, "frozen", False):
        root = root.parents[1]
    path = root / "THIRD_PARTY.txt"
    if path.is_file():
        return path.read_text(encoding="utf-8")
    return "GPL-3.0-only. See LICENSE, NOTICE.md and the dependency notices in the release."


def describe(exc):
    from tools.ae_addons import idioma_ui, user_errors
    return user_errors.message(exc, None, idioma_ui.english())


def cli():
    import argparse
    import json
    from game import VERSION
    from tools.ae_addons import idioma_ui, idioma_textos
    from tools.ae_addons.controller import execute

    # Definir o idioma antes de montar a ajuda. A escolha vale só neste processo.
    pre = argparse.ArgumentParser(add_help=False, allow_abbrev=False)
    pre.add_argument("--lang", choices=("pt-BR", "en"), help="Idioma / Language")
    pref, _ = pre.parse_known_args()
    if pref.lang is not None:
        idioma_ui.set_english(pref.lang == "en")
    en = idioma_ui.english()

    def tr(pt, english):
        return english if en else pt

    parser = argparse.ArgumentParser(parents=[pre], allow_abbrev=False, description=tr(
        f"Organize a biblioteca de animações do AE {VERSION}. Escolha a pasta do jogo, o executável "
        "ou AdultEnterprise.asi. A pasta de plugins é lida de vise.ini.",
        f"Manage your AE {VERSION} animation library. Select the game folder, runtime executable "
        "or AdultEnterprise.asi. The manager reads plugins_dir from vise.ini."))
    ops = parser.add_mutually_exclusive_group(required=True)
    operations = ("inspect", "verify", "analyze", "apply", "restore", "recover", "adopt", "prepare")
    for name in operations:
        ops.add_argument("--" + name, metavar=tr("SELEÇÃO", "SELECTION"))
    ops.add_argument("--version", action="store_true")
    ops.add_argument("--license", action="store_true")
    ops.add_argument("--check-interface", action="store_true",
                     help=tr("Confira a interface sem abrir o jogo", "Check the interface without starting the game"))
    parser.add_argument("--base", type=Path, help=tr("ZIP completo ou pasta da base OStimNG",
                                                    "Complete OStimNG base ZIP or extracted folder"))
    parser.add_argument("--add", type=Path, action="append", default=[], help=tr(
        "Complemento OStim, pacote WW, arquivo VaM, pasta SLAL ou pasta preparada offline",
        "OStim add-on, WW package, VaM file, SLAL folder or prepared offline folder"))
    parser.add_argument("--remove", action="append", default=[], metavar=tr("ID_DA_FONTE", "SOURCE_ID"))
    parser.add_argument("--rebuild", action="store_true")
    parser.add_argument("--yes", action="store_true", help=tr("Confirme a alteração. Use fontes confiáveis.",
                                                            "Confirm the change. Use trusted sources only."))
    parser.add_argument("--confirm-destination", help=tr("ID gerado por --inspect", "ID returned by --inspect"))
    parser.add_argument("--output", type=Path, help=tr("Nova pasta para --prepare", "New folder for --prepare"))
    args = parser.parse_args()
    if bool(args.output) != bool(args.prepare):
        parser.error(tr("Use --prepare FONTE --output NOVA_PASTA --yes.", "Use --prepare SOURCE --output NEW_FOLDER --yes."))
    opts = dict(base=args.base, add=args.add, remove=args.remove, replace=False, rebuild=args.rebuild)
    if not args.apply and any(opts.values()):
        parser.error(tr("As opções de pacote exigem --apply.", "Pack options require --apply."))
    if args.check_interface:
        from window import check_interface
        print(json.dumps(dict(check_interface(describe, notices), language="en" if en else "pt-BR")))
        return 0
    if args.version:
        print(json.dumps(dict(tool="AE Animation Manager", version=VERSION,
                              platform="windows-x64"), separators=(",", ":")))
        return 0
    if args.license:
        print(notices())
        return 0
    action = next(k for k in operations if getattr(args, k))
    if action in ("apply", "restore", "recover", "adopt", "prepare") and not args.yes:
        parser.error(tr("Revise a operação e confirme com --yes.", "Review the change and confirm with --yes."))
    try:
        result = execute(action, getattr(args, action), confirmation=args.confirm_destination,
                         output=args.output, **opts)
        # Traduzir apenas mensagens destinadas à exibição, após a transação.
        if en and "notice" in result:
            result["notice"] = idioma_textos.LABELS.get(result["notice"], result["notice"])
        if en and action in ("analyze", "prepare") and result.get("code") in idioma_textos.OFFLINE:
            result["message"] = idioma_textos.OFFLINE[result["code"]]
            if "warnings" in result:
                result["warnings"] = [idioma_ui.text(v) for v in result["warnings"]]
        # Only the local UI and the integrity checks need the internal profile name.
        if isinstance(result.get("destination"), dict):
            result["destination"].pop("revision", None)
        print(json.dumps(result, sort_keys=True))
        return int(action in ("analyze", "prepare") and result["status"] not in ("prepared", "ready"))
    except (Exception, SystemExit) as exc:
        print(json.dumps({"error": describe(exc)}))
        return 1


if __name__ == "__main__":
    multiprocessing.freeze_support()
    if sys.stdout:
        sys.stdout.reconfigure(encoding="utf-8", errors="replace")
    if len(sys.argv) > 1:
        raise SystemExit(cli())
    from window import run
    run(describe, notices)

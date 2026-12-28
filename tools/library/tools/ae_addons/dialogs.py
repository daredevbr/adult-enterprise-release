# SPDX-License-Identifier: GPL-3.0-only
"""Diálogos da Biblioteca 0.6.0. A thread de trabalho nunca recebe widgets Tk."""
from pathlib import Path
from queue import Empty, SimpleQueue
from threading import Thread
import tkinter as tk
from tools.ae_addons import idioma_ui as _ui
from tools.ae_addons.idioma_ui import text as _t
from tkinter import filedialog, ttk

from . import offline


_BG = "#f5f6fa"
_PAPER = "#ffffff"
_INK = "#1a2132"
_ACCENT = "#0c7565"
_MUTED = "#505b71"
_ERROR = "#9a3623"
_BODY = ("Segoe UI", 10)
_BOLD = ("Segoe UI Semibold", 10)
_FORMATS = {"ww": "The Sims 4 · WickedWhims", "vam": "Virt-A-Mate", "slal": "SLAL"}
_FILES = (("Animações locais", "*.package *.var *.vap *.json *.bvh"),
          ("WickedWhims", "*.package"), ("Virt-A-Mate", "*.var *.vap *.json *.bvh"),
          ("Todos os arquivos", "*.*"))


def _window(parent, title, subtitle):
    win = tk.Toplevel(parent)
    win.transient(parent)
    win.title(title + " · Adult Enterprise")
    win.configure(bg=_BG, padx=22, pady=18)
    win.minsize(560, 470)
    win.columnconfigure(0, weight=1)
    win.rowconfigure(1, weight=1)
    top = tk.Frame(win, bg=_BG)
    top.grid(row=0, column=0, sticky="ew", pady=(0, 14))
    tk.Label(top, text=title, bg=_BG, fg=_INK, font=("Segoe UI Semibold", 18)).pack(anchor="w")
    tk.Label(top, text=subtitle, bg=_BG, fg=_MUTED, font=_BODY).pack(anchor="w")
    panel = tk.Frame(win, bg=_PAPER, padx=18, pady=16)
    panel.grid(row=1, column=0, sticky="nsew")
    footer = tk.Frame(win, bg=_BG)
    footer.grid(row=2, column=0, sticky="ew", pady=(14, 0))

    def activate(event):
        if event.widget is win:
            win.grab_set()
            win.focus_set()

    win.bind("<Map>", activate)
    return win, panel, footer


def _button(parent, label, command, primary=False):
    return tk.Button(parent, text=label, command=command, font=_BOLD, relief="flat", bd=0,
                     padx=14, pady=7, cursor="hand2", highlightthickness=1,
                     highlightbackground="#dce1eb", highlightcolor=_ACCENT,
                     fg=_PAPER if primary else _INK, bg=_ACCENT if primary else "#eaf0f6",
                     activeforeground=_PAPER, activebackground="#085e51",
                     disabledforeground="#c3ded9" if primary else "#747f94")


def _text(parent, lines):
    frame = tk.Frame(parent, bg=_PAPER)
    frame.pack(fill="both", expand=True)
    view = tk.Text(frame, width=76, height=lines, wrap="word", font=_BODY, bd=0,
                   bg=_PAPER, fg=_INK, highlightthickness=0, padx=4, pady=6, spacing2=2)
    scroll = ttk.Scrollbar(frame, command=view.yview)
    view.configure(yscrollcommand=scroll.set)
    view.tag_configure("title", font=("Segoe UI Semibold", 11), foreground=_ACCENT, spacing3=4)
    view.tag_configure("error", font=_BOLD, foreground=_ERROR, spacing3=4)
    scroll.pack(side="right", fill="y")
    view.pack(side="left", fill="both", expand=True)
    return view


def _work(events, packs, source, output):
    def progress(label, step, count):
        events.put(("progress", (label, step, count)))

    try:
        report = (offline.inspect_source(source, packs) if output is None
                  else offline.prepare(source, output, packs, progress))
        events.put(("result", report))
    except (Exception, SystemExit):
        # Nunca levar mensagens de bibliotecas, conteúdo da fonte ou caminhos ao diagnóstico.
        events.put(("error", None))


def show_offline(parent, packs):
    """Abre a preparação de uma fonte por vez e retorna a janela secundária."""
    win, panel, footer = _window(parent, _t('Conversão offline'),
                                _t('Prepare um complemento local em uma pasta nova, fora do jogo.'))
    events = SimpleQueue()
    busy = ready = False
    source, folder, name = (tk.StringVar(master=win) for _ in range(3))
    pickers = []

    def picker(title, variable, buttons):
        row = tk.Frame(panel, bg=_PAPER)
        row.pack(fill="x")
        for label, command in buttons:
            button = _button(row, label, command)
            pickers.append(button)
            button.pack(side="right", padx=(6, 0))
        tk.Label(row, text=title, font=_BOLD, bg=_PAPER, fg=_INK).pack(side="left")
        path = ttk.Entry(panel, textvariable=variable, state="readonly", font=_BODY)
        path.pack(fill="x", pady=(7, 12), ipady=3)
        variable.trace_add("write", lambda *_: path.xview_moveto(1))

    def show(heading, message, *, error=False):
        view.configure(state="normal")
        view.delete("1.0", "end")
        view.insert("end", heading + "\n", "error" if error else "title")
        view.insert("end", message)
        view.configure(state="disabled")
        view.yview_moveto(0)

    def sync(*_):
        for widget in [*pickers, edit, back]:
            widget.configure(state="disabled" if busy else "normal")
        enabled = not busy and ready and folder.get() and name.get().strip()
        prepare_button.configure(state="normal" if enabled else "disabled")

    def close(*_):
        if busy:
            status.configure(text=_t('Aguarde a conclusão antes de fechar esta janela.'))
        else:
            win.destroy()

    def choose(directory):
        nonlocal ready
        if directory:
            picked = filedialog.askdirectory(parent=win, mustexist=True, title=_t('Escolher pasta de origem'))
        else:
            picked = filedialog.askopenfilename(parent=win, title=_t('Escolher arquivo de origem'), filetypes=_ui.file_types(_FILES))
        if picked:
            ready = False
            source.set(picked)
            name.set("AE-" + Path(picked).stem[:48])
            start(None)

    def destination():
        picked = filedialog.askdirectory(parent=win, title=_t('Onde criar a nova pasta?'), mustexist=True)
        if picked:
            folder.set(picked)
            sync()

    def convert():
        try:
            leaf = packs.clean_name(name.get())
        except packs.Problem:
            show(_t('Confira o nome'), _t('Digite apenas o nome da pasta nova, sem o caminho.'), error=True)
            return
        start(Path(folder.get()) / leaf)

    def start(output):
        nonlocal busy
        busy = True
        sync()
        status.configure(text=_t('Analisando a fonte…') if output is None else _t('Preparando conversão…'))
        show(_t('Em andamento'), _t('A instalação e a biblioteca ativa permanecem intactas.'))
        bar.configure(mode="indeterminate")
        bar.start(12)
        Thread(target=_work, args=(events, packs, Path(source.get()), output), daemon=False).start()
        win.after(75, collect)

    def collect():
        nonlocal busy, ready
        while True:
            try:
                event, result = events.get_nowait()
            except Empty:
                win.after(75, collect)
                return
            if event == "progress":
                label, i, n = result
                status.configure(text=_t(label) + (_t(' · {0} de {1}').format(i, n) if n > 1 else "…"))
                continue
            bar.stop()
            busy = False
            status.configure(text="")
            success = result and result["status"] in ("ready", "prepared")
            bar.configure(mode="determinate", maximum=1, value=int(bool(success)))
            if event == "error":
                show(_t('Não foi possível concluir'), _t('Confira a fonte e o destino antes de tentar novamente.'), error=True)
            elif not success:
                show(_t('Revise a seleção'), _ui.offline_message(result), error=True)
            else:
                ready = result["status"] == "ready"
                title = _FORMATS[result["format"]]
                if ready:
                    show(title, _ui.offline_message(result) + _t('\nUse apenas material que você tem autorização para converter.'))
                else:
                    title += _t('  ·  Cenas {0}  ·  Clipes {1}').format(result['scenes'], result['clips'])
                    info = [result["output"], _t('ID {0}  ·  Avisos copiados {1}').format(result['id'][:12], result['notices']),
                            _ui.offline_message(result), *map(_t, result["warnings"])]
                    if result["compatibleTracks"]:
                        info.append(_t('Para incluir, escolha Importar e converter e depois Pasta convertida pelo gestor.'))
                    show(title, "\n".join(info))
            sync()
            return

    picker(_t('1   Fonte local'), source, [(_t('Escolher pasta…'), lambda: choose(True)),
                                       (_t('Escolher arquivo…'), lambda: choose(False))])
    picker(_t('2   Destino fora do jogo'), folder, [(_t('Escolher destino…'), destination)])
    tk.Label(panel, text=_t('Nome da nova pasta'), bg=_PAPER, fg=_INK, font=_BOLD).pack(anchor="w")
    edit = ttk.Entry(panel, textvariable=name, font=_BODY)
    edit.pack(fill="x", pady=(4, 10), ipady=3)
    bar = ttk.Progressbar(panel)
    bar.pack(fill="x")
    status = tk.Label(panel, bg=_PAPER, fg=_MUTED, font=_BODY)
    status.pack(anchor="w", pady=(4, 0))
    view = _text(panel, 7)
    show(_t('Formatos aceitos'), _t('WickedWhims em .package, VaM em .json, .vap, .bvh ou .var e SLAL em uma pasta com slal.json e os OANIM em clips. A base OStim e os arquivos HKX exigem a montagem da biblioteca.'))
    prepare_button = _button(footer, _t('Preparar conversão'), convert, True)
    prepare_button.pack(side="right")
    back = _button(footer, _t('Voltar'), close)
    back.pack(side="left")
    name.trace_add("write", sync)
    win.protocol("WM_DELETE_WINDOW", close)
    win.bind("<Escape>", close)
    sync()
    return win


_HELP = (
    ("Quais formatos posso importar?",
     "Com a base instalada, acrescente complementos OStim, WickedWhims (.package) "
     "ou Virt-A-Mate (Timeline .json ou .vap, .bvh e .var compatíveis). Para SLAL, selecione a pasta com "
     "slal.json e uma subpasta clips contendo só OANIM v2 de 52 ou 56 ossos. "
     "WickedWhims aceita giro individual. Deslocamentos XYZ precisam ser nulos."),
    ("Como funciona a conversão offline?",
     "Escolha uma fonte autorizada de WW, VaM ou SLAL, um destino fora do jogo e o nome de uma nova pasta. "
     "Para incluir o resultado, escolha Importar e converter e depois Pasta convertida pelo gestor. "
     "Também é possível incluir a fonte diretamente. "
     "HKX exige as referências de esqueleto da base OStim. Guarde os originais e as licenças."),
    ("Como escolher uma pasta de origem?",
     "Na raiz da pasta, use um único marcador entre ww.package, vam.var, vam.vap, vam.json, vam.bvh e slal.json. "
     "Esse modo inclui os avisos de licença reconhecidos na raiz. A escolha de arquivo avulso lê só esse arquivo."),
    ("Como o destino é escolhido?",
     "Confira o destino ao lado do ASI validado. No LARP e no VODKA com AE 0.6.0 vale plugins_dir "
     "de vise.ini, com plugins como padrão. No VODKA, escolha a raiz com vodka.exe. O perfil legado "
     "VODKA 0.5.0 usa mods. Mantenha LARP e VODKA em instalações separadas, inclusive entre raiz e bin. "
     "Para um runner com outro nome, escolha o EXE. Feche o jogo e o launcher antes de aplicar."),
    ("O que acontece ao retirar um pacote?",
     "A retirada abrange o complemento inteiro. Os originais, o histórico e os favoritos são preservados. "
     "Uma cena retirada pode ficar indisponível. A biblioteca precisa de abraço e beijo dirigidos e uma cena "
     "compatível no chão para duas pessoas."),
    ("Como proteger uma biblioteca manual?",
     "A adoção valida as cenas, os clipes, os gestos e os contatos e guarda uma cópia de segurança. "
     "A base adotada continua agrupada. Você pode incluir e retirar novos complementos WW, VaM, SLAL ou "
     "pastas convertidas pelo gestor. Um pacote HKX bruto exige as referências da fonte OStim original. "
     "Mantenha a cópia de segurança da adoção, usada nas montagens seguintes."),
    ("Como voltar?",
     "Em Histórico, confira a instalação antes de restaurar a versão anterior. Se houve interrupção, recupere "
     "a operação antes de editar. Preserve a pasta AdultEnterprise.Library e as cópias de segurança."),
)


def show_help(parent, notices):
    """Consulta local, inclusive para as licenças. Links são apresentados como texto."""
    win, panel, footer = _window(parent, _t('Ajuda e limites'), _t('Formatos, uso da biblioteca e créditos.'))
    tabs = ttk.Notebook(panel)
    tabs.pack(fill="both", expand=True)
    guide = tk.Frame(tabs, bg=_PAPER, padx=10, pady=10)
    legal = tk.Frame(tabs, bg=_PAPER, padx=10, pady=10)
    tabs.add(guide, text=_t('  Orientações  '))
    tabs.add(legal, text=_t('  Licenças e créditos  '))
    view = _text(guide, 22)
    for question, answer in _ui.instructions(_HELP):
        view.insert("end", question + "\n", "title")
        view.insert("end", answer + "\n\n")
    view.configure(state="disabled")
    licenses = _text(legal, 22)
    try:
        text = notices()
    except (OSError, ValueError):
        text = _t('Não foi possível ler os avisos locais. Consulte os arquivos de licença do gestor.')
    licenses.insert("end", text)
    licenses.configure(state="disabled")
    _button(footer, _t('Voltar'), win.destroy, True).pack(side="right")
    win.bind("<Escape>", lambda _: win.destroy())
    return win

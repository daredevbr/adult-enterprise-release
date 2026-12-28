# SPDX-License-Identifier: GPL-3.0-only
"""Seleção privada de voz. Só a janela principal pode aplicar um pacote ao destino."""
from __future__ import annotations

from pathlib import Path
from queue import Empty, SimpleQueue
from threading import Thread
import tkinter as tk
from tools.ae_addons import idioma_ui as _ui
from tools.ae_addons.idioma_ui import text as _t
from tkinter import filedialog, messagebox, ttk

from tools.ae_catalog.clips import Problem, check
from tools.ae_convert import _path
from . import voice_packages as voice
from .offline import _present, _protected
from .window import BG, FONT, GREEN, INK, MINT, NAV, RED, SOFT, WHITE, button


CATEGORIES = {
    f"{kind}/{sex}": f"{title} · {label}"
    for kind, title in (("moan", "Gemido"), ("moan_muffled", "Gemido abafado"),
                        ("moan_intense", "Gemido intenso"), ("climax", "Clímax"))
    for sex, label in (("female", "feminino"), ("male", "masculino"))
}
CATEGORIES.update(kiss="Beijo", laugh="Risada")
_ERRORS = {
    "voice_name": "Use até 48 letras sem acento, números, hífen ou sublinhado. Evite nomes reservados.",
    "voice_credit": "Informe a autoria e as condições de uso em até 2.048 caracteres.",
    "voice_category": "Escolha a categoria dos trechos.",
    "voice_selection": "Marque ao menos um WAV do arquivo BSA.",
    "voice_duplicate": "Há trechos idênticos na mesma categoria. Revise a seleção.",
    "voice_record": "Escolha o arquivo voice.json ou a pasta de um pacote preparado íntegro.",
    "output_exists": "A pasta já existe. Escolha outra pasta de saída ou outro nome de pacote.",
    "protected_output": "Escolha uma pasta fora do jogo, das bibliotecas e dos pacotes preparados.",
    "unsafe_path": "Escolha um arquivo ou pasta local sem links nem redirecionamentos.",
}


def _output(folder, name, destination, packs):
    """Bloqueia também o destino indicado mesmo que faltem os marcadores de instalação."""
    target = _path(voice._local(Path(folder) / name), new=True)
    resolved = target.resolve()
    check(resolved.name.casefold() != "adultenterprise", "protected_output")
    if destination:
        root = Path(destination).parent.parent.resolve()
        check(resolved != root and root not in resolved.parents, "protected_output")
    for parent in resolved.parents:
        check(parent.name.casefold() != "adultenterprise" and not _protected(parent, packs)
              and not _present(parent / "voice.json"), "protected_output")
    return target


def _label(parent, text, *, color=INK, size=10, weight="normal", **kwargs):
    return tk.Label(parent, text=text, bg=parent["bg"], fg=color, font=(FONT, size, weight),
                    anchor="w", justify="left", **kwargs)


def _text(parent, content):
    area = tk.Frame(parent, bg=WHITE)
    area.pack(fill="both", expand=True, pady=6)
    view = tk.Text(area, height=3, width=24, wrap="char", bg=WHITE, fg=INK, relief="flat",
                   font=(FONT, 10), padx=10, pady=8)
    scroll = ttk.Scrollbar(area, command=view.yview)
    scroll.pack(side="right", fill="y")
    view.configure(yscrollcommand=scroll.set)
    view.insert("1.0", content)
    view.configure(state="disabled")
    view.pack(fill="both", expand=True)


class _Panel:
    def __init__(self, parent, *, destination, reason, packs, offline, finish, on_saved, prepared):
        self.destination, self.packs, self.finish = destination, packs, finish
        self.on_saved, self.tick = on_saved, None
        self.can_apply = bool(destination and not reason and not offline)
        self.busy = self.done = False
        self.frame = tk.Frame(parent, bg=BG, padx=18, pady=12)
        self.frame.bind("<Destroy>", self.destroyed)
        self.frame.pack(fill="both", expand=True)
        self.title = _label(self.frame, _t('Adicionar voz'), size=16, weight="bold")
        self.title.pack(fill="x")
        if destination:
            line = tk.Frame(self.frame, bg=BG)
            line.pack(fill="x")
            _label(line, _t('Destino'), color=SOFT).pack(side="left", padx=(0, 8))
            entry = tk.Entry(line, font=(FONT, 10), fg=INK, readonlybackground=BG, relief="flat")
            entry.insert(0, destination)
            entry.configure(state="readonly")
            entry.pack(fill="x", expand=True)
        if not self.can_apply:
            note = _t('Somente preparação offline. ') + (reason or _t('A cópia ficará fora do jogo.'))
            info = _label(self.frame, note, color=RED if reason else GREEN, wraplength=620)
            info.pack(fill="x")
            info.bind("<Configure>", lambda e: info.configure(wraplength=max(e.width - 8, 100)))
        self.waiting = _label(self.frame, _t('Conferindo os arquivos…'), color=GREEN, weight="bold")
        self.form = tk.Frame(self.frame, bg=BG)
        self.form.pack(fill="both", expand=True, pady=(8, 0))
        top = tk.Frame(self.form, bg=BG)
        top.pack(fill="x")
        button(top, _t('Escolher WAV ou BSA…'), self.choose, bg=NAV, fg=WHITE).pack(side="left")
        button(top, _t('Abrir voice.json…'), lambda: self.choose("json")).pack(side="left", padx=6)
        button(top, _t('Abrir pasta preparada…'), lambda: self.choose("folder")).pack(side="left")
        bar = tk.Frame(self.form, bg=BG)
        bar.pack(side="bottom", fill="x", pady=(6, 0))
        button(bar, _t('Cancelar'), self.cancel).pack(side="left")
        self.apply = button(bar, _t('Revisar inclusão'), self.review, bg=MINT, state="disabled")
        self.apply.pack(side="right")
        self.save = button(bar, _t('Preparar offline'), lambda: self.review(True), state="disabled")
        self.save.pack(side="right", padx=6)
        self.content = tk.Frame(self.form, bg=BG)
        self.content.pack(fill="both", expand=True, pady=6)
        _label(self.content, _t('Fonte local'), weight="bold", size=12).pack(fill="x", pady=(12, 4))
        _label(self.content, _t('Escolha um WAV, marque trechos em um BSA ou abra um pacote preparado.\nOs arquivos vizinhos ficam de fora. Nenhum som será reproduzido.\n\nWAV mono ou estéreo de 8 a 48 kHz, até 10,24 s por trecho.\nBSA de PC 104 ou 105 de até 64 MiB. Até 128 trechos e 32 MiB por pacote.'),
               color=SOFT).pack(fill="x")
        self.path = None
        self.page = self.form
        if prepared is not None:
            self.load(Path(prepared), "folder")

    def destroyed(self, event):
        self.done = True
        if self.tick is not None:
            self.frame.after_cancel(self.tick)
            self.tick = None

    def cancel(self):
        if not self.busy and not self.done:
            self.done = True
            self.finish(None)

    def error(self, exc):
        code = str(exc) if isinstance(exc, Problem) else ""
        messagebox.showerror(_t('Confira a seleção'), _t(_ERRORS.get(code)) or _ui.voice_issue(voice, code),
                             parent=self.frame)

    def work(self, job, success):
        # A thread só recebe dados. O ciclo Tk é o único dono dos controles e das caixas.
        results = SimpleQueue()

        def run():
            try:
                results.put(job())
            except Exception as exc:
                results.put(exc)

        def poll():
            self.tick = None
            try:
                result = results.get_nowait()
            except Empty:
                self.tick = self.frame.after(30, poll)
                return
            self.busy = False
            self.waiting.pack_forget()
            self.page.pack(fill="both", expand=True, pady=(8, 0))
            if isinstance(result, Exception):
                self.error(result)
            else:
                success(result)

        self.busy = True
        self.page.pack_forget()
        self.waiting.pack(expand=True)
        Thread(target=run).start()
        self.tick = self.frame.after(30, poll)

    def choose(self, kind="audio"):
        if self.busy or self.done or self.page is not self.form:
            return
        if kind == "folder":
            raw = filedialog.askdirectory(parent=self.frame, title=_t('Pasta com voice.json'), mustexist=True)
        else:
            types = [(_t('Pacote preparado (voice.json)'), "*.json")] if kind == "json" else [
                (_t('Vozes locais'), "*.wav *.bsa"), (_t('Todos os arquivos'), "*.*")]
            raw = filedialog.askopenfilename(parent=self.frame, title=_t('Fonte local'), filetypes=types)
        if raw:
            self.load(Path(raw), kind)

    def load(self, path, kind):
        self.path = self.source = self.package = None
        self.apply.configure(state="disabled")
        self.save.configure(state="disabled")
        for child in self.content.winfo_children():
            child.destroy()
        if kind == "json":
            if path.name.casefold() != "voice.json":
                self.error(Problem("voice_record"))
                return
            path = path.parent
        job = voice.inspect_source if kind == "audio" else voice.load_offline
        self.work(lambda: job(path), lambda result: self.loaded(path, result))

    def loaded(self, path, result):
        self.path = path
        self.package = result if isinstance(result, voice.Package) else None
        self.save.configure(state="normal")
        if self.can_apply:
            self.apply.configure(state="normal")
        if self.package:
            _label(self.content, _t('Pacote preparado · créditos e categorias preservados'),
                   color=GREEN, weight="bold").pack(fill="x")
            _text(self.content, self.description())
            return
        self.source = result
        if result["format"] == "wav":
            channels = "Mono" if result["channels"] == 1 else _t('Estéreo')
            seconds = f"{result['frames']/result['rate']:.3f}".replace(".", "." if _ui.english() else ",")
            details = f"{channels} · {result['rate']} Hz · {seconds} s"
        else:
            details = _t('{0} entradas no BSA').format(len(result['members']))
        _label(self.content, f"{details}    ·    {path.name}", color=GREEN).pack(fill="x")
        fields = tk.Frame(self.content, bg=BG)
        fields.pack(fill="x", pady=4)
        fields.columnconfigure(0, weight=1)
        fields.columnconfigure(1, weight=1)
        _label(fields, _t('Nome do pacote')).grid(row=0, column=0, sticky="w")
        _label(fields, _t('Categoria dos trechos selecionados')).grid(row=0, column=1, sticky="w")
        self.name = ttk.Entry(fields, font=(FONT, 10))
        self.name.insert(0, path.stem)
        self.name.grid(row=1, column=0, sticky="ew", padx=(0, 12))
        self.category = ttk.Combobox(fields, state="readonly", values=tuple(map(_t, CATEGORIES.values())),
                                     font=(FONT, 10), width=28)
        self.category.grid(row=1, column=1, sticky="ew")
        _label(self.content, _t('Crédito e condições de uso')).pack(fill="x")
        self.credit = tk.Text(self.content, height=2, width=32, font=(FONT, 10), wrap="word")
        self.credit.pack(fill="x")
        self.marked = set()
        if result["format"] == "bsa":
            self.archive()
        else:
            _label(self.content, _t('A conversão gera WAV PCM16 e preserva o original.\nA categoria orienta a reprodução e não cria eventos de jogo.'), color=SOFT
                   ).pack(fill="x", pady=8)

    def archive(self):
        bar = tk.Frame(self.content, bg=BG)
        bar.pack(fill="x", pady=5)
        _label(bar, _t('Filtrar nomes')).pack(side="left")
        self.query = tk.StringVar(bar)
        ttk.Entry(bar, textvariable=self.query).pack(side="left", padx=6, fill="x", expand=True)
        self.count = _label(bar, "", color=GREEN)
        self.count.pack(side="right")
        self.status = _label(self.content, _t('Clique ou use Espaço para marcar cada WAV.'), color=SOFT)
        self.status.pack(side="bottom", fill="x")
        rows = tk.Frame(self.content, bg=WHITE)
        rows.pack(fill="both", expand=True)
        self.listing = tk.Listbox(rows, height=3, exportselection=False, font=(FONT, 10),
                                  activestyle="dotbox", selectbackground=MINT, selectforeground=NAV)
        x = ttk.Scrollbar(rows, orient="horizontal", command=self.listing.xview)
        y = ttk.Scrollbar(rows, command=self.listing.yview)
        x.pack(side="bottom", fill="x")
        y.pack(side="right", fill="y")
        self.listing.configure(xscrollcommand=x.set, yscrollcommand=y.set)
        self.listing.pack(fill="both", expand=True)
        self.listing.bind("<Button-1>", self.click)
        self.listing.bind("<space>", lambda e: self.toggle(self.listing.index("active")))
        self.query.trace_add("write", self.filter)
        self.filter()

    def filter(self, *_):
        query = self.query.get().casefold()
        self.rows = [row for row in self.source["members"] if query in row["name"].casefold()]
        self.listing.delete(0, "end")
        self.listing.insert("end", *(self.caption(row) for row in self.rows))
        self.update_count()

    def update_count(self):
        self.count.configure(text=_t('{0} na lista · {1} WAV marcados').format(len(self.rows), len(self.marked)))

    def caption(self, row):
        if row["code"] != "ready":
            return _t('Indisponível    ') + row["name"]
        return ("[x]    " if row["name"] in self.marked else "[  ]    ") + row["name"]

    def click(self, event):
        # nearest devolve o último item até quando o clique é fora das linhas.
        index = self.listing.nearest(event.y)
        bounds = self.listing.bbox(index)
        if bounds and bounds[1] <= event.y < bounds[1] + bounds[3]:
            self.listing.focus_set()
            self.toggle(index)
        return "break"

    def toggle(self, index):
        if 0 <= index < len(self.rows):
            row = self.rows[index]
            if row["code"] != "ready":
                self.status.configure(text=_ui.voice_issue(voice, row["code"]), fg=RED)
            elif len(self.marked) == 128 and row["name"] not in self.marked:
                self.status.configure(text=_t('O pacote aceita até 128 trechos.'), fg=RED)
            else:
                self.marked.symmetric_difference_update((row["name"],))
                self.listing.delete(index)
                self.listing.insert(index, self.caption(row))
                self.listing.activate(index)
                self.listing.selection_clear(0, "end")
                self.listing.selection_set(index)
                self.update_count()
                self.status.configure(text=_t('Só os WAV marcados entram no pacote, mesmo com filtro.'), fg=SOFT)
        return "break"

    def description(self):
        pack = self.package
        rows = "\n".join(f"{_t(CATEGORIES[c.category])} · {c.digest}.wav" for c in pack.clips)
        return (_t('Pacote    {0}\nPasta    {1}\nID    {2}\n\nCrédito\n{3}\n\nTrechos ({4})\n{5}').format(pack.name, self.path, pack.record()['id'], pack.credit, len(pack.clips), rows))

    def plan(self):
        if self.package:
            path, package = self.path, self.package

            def reopen():
                check(voice.load_offline(path) == package, "source_changed")
                return package

            return package.name, self.description(), reopen
        name, credit = self.name.get().strip(), self.credit.get("1.0", "end-1c").strip()
        voice._name(name)
        check(credit and len(credit) <= 2048 and all(c.isprintable() or c == "\n" for c in credit),
              "voice_credit")
        check(self.category.current() >= 0, "voice_category")
        key = tuple(CATEGORIES)[self.category.current()]
        members = sorted(self.marked) if self.source["format"] == "bsa" else [""]
        check(members, "voice_selection")
        digest = self.source["sha256"]
        rows = tuple(voice.Selection(self.path, digest, key, member) for member in members)
        summary = (_t('Pacote    {0}\nFonte    {1}\nSHA-256 da fonte    {2}\nCategoria    {3}\n\nCrédito\n{4}\n\nTrechos ({5})\n').format(name, self.path, digest, _t(CATEGORIES[key]), credit, len(rows))
                   + "\n".join(member or self.path.name for member in members))
        return name, summary, lambda: voice.prepare(name, rows, credit, authorized=True)

    def review(self, offline=False):
        if (self.busy or self.done or not self.path or self.page is not self.form
                or not (offline or self.can_apply)):
            return
        try:
            name, summary, prepare = self.plan()
            if offline:
                folder = filedialog.askdirectory(parent=self.frame, mustexist=True,
                                                 title=_t('Criar uma nova pasta de pacote em…'))
                if not folder:
                    return
                target = _output(folder, name, self.destination, self.packs)
            else:
                target = Path(self.destination) / name
        except (Problem, OSError, RuntimeError) as exc:
            self.error(exc)
            return
        self.form.pack_forget()
        self.page = tk.Frame(self.frame, bg=BG)
        self.page.pack(fill="both", expand=True, pady=(8, 0))
        self.title.configure(text=_t('Preparar cópia offline?') if offline else _t('Revisar inclusão'))
        bar = tk.Frame(self.page, bg=BG)
        bar.pack(side="bottom", fill="x")
        button(bar, _t('Voltar'), self.back).pack(side="left")
        self.confirm = button(bar, _t('Preparar') if offline else _t('Continuar'),
                              lambda: self.approve(prepare, target if offline else None),
                              bg=MINT, state="disabled")
        self.confirm.pack(side="right")
        self.rights = tk.BooleanVar(self.page, False)
        self.consent = tk.Checkbutton(self.page, text=_t('Tenho autorização para usar estes trechos.'),
                                      bg=BG, activebackground=BG, fg=INK, font=(FONT, 11, "bold"),
                                      variable=self.rights, command=self.permission)
        self.consent.pack(side="bottom", anchor="w", pady=8)
        note = (_t('A cópia fica fora do jogo.') if offline else _t('A janela principal ainda confirmará o destino.'))
        _label(self.page, note + _t(' Os originais serão preservados.'), color=GREEN).pack(fill="x")
        _text(self.page, (_t('Nova pasta offline') if offline else _t('Destino do pacote')) +
              f"\n{target}\n\n{summary}")

    def permission(self):
        self.confirm.configure(state="normal" if self.rights.get() else "disabled")

    def back(self):
        if self.busy or self.done or self.page is self.form:
            return
        self.page.destroy()
        self.title.configure(text=_t('Adicionar voz'))
        self.page = self.form
        self.form.pack(fill="both", expand=True, pady=(8, 0))

    def approve(self, prepare, output):
        if self.busy or self.done or self.page is self.form or not self.rights.get():
            return
        self.rights.set(False)
        self.permission()
        packs, destination = self.packs, self.destination

        def job():
            package = prepare()
            if output:
                target = _output(output.parent, package.name, destination, packs)
                return voice.save_offline(package, target, packs=packs)
            return package

        def success(result):
            self.done = True
            if output:
                messagebox.showinfo(_t('Pacote preparado'), _t('Cópia verificada em\n{0}\n\nID    {1}').format(output, result['id']),
                                    parent=self.frame)
                try:
                    if self.on_saved is not None:
                        self.on_saved(output, result)
                finally:
                    self.finish(None)
            else:
                self.finish(result)

        self.work(job, success)


def build_panel(parent, *, destination, reason, packs, offline, finish, on_saved=None, prepared=None):
    return _Panel(parent, destination=destination, reason=reason, packs=packs, offline=offline,
                  finish=finish, on_saved=on_saved, prepared=prepared)


def show(parent, *, destination: str, reason: str, packs, offline: bool = False,
         on_saved=None, prepared=None) -> voice.Package | None:
    dialog = tk.Toplevel(parent)
    dialog.withdraw()
    dialog.title(_t('Adult Enterprise · Pacotes de voz'))
    dialog.transient(parent.winfo_toplevel())
    result = None

    def finish(package):
        nonlocal result
        result = package
        dialog.destroy()

    panel = build_panel(dialog, destination=destination, reason=reason, packs=packs,
                        offline=offline, finish=finish, on_saved=on_saved, prepared=prepared)
    dialog.protocol("WM_DELETE_WINDOW", panel.cancel)
    dialog.bind("<Escape>", lambda e: panel.cancel())
    width, height = min(840, dialog.winfo_screenwidth()-36), min(650, dialog.winfo_screenheight()-80)
    dialog.minsize(min(width, 720), min(height, 560))
    dialog.geometry(f"{width}x{height}")
    dialog.deiconify()
    dialog.grab_set()
    parent.wait_window(dialog)
    return result

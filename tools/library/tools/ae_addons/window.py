# SPDX-License-Identifier: GPL-3.0-only
"""AE Animation Manager 0.6.0. A lógica de destino é a mesma usada pela CLI."""
import math
from pathlib import Path
from queue import Empty, SimpleQueue
import threading
import tkinter as tk
from tools.ae_addons import idioma_ui as _ui
from tools.ae_addons.idioma_ui import text as _t
from tkinter import filedialog, messagebox, ttk


NAME = "Adult Enterprise · Biblioteca de animações"
INK, NAV, MINT = "#1a2132", "#1b2339", "#85ecd1"
BG, WHITE, SOFT = "#f5f6fa", "#ffffff", "#626b7d"
GREEN, RED = "#0c7565", "#a1323d"
FONT = "Segoe UI"
FILES = [("Pacotes de animação", "*.zip *.package *.var *.vap *.bvh *.json"),
         ("OStim", "*.zip"), ("WickedWhims", "*.package"), ("VaM", "*.var *.vap *.bvh *.json")]
PROGRESS = {
    "Checking source files": "Conferindo fontes", "Reading pack": "Lendo pacote",
    "Verifying source packs": "Conferindo as origens", "Converting local add-on": "Convertendo complemento",
    "Checking local add-on": "Validando complemento", "Saving previous library": "Guardando versão anterior",
    "Checking the base skeleton": "Conferindo esqueleto", "Finding scenes": "Localizando cenas",
    "Converting motion": "Convertendo movimentos", "Reading clips back": "Relendo clipes",
    "Linking scenes": "Associando cenas", "Preparing base icons": "Preparando ícones",
    "Preparing support files": "Preparando recursos", "Checking track references": "Conferindo trilhas",
    "Building contact tracks": "Calculando contatos", "Checking clips": "Verificando clipes",
    "Reading prepared add-on": "Conferindo complemento convertido",
}


def button(parent, text, fn, *, bg=WHITE, fg=INK, pad=13, **opts):
    return tk.Button(parent, text=text, command=fn, bg=bg, fg=fg, activebackground=MINT,
                     activeforeground=NAV, disabledforeground="#8994a8", font=(FONT, 10, "bold"),
                     borderwidth=0, highlightthickness=1, relief="flat", padx=pad, pady=8,
                     cursor="hand2", **opts)


def source_kind(path):
    return {".package": "WickedWhims", ".zip": "OStim", ".var": "VaM", ".json": "VaM",
            ".bvh": "VaM", ".vap": "VaM"}.get(path.suffix.lower(), _t('Pasta'))


def destination(info):
    d = info["destination"]
    family = {"larp": "LARP / bin" if d["runtime"].lower() == "bin" else "LARP",
              "vodka": _t('VODKA legado') if d["revision"] == "1498dfa" else "VODKA", "other": _t('Runner compatível')}[d["family"]]
    return f"{family}  ·  VISE {_t(d['vise'])}  ·  AE {d['ae']}"


def explanation(exc, describe):
    from tools.ae_addons import user_errors
    return user_errors.message(exc, describe, _ui.english())


class Window:
    def __init__(self, win, describe, notices, packs, execute):
        self.win, self.describe, self.notices = win, describe, notices
        self.packs, self.execute = packs, execute
        self.events, self.cancel = SimpleQueue(), threading.Event()
        self.busy, self.action, self.selection, self.info = False, "", None, {}
        self.query, self.kind = tk.StringVar(win), tk.StringVar(win, _t('Todos os formatos'))
        self.controls = {}
        self.clear()
        win.title(_t('Adult Enterprise · Biblioteca 0.6.0'))
        win.configure(bg=BG)
        win.geometry(f"{min(1120, win.winfo_screenwidth()-36)}x{min(735, win.winfo_screenheight()-80)}")
        win.minsize(805, 565)
        win.protocol("WM_DELETE_WINDOW", self.close)
        self.sidebar = tk.Frame(win, bg=NAV, width=211)
        self.sidebar.pack(side="left", fill="y")
        self.sidebar.pack_propagate(False)
        self.main = tk.Frame(win, bg=BG, padx=25, pady=20)
        self.main.pack(side="left", fill="both", expand=True)
        self.build()
        self.language = _ui.Switch(self, Window.render, button)
        self.render()
        self.tick = win.after(80, self.collect)

    def clear(self):
        self.base, self.add, self.remove = None, [], set()
        self.query.set("")
        self.kind.set(_t('Todos os formatos'))

    def build(self):
        side = self.sidebar
        brand = tk.Frame(side, bg=NAV)
        brand.pack(fill="x", padx=18, pady=(14, 5))
        tk.Label(brand, text="AE", font=(FONT, 16, "bold"), padx=7, pady=3, bg=MINT, fg=NAV).pack(side="left")
        tk.Label(brand, text="Adult\nEnterprise", font=(FONT, 11, "bold"), bg=NAV, fg=WHITE,
                 justify="left").pack(side="left", padx=10)
        for key, symbol, title, fn in (
            ("home", "\ue8f1", _t('Biblioteca'), self.render),
            ("import", "\ue898", _t('Importar e converter'), self.pick),
            ("history", "\ue81c", _t('Histórico'), self.history),
            ("open", "\ue8da", _t('Abrir instalação'), self.open_location),
            ("offline", "\ue896", _t('Conversão offline'), self.offline),
            ("help", "\ue897", _t('Ajuda e limites'), self.help),
        ):
            if key in ("open", "help"):
                tk.Frame(side, bg="#384258", height=1).pack(fill="x", padx=20, pady=14)
            color = "#28434e" if key == "home" else NAV
            row = tk.Frame(side, bg=color)
            row.pack(fill="x", padx=10, pady=3)
            accent = MINT if key == "home" else "#e1e7f6"
            icon = tk.Label(row, text=symbol, font=("Segoe MDL2 Assets", 12), bg=color, fg=accent, padx=7)
            icon.pack(side="left", padx=(4, 0))
            item = button(row, title, fn, bg=color, fg=accent, pad=2, anchor="w")
            item.pack(side="left", fill="x", expand=True)
            self.controls[key] = item
            icon.bind("<Button-1>", lambda _, b=item: b.invoke())
        tk.Label(side, text=_t('AE 0.6.0\nApenas arquivos locais'), bg=NAV, fg=MINT,
                 font=(FONT, 9), justify="left", anchor="w").pack(side="bottom", fill="x", padx=22, pady=12)
        title = tk.Frame(self.main, bg=BG)
        title.pack(fill="x")
        self.control(title, "add", _t('+  Adicionar'), self.pick, primary=True)
        self.control(title, "verify", _t('Verificar'), lambda: self.start("verify"))
        tk.Label(title, text=_t('Biblioteca de animações'), bg=BG, fg=INK, font=(FONT, 18, "bold")).pack(side="left")
        self.subtitle = self.label(self.main, "", 10, SOFT)
        self.subtitle.pack(anchor="w", pady=(3, 16))
        self.hero = tk.Canvas(self.main, height=123, bg="#20344b", bd=0, highlightthickness=0)
        self.hero.pack(fill="x")
        self.hero.bind("<Configure>", self.banner)
        self.controls["location"] = button(self.hero, _t('Abrir instalação'), self.open_location, bg=MINT, fg=NAV)
        self.controls["location"].place(relx=1, x=-17, y=16, anchor="ne")
        self.hero.bind("<Button-1>", self.show_path)
        top = tk.Frame(self.main, bg=BG)
        top.pack(fill="x", pady=(15, 10))
        self.label(top, _t('Pacotes por origem'), 12, INK, bold=True).pack(side="left")
        self.format_filter = ttk.Combobox(top, values=(_t('Todos os formatos'), "WickedWhims", "VaM", "SLAL", "OStim", "Local", _t('Pasta'), _t('Convertido')),
                     textvariable=self.kind, width=17, state="readonly")
        self.format_filter.pack(side="right")
        ttk.Entry(top, textvariable=self.query, width=17).pack(side="right", padx=7)
        self.label(top, _t('Buscar'), 9, SOFT).pack(side="right")
        style = ttk.Style(self.win)
        style.theme_use("clam")
        style.configure("Treeview", font=(FONT, 10), rowheight=40, background=WHITE, foreground=INK,
                        fieldbackground=WHITE, borderwidth=0)
        style.configure("Treeview.Heading", font=(FONT, 9, "bold"), padding=(4, 7), relief="flat",
                        background="#e9edf5", foreground="#586376")
        style.map("Treeview", background=[("selected", "#d6f4ec")], foreground=[("selected", "#074c42")])
        # Os comandos de rodapé ficam acessíveis mesmo com a janela reduzida.
        bottom = tk.Frame(self.main, bg=BG)
        bottom.pack(side="bottom", fill="x")
        self.feedback = self.label(bottom, _t('AE 0.6.0 · Recomendamos VISE 1.1.0 ou mais recente. Outras versões podem não funcionar.'), 10, SOFT)
        self.feedback.pack(side="bottom", fill="x", pady=(4, 0))
        self.progress = ttk.Progressbar(bottom, mode="determinate")
        self.progress.pack(side="bottom", fill="x", pady=(8, 2))
        self.control(bottom, "apply", _t('Aplicar alterações'), self.apply, primary=True)
        self.control(bottom, "reset", _t('Descartar'), self.discard)
        self.control(bottom, "remove", _t('Retirar pacote'), self.toggle)
        self.control(bottom, "cancel", _t('Cancelar'), self.cancel_apply, left=True)
        frame = tk.Frame(self.main, bg=WHITE)
        frame.pack(fill="both", expand=True, pady=(0, 12))
        bar = ttk.Scrollbar(frame)
        bar.pack(side="right", fill="y")
        self.list = ttk.Treeview(frame, columns=("name", "format", "id", "scenes", "status"),
                                 show="headings", selectmode="browse", height=3, yscrollcommand=bar.set)
        bar.configure(command=self.list.yview)
        for key, text, size in (("name", _t('Pacote'), 230), ("format", _t('Formato'), 109), ("id", "ID", 90),
                                ("scenes", _t('Cenas'), 62), ("status", _t('Estado'), 112)):
            self.list.heading(key, text=text, anchor="w")
            self.list.column(key, width=size, minwidth=60 if key=="name" else size, stretch=key=="name")
        self.list.tag_configure("new", foreground=GREEN)
        self.list.tag_configure("remove", foreground=RED)
        self.list.tag_configure("alt", background="#f7f9fc")
        self.list.pack(fill="both", expand=True)
        self.list.bind("<<TreeviewSelect>>", lambda _: self.sync())
        self.list.bind("<Double-1>", self.details)
        self.list.bind("<Return>", self.details)
        for var in (self.query, self.kind):
            var.trace_add("write", lambda *_: self.rows())
        self.blank = tk.Label(frame, bg=WHITE, fg=SOFT, font=(FONT, 11), justify="center", wraplength=450)

    @staticmethod
    def label(parent, text, size, color, bold=False):
        return tk.Label(parent, text=text, fg=color, bg=BG, font=(FONT, size, "bold" if bold else "normal"), anchor="w")

    def control(self, parent, key, label, command, *, primary=False, left=False):
        widget = button(parent, label, command, bg=GREEN if primary else WHITE,
                        fg=WHITE if primary else INK, pad=10)
        widget.pack(side="left" if left else "right", padx=(0 if left else 6, 0))
        self.controls[key] = widget

    def banner(self, event=None):
        canvas = self.hero
        canvas.delete("all")
        width = max(450, canvas.winfo_width())
        for i in range(21):
            coords = []
            for j in range(72):
                f = j / 71
                coords.extend([width*(.52+.49*f), 90+i*2 + 24*math.sin(8*f+i*.1) - 55*f])
            canvas.create_line(*coords, fill=f"#{41+i:02x}{74+i*3:02x}{95+i*2:02x}", smooth=True)
        valid = bool(self.info)
        self.controls["location"].configure(text=_t('Trocar destino') if valid else _t('Abrir instalação'))
        canvas.create_text(18, 12, text=_t('DESTINO CONFIRMADO') if valid else _t('DESTINO DA BIBLIOTECA'),
                           font=(FONT, 9, "bold"), anchor="nw", fill=MINT)
        label = canvas.create_text(18, 36, text=destination(self.info) if valid else _t('Abra a instalação do Adult Enterprise'),
                                   font=(FONT, 11, "bold"), anchor="nw", fill=WHITE, width=width-max(178, self.controls["location"].winfo_reqwidth() + 44))
        line = canvas.create_text(18, canvas.bbox(label)[3]+10, anchor="nw", fill="#edf3fc", width=width-36,
                                  text=self.info["paths"]["library"] if valid else _t('Selecione a pasta, o executável ou o ASI do AE.'),
                                  font=("Consolas", 10))
        canvas.configure(height=max(123, canvas.bbox(line)[3]+12))

    def render(self):
        self.banner()
        data = self.info.get("summary", {})
        state = self.info.get("status")
        label = {"unmanaged": _t('Biblioteca manual · sem registro de origem'),
                 "interrupted": _t('Operação interrompida · recuperação necessária'),
                 "empty": _t('Instalação confirmada · biblioteca vazia')}.get(state)
        if state == "installed":
            count = len(self.info["packs"])
            label = (_t('{0} {1}   ·   {2} cenas   ·   {3} clipes').format(count, _t('pacote' if count == 1 else 'pacotes'), data['scenes'], data['clips'])
                     + (_t('   ·   Versão anterior disponível') if self.info["restore"] else ""))
        self.subtitle.configure(text=label or _t('Importação, conversão e histórico local'))
        self.rows()

    def rows(self):
        self.list.delete(*self.list.get_children())
        self.entries = {}
        counts = self.info.get("summary", {}).get("packScenes", {})
        lines = []
        for i, item in enumerate(self.info.get("packs", [])):
            gone = item["id"] in self.remove
            lines.append((item["id"], item["name"], _t(item["format"]), item["id"][:8],
                          counts.get(item["label"], "—"), _t('A retirar') if gone else _t('Ativo') if i else "Base", i == 0))
        for path in ([self.base] if self.base else []) + self.add:
            lines.append((path, path.name, source_kind(path), "—", "—", _t('A incluir'), path == self.base))
        for value, name, kind, uid, count, status, base in lines:
            if self.kind.get() not in (_t('Todos os formatos'), kind):
                continue
            if self.query.get().strip().casefold() not in f"{name} {kind} {uid}".casefold():
                continue
            tag = ("remove" if status == _t('A retirar') else "new" if status == _t('A incluir')
                   else "alt" if len(self.entries) % 2 else "")
            row = self.list.insert("", "end", values=(name, kind, uid, count, status), tags=(tag,))
            self.entries[row] = value, base
        if self.entries:
            self.blank.place_forget()
        else:
            msg = {"empty": _t('Use Instalar base no instalador do AE.\nSe já tem a base OStimNG, use Adicionar e escolha o ZIP ou a pasta.'),
                   "interrupted": _t('Abra o histórico para recuperar a biblioteca.'),
                   "unmanaged": _t('Verifique e adote a biblioteca com uma cópia de segurança.'),
                   "installed": _t('Nenhum pacote corresponde à busca.')}.get(self.info.get("status"),
                   _t('Nenhuma instalação selecionada.\nVocê também pode converter arquivos offline.'))
            self.blank.configure(text=msg)
            self.blank.place(relx=.5, rely=.56, anchor="center")
        self.sync()

    def selected(self):
        selection = self.list.selection()
        return self.entries.get(selection[0], (None, False)) if selection else (None, False)

    def changed(self):
        return bool(self.base or self.add or self.remove)

    def sync(self):
        status = self.info.get("status")
        value, base = self.selected()
        editing = status in ("empty", "installed") and not self.info.get("notice")
        enabled = dict(verify=status in ("installed", "unmanaged"), history=bool(self.info),
                       remove=editing and value is not None and not base, reset=self.changed(),
                       apply=(editing and bool(self.info["packs"] or self.base)) or status in ("interrupted", "unmanaged"))
        if self.info.get("protectedBase") and len(self.info["packs"]) == 1 and not self.add:
            enabled["apply"] = False
        for name, widget in self.controls.items():
            allowed = self.can_cancel() if name=="cancel" else (
                not self.busy and enabled.get(name, True))
            widget.configure(state="normal" if allowed else "disabled")
        self.controls["remove"].configure(text=_t('Manter') if value in self.remove else
                                         _t('Cancelar inclusão') if isinstance(value, Path) else _t('Retirar pacote'))
        self.controls["apply"].configure(text={"unmanaged": _t('Verificar e adotar'), "interrupted": _t('Recuperar')}.get(
            status, _t('Reconstruir') if status=="installed" and not self.changed() else _t('Aplicar alterações')))

    def ask(self, title, detail):
        return messagebox.askyesno(title, detail, parent=self.win, default="no")

    def close(self):
        if self.busy:
            self.feedback.configure(text=_t('Aguarde o fim da operação antes de fechar.'), fg=RED)
            return
        if self.changed() and not self.ask(_t(NAME), _t('Descartar a seleção ainda não aplicada?')):
            return
        self.win.after_cancel(self.tick)
        self.win.destroy()

    def help(self):
        from tools.ae_addons.dialogs import show_help
        show_help(self.win, self.notices)

    def offline(self):
        from tools.ae_addons.dialogs import show_offline
        show_offline(self.win, self.packs)

    def options(self, title, buttons):
        dialog = tk.Toplevel(self.win)
        dialog.withdraw()
        dialog.title(title)
        dialog.transient(self.win)
        dialog.resizable(False, False)
        dialog.configure(bg=BG, padx=18, pady=16)
        result = []

        def pick(value):
            result.append(value)
            dialog.destroy()

        self.label(dialog, title, 12, INK, bold=True).pack(anchor="w", pady=(0, 8))
        for value, name in buttons:
            item = button(dialog, name, lambda k=value: pick(k), width=35, anchor="w")
            item.pack(fill="x", pady=3)
            if value == buttons[0][0]:
                item.focus_set()
        button(dialog, _t('Cancelar'), dialog.destroy, bg=BG, fg=GREEN).pack(anchor="e", pady=(5, 0))
        dialog.bind("<Escape>", lambda _: dialog.destroy())
        dialog.update_idletasks()
        x = self.win.winfo_rootx() + (self.win.winfo_width()-dialog.winfo_reqwidth())//2
        y = self.win.winfo_rooty() + (self.win.winfo_height()-dialog.winfo_reqheight())//2
        dialog.geometry(f"+{max(0,x)}+{max(0,y)}")
        dialog.deiconify()
        dialog.grab_set()
        self.win.wait_window(dialog)
        return result[0] if result else None

    def open_location(self):
        key = self.options(_t('Abrir instalação'), [("folder", _t('Pasta do runner, plugins ou biblioteca')),
                                                 ("exe", _t('Executável do runner (.exe)')),
                                                 ("asi", _t('Módulo do AE (.asi)'))])
        if not key:
            return
        if key == "folder":
            path = filedialog.askdirectory(title=_t('Localizar instalação'), parent=self.win, mustexist=True)
        else:
            types = [(_t('Executável do runner'), "*.exe")] if key == "exe" else [("Adult Enterprise", "AdultEnterprise.asi")]
            path = filedialog.askopenfilename(title=_t('Localizar instalação'), filetypes=types, parent=self.win)
        if path:
            self.start("inspect", selection=Path(path))

    @staticmethod
    def location_text(info):
        pair = info["destination"]["pair"]
        return (_t('{0}\n\nBiblioteca\n{1}\n\nHistórico\n{2}\n\nSHA-256 abreviado\nASI  {3}    Manifesto  {4}').format(destination(info), info['paths']['library'], info['paths']['history'], pair['AdultEnterprise.asi'][:12], pair['AdultEnterprise.manifest.json'][:12]))

    def show_path(self, _=None):
        if self.info and not self.busy:
            messagebox.showinfo(_t('Destino confirmado'), self.location_text(self.info), parent=self.win)

    def pick(self):
        if not self.info:
            self.open_location()
            return
        if self.info.get("notice") or self.info["status"] == "interrupted":
            messagebox.showinfo(_t(NAME), _t(self.info.get("notice")) or _t('Recupere a operação interrompida antes de editar.'),
                                parent=self.win)
            return
        is_base = not self.info["packs"] and self.base is None
        title = _t('Escolha a base OStimNG') if is_base else _t('Adicionar complemento')
        adopted = self.info.get("protectedBase")
        choices = [("file", _t('Arquivo ZIP') if is_base else _t('Arquivos WW ou VaM') if adopted else _t('Arquivos OStim, WW ou VaM')),
                   ("folder", _t('Pasta OStim') if is_base else _t('Pasta WW, VaM ou SLAL') if adopted else _t('Pasta OStim, WW, VaM ou SLAL'))]
        if not is_base:
            choices.append(("prepared", _t('Pasta convertida pelo gestor')))
        key = self.options(title, choices)
        if not key:
            return
        opts = dict(parent=self.win, title=title)
        if key in ("folder", "prepared"):
            paths = [filedialog.askdirectory(**opts, mustexist=True)]
        elif is_base:
            paths = [filedialog.askopenfilename(**opts, filetypes=FILES[1:2])]
        else:
            paths = filedialog.askopenfilenames(**opts, filetypes=_ui.file_types(FILES[2:] if adopted else FILES))
        picked = [Path(p) for p in paths if p]
        if not picked:
            return
        if is_base:
            self.base = picked[0]
        else:
            self.add.extend(p for p in picked if p not in self.add and p != self.base)
        self.query.set("")
        self.kind.set(_t('Todos os formatos'))
        self.feedback.configure(text=_t('Seleção pendente. Revise os pacotes antes de aplicar.'), fg=GREEN)
        self.rows()

    def details(self, _=None):
        value, base = self.selected()
        if self.busy or value is None:
            return
        if isinstance(value, Path):
            text = _t('Fonte selecionada\n{0}').format(value)
        else:
            item = next(i for i in self.info["packs"] if i["id"] == value)
            text = _t('{0}  ·  {1}\n\nID da origem\n{2}').format(_t(item['format']), item['name'], value)
        text += "\n\n" + (_t('Base protegida.') if base else _t('A retirada abrange todo o pacote e preserva os originais.'))
        messagebox.showinfo(_t('Detalhes da origem'), text, parent=self.win)

    def toggle(self):
        value, base = self.selected()
        if value is None or base:
            return
        if isinstance(value, Path):
            self.add.remove(value)
        elif value in self.remove:
            self.remove.remove(value)
        else:
            self.remove.add(value)
        self.rows()
        self.feedback.configure(text=_t('As alterações serão aplicadas após a confirmação.'), fg=GREEN)

    def discard(self):
        self.clear()
        self.rows()
        self.feedback.configure(text=_t('Seleção descartada. Biblioteca preservada.'), fg=SOFT)

    def history(self):
        if self.changed():
            messagebox.showinfo(_t(NAME), _t('Antes de restaurar, aplique ou descarte as mudanças pendentes.'), parent=self.win)
            return
        if not self.info.get("restore"):
            messagebox.showinfo(_t('Histórico'), self.location_text(self.info)+_t('\n\nNenhum retorno disponível.'),
                                parent=self.win)
            return
        recover = self.info["status"] == "interrupted"
        question = (_t('Recuperar a operação interrompida?') if recover else
                    _t('Restaurar a versão anterior? Se esta foi a primeira instalação, a biblioteca ativa será retirada.'))
        if self.ask(_t('Recuperação') if recover else _t('Histórico'), question + "\n\n" + self.location_text(self.info)):
            self.start("recover" if recover else "restore")

    def apply(self):
        if self.info["status"] == "interrupted":
            return self.history()
        path = self.info["paths"]["library"]
        if self.info["status"] == "unmanaged":
            if self.ask(_t('Adotar após verificação e backup'),
                        _t('Validar a biblioteca e criar uma cópia de segurança antes de adotar?\n\n{0}\n\nA base ficará agrupada e protegida. Você poderá incluir e retirar novos complementos.').format(path)):
                self.start("adopt")
            return
        lines = []
        if self.base:
            lines.append(f"Base   {self.base.name}")
        lines += [_t('Incluir   {0}').format(p.name) for p in self.add]
        lines += [_t('Retirar pacote   {0}   ·   {1}').format(p['name'], p['id'][:8]) for p in self.info["packs"] if p["id"] in self.remove]
        if len(lines) > 12:
            self.review_many(lines)
        elif self.ask(_t('Revisar alterações'), _t('Biblioteca confirmada\n{0}\n\n').format(path) +
                      ("\n".join(lines) or _t('Reconstruir a biblioteca com as fontes locais.')) +
                      _t('\n\nUse somente material autorizado. A versão anterior ficará no histórico. Mantenha o jogo fechado. Aplicar agora?')):
            self.publish()

    def review_many(self, lines):
        dialog = tk.Toplevel(self.win, bg=BG, padx=16, pady=14)
        dialog.title(_t('Revisar alterações'))
        dialog.transient(self.win)
        tk.Label(dialog, text=self.info["paths"]["library"], wraplength=630, bg=BG, fg=INK).pack(fill="x")
        box = tk.Text(dialog, height=14, width=72, wrap="char", font=(FONT, 10))
        box.pack(fill="both", expand=True, pady=10)
        box.insert("1.0", "\n".join(lines))
        box.configure(state="disabled")
        self.label(dialog, _t('Use fontes autorizadas. A versão anterior ficará no histórico.'), 10, SOFT).pack()
        button(dialog, _t('Cancelar'), dialog.destroy).pack(side="left", pady=10)
        button(dialog, _t('Aplicar alterações'), lambda: (dialog.destroy(), self.publish()),
               bg=GREEN, fg=WHITE).pack(side="right", pady=10)
        dialog.bind("<Escape>", lambda _: dialog.destroy())
        dialog.grab_set()

    def can_cancel(self):
        return self.busy and self.action == 'apply' and not self.cancel.is_set() and not self.sealed.is_set()

    def cancel_apply(self):
        if self.can_cancel():
            self.cancel.set()
            self.feedback.configure(text=_t('Cancelando…'), fg=SOFT)
            self.sync()

    def publish(self):
        self.start("apply", base=self.base, add=tuple(self.add), remove=tuple(self.remove),
                   rebuild=not self.changed(), cancel=self.cancel)

    def start(self, action, selection=None, **options):
        if self.busy:
            return
        self.action, self.busy = action, True
        self.cancel.clear()
        self.sealed = threading.Event()
        self.sync()
        self.progress.configure(mode="indeterminate")
        self.progress.start(12)
        self.feedback.configure(text=_t('Conferindo arquivos locais…'), fg=SOFT)
        chosen = selection or self.selection
        confirmation = self.info.get("confirmation")

        def report(label, i, n):
            if label == "Saving previous library":
                self.sealed.set()
            self.events.put(("progress", (label, i, n)))

        def worker():
            try:
                result = self.execute(action, chosen, local=True, confirmation=confirmation, progress=report, **options)
                self.sealed.set()
                self.events.put((action, (chosen, result)))
            except (Exception, SystemExit) as exc:
                self.sealed.set()
                if action == "apply" and self.cancel.is_set() and _ui.confirmed_cancel(exc, self.packs):
                    self.events.put(("cancelled", None))
                else:
                    self.events.put(("error", explanation(exc, self.describe)))
        threading.Thread(target=worker, daemon=False).start()

    def collect(self):
        while True:
            try:
                kind, data = self.events.get_nowait()
            except Empty:
                break
            if kind == "progress":
                label, i, n = data
                if label == "Saving previous library":
                    self.action = "commit"
                    self.sync()
                if n:
                    self.progress.stop()
                    self.progress.configure(mode="determinate", value=min(i, n), maximum=n)
                text = _ui.progress(label, PROGRESS)
                self.feedback.configure(text=text + (f"   {i} / {n}" if n else "…"))
                continue
            self.busy, self.action = False, ""
            self.progress.stop()
            self.progress.configure(mode="determinate", value=int(kind not in ("error", "cancelled")), maximum=1)
            self.sync()
            if kind == "cancelled":
                self.feedback.configure(text=_t('Operação cancelada. A biblioteca foi preservada.'), fg=SOFT)
                continue
            if kind == "error":
                self.feedback.configure(text=_t('Operação não concluída. Leia o aviso e confira o destino e os arquivos.'), fg=RED)
                messagebox.showerror(_t(NAME), data, parent=self.win)
                continue
            path, result = data
            if kind == "verify":
                self.feedback.configure(text=_ui.feedback(self, 'Verificada   ·   {0} cenas   ·   {1} clipes   ·   abraço, beijo e piso disponíveis', result['scenes'], result['clips']), fg=GREEN)
                continue
            if kind == "inspect":
                text = self.location_text(result)
                if self.changed():
                    text += _t('\n\nEsta seleção vai descartar suas alterações ainda não aplicadas.')
                if not self.ask(_t('Confirmar destino'), text + _t('\n\nAbrir esta biblioteca?')):
                    self.feedback.configure(text=_t('Seleção anterior mantida.'), fg=SOFT)
                    continue
            self.info, self.selection = result, path
            self.clear()
            self.render()
            msg = {"inspect": _t('Destino confirmado. Clique no painel para conferir o caminho.'),
                   "adopt": _t('Cópia verificada. Você já pode incluir e retirar novos complementos.'),
                   "recover": _t('Recuperação concluída.'), "restore": _t('Versão anterior restaurada.'),
                   "apply": _t('Biblioteca atualizada e verificada.')}[kind]
            if kind == "inspect" and result.get("notice"):
                msg = _t('Adote com backup para gerenciar novos complementos sem alterar a base.')
            if kind == "inspect" and result.get("protectedBase"):
                msg = _t('Base protegida. Adicione WW, VaM, SLAL ou uma pasta convertida pelo gestor.')
            self.feedback.configure(text=msg, fg=GREEN)
        self.tick = self.win.after(80, self.collect)


def check_interface(describe, notices):
    """Confere o Tk da montagem sem selecionar pasta ou mostrar janelas."""
    import packs
    from tools.ae_addons import dialogs
    from tools.ae_addons.controller import execute

    root = tk.Tk()
    root.withdraw()
    try:
        library = Window(root, describe, notices, packs, execute)
        root.update_idletasks()
        for show, data in ((dialogs.show_help, notices), (dialogs.show_offline, packs)):
            child = show(root, data)
            child.withdraw()
            child.update_idletasks()
            child.destroy()
        return dict(status="ready", tk=root.tk.call("info", "patchlevel"), controls=sorted(library.controls))
    finally:
        root.destroy()


def run(describe, notices):
    import packs
    from tools.ae_addons.controller import execute

    root = tk.Tk()
    Window(root, describe, notices, packs, execute)
    root.mainloop()

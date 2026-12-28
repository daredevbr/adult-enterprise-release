# SPDX-License-Identifier: GPL-3.0-only
"""Biblioteca 0.6.0. A mesma seleção confirmada serve às duas coleções."""
from pathlib import Path
from queue import Empty, SimpleQueue
from threading import Thread
import tkinter as tk
from tools.ae_addons import idioma_ui as _ui
from tools.ae_addons.idioma_ui import text as _t
from tkinter import messagebox, ttk

from tools.ae_addons import dialogs, voice_dialog, voice_packages as voice, voice_view
from tools.ae_addons.window import (BG, FONT, GREEN, INK, MINT, NAV, RED, SOFT, WHITE,
                                    Window as Animations, button, explanation)
from tools.ae_catalog.clips import Problem


_GUIDE = (
    ("Como instalar as animações no AE 0.6.0?",
     "Ao instalar o AE com a biblioteca vazia, o instalador baixa a base OStimNG e converte as animações neste "
     "computador. Se a base já aparece na lista, use Adicionar só para incluir complementos. "
     "Se o download falhar, abra o instalador do AE na mesma pasta e escolha Instalar base ou Tentar novamente. "
     "Para usar uma cópia local, clique em Abrir instalação, confirme o destino e use Adicionar para escolher "
     "o ZIP completo ou a pasta extraída da base. Confira a lista e escolha Aplicar alterações. "
     "Recomendamos VISE 1.1.0 ou mais recente. Outras versões podem não funcionar."),
    ("Como adicionar vozes?",
     "Em Pacotes de voz, selecione arquivos WAV ou marque os trechos de um BSA de PC 104 ou 105. "
     "Também é possível abrir uma pasta preparada com voice.json. Revise os créditos, a categoria e "
     "a autorização de uso. Se o destino indicar Vozes e animações, instale a base antes de aplicar o pacote. Para outras "
     "edições, prepare uma pasta nova fora do jogo. Nenhuma fonte será reproduzida pelo gerenciador."),
    ("Quais são os limites de áudio?",
     "WAV PCM de 8, 16, 24 ou 32 bits ou float32, um ou dois canais, 8 a 48 kHz, até 10,24 s e 4 MiB. "
     "BSA de até 64 MiB. Cada pacote admite 128 trechos, 128 MiB de fontes e 32 MiB de saída PCM16. "
     "São até 32 pacotes por biblioteca. A categoria orienta o áudio e não cria eventos de jogo."),
    ("Como voltar com segurança?",
     "Use Histórico para recuperar uma troca interrompida ou para restaurar só as vozes. Restaurar a "
     "biblioteca inteira inclui as vozes. A operação precisa de espaço para outra cópia da biblioteca. "
     "Se mudou o ASI, volte ao par confirmado na instalação de origem para acessar o histórico anterior."),
    ("Como importar HKX de Skyrim LE?",
     "Escolha o pacote OStim com a base original. HKX v8 de 32 ou 64 bits aceita spline ou trilhas "
     "intercaladas compatíveis. São necessários 22 ossos centrais. Dedos sem trilha ficam neutros. "
     "O importador não usa HKX avulso nem reconstrói o esqueleto de uma biblioteca adotada."),
)
_TITLES = {"home": "Biblioteca", "voices": "Pacotes de voz", "history": "Histórico"}
_NOTES = {"voices": "Organize os trechos por origem e mantenha os créditos com o pacote.",
          "history": "A recuperação e o retorno pertencem à instalação selecionada."}


def _help(parent, notices):
    win, card, footer = dialogs._window(parent, _t('Ajuda e limites'), _t('Formatos, uso local e créditos.'))
    tabs = ttk.Notebook(card)
    tabs.pack(fill="both", expand=True)
    for name in (_t('Orientações'), _t('Licenças e créditos')):
        page = tk.Frame(tabs, bg=WHITE, padx=10, pady=10)
        tabs.add(page, text=f"  {name}  ")
        text = dialogs._text(page, 22)
        if name == _t('Orientações'):
            for title, body in _ui.instructions(_GUIDE + dialogs._HELP):
                body = body.replace("O leitor de WickedWhims recusa deslocamentos adicionais não nulos no XML.",
                                    "WickedWhims aceita giro individual. Deslocamentos XYZ precisam ser nulos.")
                text.insert("end", title + "\n", "title")
                text.insert("end", body + "\n\n")
        else:
            try:
                text.insert("end", notices())
            except (ValueError, OSError):
                text.insert("end", _t('Consulte os avisos de licença da distribuição.'))
        text.configure(state="disabled")
    button(footer, _t('Voltar'), win.destroy, bg=GREEN, fg=WHITE).pack(side="right")
    win.bind("<Escape>", lambda _: win.destroy())
    return win


def _names(values):
    return ", ".join(values) or _t('Nenhum pacote gerenciado')


def _groups(groups):
    return "   ·   ".join(f"{_t(voice_dialog.CATEGORIES[key])} ({n})" for key, n in sorted(groups.items()))


def _problem(exc, describe):
    if not isinstance(exc, Problem):
        return explanation(exc, describe)
    return {
        "voice_record": _t('O registro de propriedade ou crédito divergiu. Confira a instalação original.'),
        "voice_state": _t('O destino mudou. Abra a instalação e confirme novamente.'),
        "voice_stage": _t('A cópia de trabalho mudou. Confira o destino e a pasta de histórico.'),
        "voice_backup": _t('A cópia de segurança não confere. Preserve a pasta do histórico.'),
        "voice_foreign": _t('Há arquivos externos incompatíveis na biblioteca. Preserve a cópia original.'),
    }.get(str(exc), _ui.voice_issue(voice, str(exc)))


class Window(Animations):
    def build(self):
        self.page, self.view, self.log = "home", {}, {}
        self.prepared, self.open_picker = {}, False
        self.voice_events = SimpleQueue()
        self.main.configure(padx=20, pady=14)
        super().build()
        self.win.title(_t('Adult Enterprise · Biblioteca 0.6.0'))
        self.win.minsize(840, 600)
        self.controls["home"].configure(command=lambda: self.navigate("home"))
        self.controls["import"].configure(command=self.import_menu)
        row = tk.Frame(self.sidebar, bg=NAV)
        row.pack(fill="x", padx=10, pady=3, before=self.controls["import"].master)
        icon = tk.Label(row, text="\ue767", font=("Segoe MDL2 Assets", 12), padx=7, bg=NAV, fg=WHITE)
        icon.pack(side="left", padx=(4, 0))
        self.controls["voices"] = button(row, _t('Pacotes de voz'), lambda: self.navigate("voices"),
                                         bg=NAV, fg=WHITE, pad=2, anchor="w")
        self.controls["voices"].pack(side="left", fill="x", expand=True)
        icon.bind("<Button-1>", lambda _: self.controls["voices"].invoke())

        head, footer = self.controls["add"].master, self.controls["apply"].master
        self.title = next(w for w in head.winfo_children() if isinstance(w, tk.Label))
        self.subtitle.pack_configure(pady=(2, 10))
        self.feedback.configure(wraplength=570)
        self.main.bind("<Configure>", lambda e: self.feedback.configure(wraplength=max(440, e.width-50)))
        # Conservar a tabela, os filtros, o rodapé e a transação de animações da 02.
        listing = self.list.master
        toolbar = next(w for w in self.main.winfo_children() if isinstance(w, tk.Frame)
                       and any(isinstance(c, ttk.Combobox) for c in w.winfo_children()))
        next(w for w in toolbar.winfo_children() if isinstance(w, tk.Label)).configure(text=_t('Animações por origem'))
        card = tk.Frame(self.main, bg=WHITE, padx=12, pady=6)
        self._action(card, "manageVoices", _t('Gerenciar vozes  ›'), lambda: self.navigate("voices"))
        tk.Label(card, text="\ue767", font=("Segoe MDL2 Assets", 14), fg=GREEN, bg="#d6f4ec",
                 padx=8, pady=6).pack(side="left", padx=(0, 10))
        self.voice_count = tk.Label(card, font=(FONT, 10, "bold"), fg=INK, bg=WHITE,
                                    justify="left", anchor="w")
        self.voice_count.pack(side="left", fill="x", expand=True)
        self.home_widgets = (card, toolbar, listing)
        self.head_actions = ("add", "verify", "voiceAdd", "returnHome")
        self.foot_actions = ("apply", "reset", "remove", "cancel", "voiceRemove", "voiceDetails", "voiceOffline",
                             "voiceHistory", "returnVoices")
        self.control(head, "voiceAdd", _t('+  Adicionar voz'), self.add_voice, primary=True)
        self.control(head, "returnHome", _t('Voltar à biblioteca'), lambda: self.navigate("home"))
        self.control(footer, "voiceRemove", _t('Retirar pacote'), self.remove_voice)
        self.controls["voiceRemove"].configure(fg=RED)
        self.control(footer, "voiceDetails", _t('Detalhes'), self.details_voice)
        self.control(footer, "voiceOffline", _t('Preparar offline'), lambda: self.add_voice(offline=True), left=True)
        self.control(footer, "voiceHistory", _t('Histórico e retorno'), self.history, left=True)
        self.control(footer, "returnVoices", _t('Ver pacotes de voz'), lambda: self.navigate("voices"), left=True)
        self.build_voices()
        self.build_history()
        self.layout()

    def _action(self, parent, key, text, fn):
        widget = button(parent, text, fn, bg="#e4f6f1", fg=GREEN, pad=9)
        widget.pack(side="right", padx=(8, 0))
        self.controls[key] = widget

    def build_voices(self):
        self.voices = tk.Frame(self.main, bg=BG)
        self.hint = tk.Label(self.voices, bg="#e1f5ef", font=(FONT, 10, "bold"),
                             padx=11, pady=8, justify="left", anchor="w")
        self.hint.pack(fill="x")
        self.voice_path = tk.Label(self.voices, bg=BG, fg=SOFT, font=("Consolas", 10),
                                   justify="left", anchor="w")
        self.voice_path.pack(fill="x", pady=7)
        self.voices.bind("<Configure>", self.wrap)
        frame = tk.Frame(self.voices, bg=WHITE)
        frame.pack(fill="both", expand=True)
        bar = ttk.Scrollbar(frame)
        bar.pack(side="right", fill="y")
        self.table = ttk.Treeview(frame, columns=("name", "group", "count", "owner"), show="headings",
                                  height=2, selectmode="browse", yscrollcommand=bar.set)
        for key, name, size in (("name", _t('Pacote'), 148), ("group", _t('Categoria'), 228),
                                ("count", _t('Trechos'), 80), ("owner", _t('Origem'), 113)):
            self.table.heading(key, text=name, anchor="w")
            self.table.column(key, width=size, minwidth=100 if key == "group" else size, stretch=key=="group")
        bar.configure(command=self.table.yview)
        self.table.pack(fill="both", expand=True)
        self.table.tag_configure("locked", foreground=SOFT)
        self.table.bind("<<TreeviewSelect>>", lambda _: self.sync())
        for key in ("<Return>", "<Double-1>"):
            self.table.bind(key, lambda _: self.details_voice())
        self.empty = tk.Label(frame, font=(FONT, 10), fg=SOFT, bg=WHITE)
        self.items = {}

    def wrap(self, event):
        for label in (self.hint, self.voice_path):
            label.configure(wraplength=max(400, event.width-32))

    def build_history(self):
        self.timeline = tk.Frame(self.main, bg=BG)
        for key, label, action, fn in (("restoreAll", _t('Última versão da biblioteca'), _t('Restaurar biblioteca'),
                                       self.restore_all),
                                      ("voiceUndo", _t('Histórico de vozes'), _t('Restaurar vozes'), self.undo_voice)):
            panel = tk.Frame(self.timeline, bg=WHITE, padx=12, pady=9)
            panel.pack(fill="x", pady=(0, 8))
            self._action(panel, key, action, fn)
            tk.Label(panel, text=label, bg=WHITE, fg=INK, font=(FONT, 11, "bold")).pack(anchor="w")
            detail = tk.Label(panel, font=(FONT, 9), bg=WHITE, fg=SOFT, anchor="w", justify="left")
            detail.pack(fill="x", pady=(3, 0))
            setattr(self, key + "_text", detail)
        self.label(self.timeline, _t('Atividade desta sessão'), 10, INK, bold=True).pack(anchor="w")
        self.activity = dialogs._text(self.timeline, 3)

    def layout(self):
        page = self.page
        self.title.configure(text=_t(_TITLES[page]))
        for key in _TITLES:
            row = self.controls[key].master
            bg, fg = ("#28434e", MINT) if key == page else (NAV, "#e1e7f6")
            row.configure(bg=bg)
            for child in row.winfo_children():
                child.configure(bg=bg, fg=fg)
        for name in self.head_actions + self.foot_actions:
            self.controls[name].pack_forget()
        for panel in (*self.home_widgets, self.voices, self.timeline):
            panel.pack_forget()
        if page == "home":
            keys = ("add", "verify", "apply", "reset", "remove", "cancel")
            card, toolbar, listing = self.home_widgets
            card.pack(fill="x", pady=(10, 0))
            toolbar.pack(fill="x", pady=9)
            listing.pack(fill="both", expand=True, pady=(0, 9))
        else:
            keys = (("voiceAdd", "voiceRemove", "voiceDetails", "voiceOffline", "voiceHistory")
                    if page == "voices" else ("returnHome", "returnVoices"))
            (self.voices if page == "voices" else self.timeline).pack(fill="both", expand=True, pady=10)
        for key in keys:
            side = "left" if key in ("cancel", "voiceOffline", "voiceHistory", "returnVoices") else "right"
            self.controls[key].pack(side=side, padx=(0, 5) if side=="left" else (5, 0))

    @staticmethod
    def location_text(info):
        audio = _t('Vozes e animações') if info["destination"].get("voices") is True else _t('Vozes apenas offline')
        return Animations.location_text(info) + "\n\n" + audio + (
            _t('\n\nRecomendamos VISE 1.1.0 ou mais recente. Outras versões podem não funcionar.') if info["destination"]["revision"] == "folego060" else "")

    def help(self):
        return _help(self.win, self.notices)

    def history(self):
        self.navigate("history")

    def import_menu(self):
        choice = self.options(_t('Importar e converter'), [("animations", _t('Animações · OStim, WW, VaM ou SLAL')),
                                                      ("voices", _t('Adicionar voz · WAV, BSA ou pasta pronta')),
                                                      ("offline", _t('Conversão offline'))])
        if choice == "animations":
            self.navigate("home")
            self.pick()
        elif choice == "voices":
            self.navigate("voices")
            if self.busy:
                self.open_picker = True
            else:
                self.add_voice()
        elif choice == "offline":
            self.offline()

    def offline(self):
        key = self.options(_t('Conversão offline'), [("animations", _t('Animações · WW, VaM ou SLAL')),
                                                 ("voices", _t('Vozes · WAV ou BSA'))])
        if key == "voices":
            self.add_voice(offline=True)
        elif key == "animations":
            super().offline()

    def navigate(self, page):
        if self.busy:
            return
        self.page = page
        self.layout()
        self.render()

    def render(self):
        super().render()
        self.view = {}
        self.refresh()
        if self.page != "home" and self.info.get("status") == "installed":
            if self.page == "history" or not voice_view.reason(self.info):
                self.background("read", history=self.page == "history")

    def refresh(self):
        rows = self.info.get("summary", {}).get("voicePacks", [])
        count = len(rows) if isinstance(rows, list) else 0
        caption = (_t('1 pacote gerenciado') if count == 1 else _t('{0} pacotes gerenciados').format(count))
        if not self.info or not self.info["destination"].get("voices"):
            caption = _t('Preparação offline')
        self.voice_count.configure(text=_t('Pacotes de voz   ·   ') + caption)
        if self.page != "home":
            self.subtitle.configure(text=_t(_NOTES[self.page]))
        if self.page == "voices":
            self.voice_rows()
        elif self.page == "history":
            self.history_rows()
        self.sync()

    def audio_path(self):
        return str(Path(self.info["paths"]["library"]) / voice.WAV) if self.info else ""

    def limitation(self):
        return _t(voice_view.reason(self.info, self.changed()) or self.view.get("error", ""))

    def voice_rows(self):
        blocked = self.limitation()
        self.hint.configure(text=blocked or _t('Vozes neste destino   ·   Apenas pacotes registrados podem ser retirados.'),
                            bg="#fff2dc" if blocked else "#e1f5ef", fg="#815519" if blocked else GREEN)
        self.voice_path.configure(text=self.audio_path() or _t('Sem destino confirmado   ·   Preparação offline'))
        self.table.delete(*self.table.get_children())
        self.items = {}
        for row in self.view.get("rows", ()):
            groups = row["categories"]
            key = self.table.insert("", "end", values=(row["name"], _groups(groups),
                                                        sum(groups.values()), _t('Gerenciado')))
            self.items[key] = row
        for name in self.view.get("protected", ()):
            self.table.insert("", "end", values=(name, _t('Origem externa'), "—", _t('Protegido')), tags=("locked",))
        for path, record in self.prepared.items():
            key = self.table.insert("", "end", values=(record["name"], _t('Preparado nesta sessão'), "—", "Offline"))
            self.items[key] = dict(record, path=path)
        if self.table.get_children():
            self.empty.place_forget()
        else:
            self.empty.configure(text=_t('Sem pacotes registrados.') if "rows" in self.view else
                                 _t('Selecione uma fonte local para preparar vozes offline.'))
            self.empty.place(relx=.5, rely=.6, anchor="center")

    def history_rows(self):
        state = self.info.get("status")
        first, second = _t('Nenhuma versão disponível.'), _t('Sem alteração registrada.')
        if state == "interrupted":
            first = _t('Operação interrompida. Recupere antes de editar.')
        elif self.changed():
            first = _t('Aplique ou descarte a seleção de animações primeiro.')
        elif state == "installed":
            prior = self.view.get("previous")
            if "error" in self.view:
                first = _t('Confira o histórico e o par da instalação de origem.')
            elif "previous" not in self.view:
                first = _t('Conferindo o histórico deste destino…')
            elif prior is None:
                first = _t('Antes da gestão. Retorna à base manual ou retira a primeira instalação.')
            else:
                now = self.info["summary"]
                first = (_t('Atual   {0} cenas · {1} clipes\nAnterior   {2} cenas · {3} clipes').format(now['scenes'], now['clips'], prior.get('scenes', '—'), prior.get('clips', '—')))
        old = self.view.get("previousVoices")
        if old is not None:
            current = [row["name"] for row in self.info["summary"]["voicePacks"]]
            second = _t('Em uso   {0}\nAnterior   {1}').format(_brief(current), _brief(old))
        elif self.limitation():
            second = self.limitation()
        self.restoreAll_text.configure(text=first)
        self.voiceUndo_text.configure(text=second)
        self.controls["restoreAll"].configure(text=_t('Revisar recuperação') if state=="interrupted" else _t('Restaurar biblioteca'))
        self.activity.configure(state="normal")
        self.activity.delete("1.0", "end")
        entries = self.log.get(self.identity(), [])
        self.activity.insert("end", "\n".join(map(_t, reversed(entries))) or _t('Ainda não houve alterações nesta sessão.'))
        self.activity.configure(state="disabled")

    def identity(self):
        if self.info:
            return (self.info["paths"]["library"], self.info["destination"]["revision"])

    def chosen_voice(self):
        keys = self.table.selection()
        return self.items.get(keys[0]) if keys else None

    def sync(self):
        super().sync()
        if self.busy:
            return
        selected = self.chosen_voice() is not None
        prepared = selected and "path" in self.chosen_voice()
        self.controls["voiceDetails"].configure(text=_t('Revisar') if prepared else _t('Detalhes'))
        interrupted = self.info.get("status") == "interrupted"
        available = not self.limitation()
        enabled = dict(voiceRemove=selected and not prepared and available, voiceDetails=selected,
                       voiceUndo=available and self.view.get("previousVoices") is not None,
                       restoreAll=self.info.get("restore") and not self.changed()
                       and (interrupted or "previous" in self.view), voiceHistory=bool(self.info))
        for key, value in enabled.items():
            self.controls[key].configure(state="normal" if value else "disabled")

    def details_voice(self):
        row = self.chosen_voice()
        if self.busy or not row:
            return
        if "path" in row:
            return self.add_voice(prepared=row["path"])
        detail = (_t('Pacote   {0}\n{1}\n\nCrédito\n{2}\n\nID da origem\n{3}\n\nPasta\n{4}').format(row['name'], _groups(row['categories']), row['credit'], row['id'], Path(self.audio_path()) / row['name']))
        popup, panel, footer = dialogs._window(self.win, _t('Detalhes da voz'), _t('A retirada abrange o pacote inteiro.'))
        text = dialogs._text(panel, 16)
        text.insert("end", detail)
        text.configure(state="disabled")
        button(footer, _t('Voltar'), popup.destroy, bg=GREEN, fg=WHITE).pack(side="right")
        popup.bind("<Escape>", lambda _: popup.destroy())
        return popup

    def saved(self, path, record):
        self.prepared[path] = record
        self.feedback.configure(text=_ui.feedback(self, '{0} foi preparado fora do jogo. Revise em Pacotes de voz.', record['name']), fg=GREEN)
        self.refresh()

    def add_voice(self, *, offline=False, prepared=None):
        if self.busy:
            return
        reason = self.limitation()
        package = voice_dialog.show(self.win, destination=self.audio_path(), reason=reason, packs=self.packs,
                                    offline=offline, on_saved=self.saved, prepared=prepared)
        if not package or reason or offline:
            return
        saved = self.info["summary"].get("voicePacks", [])
        existing = [r["name"] for r in saved] + self.view.get("protected", [])
        if any(name.casefold() == package.name.casefold() for name in existing):
            messagebox.showerror(_t('Inclusão indisponível'), _ui.voice_issue(voice, "voice_collision"), parent=self.win)
            return
        target = Path(self.audio_path()) / package.name
        if self.ask(_t('Adicionar pacote de voz?'),
                    _t('{0}   ·   {1} trecho(s) PCM16\n\nDestino confirmado\n{2}\n\nO crédito ficará com o pacote. Mantenha o jogo fechado. A biblioteca será copiada antes da troca.').format(package.name, len(package.clips), target)):
            self.background("add", add=package)

    def remove_voice(self):
        row = self.chosen_voice()
        if self.busy or not row or "path" in row or self.limitation():
            return
        rest = [r["name"] for r in self.view["rows"] if r["id"] != row["id"]]
        if self.ask(_t('Retirar o pacote inteiro?'),
                    _t('{0}   ·   {1}\n{2}\n\nApós a retirada\n{3}\n\nAs animações, os originais e os pacotes externos serão preservados. Mantenha o jogo fechado.').format(row['name'], row['id'][:12], self.audio_path(), _names(rest))):
            self.background("remove", remove=row["id"])

    def undo_voice(self):
        earlier = self.view.get("previousVoices")
        if self.busy or self.limitation() or earlier is None:
            return
        if self.ask(_t('Restaurar a versão anterior das vozes?'),
                    _t('Destino confirmado\n{0}\n\nVozes após o retorno\n{1}\n\nAs animações atuais e os pacotes externos serão preservados. Mantenha o jogo fechado.').format(self.audio_path(), _names(earlier))):
            self.background("undo", restore=True)

    def restore_all(self):
        interrupted = self.info.get("status") == "interrupted"
        if self.busy or self.changed() or not self.info.get("restore") or not (interrupted or "previous" in self.view):
            return
        title = _t('Recuperar a operação interrompida?') if interrupted else _t('Restaurar a biblioteca inteira?')
        text = (_t('A recuperação confere os arquivos e o diário antes da reposição.') if interrupted else
                _t('O retorno inclui animações e vozes. Se foi a primeira instalação, a biblioteca ativa será retirada.'))
        if self.ask(title, self.location_text(self.info) + "\n\n" + text + _t('\nMantenha o jogo fechado.')):
            self.start("recover" if interrupted else "restore")

    def background(self, event, **kwargs):
        if self.busy or not self.info or (event != "read" and self.limitation()):
            return
        selected, expected = self.selection, self.info["confirmation"]
        self.busy, self.action = True, "voices"
        self.sync()
        self.progress.configure(mode="indeterminate")
        self.progress.start(12)
        self.feedback.configure(text=_t('Conferindo o destino e os registros locais…'), fg=SOFT)

        def report(label, completed, total):
            self.events.put(("progress", (label, completed, total)))

        def work():
            try:
                result = (voice_view.inspect(selected, expected, **kwargs) if event == "read" else
                          voice_view.change(selected, expected, progress=report, **kwargs))
                self.voice_events.put((event, result, None))
            except (Exception, SystemExit) as exc:
                self.voice_events.put((event, None, _problem(exc, self.describe)))
        Thread(target=work, daemon=False).start()

    def finished(self, event, result, error):
        self.busy, self.action = False, ""
        self.progress.stop()
        self.progress.configure(mode="determinate", maximum=1, value=int(error is None))
        if error:
            self.open_picker = False
            self.view = dict(error=_ui.source(_t('Confira a instalação e o histórico da edição de origem.')))
            self.refresh()
            self.feedback.configure(text=_t('Confira o destino antes de continuar.'), fg=RED)
            if event == "read":
                messagebox.showerror(_t('Histórico e propriedade'), error + "\n\n" + _t(self.view["error"]), parent=self.win)
            elif self.ask(_t('Conferir a biblioteca?'), error + _t('\n\nReabrir o destino para verificar se há uma recuperação pendente? Nenhuma operação será repetida.')):
                self.start("inspect", selection=self.selection)
            return
        if event == "read":
            self.view = result
            self.refresh()
            self.feedback.configure(text=_t('Registro do destino conferido. Mantenha o jogo fechado ao aplicar.'), fg=SOFT)
            if self.open_picker:
                self.open_picker = False
                self.add_voice()
            return
        self.info = result
        message = {"add": _t('Pacote de voz adicionado.'), "remove": _t('Pacote de voz retirado.'),
                   "undo": _t('Vozes restauradas. Animações mantidas.')}[event]
        self.record(message)
        self.render()
        self.feedback.configure(text=message, fg=GREEN)

    def record(self, message):
        lines = self.log.setdefault(self.identity(), [])
        lines.append(_ui.source(message))
        del lines[:-100]

    def collect(self):
        # O fluxo herdado trata o progresso e os resultados das animações.
        before, action = self.info, self.action
        super().collect()
        if self.info is not before and action not in ("inspect", "voices"):
            self.record(self.feedback.cget("text"))
        try:
            event = self.voice_events.get_nowait()
        except Empty:
            return
        self.finished(*event)


def _brief(values):
    label = _names(values)
    return label if len(label) < 48 else _t('{0} pacotes · {1}…').format(len(values), label[:32])


def check_interface(describe, notices):
    """Confere páginas e controles em uma raiz oculta, sem selecionar instalação nem reproduzir som."""
    import packs
    from tools.ae_addons.controller import execute
    root = tk.Tk()
    root.withdraw()
    try:
        window = Window(root, describe, notices, packs, execute)
        for page in ("voices", "history", "home"):
            window.navigate(page)
            root.update_idletasks()
        holder = tk.Frame(root)
        voice_dialog.build_panel(holder, destination="", reason=window.limitation(), packs=packs,
                                 offline=True, finish=lambda _: None)
        root.update_idletasks()
        holder.destroy()
        for show in (window.help, lambda: dialogs.show_offline(root, packs)):
            child = show()
            child.withdraw()
            child.update_idletasks()
            child.destroy()
        root.after_cancel(window.tick)
        return dict(status="ready", tk=root.tk.call("info", "patchlevel"), controls=sorted(window.controls))
    finally:
        root.destroy()


def run(describe, notices):
    import packs
    from tools.ae_addons.controller import execute
    root = tk.Tk()
    Window(root, describe, notices, packs, execute)
    root.mainloop()

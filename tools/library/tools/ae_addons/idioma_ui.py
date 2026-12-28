# SPDX-License-Identifier: GPL-3.0-only
"""Idioma da interface Tk durante esta execução. Não lê nem escreve preferências do jogador."""
import ctypes
import tkinter as tk

from .idioma_textos import GUIDE, LABELS, OFFLINE, VOICE


def _windows_english():
    try:
        # LANG_PORTUGUESE inclui pt-BR e pt-PT. LANGID guarda o idioma nos dez bits baixos.
        return (ctypes.windll.kernel32.GetUserDefaultUILanguage() & 0x3FF) != 0x16
    except (AttributeError, OSError):
        return True


_english = _windows_english()
_PT = {en: pt for pt, en in LABELS.items()}


def english():
    return _english


def set_english(value):
    global _english
    _english = bool(value)


def text(pt):
    """Só para literais e rótulos conhecidos do aplicativo, antes de interpolar os dados."""
    return LABELS.get(pt, pt) if _english else pt


def source(label):
    """A atividade da sessão guarda a referência PT de cada evento, sem traduzir nomes de arquivo."""
    return _PT.get(label, label)


def feedback(window, template, *values):
    # As duas mensagens de rodapé com campos têm de sobreviver à troca de idioma.
    window.last_message = template, values
    return text(template).format(*values)


def file_types(types):
    return [(text(label), glob) for label, glob in types]


def instructions(topics):
    return tuple(GUIDE[title] for title, _ in topics) if _english else topics


def voice_issue(voice, code):
    if not _english:
        return voice.diagnostic(code)
    for suffix, issue in voice._UNSUPPORTED.items():
        if code == issue:
            return f"The manager cannot read {suffix[1:].upper()}. Select a compatible WAV file."
    return VOICE.get(code, "Could not validate the voice selection.")


def offline_message(report):
    if _english:
        return OFFLINE.get(report["code"], OFFLINE["conversion_failed"])
    return report["message"]


def progress(label, translated):
    if _english:
        return text(label)
    if label == "Motion converted":
        return "Movimentos convertidos"
    if label == "Building the library":
        return "Montando a biblioteca"
    return translated.get(label, label)


def confirmed_cancel(exc, packs):
    """Não ocultar falha de gravação nem tratar pedido tardio como cancelamento confirmado."""
    return isinstance(exc, packs.Problem) and str(exc) in (
        "Cancelled. Your active library is unchanged.", "Operação cancelada. A biblioteca foi preservada.")


def _static_captions(parent):
    # Captura única ao construir o formulário vazio, antes de receber um destino.
    # Campos, menus de arquivo, créditos e listas do jogador não entram aqui.
    for widget in parent.winfo_children():
        if isinstance(widget, (tk.Label, tk.Button)):
            caption = source(widget.cget("text"))
            if caption in LABELS:
                yield widget, caption
        elif isinstance(widget, (tk.Frame, tk.Canvas)):
            yield from _static_captions(widget)


class Switch:
    """Atualiza a janela já existente sem reabrir a instalação ou reiniciar uma tarefa."""
    def __init__(self, window, paint, button):
        self.ui = window
        self.paint = paint
        self.title = source(window.win.title())
        self.labels = tuple(_static_captions(window.win))
        self.formats = tuple(map(source, window.format_filter["values"]))
        self.columns = [(table, key, source(table.heading(key, "text")))
                        for table in (window.list, window.table) for key in table["columns"]]
        side = window.sidebar
        row = tk.Frame(side, bg=side["bg"])
        row.pack(fill="x", padx=12, pady=(1, 10), before=window.controls["home"].master)
        for key, label, value in (("ptBR", "Português", False), ("en", "English", True)):
            item = button(row, label, lambda chosen=value: self.choose(chosen), pad=2)
            item.configure(pady=4)
            item.pack(side="left", fill="x", expand=True, padx=2)
            window.controls[key] = item
        # A escala do Tk pode superar o espaço disponível na tela.
        # Reservar espaço para os dois idiomas antes de exibir a janela.
        scale = max(1, window.win.winfo_fpixels("1i") / 96)
        width = max(211, round(200 * scale))
        side.configure(width=width)
        screen = window.win.winfo_screenwidth(), window.win.winfo_screenheight()
        # Keep controls readable inside the work area on shorter displays. Limit only
        # these widgets' fonts, without changing Tk scaling for the entire process.
        available = screen[0] - 36, screen[1] - 80
        fit = max(1, min(scale, (available[0] - 32) / 730, (available[1] - 280) / 320))
        if fit < scale - 0.01:
            def fit_font(widget):
                if isinstance(widget, (tk.Label, tk.Text, tk.Button)):
                    font = widget.tk.splitlist(widget.cget("font"))
                    if len(font) >= 2 and str(font[1]).isdigit():
                        pixels = round(int(font[1]) * fit * 96 / 72)
                        widget.configure(font=(font[0], -pixels, *font[2:]))
                for child in widget.winfo_children():
                    fit_font(child)
            fit_font(window.win)
            if available[0] < width + round(530 * fit) + 32:
                width = max(211, round(200 * fit))
                side.configure(width=width)
        min_w = min(available[0], max(840, width + round(530 * scale) + 32))
        min_h = min(available[1], max(600, round(480 * scale), round(280 + 320 * scale)))
        window.win.minsize(min_w, min_h)
        if scale > 1.05:
            for key in ("home", "import", "history", "open", "offline", "help", "voices"):
                window.controls[key].configure(pady=4)
            for frame in side.pack_slaves():
                if isinstance(frame, tk.Frame) and frame["height"] == 1:
                    frame.pack_configure(pady=6)
        self.accent()

    def accent(self):
        for key in ("ptBR", "en"):
            active = (key == "en") == _english
            self.ui.controls[key].configure(bg="#85ecd1" if active else "#28434e",
                                            fg="#1b2339" if active else "white")

    def choose(self, use_english):
        w = self.ui
        if w.busy or _english == use_english or w.win.grab_current() is not None:
            return
        # A seleção usa caminho/ID e índice, nunca o rótulo no idioma anterior.
        index = w.format_filter.current()
        selected = w.selected()
        voices = w.table.selection()
        voice = w.table.index(voices[0]) if voices else None
        offsets = (w.list.yview(), w.table.yview(), w.activity.yview())
        label = w.feedback.cget("text")
        template, values = getattr(w, "last_message", ("", ()))
        dynamic = bool(template and text(template).format(*values) == label)
        set_english(use_english)
        self.accent()
        w.win.title(text(self.title))
        for widget, key in self.labels:
            widget.configure(text=text(key))
        for table, key, title in self.columns:
            table.heading(key, text=text(title))
        w.format_filter.configure(values=tuple(map(text, self.formats)))
        w.format_filter.current(max(0, index))
        w.feedback.configure(text=text(template).format(*values) if dynamic else text(source(label)))
        w.layout()
        self.paint(w)  # Janela-base. A versão derivada de render() dispararia uma leitura do disco.
        w.refresh()
        for key, record in w.entries.items():
            if record == selected:
                w.list.selection_set(key)
                w.list.focus(key)
                break
        rows = w.table.get_children()
        if voice is not None and voice < len(rows):
            w.table.selection_set(rows[voice])
            w.table.focus(rows[voice])
        for widget, offset in zip((w.list, w.table, w.activity), offsets):
            if offset:
                widget.yview_moveto(offset[0])
        w.sync()

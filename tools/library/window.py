# SPDX-License-Identifier: GPL-3.0-only
"""A single offline window. All file and motion work runs outside the UI thread."""
import ctypes
from pathlib import Path
import queue
import threading
import tkinter as tk
from tkinter import filedialog, messagebox, ttk

from game import VERSION
from library import execute

INK = "#12293b"
TEXT = "#223f53"
ACCENT = "#00685f"
SOFT = "#eef3f5"
WHITE = "#ffffff"
FAINT = "#476276"
RED = "#982c26"
NAME = "AE Animation Manager"


def describe_summary(data):
    return ("{scenes:,} scenes   •   {clips:,} clips   •   {floor:,} floor scenes   •   "
            "Hug and kiss verified").format(**data)


class Window:
    def __init__(self, win, describe, notices):
        self.win, self.describe, self.notices = win, describe, notices
        win.title(NAME + "   /   " + VERSION)
        win.configure(bg=SOFT)
        win.protocol("WM_DELETE_WINDOW", self.close)
        self.activity = queue.SimpleQueue()
        self.busy = self.cancellable = False
        self.folder = tk.StringVar()
        self.mode = tk.StringVar(value="ZIP file")
        self.view = {}
        self.base, self.add, self.remove = None, [], set()
        self.controls = {}
        self.rows = []
        self.cancel_event = threading.Event()
        style = ttk.Style(win)
        style.theme_use("clam")
        style.configure(".", font=("Segoe UI", 10), background=SOFT, foreground=TEXT)
        style.configure("TEntry", fieldbackground=WHITE, padding=7)
        style.configure("TButton", padding=(10, 7), font=("Segoe UI Semibold", 10),
                        background=WHITE, bordercolor="#d1dce1", focuscolor=ACCENT)
        style.map("TButton", foreground=[("disabled", "#7b8c97")],
                  background=[("disabled", "#e4ebef"), ("active", "#d6efea")])
        style.configure("Main.TButton", foreground=WHITE, background=ACCENT, bordercolor=ACCENT)
        style.map("Main.TButton", foreground=[("disabled", "#607582")],
                  background=[("disabled", "#dfe8ea"), ("active", "#02524d")])
        style.configure("Treeview", rowheight=max(27, round(win.winfo_fpixels("0.30i"))),
                        background=WHITE, fieldbackground=WHITE, borderwidth=0)
        style.configure("Treeview.Heading", font=("Segoe UI Semibold", 9), background="#dce6ec", padding=4)
        style.map("Treeview", background=[("selected", "#c2ece6")], foreground=[("selected", INK)])
        style.configure("TProgressbar", troughcolor="#d7e4e6", background=ACCENT, thickness=6)

        top = tk.Frame(win, bg=INK, padx=24, pady=13)
        top.pack(fill="x")
        tk.Label(top, text="AE", font=("Segoe UI", 15, "bold"), fg=INK, bg="#81e7d5", padx=9,
                 pady=3).pack(side="left", padx=(0, 13))
        tk.Label(top, text="Animation Manager", font=("Segoe UI Semibold", 17), fg=WHITE,
                 bg=INK).pack(side="left")
        tk.Button(top, text="Help & licenses", bg=INK, fg="#b7eee6", font=("Segoe UI", 10, "underline"),
                  relief="flat", borderwidth=0, command=self.help).pack(side="right")
        main = ttk.Frame(win, padding=(24, 13, 24, 18))
        main.pack(fill="both", expand=True)
        main.columnconfigure(0, weight=1)
        main.rowconfigure(5, weight=1)
        self.heading(main, "1    Choose your LARP folder", 0)
        folder_row = ttk.Frame(main)
        folder_row.grid(row=1, column=0, sticky="ew", pady=(6, 12))
        folder_row.columnconfigure(0, weight=1)
        self.entry = ttk.Entry(folder_row, textvariable=self.folder, width=40)
        self.entry.grid(row=0, column=0, sticky="ew")
        self.button(folder_row, "browse", "Browse…", self.browse, 1)
        self.button(folder_row, "scan", "Check folder", self.inspect, 2)
        self.heading(main, "2    Choose your animation packs", 2)
        ttk.Label(main, text="Start with OStim Standalone. Use only packs you have permission to convert.",
                  foreground=FAINT).grid(row=3, column=0, sticky="w", pady=(1, 5))
        edit = ttk.Frame(main)
        edit.grid(row=4, column=0, sticky="ew", pady=(0, 7))
        self.kind = ttk.Combobox(edit, textvariable=self.mode, values=("ZIP file", "Folder"),
                                 state="readonly", width=10)
        self.kind.grid(row=0, column=0, padx=(0, 6))
        self.button(edit, "base", "Choose base…", lambda: self.pick(True), 1)
        self.button(edit, "add", "Add pack…", lambda: self.pick(False), 2)
        self.button(edit, "remove", "Remove", self.toggle, 3)
        self.button(edit, "reset", "Reset list", self.reset, 4)
        block = ttk.Frame(main)
        block.grid(row=5, column=0, sticky="nsew")
        bar = ttk.Scrollbar(block)
        self.tree = ttk.Treeview(block, columns=("role", "pack", "status"),
                                 selectmode="browse", show="headings", height=6, yscrollcommand=bar.set)
        for key, title, width in (("role", "Type", 95), ("pack", "Source", 465), ("status", "Status", 127)):
            self.tree.column(key, width=width, stretch=key == "pack", minwidth=75)
            self.tree.heading(key, text=title, anchor="w")
        self.tree.tag_configure("del", foreground=RED)
        self.tree.tag_configure("new", foreground=ACCENT)
        bar.configure(command=self.tree.yview)
        bar.pack(side="right", fill="y")
        self.tree.pack(side="left", fill="both", expand=True)
        self.heading(main, "3    Build and verify", 6, pady=(13, 4))
        self.feedback = tk.Label(main, bg=WHITE, fg=INK, anchor="w", justify="left", padx=12, pady=5,
                                 height=3, wraplength=655, font=("Segoe UI", 10))
        self.feedback.grid(row=7, column=0, sticky="ew")
        self.feedback.bind("<Configure>", lambda e: self.feedback.configure(wraplength=max(200, e.width - 30)))
        self.progress = ttk.Progressbar(main, mode="determinate")
        self.progress.grid(row=8, column=0, sticky="ew", pady=(0, 11))
        footer = ttk.Frame(main)
        footer.grid(row=9, column=0, sticky="ew")
        footer.columnconfigure(2, weight=1)
        self.button(footer, "undo", "Restore previous", self.restore, 0)
        self.button(footer, "verify", "Verify", lambda: self.start("verify"), 1)
        self.button(footer, "cancel", "Cancel", self.cancel, 3)
        self.button(footer, "apply", "Build library", self.apply, 4, "Main.TButton")
        self.folder.trace_add("write", self.changed)
        self.tree.bind("<<TreeviewSelect>>", lambda _: self.sync())
        self.changed()
        win.update_idletasks()
        min_w, min_h = win.winfo_reqwidth(), win.winfo_reqheight()
        win.minsize(min_w, min_h - 3 * int(style.lookup("Treeview", "rowheight") or 27))

        win.geometry("%dx%d" % (max(min_w, 790), min(min_h + 10, win.winfo_screenheight() - 90)))
        win.after(120, self.collect)

    def heading(self, parent, text, row, pady=0):
        ttk.Label(parent, text=text, foreground=INK, font=("Segoe UI Semibold", 11)).grid(
            row=row, column=0, sticky="w", pady=pady)

    def button(self, parent, ident, text, fn, col, style="TButton"):
        b = self.controls[ident] = ttk.Button(parent, text=text, command=fn, style=style)
        b.grid(row=0, column=col, padx=(6 if col else 0, 0))

    def notice(self, text, error=False):
        self.feedback.configure(text=text, fg=RED if error else TEXT)

    def changed(self, *_):
        self.view = {}
        self.reset()
        self.notice(f"Install AE {VERSION} first. Select the LARP installation or its bin folder. "
                    "The manager reads the VISE plugins folder from vise.ini. Close the game and launcher.")

    def browse(self):
        picked = filedialog.askdirectory(parent=self.win, mustexist=True, title="Choose your LARP folder")
        if picked:
            self.folder.set(picked)
            self.inspect()

    def inspect(self):
        if self.base or self.add or self.remove:
            if not messagebox.askyesno(NAME, "Discard the pending selection and check this folder again?",
                                      parent=self.win):
                return
        self.start("inspect")

    def reset(self):
        self.base, self.add, self.remove = None, [], set()
        self.render()

    def render(self):
        self.rows = []
        self.tree.delete(*self.tree.get_children())
        current = self.view.get("packs", [])
        items = [("Base", i["name"], "Installed", i["id"]) if pos == 0
                 else ("Add-on", i["name"], "Remove" if i["id"] in self.remove else "Installed", i["id"])
                 for pos, i in enumerate(current)]
        if self.base:
            items[:1] = [("Base", self.base.name, "Replace" if current else "Add", None)]
        items.extend(("Add-on", p.name, "Add", p) for p in self.add)
        for role, name, status, value in items:
            self.tree.insert("", "end", iid=str(len(self.rows)), values=(role, name, status),
                             tags=("del" if status == "Remove" else "new" if status != "Installed" else "",))
            self.rows.append(value)
        self.sync()

    def sync(self):
        active = bool(self.view)
        pending = self.view.get("status") == "interrupted"
        readable = active and not pending
        editing = readable and self.view.get("status") != "paired"
        select = self.tree.selection()
        selected = self.rows[int(select[0])] if select and int(select[0]) < len(self.rows) else None
        valid = bool(self.base or self.view.get("packs"))
        change = self.base or self.add or self.remove
        enabled = dict(browse=True, scan=bool(self.folder.get().strip()), base=editing,
                       add=editing and valid, remove=editing and select and int(select[0]) > 0,
                       reset=change, undo=self.view.get("restore"), verify=readable and self.view.get("status") != "empty",
                       apply=editing and valid)
        self.entry.configure(state="disabled" if self.busy else "normal")
        self.kind.configure(state="disabled" if self.busy else "readonly")
        for name, b in self.controls.items():
            ok = self.cancellable if name == "cancel" else (not self.busy and enabled.get(name))
            b.configure(state="normal" if ok else "disabled")
        self.controls["remove"].configure(text="Keep" if selected in self.remove else "Remove")
        self.controls["undo"].configure(text="Recover" if pending else "Restore previous")
        self.controls["apply"].configure(text="Build library" if change or not valid else "Rebuild")

    def pick(self, main):
        title = "Select OStim Standalone" if main else "Select an additional OStim pack"
        if self.mode.get() == "Folder":
            files = [filedialog.askdirectory(title=title, parent=self.win, mustexist=True)]
        else:
            opts = dict(parent=self.win, title=title, filetypes=(("ZIP archives", "*.zip"),))
            files = [filedialog.askopenfilename(**opts)] if main else filedialog.askopenfilenames(**opts)
        for file in files:
            if not file:
                continue
            path = Path(file)
            if main:
                self.base = path
            elif path not in self.add:
                self.add.append(path)
            self.notice("Ready when you are. Build library applies this list and keeps a backup of your current library.")
        self.render()

    def toggle(self):
        idx = int(self.tree.selection()[0])
        if idx == 0:
            return
        value = self.rows[idx]
        if isinstance(value, Path):
            self.add.remove(value)
        elif value in self.remove:
            self.remove.remove(value)
        else:
            self.remove.add(value)
        self.render()
        self.notice("List updated. Choose Build library to apply your changes, or Reset list to discard them.")

    def apply(self):
        unknown = self.view.get("status") == "unmanaged"
        if unknown and not messagebox.askyesno(NAME,
                "There is an existing library without a manager record. Back up and replace animations, "
                "data, icons, sounds, translations and pack-credits? All other files stay in place.",
                icon="warning", default="no", parent=self.win):
            return
        if messagebox.askyesno(NAME, "Convert the selected packs and apply this list?\n\n"
                "Only use authorized packs from trusted creators. This can take several minutes. "
                "Your local sources and previous library will stay in AdultEnterprise.Library. "
                "Keep the game closed until it finishes.", default="no", parent=self.win):
            self.start("apply", base=self.base, add=tuple(self.add), remove=tuple(self.remove), replace=unknown,
                       rebuild=not (self.base or self.add or self.remove), expected=self.view.get("id", ""))

    def restore(self):
        recover = self.view["status"] == "interrupted"
        if messagebox.askyesno(NAME, "Return to the library from before the last change? "
                               "After a first install this removes the active library. "
                               "Your game saves and preferences stay in place.",
                               parent=self.win, default="no"):
            self.start("recover" if recover else "restore", expected=self.view.get("id", ""))

    def start(self, action, **opts):
        root = self.folder.get().strip()
        self.progress.configure(value=0)
        self.cancel_event.clear()
        self.busy, self.cancellable = True, action == "apply"
        self.sync()
        self.notice("Checking local files…")
        self.progress.configure(mode="indeterminate")
        self.progress.start(13)

        def report(stage, i, n):
            self.activity.put(("progress", (stage, i, n)))

        def run():
            try:
                value = execute(action, root, progress=report, cancel=self.cancel_event, **opts)
                self.activity.put((action, value))
            except (Exception, SystemExit) as exc:
                self.activity.put(("error", self.describe(exc)))
        threading.Thread(target=run, daemon=False).start()

    def collect(self):
        while not self.activity.empty():
            event, data = self.activity.get()
            if event == "progress":
                label, i, n = data
                if label == "Saving previous library":
                    self.cancellable = False
                    self.sync()
                if n:
                    self.progress.stop()
                    self.progress.configure(mode="determinate", maximum=n, value=min(i, n))
                elif str(self.progress["mode"]) != "indeterminate":
                    self.progress.configure(mode="indeterminate")
                    self.progress.start(13)
                self.notice(label + ("   %s / %s" % (i, n) if n else "…"))
                continue
            self.busy = self.cancellable = False
            self.progress.stop()
            self.progress.configure(mode="determinate", maximum=1, value=int(event != "error"))
            if event == "verify":
                self.notice(describe_summary(data))
            elif event == "error":
                self.notice(data + "  Check the folder again before continuing.", True)
                if not self.view or not self.rows:
                    self.view = {}
            else:
                self.view = data
                self.reset()
                status = data["status"]
                if status == "installed":
                    text = ("Built and checked.  " + describe_summary(data["summary"]) if event == "apply"
                            else "Library found. Choose Verify to check the installed files.")
                elif status == "interrupted":
                    text = "An update stopped early. Choose Recover before making another change."
                elif status == "paired":
                    text = ("Paired installation. Verify is available. To change this library, "
                            "restore the pair with its original manager first.")
                elif status == "unmanaged":
                    text = "A library is already here. Verify it, or choose a base to make a new one with a backup."
                else:
                    text = "Choose the full base from its author, then add optional packs. ZIPs and folders both work."
                self.notice(text)
            self.sync()
        self.win.after(120, self.collect)

    def cancel(self):
        self.cancellable = False
        self.cancel_event.set()
        self.sync()
        self.notice("Finishing the current step safely…")

    def close(self):
        if not self.busy:
            self.win.destroy()
        elif self.cancellable and messagebox.askyesno(NAME, "Cancel this conversion?", parent=self.win):
            self.cancel()

    def help(self):
        dlg = tk.Toplevel(self.win)
        dlg.title("Quick start and licenses")
        text = tk.Text(dlg, wrap="word", width=84, height=27, font=("Segoe UI", 10), bg=WHITE, fg=INK,
                       padx=17, pady=17)
        bar = ttk.Scrollbar(dlg, command=text.yview)
        bar.pack(side="right", fill="y")
        text.configure(yscrollcommand=bar.set)
        text.pack(fill="both", expand=True)
        text.insert("end", f"Start with the AE {VERSION} setup or manual ZIP and VISE 0.9.10. "
                    "Select the LARP installation or its bin folder, even for a custom plugins_dir. "
                    "Get the full OStim Standalone "
                    "source ZIP and check the animation permissions in the official guide.\n\n"
                    f"https://github.com/daredevbr/adult-enterprise-release/blob/v{VERSION}/ANIMATIONS.md\n\n"
                    "Choose base sets the skeleton and required gestures. Add pack adds optional scenes. "
                    "Remove excludes one add-on on the next build. Rebuild reads the cached packs again. "
                    "Verify reads the installed library, ignoring pending edits. Restore previous returns to the "
                    "last backed-up library. Keep AdultEnterprise.Library for recovery. No downloads or game launch.\n\n"
                    + self.notices())
        text.configure(state="disabled")


def run(describe, notices):
    try:
        ctypes.windll.shcore.SetProcessDpiAwareness(1)
    except (AttributeError, OSError):
        pass
    win = tk.Tk()
    Window(win, describe, notices)
    win.mainloop()

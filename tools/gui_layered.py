"""nx2-layered's window: the game's dump, its update, the card, and one button. It runs nx2layered.py (make, install, tools) and
shows what it says. `python nx2layered.py` with nothing after it opens this."""
import json
import os
import queue
import string
import subprocess
import sys
import threading
import tkinter as tk
from tkinter import filedialog, ttk

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__))).replace('\\', '/')
sys.path.insert(0, ROOT)
sys.path.insert(0, f'{ROOT}/tools')
import nx2layered as nl  # noqa: E402
from layered import VERSION  # noqa: E402

FONT = 'Segoe UI' if os.name == 'nt' else 'Helvetica'
BG, CARD, INK, SOFT, LINE = '#F3F4F8', '#FFFFFF', '#1F2330', '#667085', '#E3E6EE'
PRIMARY, PRIMARY_DARK, PRIMARY_SOFT = '#00897B', '#00695C', '#E0F2F1'
GOOD, BAD, WARN, WARN_BG = '#2E7D32', '#C62828', '#8A5300', '#FFF4DC'
RISK, RISK_LINE, RISK_BG = '#B3261E', '#EBA9A4', '#FDF1F0'
GAMES = [('Game (NUP, NSP or XCI)', '*.nup *.nsp *.xci'), ('All files', '*.*')]
SETTINGS = os.path.expanduser('~/.nx2-layered.json')


def removable_drives():
    """The drives a card may be (Windows): (path, label), the ones that look like a console's first."""
    if os.name != 'nt':
        return []
    import ctypes
    k, out = ctypes.windll.kernel32, []
    for letter in string.ascii_uppercase:
        root = f'{letter}:\\'
        if k.GetDriveTypeW(root) != 2:
            continue
        name, fs = ctypes.create_unicode_buffer(64), ctypes.create_unicode_buffer(64)
        if not k.GetVolumeInformationW(root, name, 64, None, None, None, fs, 64):
            continue
        looks = os.path.isdir(f'{root}switch')
        out.append((looks, f'{letter}:', f'{letter}:  {name.value or "no name"}  ·  {fs.value}' + ('' if fs.value == 'exFAT' else '  ·  not exFAT')))
    return [(p, label) for _, p, label in sorted(out, key=lambda x: not x[0])]


class App:
    def __init__(self, root):
        self.root, self.q, self.proc = root, queue.Queue(), None
        root.title('nx2-layered')
        root.configure(bg=BG)
        root.minsize(760, 640)
        saved = {}
        try:
            saved = json.load(open(SETTINGS, encoding='utf-8'))
        except (OSError, ValueError):
            pass
        st = ttk.Style()
        st.theme_use('clam')
        st.configure('.', font=(FONT, 10), background=CARD, foreground=INK)
        st.configure('Primary.TButton', background=PRIMARY, foreground='white', font=(FONT, 11, 'bold'), padding=(22, 10), borderwidth=0)
        st.map('Primary.TButton', background=[('disabled', '#B0BEC5'), ('active', PRIMARY_DARK)])
        st.configure('Soft.TButton', background=PRIMARY_SOFT, foreground=PRIMARY_DARK, padding=(14, 7), borderwidth=0)
        st.map('Soft.TButton', background=[('active', '#B2DFDB')])
        st.configure('TRadiobutton', background=CARD)
        st.configure('TCheckbutton', background=CARD)

        head = tk.Frame(root, bg=PRIMARY)
        head.pack(fill='x')
        tk.Label(head, text='nx2-layered', bg=PRIMARY, fg='white', font=(FONT, 16, 'bold')).pack(side='left', padx=(20, 10), pady=12)
        tk.Label(head, text='a game run in place of an installed title (kaiHEN LayeredFS)', bg=PRIMARY, fg='#B2DFDB',
                 font=(FONT, 9)).pack(side='left')
        tk.Label(head, text=VERSION, bg=PRIMARY, fg='#B2DFDB', font=(FONT, 9)).pack(side='right', padx=20)
        body = tk.Frame(root, bg=BG, padx=18, pady=12)
        body.pack(fill='both', expand=True)

        gaps = nl.missing()
        need = [g for g in gaps if 'optional' not in g[1]]
        if need:
            self.notice(body, WARN, WARN_BG, '#F0D9A8', '⚠  Missing: ' + ', '.join(g[0] for g in need),
                        'python nx2layered.py setup says how to install each.')
        self.notice(body, RISK, RISK_BG, RISK_LINE, '⚠  Experimental: it moves your installed games\' saves around.',
                    'Back up your saves first. Use your own dumps only. Read the README.')

        c = self.card(body, 1, 'The game', 'a Switch 2 game\'s NUP or folder, or a Switch game\'s NSP or XCI')
        self.game = tk.StringVar(value=saved.get('game', ''))
        self.update = tk.StringVar(value=saved.get('update', ''))
        self.name = tk.StringVar()
        self.row_file(c, 'Dump', self.game, lambda: self.pick(self.game, folder_too=True))
        # (a game card with more than one game: which of them; the list is filled when such a dump is chosen)
        self.which = tk.StringVar()
        self.which_row = tk.Frame(c, bg=CARD)
        tk.Label(self.which_row, text='Which game', bg=CARD, fg=INK, width=18, anchor='w').pack(side='left')
        self.which_box = ttk.Combobox(self.which_row, textvariable=self.which, width=52, state='readonly')
        self.which_box.pack(side='left')
        tk.Label(self.which_row, text='this dump has more than one', bg=CARD, fg=SOFT, font=(FONT, 9)).pack(side='left', padx=8)
        self.game.trace_add('write', lambda *_: self.root.after(300, self.list_games))
        self.listed_for = None
        self.row_file(c, 'Update (optional)', self.update, lambda: self.pick(self.update))
        row = tk.Frame(c, bg=CARD)
        row.pack(fill='x', pady=3)
        tk.Label(row, text='Short name (optional)', bg=CARD, fg=INK, width=18, anchor='w').pack(side='left')
        ttk.Entry(row, textvariable=self.name, width=26).pack(side='left')
        tk.Label(row, text='its folder on the card: /nx2/<name>/', bg=CARD, fg=SOFT, font=(FONT, 9)).pack(side='left', padx=8)
        self.keys = tk.StringVar(value=saved.get('keys', nl.default_keys() or ''))
        self.row_file(c, 'Keys (NSP or XCI)', self.keys, lambda: self.pick(self.keys, types=[('prod.keys', '*.keys'), ('All files', '*.*')]))

        c = self.card(body, 2, 'The card', 'exFAT; kaiHEN 20261128.1 or later on the console')
        self.how = tk.StringVar(value=saved.get('how', 'ftp'))
        self.drive = tk.StringVar()
        self.ftp = tk.StringVar(value=saved.get('ftp', ''))
        row = tk.Frame(c, bg=CARD)
        row.pack(fill='x', pady=3)
        ttk.Radiobutton(row, text='Over FTP', variable=self.how, value='ftp').pack(side='left')
        ttk.Entry(row, textvariable=self.ftp, width=22).pack(side='left', padx=(8, 0))
        tk.Label(row, text='the console\'s address and port', bg=CARD, fg=SOFT, font=(FONT, 9)).pack(side='left', padx=8)
        row = tk.Frame(c, bg=CARD)
        row.pack(fill='x', pady=3)
        ttk.Radiobutton(row, text='The card in this PC', variable=self.how, value='sd').pack(side='left')
        drives = removable_drives()
        self.drive_names = {label: p for p, label in drives}
        combo = ttk.Combobox(row, textvariable=self.drive, values=list(self.drive_names) or ['(no removable drive)'], width=42, state='readonly')
        combo.pack(side='left', padx=(8, 0))
        if drives:
            self.drive.set(drives[0][1])
        row = tk.Frame(c, bg=CARD)
        row.pack(fill='x', pady=3)
        ttk.Radiobutton(row, text='Only build it (out/)', variable=self.how, value='none').pack(side='left')

        bar = tk.Frame(body, bg=BG)
        bar.pack(fill='x', pady=(10, 6))
        self.go = ttk.Button(bar, text='Make and install', style='Primary.TButton', command=self.make)
        self.go.pack(side='left')
        self.remake_btn = ttk.Button(bar, text='Programs only, made again', style='Soft.TButton', command=self.remake)
        self.remake_btn.pack(side='left', padx=(10, 0))
        self.tools_btn = ttk.Button(bar, text='Only Donor options and Put back', style='Soft.TButton', command=self.tools)
        self.tools_btn.pack(side='left', padx=10)
        self.status = tk.Label(bar, text='', bg=BG, fg=SOFT, font=(FONT, 10))
        self.status.pack(side='left', padx=6)

        out = tk.Frame(body, bg=LINE, padx=1, pady=1)
        out.pack(fill='both', expand=True)
        self.log = tk.Text(out, height=12, bg='#1E222B', fg='#E6E9EF', insertbackground='white', font=('Consolas', 9), relief='flat',
                           wrap='word', padx=10, pady=8)
        self.log.pack(fill='both', expand=True)
        self.log.tag_configure('bad', foreground='#FF8A80')
        self.log.tag_configure('good', foreground='#A5D6A7')
        self.say('Choose the game and the card, then Make and install. The console: homebrew menu, folder "nx2-layered".\n')
        self.root.after(100, self.drain)

    # ------------------------------------------------------------------ pieces
    def notice(self, parent, ink, bg, line, title, text):
        box = tk.Frame(parent, bg=line, padx=1, pady=1)
        box.pack(fill='x', pady=(0, 8))
        inner = tk.Frame(box, bg=bg, padx=14, pady=7)
        inner.pack(fill='x')
        tk.Label(inner, text=title, bg=bg, fg=ink, font=(FONT, 10, 'bold')).pack(anchor='w')
        tk.Label(inner, text=text, bg=bg, fg=INK, font=(FONT, 9)).pack(anchor='w', padx=(22, 0))

    def card(self, parent, number, title, hint):
        outer = tk.Frame(parent, bg=LINE, padx=1, pady=1)
        outer.pack(fill='x', pady=(0, 10))
        inner = tk.Frame(outer, bg=CARD, padx=16, pady=10)
        inner.pack(fill='x')
        head = tk.Frame(inner, bg=CARD)
        head.pack(fill='x', pady=(0, 6))
        tk.Label(head, text=str(number), bg=PRIMARY, fg='white', font=(FONT, 9, 'bold'), width=2).pack(side='left', padx=(0, 8))
        tk.Label(head, text=title, bg=CARD, fg=INK, font=(FONT, 11, 'bold')).pack(side='left')
        tk.Label(head, text=hint, bg=CARD, fg=SOFT, font=(FONT, 9)).pack(side='left', padx=10)
        return inner

    def row_file(self, parent, label, var, browse):
        row = tk.Frame(parent, bg=CARD)
        row.pack(fill='x', pady=3)
        if not hasattr(self, 'which_anchor'):
            self.which_anchor = row  # (the first one, the dump's: the list of a card's games goes under it)
        tk.Label(row, text=label, bg=CARD, fg=INK, width=18, anchor='w').pack(side='left')
        ttk.Entry(row, textvariable=var).pack(side='left', fill='x', expand=True)
        ttk.Button(row, text='Browse…', style='Soft.TButton', command=browse).pack(side='left', padx=(8, 0))

    def pick(self, var, folder_too=False, types=GAMES):
        p = filedialog.askopenfilename(filetypes=types)
        if not p and folder_too:
            p = filedialog.askdirectory(title='Or the game\'s unpacked folder')
        if p:
            var.set(p)

    def list_games(self):
        """The games of the chosen dump, when it is an NSP or XCI with more than one (read in the background)."""
        game = self.game.get().strip()
        if game == self.listed_for:
            return
        self.listed_for = game
        self.which_row.pack_forget()
        self.which.set('')
        if not (os.path.isfile(game) and game.lower().endswith(('.nsp', '.xci'))):
            return
        keys = self.keys.get().strip()

        def work():
            r = subprocess.run([sys.executable, f'{ROOT}/tools/nsp.py', game] + (['--keys', keys] if keys else []), capture_output=True,
                               text=True, encoding='utf-8', errors='replace', creationflags=getattr(subprocess, 'CREATE_NO_WINDOW', 0))
            found = []
            for line in r.stdout.splitlines():
                parts = line.split(None, 1)
                if len(parts) == 2 and len(parts[0]) == 16 and all(ch in '0123456789abcdef' for ch in parts[0]) and not parts[1].startswith(('Program', 'Meta')):
                    found.append(f'{parts[0]}  {parts[1].rsplit("(", 1)[0].strip()}')
            self.q.put(('games', game, found))
        threading.Thread(target=work, daemon=True).start()

    def say(self, text, tag=None):
        self.log.insert('end', text, tag)
        self.log.see('end')

    # ------------------------------------------------------------------ running
    def target(self):
        if self.how.get() == 'ftp':
            return ['--ftp', self.ftp.get().strip()] if self.ftp.get().strip() else None
        if self.how.get() == 'sd':
            d = self.drive_names.get(self.drive.get())
            return ['--sd', d] if d else None
        return []

    def keep(self):
        try:
            json.dump({'game': self.game.get(), 'update': self.update.get(), 'keys': self.keys.get(), 'how': self.how.get(),
                       'ftp': self.ftp.get()}, open(SETTINGS, 'w', encoding='utf-8'))
        except OSError:
            pass

    def make(self):
        game, where = self.game.get().strip(), self.target()
        if not game or not os.path.exists(game):
            return self.say('Choose the game\'s dump first.\n', 'bad')
        if where is None:
            return self.say('Choose the card: an FTP address, or a drive.\n', 'bad')
        cmd = ['make', game] + where
        if self.update.get().strip():
            cmd += ['--update', self.update.get().strip()]
        if self.name.get().strip():
            cmd += ['--name', self.name.get().strip()]
        if game.lower().endswith(('.nsp', '.xci')) and self.keys.get().strip():
            cmd += ['--keys', self.keys.get().strip()]
        if self.which.get().strip():
            cmd += ['--program', self.which.get().split()[0]]
        self.keep()
        self.start(cmd)

    def remake(self):
        """Every game's program made again from build/ (no dump), and only the programs put on the card."""
        where = self.target()
        if where is None:
            return self.say('Choose the card: an FTP address, or a drive.\n', 'bad')
        self.start(['remake'] + where)

    def tools(self):
        where = self.target()
        if where is None:
            return self.say('Choose the card: an FTP address, or a drive.\n', 'bad')
        self.start(['tools'] + where)

    def start(self, args):
        if self.proc:
            return
        self.go.state(['disabled'])
        self.tools_btn.state(['disabled'])
        self.remake_btn.state(['disabled'])
        self.status.configure(text='working…', fg=SOFT)
        self.say(f'\n> nx2layered.py {" ".join(args)}\n')
        env = dict(os.environ, PYTHONUNBUFFERED='1')
        self.proc = subprocess.Popen([sys.executable, '-u', f'{ROOT}/nx2layered.py'] + args, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                                     text=True, encoding='utf-8', errors='replace', env=env, cwd=ROOT,
                                     creationflags=getattr(subprocess, 'CREATE_NO_WINDOW', 0))

        def read(p):
            for line in p.stdout:
                self.q.put(line)
            self.q.put(('end', p.wait()))
        threading.Thread(target=read, args=(self.proc,), daemon=True).start()

    def drain(self):
        try:
            while True:
                item = self.q.get_nowait()
                if isinstance(item, tuple) and item[0] == 'games':
                    if item[1] == self.game.get().strip() and len(item[2]) > 1:
                        self.which_box.configure(values=item[2])
                        self.which.set(item[2][0])
                        self.which_row.pack(fill='x', pady=3, after=self.which_anchor)
                        self.say(f'This dump has {len(item[2])} games: choose which in "Which game".\n')
                    continue
                if isinstance(item, tuple):
                    ok = item[1] == 0
                    self.proc = None
                    self.go.state(['!disabled'])
                    self.tools_btn.state(['!disabled'])
                    self.remake_btn.state(['!disabled'])
                    self.status.configure(text='done' if ok else 'it stopped: see the lines above', fg=GOOD if ok else BAD)
                    self.say('done\n' if ok else 'stopped\n', 'good' if ok else 'bad')
                else:
                    self.say(item, 'bad' if item.startswith(('FAILED', 'MISSING', 'Traceback')) else None)
        except queue.Empty:
            pass
        self.root.after(100, self.drain)


def main():
    root = tk.Tk()
    App(root)
    root.mainloop()


if __name__ == '__main__':
    main()

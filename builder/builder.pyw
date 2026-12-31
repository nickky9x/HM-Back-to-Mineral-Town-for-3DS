#!/usr/bin/env python3
"""The builder of Back to Mineral Town: choose your own disc image of Harvest Moon: Back to Nature (USA), it is
checked, and the game for the New Nintendo 3DS is built from it. A window over  build.py --3ds.

As HM-Back-to-Mineral-Town-Builder.exe (builder/build_builder.py) it carries the scripts, the sources and a Python
to run them, and nothing of the game. From a checkout:  python builder/builder.pyw

  --version            its version
  --selftest           checks what it carries, without a window
  --check DISC         checks a disc image, without a window
"""
import os, sys

FROZEN = getattr(sys, 'frozen', False)
if FROZEN and sys.argv[1:2] and sys.argv[1].endswith('.py'):
    # "Builder.exe script.py ...": the build scripts run with the Python this exe carries
    import runpy, traceback
    for s in (sys.stdout, sys.stderr):
        if s:
            s.reconfigure(encoding='utf-8', errors='replace', line_buffering=True)
    sys.argv = sys.argv[1:]
    sys.path.insert(0, os.path.dirname(os.path.abspath(sys.argv[0])))
    try:
        runpy.run_path(sys.argv[0], run_name='__main__')
    except SystemExit:
        raise
    except BaseException:
        traceback.print_exc()
        sys.exit(1)
    sys.exit()

import filecmp, glob, hashlib, json, queue, re, shutil, socket, string, struct, subprocess, threading, time, urllib.request, webbrowser

HERE = os.path.dirname(os.path.abspath(__file__))
WINDOWS = os.name == 'nt'
if FROZEN:
    SRC = os.path.join(sys._MEIPASS, 'src')
    # a folder without spaces or accents, whatever the user is called: devkitPro's make can't have them
    WORK = os.path.join(os.environ.get('PUBLIC', r'C:\Users\Public') if WINDOWS else os.path.expanduser('~'), 'HM-Back-to-Mineral-Town')
else:
    SRC = WORK = os.path.dirname(HERE)
with open(os.path.join(SRC, 'builder', 'VERSION'), encoding='ascii') as _f:
    VERSION = _f.read().strip()
DEVKITPRO = r'C:\devkitPro' if WINDOWS else os.environ.get('DEVKITPRO', '/opt/devkitpro')
DEVKITPRO_PAGE = 'https://github.com/devkitPro/installer/releases/latest'
PROJECT = 'https://github.com/nickky9x/HM-Back-to-Mineral-Town-for-3DS'
WHOLE_SHA1 = 'cb26381fa1336bdd15f07469e59f1143ccf37b03'         # a known good .bin; others may do: the game's files decide


SETTINGS = os.path.join(WORK, 'builder.json')                   # the disc and where the game goes, for the next time
RELEASE = 'https://api.github.com/repos/nickky9x/HM-Back-to-Mineral-Town-for-3DS/releases/latest'
EXE = 'HM-Back-to-Mineral-Town-Builder.exe'
PORT = 17496                                                    # 3ds/updater.c


class Wrong(Exception):
    """what to tell the player"""


def scripts():
    """build.py and tools/iso.py, for the checksums and the disc's files: one place says which game it is"""
    for p in (os.path.join(SRC, 'tools'), SRC):
        if p not in sys.path:
            sys.path.insert(0, p)
    import build, iso
    return build, iso


def check_disc(path, step=lambda part: None):
    """the .bin of a disc image, checked: Wrong, or (the .bin's path, what to say)"""
    build, iso = scripts()
    if not os.path.isfile(path):
        raise Wrong('This file is not there any more.')
    try:
        bin_path = iso.resolve_bin(path)
    except SystemExit as e:
        raise Wrong(str(e))
    if not os.path.isfile(bin_path):
        raise Wrong('The .cue asks for "%s", which is not beside it.' % os.path.basename(bin_path))
    size = os.path.getsize(bin_path)
    with open(bin_path, 'rb') as f:
        raw = f.read(12) == b'\0' + b'\xff' * 10 + b'\0'
    if not raw or size % 2352:
        if size % 2048 == 0 and size and not raw:
            raise Wrong('This is a 2048-byte .iso: it has lost the music and the videos. Dump your disc as .bin + .cue.')
        raise Wrong('This is not a PlayStation disc image (raw .bin, or its .cue).')
    try:
        disc = iso.Disc(bin_path)
        for i, (name, want) in enumerate(build.GAME_FILES.items()):
            step(i / 4)
            e = iso.find_file(disc, name)
            if not e:
                raise Wrong('This is another game: %s is not on it. It must be Harvest Moon: Back to Nature (USA), SLUS-01115.' % name)
            if hashlib.sha256(disc.read_extent(e['lba'], e['size'])).hexdigest() != want:
                raise Wrong('Checksum mismatch in %s: another version of the game, a patched disc or a bad dump. '
                            'Only the original USA release (SLUS-01115) works.' % name)
    except (IndexError, ValueError, OSError) as e:
        raise Wrong('The image could not be read: %s' % e)
    step(.75)
    h = hashlib.sha1()
    with open(bin_path, 'rb') as f:
        for block in iter(lambda: f.read(1 << 20), b''):
            h.update(block)
    step(1)
    return bin_path, 'Checksum OK: Harvest Moon: Back to Nature (USA), SLUS-01115%s' % (
        '' if h.hexdigest() == WHOLE_SHA1 else '  (the image differs from the known dump, the game\'s files are right)')


def missing_tools():
    """what of devkitPro is not there"""
    need = {'devkitARM': 'devkitARM', 'libctru': 'libctru', 'citro3d': os.path.join('libctru', 'include', 'citro3d.h'),
            '3DS tools': os.path.join('tools', 'bin', 'picasso' + ('.exe' if WINDOWS else ''))}
    if WINDOWS:
        need['msys2'] = os.path.join('msys2', 'usr', 'bin', 'bash.exe')
    return [n for n, p in need.items() if not os.path.exists(os.path.join(DEVKITPRO, p))]


def put_sources():
    """what the exe carries to WORK, only what changed: a second build is quick"""
    if SRC == WORK:
        return
    here = set()
    for d, _, names in os.walk(SRC):
        for n in names:
            a = os.path.join(d, n)
            rel = os.path.relpath(a, SRC)
            b = os.path.join(WORK, rel)
            here.add(os.path.normcase(rel))
            if os.path.exists(b) and filecmp.cmp(a, b, shallow=False):
                continue
            os.makedirs(os.path.dirname(b), exist_ok=True)
            shutil.copyfile(a, b)
    for top in ('runtime', '3ds'):                  # a source an older version had would be compiled too
        for d, _, names in os.walk(os.path.join(WORK, top)):
            for n in names:
                rel = os.path.relpath(os.path.join(d, n), WORK)
                if n.endswith('.c') and os.path.normcase(rel) not in here:
                    os.remove(os.path.join(WORK, rel))


def number(v):
    """1.10 is after 1.9"""
    return [int(x) for x in re.findall(r'\d+', v)]


def newest():
    """(version, the exe's address, its SHA-256) of the last release, if it is newer than this one"""
    q = urllib.request.Request(RELEASE, headers={'User-Agent': 'BtMT-Builder', 'Accept': 'application/vnd.github+json'})
    with urllib.request.urlopen(q, timeout=10) as r:
        x = json.load(r)
    v = x['tag_name'].lstrip('v')
    if number(v) <= number(VERSION):
        return None
    for a in x['assets']:
        if a['name'] == EXE and a['browser_download_url'].startswith(PROJECT + '/releases/download/'):
            return v, a['browser_download_url'], (a.get('digest') or '').replace('sha256:', '')
    return None


def update_self(url, sha, step):
    """the new Builder in the place of this one (Windows lets a running .exe be renamed), started"""
    here, new, old = sys.executable, sys.executable + '.new', sys.executable + '.old'
    h, got = hashlib.sha256(), 0
    with urllib.request.urlopen(urllib.request.Request(url, headers={'User-Agent': 'BtMT-Builder'}), timeout=30) as r, open(new, 'wb') as f:
        size = int(r.headers.get('Content-Length') or 0)
        for b in iter(lambda: r.read(1 << 16), b''):
            f.write(b)
            h.update(b)
            got += len(b)
            step(got / size if size else 0)
    if len(sha) != 64 or h.hexdigest() != sha:
        os.remove(new)
        raise Wrong('The new Builder did not arrive whole. Try again, or download it from the page.')
    if os.path.exists(old):
        os.remove(old)
    os.rename(here, old)
    try:
        os.rename(new, here)
    except OSError:
        os.rename(old, here)
        raise
    subprocess.Popen([here], env=dict(os.environ, PYINSTALLER_RESET_ENVIRONMENT='1'))


def addresses():
    """this computer's, one a network: a broadcast goes out of each"""
    try:
        found = [a for a in socket.gethostbyname_ex(socket.gethostname())[2] if not a.startswith('127.')]
    except OSError:
        found = []
    return found + ['']


def find_console(seconds, to='255.255.255.255', port=PORT):
    """(address, 'cia' or '3dsx', its version) of the console that waits on its Update page, or None"""
    out = []
    for a in addresses():
        s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        s.setsockopt(socket.SOL_SOCKET, socket.SO_BROADCAST, 1)
        s.settimeout(.15)
        try:
            s.bind((a, 0))
            out.append(s)
        except OSError:
            s.close()
    end = time.time() + seconds
    try:
        while time.time() < end:
            for s in out:
                try:
                    s.sendto(b'BTMT?', (to, port))
                    said, who = s.recvfrom(64)
                except OSError:                     # (nobody, or no way out there)
                    continue
                m = re.fullmatch(rb'BTMT1 (cia|3dsx) ([\w.]+)', said)
                if m:
                    return who[0], m.group(1).decode(), m.group(2).decode()
            time.sleep(.2)
    finally:
        for s in out:
            s.close()
    return None


def send_console(address, kind, code, path, step=lambda part: None, port=PORT):
    """the built game to the console: see 3ds/updater.c"""
    with open(path, 'rb') as f:
        data = f.read()
    head = b'BTMTUPD1' + code.encode().ljust(8, b'\0') + kind.encode().ljust(8, b'\0') + struct.pack('<II', len(data), 0) + hashlib.sha256(data).digest()
    say = {b'N': 'The console did not take it: is the code right?', b'S': 'The file did not arrive whole. Try again.',
           b'W': 'The console could not write it to its SD card. Is there room?',
           b'I': 'It is on the card, but the console could not install it: open FBI and install /cias/hmbtn.cia.',
           b'': 'The console closed the connection. Open its Update page again.'}
    try:
        with socket.create_connection((address, port), timeout=15) as s:
            s.sendall(head)
            a = s.recv(1)
            if a != b'Y':
                raise Wrong(say.get(a, 'The console answered something odd.'))
            for i in range(0, len(data), 1 << 15):
                s.sendall(data[i:i + (1 << 15)])
                step(min(1, (i + (1 << 15)) / len(data)))
            s.settimeout(180)                       # (it installs it before it answers)
            a = s.recv(1)
            if a != b'D':
                raise Wrong(say.get(a, 'The console answered something odd.'))
    except OSError as e:
        raise Wrong('The connection to the console broke (%s). Try again.' % e)


def azahar():
    """the emulator's SD card, if it is on this computer"""
    for d in ([os.path.join(os.environ.get('APPDATA', ''), 'Azahar', 'sdmc')] if WINDOWS else
              [os.path.expanduser('~/.local/share/azahar-emu/sdmc')]):
        if os.path.isdir(d):
            return d
    return None


def sd_card():
    """a drive that looks like a 3DS's card"""
    if WINDOWS:
        for c in string.ascii_uppercase[3:]:
            if os.path.isdir('%s:\\Nintendo 3DS' % c):
                return c + ':\\'
    return None


class Builder:
    def __init__(self, tk, ttk, filedialog, messagebox):
        self.tk, self.filedialog, self.messagebox = tk, filedialog, messagebox
        self.q, self.disc, self.running, self.out = queue.Queue(), None, None, None
        w = self.w = tk.Tk()
        w.title('Harvest Moon: Back to Mineral Town - Builder ' + VERSION)
        w.minsize(660, 560)
        try:
            w.iconbitmap(os.path.join(SRC, 'dist-template', 'launcher-assets', 'icon.ico'))
        except tk.TclError:
            pass
        f = ttk.Frame(w, padding=14)
        f.pack(fill='both', expand=True)
        f.columnconfigure(0, weight=1)
        self.new = None
        ttk.Label(f, text='Harvest Moon: Back to Mineral Town', font=('', 16, 'bold')).grid(sticky='w', columnspan=2)
        ttk.Label(f, text='For the New Nintendo 3DS. Built on this computer, from your own disc.').grid(sticky='w', columnspan=2, pady=(0, 10))

        ttk.Label(f, text='1. Your disc image: Harvest Moon: Back to Nature (USA), .cue, .bin or .iso', font=('', 10, 'bold')).grid(sticky='w', columnspan=2)
        self.path = tk.StringVar()
        ttk.Entry(f, textvariable=self.path, state='readonly').grid(row=3, column=0, sticky='ew', pady=3)
        self.browse = ttk.Button(f, text='Choose...', command=self.choose)
        self.browse.grid(row=3, column=1, padx=(6, 0))
        self.state = tk.Label(f, text='No disc chosen yet.', anchor='w', justify='left', wraplength=620, fg='#666666')
        self.state.grid(sticky='ew', columnspan=2, pady=(0, 10))

        ttk.Label(f, text='2. Where the game goes', font=('', 10, 'bold')).grid(sticky='w', columnspan=2)
        self.where = tk.StringVar(value='folder')
        ttk.Radiobutton(f, text='Send it to the console over Wi-Fi (it must have version 1.1 or later)', variable=self.where, value='wifi').grid(sticky='w', columnspan=2)
        ttk.Radiobutton(f, text='Only build it, and open the folder', variable=self.where, value='folder').grid(sticky='w', columnspan=2)
        ttk.Radiobutton(f, text='Also copy it, with the disc, to this SD card (or Azahar\'s sdmc folder):', variable=self.where, value='sd').grid(sticky='w', columnspan=2)
        found = sd_card() or azahar()
        self.sd = tk.StringVar(value=found or '')
        ttk.Entry(f, textvariable=self.sd).grid(row=9, column=0, sticky='ew', padx=(20, 0))
        self.browse_sd = ttk.Button(f, text='Choose...', command=self.choose_sd)
        self.browse_sd.grid(row=9, column=1, padx=(6, 0))
        self.cia = tk.BooleanVar()
        ttk.Checkbutton(f, text='Also make hmbtn.cia, for an icon on the HOME Menu (downloads two small tools)', variable=self.cia).grid(sticky='w', columnspan=2, pady=(2, 10))

        self.news = tk.Frame(f)
        self.news.grid(sticky='ew', columnspan=2)
        self.news_text = tk.Label(self.news, anchor='w', fg='#1c5c9c')
        self.news_text.pack(side='left', fill='x', expand=True)
        self.news_go = ttk.Button(self.news, text='Update the Builder', command=self.update_builder)
        self.news_go.pack(side='right')
        self.tools = tk.Frame(f)
        self.tools.grid(sticky='ew', columnspan=2)
        tk.Label(self.tools, text='devkitPro, the free 3DS compiler, is needed once: tick "3DS Development" in its installer and keep C:\\devkitPro.',
                 anchor='w', justify='left', wraplength=460, fg='#a04000').pack(side='left', fill='x', expand=True)
        ttk.Button(self.tools, text='Check again', command=self.refresh).pack(side='right')
        ttk.Button(self.tools, text='Get devkitPro', command=lambda: webbrowser.open(DEVKITPRO_PAGE)).pack(side='right', padx=4)

        self.go = ttk.Button(f, text='Build', command=self.build)
        self.go.grid(sticky='ew', columnspan=2, pady=(6, 4), ipady=6)
        self.bar = ttk.Progressbar(f, maximum=1000)
        self.bar.grid(sticky='ew', columnspan=2)
        self.now = ttk.Label(f, text='')
        self.now.grid(sticky='w', columnspan=2)
        self.log = tk.Text(f, height=10, state='disabled', wrap='word', font=('Consolas' if WINDOWS else 'monospace', 9))
        self.log.grid(sticky='nsew', columnspan=2, pady=(4, 0))
        f.rowconfigure(self.log.grid_info()['row'], weight=1)
        w.protocol('WM_DELETE_WINDOW', self.close)
        self.news.grid_remove()                     # (now that each has its row)
        self.refresh()
        w.after(60, self.poll)
        try:                                        # as it was the last time
            with open(SETTINGS, encoding='utf-8') as s:
                old = json.load(s)
            if old.get('where') in ('folder', 'sd', 'wifi'):
                self.where.set(old['where'])
            self.sd.set(old.get('sd') or self.sd.get())
            self.cia.set(bool(old.get('cia')))
            if os.path.isfile(old.get('disc', '')):
                self.check(old['disc'])
        except (OSError, ValueError, AttributeError, TypeError):
            pass
        threading.Thread(target=self.ask_newest, daemon=True).start()

    def ask_newest(self):
        try:
            if FROZEN and os.path.exists(sys.executable + '.old'):
                os.remove(sys.executable + '.old')
        except OSError:
            pass
        try:
            found = newest()
            if found:
                self.q.put(('new', found))
        except Exception:                           # no network: not worth a word
            pass

    def update_builder(self):
        if not (FROZEN and WINDOWS):
            webbrowser.open(PROJECT + '/releases/latest')
            return
        self.running = 'update'
        self.refresh()

        def work():
            try:
                self.q.put(('now', 'Downloading the new Builder...'))
                update_self(self.new[1], self.new[2], lambda x: self.q.put(('bar', x)))
                self.q.put(('quit', None))
            except Exception as e:
                self.q.put(('failed', str(e)))
        threading.Thread(target=work, daemon=True).start()

    def remember(self):
        try:
            os.makedirs(WORK, exist_ok=True)
            with open(SETTINGS, 'w', encoding='utf-8') as s:
                json.dump({'disc': self.path.get(), 'where': self.where.get(), 'sd': self.sd.get(), 'cia': self.cia.get()}, s)
        except OSError:
            pass

    def refresh(self):
        gone = missing_tools()
        if gone:
            self.tools.grid()
        else:
            self.tools.grid_remove()
        self.go['state'] = 'normal' if self.disc and not gone and not self.running else 'disabled'
        for b in (self.browse, self.browse_sd, self.news_go):
            b['state'] = 'disabled' if self.running else 'normal'

    def say(self, text, colour):
        self.state.config(text=text, fg=colour)

    def write(self, line):
        self.log.config(state='normal')
        self.log.insert('end', line + '\n')
        self.log.config(state='disabled')
        self.log.see('end')

    def choose(self):
        p = self.filedialog.askopenfilename(title='Your disc image', filetypes=[('Disc image', '*.cue *.bin *.iso *.img'), ('All files', '*')])
        if p:
            self.check(p)

    def check(self, p):
        self.path.set(os.path.normpath(p))
        self.disc, self.running = None, 'check'
        self.say('Checking the disc...', '#666666')
        self.refresh()

        def work():
            try:
                self.q.put(('disc', check_disc(p, lambda x: self.q.put(('bar', x)))))
            except Wrong as e:
                self.q.put(('bad', str(e)))
            except Exception as e:
                self.q.put(('bad', 'The disc could not be checked: %s' % e))
        threading.Thread(target=work, daemon=True).start()

    def choose_sd(self):
        p = self.filedialog.askdirectory(title='The SD card, or the emulator\'s sdmc folder')
        if p:
            self.sd.set(os.path.normpath(p))
            self.where.set('sd')

    def build(self):
        sd = self.sd.get().strip() if self.where.get() == 'sd' else None
        if self.where.get() == 'sd' and not (sd and os.path.isdir(sd)):
            self.messagebox.showerror('Builder', 'Choose the SD card first.')
            return
        wifi = self.where.get() == 'wifi'
        self.remember()
        cmd = [os.path.join(WORK, 'build.py'), '--3ds', '--disc', self.disc] + (['--cia'] if self.cia.get() or wifi else [])
        self.running, self.out = 'build', sd and os.path.join(sd, '3ds', 'hmbtn')
        self.log.config(state='normal')
        self.log.delete('1.0', 'end')
        self.log.config(state='disabled')
        self.refresh()
        threading.Thread(target=self.work, args=(cmd, sd, wifi), daemon=True).start()

    def work(self, cmd, sd, wifi=False):
        try:
            self.q.put(('now', 'Preparing...'))
            put_sources()
            total = sum(len(glob.glob(os.path.join(SRC, p))) for p in (os.path.join('runtime', '*.c'), os.path.join('3ds', '*.c'))) + 150
            env = dict(os.environ, PYTHONIOENCODING='utf-8', PYTHONUNBUFFERED='1')
            self.p = subprocess.Popen([sys.executable] + cmd, cwd=WORK, env=env, stdin=subprocess.DEVNULL, stdout=subprocess.PIPE,
                                      stderr=subprocess.STDOUT, text=True, encoding='utf-8', errors='replace',
                                      creationflags=getattr(subprocess, 'CREATE_NO_WINDOW', 0))
            done = 0
            for line in self.p.stdout:
                line = line.rstrip()
                self.q.put(('log', line))
                if re.fullmatch(r'\w+\.c', line):   # one compiled (3ds/Makefile)
                    total = max(total, done + 10) if generated_count() is None else generated_count() + total_sources()
                    done += 1
                    self.q.put(('now', 'Compiling: %d of about %d' % (min(done, total), total)))
                    self.q.put(('bar', .05 + .9 * min(done / total, 1)))
                elif line.startswith(('reading', 'recompiling')):
                    self.q.put(('now', 'Translating the game\'s code...'))
            if self.p.wait():
                raise Wrong('The build stopped with an error. The last lines below say why.')
            out = os.path.join(WORK, 'dist', '3ds')
            if sd:
                self.q.put(('now', 'Copying to the card...'))
                self.copy(out, sd)
            else:
                self.out = out
            self.q.put(('send' if wifi else 'done', self.out))
        except Wrong as e:
            self.q.put(('failed', str(e)))
        except Exception as e:
            self.q.put(('failed', '%s: %s' % (type(e).__name__, e)))

    def send(self, out):
        """asks for the console's code, then sends (the window's thread, then one of its own)"""
        from tkinter import simpledialog
        code = simpledialog.askstring('Send over Wi-Fi', 'The game is built.\n\nOn the console, in the game: the gear > System > Update > Get it.\n'
                                      'Type the 4 digits it shows:', parent=self.w)
        if not code:
            self.q.put(('done', out))
            return
        self.running = 'send'
        self.refresh()

        def work():
            try:
                self.q.put(('now', 'Looking for the console...'))
                found = find_console(12)
                if not found:
                    self.q.put(('lost', (out, code)))
                    return
                self.push(out, code.strip(), *found[:2])
            except Exception as e:
                self.q.put(('unsent', (out, str(e))))
        threading.Thread(target=work, daemon=True).start()

    def push(self, out, code, address, kind):
        self.q.put(('now', 'Sending to %s...' % address))
        send_console(address, kind, code, os.path.join(out, 'hmbtn.' + kind), lambda x: self.q.put(('bar', x)))
        self.q.put(('sent', out))

    def no_console(self, out, code):
        """not found by itself (a network that lets no broadcast through): its address, as it shows it"""
        from tkinter import simpledialog
        address = simpledialog.askstring('Send over Wi-Fi', 'The console was not found. Is it on the same Wi-Fi, on its Update page?\n\n'
                                         'Type the address it shows (like 192.168.1.23):', parent=self.w)
        if not address:
            self.q.put(('unsent', (out, 'The console was not found.')))
            return

        def work():
            try:
                found = find_console(3, address.strip())
                if not found:
                    raise Wrong('Nothing answers at %s.' % address)
                self.push(out, code.strip(), *found[:2])
            except Exception as e:
                self.q.put(('unsent', (out, str(e))))
        threading.Thread(target=work, daemon=True).start()

    def copy(self, out, sd):
        """the game, and the disc if the card has none: the saves and the options there are not touched"""
        build, iso = scripts()
        build.copy_to_sd(sd, out, ['hmbtn.3dsx'], self.disc)
        if self.cia.get():
            os.makedirs(os.path.join(sd, 'cias'), exist_ok=True)
            shutil.copyfile(os.path.join(out, 'hmbtn.cia'), os.path.join(sd, 'cias', 'hmbtn.cia'))

    def poll(self):
        try:
            while True:
                kind, x = self.q.get_nowait()
                if kind == 'log':
                    self.write(x)
                elif kind == 'bar':
                    self.bar['value'] = x * 1000
                elif kind == 'now':
                    self.now['text'] = x
                elif kind == 'new':
                    self.new = x
                    self.news_text['text'] = 'Version %s is out!' % x[0]
                    self.news.grid()
                elif kind == 'quit':
                    self.w.destroy()
                    return
                elif kind == 'send':
                    self.now['text'] = 'Built.'
                    self.send(x)
                elif kind == 'lost':
                    self.no_console(*x)
                elif kind == 'sent':
                    self.running = None
                    self.refresh()
                    self.now['text'] = 'Sent.'
                    self.messagebox.showinfo('Builder', 'The console has the new version.\nSave, close the game there and open it again.')
                elif kind == 'unsent':
                    self.running = None
                    self.refresh()
                    self.now['text'] = 'Built, not sent.'
                    if self.messagebox.askretrycancel('Builder', x[1] + '\n\nThe game is built, in\n' + x[0]):
                        self.send(x[0])
                elif kind in ('disc', 'bad'):
                    self.running = None
                    self.bar['value'] = 0
                    if kind == 'disc':
                        self.disc = x[0]
                        self.say('\u2714 ' + x[1], '#1c7c2c')
                    else:
                        self.say('\u2718 ' + x, '#b01818')
                    self.refresh()
                else:
                    self.running = None
                    self.refresh()
                    self.bar['value'] = 1000 if kind == 'done' else 0
                    if kind == 'done':
                        self.now['text'] = 'Done: ' + x
                        self.messagebox.showinfo('Builder', 'The game is ready:\n%s\n\nIt was made from your disc: it is only for you, please don\'t share it.' % x)
                        if WINDOWS:
                            os.startfile(x)
                    else:
                        self.now['text'] = 'Not built.'
                        self.messagebox.showerror('Builder', x)
        except queue.Empty:
            pass
        self.w.after(60, self.poll)

    def close(self):
        if self.running == 'build':
            if not self.messagebox.askyesno('Builder', 'Stop the build?'):
                return
            p = getattr(self, 'p', None)
            if p and p.poll() is None:
                if WINDOWS:                         # with make and the compilers under it
                    subprocess.call(['taskkill', '/F', '/T', '/PID', str(p.pid)], creationflags=subprocess.CREATE_NO_WINDOW)
                else:
                    p.kill()
        self.w.destroy()


def total_sources():
    return sum(len(glob.glob(os.path.join(WORK, p))) for p in (os.path.join('runtime', '*.c'), os.path.join('3ds', '*.c')))


def generated_count():
    return len(glob.glob(os.path.join(WORK, 'generated', '*.c'))) or None


def selftest():
    build, iso = scripts()
    for n in ('build.py', 'tools/recomp.py', 'tools/mod_art.py', 'tools/mod_art.patch', 'tools/check_3dsx.py', '3ds/Makefile', '3ds/ui.c', 'runtime/mine.c'):
        if not os.path.isfile(os.path.join(SRC, *n.split('/'))):
            sys.exit('missing: ' + n)
    print('sources all right; %d files of the game to check; devkitPro lacks: %s' % (len(build.GAME_FILES), ', '.join(missing_tools()) or 'nothing'))


def main():
    a = sys.argv[1:]
    if a[:1] == ['--version']:
        return print(VERSION)
    if a[:1] == ['--selftest']:
        return selftest()
    if a[:1] == ['--check']:
        try:
            return print(check_disc(a[1])[1])
        except Wrong as e:
            sys.exit(str(e))
    import tkinter as tk
    from tkinter import filedialog, messagebox, ttk
    if WINDOWS:
        try:
            import ctypes
            ctypes.windll.shcore.SetProcessDpiAwareness(1)
        except (OSError, AttributeError):
            pass
    Builder(tk, ttk, filedialog, messagebox).w.mainloop()


if __name__ == '__main__':
    main()

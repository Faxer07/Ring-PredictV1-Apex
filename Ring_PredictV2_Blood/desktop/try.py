"""Tries the built program on a real Windows desktop, the way a player uses it:

    python desktop/try.py FOLDER_WITH_THE_PROGRAM FOLDER_FOR_PICTURES

A window without a border stands in for the game and shows a screenshot of its map. The capture hotkey is pressed while that
window has the keyboard. Then the ring has to be read, the game has to have kept the keyboard, and a click on the overlay has
to arrive in the game. Needs Pillow.
"""
import ctypes, os, subprocess, sys, tempfile, threading, time, tkinter
from ctypes import wintypes
from pathlib import Path
from PIL import Image, ImageGrab, ImageTk

program, pictures = Path(sys.argv[1]).resolve() / 'RingPredictor.exe', Path(sys.argv[2]).resolve()
pictures.mkdir(parents=True, exist_ok=True)
fixture = Path(__file__).resolve().parents[2] / 'Ring_PredictV2/tests/fixtures/screens/storm-point-1-scanned.webp'   # Storm Point with Ring 2
user = ctypes.windll.user32
user.SetProcessDpiAwarenessContext(ctypes.c_void_p(-4))
user.FindWindowW.restype = user.GetForegroundWindow.restype = wintypes.HWND
notes = Path(tempfile.mkdtemp())
log, wrong = notes / 'said.txt', []


def check(what, fine):
    print('ok   ' if fine else 'WRONG', what, flush=True)
    if not fine: wrong.append(what)


def key(*codes):
    for c in codes: user.keybd_event(c, 0, 0, 0); time.sleep(.05)
    for c in reversed(codes): user.keybd_event(c, 0, 2, 0); time.sleep(.05)


def click(x, y):
    user.SetCursorPos(x, y); time.sleep(.2)
    user.mouse_event(2, 0, 0, 0, 0); time.sleep(.05); user.mouse_event(4, 0, 0, 0, 0); time.sleep(.3)


def shot(name): ImageGrab.grab().save(pictures / f'{name}.png')


def until(done, seconds):
    end = time.time() + seconds
    while time.time() < end:
        if done(): return True
        time.sleep(.1)
    return False


def said(): return log.read_text('utf-8') if log.exists() else ''


looks = notes / 'looks'; looks.mkdir()
subprocess.run([program, '--look', looks], timeout=60, check=True)
print((looks / 'look.txt').read_text())
for f in looks.iterdir(): f.replace(pictures / f.name) if f.suffix == '.png' else None

app = subprocess.Popen([program, '--settings', notes / 'config.json', '--data-dir', notes / 'data', '--log', log])
window = lambda: user.FindWindowW('RingPredictV2', 'Ring Predictor V2')
check('the window opens', until(lambda: window() and user.IsWindowVisible(window()), 30))
time.sleep(2)
shot('1-start')

game = tkinter.Tk()
game.overrideredirect(True)
w, h = game.winfo_screenwidth(), game.winfo_screenheight()
picture = Image.open(fixture).convert('RGB')
tall = round(picture.height * w / picture.width)
picture = picture.resize((w, tall))
face = ImageTk.PhotoImage(picture)
game.geometry(f'{w}x{h}+0+0')
canvas = tkinter.Canvas(game, width=w, height=h, bg='black', highlightthickness=0)
canvas.pack()
canvas.create_image(0, (h - tall) // 2, image=face, anchor='nw')
clicks = []
game.bind('<Button-1>', lambda e: clicks.append((e.x, e.y)))


def play():
    try:
        time.sleep(1.5)
        user.ShowWindow(window(), 6)                                # out of the way, as in a match
        time.sleep(1)
        click(w // 2, h - 60)                                       # the game takes the keyboard
        clicks.clear()
        front = user.GetForegroundWindow()
        shot('2-game')
        key(0x12, 0x5A)                                             # ALT+Z
        check('the ring is read off the screen', until(lambda: 'Ring 2' in said(), 20))
        time.sleep(1)
        shot('3-read')
        check('the game kept the keyboard', user.GetForegroundWindow() == front)
        over = user.FindWindowW('RingPredictV2', 'Ring Predictor overlay')
        r = wintypes.RECT()
        user.GetWindowRect(over, ctypes.byref(r))
        check('the overlay is on the screen', bool(user.IsWindowVisible(over)) and r.right > r.left)
        click((r.left + r.right) // 2, (r.top + r.bottom) // 2)
        check('a click on the overlay arrives in the game', until(lambda: clicks, 3))
        key(0x12, 0x59)                                             # ALT+Y
        check('ALT+Y puts the overlay away', until(lambda: not user.IsWindowVisible(over), 3))
        key(0x12, 0x59)
        check('and brings it back', until(lambda: user.IsWindowVisible(over), 3))
    except Exception as e: check(f'no error ({e!r})', False)
    finally: game.after(0, game.destroy)


threading.Thread(target=play, daemon=True).start()
game.mainloop()
user.ShowWindow(window(), 9)
time.sleep(1.5)
shot('4-program')
user.PostMessageW(window(), 0x10, 0, 0)
try: check('it ends without an error', app.wait(20) == 0)
except subprocess.TimeoutExpired: app.kill(); check('it ends', False)
print(said())
sys.exit(1 if wrong else 0)

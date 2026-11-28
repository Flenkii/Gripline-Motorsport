"""Preview of Gripline Motorsport cards and menu: runs the real gm_paint.c (built as a .so),
text via PIL with Inter (in the game it is Segoe UI). Usage: python3 preview.py out.png [background.png]"""
import ctypes as C, sys, subprocess, os
import numpy as np
from PIL import Image, ImageFont, ImageDraw
here = os.path.dirname(os.path.abspath(__file__)); root = os.path.dirname(here)
so = os.path.join('/tmp', 'gm_paint_preview.so')
subprocess.check_call(['gcc', '-shared', '-fPIC', '-O2', '-fno-math-errno', '-fshort-wchar', '-w', '-I', os.path.join(root, 'tests'),
                       '-o', so, os.path.join(root, 'src', 'gm_paint.c')])
lib = C.CDLL(so)
W, H = 1920, 1080
FONT_PX = (C.c_float * 13).in_dll(lib, 'gm_font_px'); BOLD = (C.c_int * 13).in_dll(lib, 'gm_font_bold')
fonts = {}
def size_of(cv, i): return lib.gm_font_size(cv, i)
def font(i, px_size):
    k = (i, int(px_size))
    if k not in fonts:
        name = 'Inter-SemiBold.otf' if BOLD[i] else 'Inter-Regular.otf'
        fonts[k] = ImageFont.truetype('/usr/share/fonts/opentype/inter/' + name, max(6, int(px_size)))
    return fonts[k]
class Canvas(C.Structure): pass
MEASURE = C.CFUNCTYPE(C.c_int, C.POINTER(Canvas), C.c_int, C.c_void_p, C.c_int)
RENDER = C.CFUNCTYPE(None, C.POINTER(Canvas), C.c_int, C.c_int, C.c_int, C.c_void_p, C.c_int)
Canvas._fields_ = [('px', C.c_void_p), ('mask', C.c_void_p), ('w', C.c_int), ('h', C.c_int), ('s', C.c_float),
                   ('user', C.c_void_p), ('measure', MEASURE), ('render', RENDER), ('tele', C.c_float)]
lib.gm_font_size.argtypes = [C.POINTER(Canvas), C.c_int]; lib.gm_font_size.restype = C.c_float
def wtext(p, n): return C.string_at(p, n * 2).decode('utf-16-le')
px = np.zeros((H, W, 4), np.uint8); mask = np.zeros((H, W, 4), np.uint8)
def measure(cv, f, t, n):
    return int(round(font(f, size_of(cv, f)).getlength(wtext(t, n))))
def render(cv, f, x, y, t, n):
    fs = size_of(cv, f); ft = font(f, fs); txt = wtext(t, n)
    w = int(ft.getlength(txt)) + 8; h = int(fs * 1.6) + 4
    im = Image.new('L', (w, h), 0); ImageDraw.Draw(im).text((0, int(fs * 0.12)), txt, font=ft, fill=255)
    a = np.array(im)
    y0, x0 = max(y, 0), max(x, 0); y1, x1 = min(y + h, H), min(x + w, W)
    if y1 <= y0 or x1 <= x0: return
    sub = a[y0 - y:y1 - y, x0 - x:x1 - x]
    m = mask[y0:y1, x0:x1, 1]; np.maximum(m, sub, out=m)
m_cb, r_cb = MEASURE(measure), RENDER(render)
cv = Canvas(px.ctypes.data, mask.ctypes.data, W, H, H / 1080.0 * 0.86, None, m_cb, r_cb, 1.0)

class Row(C.Structure): _fields_ = [('label', C.c_uint16 * 48), ('value', C.c_uint16 * 48), ('kind', C.c_int), ('on', C.c_int), ('swatch', C.c_int)]
class Panel(C.Structure): _fields_ = [('title', C.c_uint16 * 96), ('hint', C.c_uint16 * 96), ('rows', Row * 24), ('count', C.c_uint), ('selected', C.c_int)]
def put(arr, text):
    b = text.encode('utf-16-le'); u = [int.from_bytes(b[i:i+2], 'little') for i in range(0, len(b), 2)]
    for i, v in enumerate(u[:len(arr) - 1]): arr[i] = v
    arr[min(len(u), len(arr) - 1)] = 0
def wbuf(text):
    b = (text + '\0').encode('utf-16-le'); return C.create_string_buffer(b, len(b))
CHOICE, ACTION, INFO, WARN, SECTION, SWITCH = range(6)
rows = [(SECTION, 'COCKPIT', '', 0, -1), (SWITCH, 'Lenkrad 1:1', 'An', 1, -1), (SWITCH, 'Hände ausblenden', 'An', 1, -1),
        (SECTION, 'ANZEIGE', '', 0, -1), (SWITCH, 'Karten', 'An', 1, -1), (CHOICE, 'Farbe', 'Rot', 0, 0),
        (ACTION, 'Testkarte zeigen', 'Enter', 0, -1), (SECTION, 'STATUS', '', 0, -1), (INFO, 'Lenkrad 1:1 aktiv', '900°', 0, -1),
        (INFO, 'Autos mit 1:1-Rad', '315', 0, -1), (WARN, 'Änderung gilt', 'nach FM5-Neustart', 0, -1), (ACTION, 'Schließen', 'F8', 0, -1)]
accent = int(sys.argv[3]) if len(sys.argv) > 3 else 0
p = Panel(); put(p.title, 'Menü'); put(p.hint, '↑↓ wählen    ←→ ändern    Esc schließen')
for i, (k, l, v, on, sw) in enumerate(rows):
    put(p.rows[i].label, l); put(p.rows[i].value, v); p.rows[i].kind = k; p.rows[i].on = on; p.rows[i].swatch = sw
p.count = len(rows); p.selected = 2
lib.gm_paint_card.argtypes = [C.POINTER(Canvas), C.c_char_p, C.c_char_p, C.c_int, C.c_int, C.c_int, C.c_float, C.c_float, C.c_float, C.c_int, C.c_int]
lib.gm_paint_panel.argtypes = [C.POINTER(Canvas), C.POINTER(Panel), C.c_float, C.c_float, C.c_int]
left = lib.gm_paint_panel(C.byref(cv), C.byref(p), 1.0, 0.0, accent)
y = 28
for title, line, tone, rem in [('Gripline Motorsport ist aktiv', 'Lenkrad 1:1 (900°)  ·  F8 = Menü', 0, 0.7),
                               ('Lenkrad-Dateien neu erstellt', 'Dreht das Rad noch nicht 1:1? FM5 einmal neu starten.', 1, 0.4)]:
    y += lib.gm_paint_card(C.byref(cv), wbuf(title), wbuf(line), tone, left - 24, y, 1.0, 0.0, rem, accent, 1) + 12
# telemetry panel (left middle), as gm_telemetry.c builds it
class TRow(C.Structure): _fields_ = [('label', C.c_uint16 * 48), ('value', C.c_uint16 * 48), ('kind', C.c_int), ('tone', C.c_int), ('bar', C.c_float)]
class TPanel(C.Structure): _fields_ = [('title', C.c_uint16 * 96), ('rows', TRow * 18), ('count', C.c_uint)]
HERO, PILL, BAR, TEXT, TSEC, TINFO = range(6)
trows = [(HERO, 'SPEED', '87 mph', 0, 0), (PILL, 'Grip', 'Rutscht 6°', 1, 0), (BAR, 'Querkraft', '0.82 g', 0, 0.55),
         (BAR, 'Beschleunigung', '-0.41 g', 0, -0.4), (BAR, 'Drehrate', '24 °/s', 0, 0.3), (TEXT, 'Steigung', '+3 %', 0, 0),
         (TEXT, '0-60 mph', '4.82 s', 0, 0), (TEXT, 'Viertelmeile', '12.91 s', 0, 0), (TEXT, 'Bremsweg 60-0', '34.2 m', 0, 0),
         (TSEC, 'BESTWERTE', '', 0, 0), (TINFO, 'Höchsttempo', '142 mph', 0, 0), (TINFO, 'Beste Querkraft', '1.12 g', 0, 0)]
tp = TPanel(); put(tp.title, 'Live-Telemetrie')
for i, (k, l, v, tone, bar) in enumerate(trows):
    put(tp.rows[i].label, l); put(tp.rows[i].value, v); tp.rows[i].kind = k; tp.rows[i].tone = tone; tp.rows[i].bar = bar
tp.count = len(trows)
lib.gm_paint_tele.argtypes = [C.POINTER(Canvas), C.POINTER(TPanel), C.c_float, C.c_int, C.c_int, C.c_int, C.c_int]
lib.gm_paint_tele(C.byref(cv), C.byref(tp), 1.0, accent, 0, 90, 100)
# composite over a background
bg = Image.open(sys.argv[2]).convert('RGB').resize((W, H)) if len(sys.argv) > 2 and sys.argv[2] != '-' else None
if bg is None:
    g = np.linspace(0, 1, H)[:, None, None]
    base = (np.array([70, 90, 110]) * (1 - g) + np.array([25, 28, 30]) * g) * np.ones((1, W, 1))
    base[int(H * 0.62):, :, :] = [40, 42, 45]
else: base = np.array(bg, float)
a = px[:, :, 3:4] / 255.0; rgb = px[:, :, [2, 1, 0]].astype(float)
out = rgb + base * (1 - a)
Image.fromarray(np.clip(out, 0, 255).astype(np.uint8)).save(sys.argv[1])
print('ok', sys.argv[1])

import ctypes, ctypes.wintypes as wt, subprocess, sys, time, json, urllib.request, os
from PIL import Image

user32 = ctypes.windll.user32
gdi32 = ctypes.windll.gdi32

EXE_DIR = sys.argv[1]
OUT = sys.argv[2]
os.makedirs(OUT, exist_ok=True)

log = open(os.path.join(OUT, "console.txt"), "w", encoding="utf-8", errors="replace")
proc = subprocess.Popen([os.path.join(EXE_DIR, "SimpleGame.exe")], cwd=EXE_DIR, stdout=log, stderr=subprocess.STDOUT)

def find_window():
	found = []
	@ctypes.WINFUNCTYPE(wt.BOOL, wt.HWND, wt.LPARAM)
	def cb(hwnd, lp):
		pid = wt.DWORD()
		user32.GetWindowThreadProcessId(hwnd, ctypes.byref(pid))
		if pid.value == proc.pid:
			buf = ctypes.create_unicode_buffer(64)
			user32.GetClassNameW(hwnd, buf, 64)
			if buf.value.startswith("GLFW") and user32.IsWindowVisible(hwnd):
				found.append(hwnd)
		return True
	user32.EnumWindows(cb, 0)
	return found[0] if found else None

hwnd = None
for i in range(60):
	time.sleep(0.5)
	hwnd = find_window()
	if hwnd: break
print("hwnd", hwnd, flush=True)

def lparam(vk, up):
	sc = user32.MapVirtualKeyW(vk, 0)
	lp = 1 | (sc << 16)
	if up: lp |= (1 << 30) | (1 << 31)
	return lp

def down(vk): user32.PostMessageW(hwnd, 0x100, vk, lparam(vk, False))
def up(vk): user32.PostMessageW(hwnd, 0x101, vk, lparam(vk, True))
def key(vk, wait=1.0):
	down(vk); time.sleep(0.08); up(vk); time.sleep(wait)
def hold(vk, secs):
	down(vk); time.sleep(secs); up(vk); time.sleep(0.3)

def shot(name):
	r = wt.RECT()
	user32.GetClientRect(hwnd, ctypes.byref(r))
	w, h = r.right, r.bottom
	hdc = user32.GetDC(hwnd)
	mdc = gdi32.CreateCompatibleDC(hdc)
	bmp = gdi32.CreateCompatibleBitmap(hdc, w, h)
	gdi32.SelectObject(mdc, bmp)
	user32.PrintWindow(hwnd, mdc, 3)
	class BIH(ctypes.Structure):
		_fields_ = [("biSize", wt.DWORD), ("biWidth", wt.LONG), ("biHeight", wt.LONG), ("biPlanes", wt.WORD), ("biBitCount", wt.WORD), ("biCompression", wt.DWORD), ("biSizeImage", wt.DWORD), ("biXPelsPerMeter", wt.LONG), ("biYPelsPerMeter", wt.LONG), ("biClrUsed", wt.DWORD), ("biClrImportant", wt.DWORD)]
	bih = BIH(ctypes.sizeof(BIH), w, -h, 1, 32, 0, 0, 0, 0, 0, 0)
	buf = ctypes.create_string_buffer(w * h * 4)
	gdi32.GetDIBits(mdc, bmp, 0, h, buf, ctypes.byref(bih), 0)
	img = Image.frombuffer("RGBA", (w, h), buf, "raw", "BGRA", 0, 1).convert("RGB")
	img.save(os.path.join(OUT, name + ".jpg"), quality=85, optimize=True)
	gdi32.DeleteObject(bmp); gdi32.DeleteDC(mdc); user32.ReleaseDC(hwnd, hdc)
	print("shot", name, w, h, flush=True)

def state():
	try:
		with urllib.request.urlopen("http://localhost:8080/state", timeout=3) as f:
			return json.loads(f.read().decode("utf-8"))
	except Exception as e:
		return {"error": str(e)}

def save_state(name):
	s = state()
	with open(os.path.join(OUT, name + ".json"), "w", encoding="utf-8") as f:
		json.dump(s, f, ensure_ascii=False, indent=1)
	return s

def close_dialogs(limit=20):
	for i in range(limit):
		s = state()
		d = s.get("dialog", {})
		if not d.get("open"): return s
		key(0x45, 1.2)
	return state()

VK = dict(E=0x45, Y=0x59, C=0x43, S=0x53, D=0x44, A=0x41, W=0x57, F2=0x71, F5=0x74, SPACE=0x20, M=0x4D, B=0x42, TAB=0x09, J=0x4A)

step = sys.argv[3] if len(sys.argv) > 3 else "all"
try:
	time.sleep(4)
	key(VK["SPACE"], 3)      # skip the opening film
	shot("00_monitor_ask")
	key(VK["Y"], 4)          # answer yes: the monitor starts
	s = save_state("state_title")
	print("title state keys", list(s.keys())[:12], flush=True)
	key(VK["SPACE"], 2)      # title menu
	shot("01_title")
	key(VK["F2"], 6)         # straight to Route 32
	close_dialogs()
	shot("02_route32_start")
	save_state("state_route32_start")
	key(VK["C"], 1.5)
	shot("03_stats_window")
	key(VK["C"], 1.0)
	for i in range(4):
		hold(VK["S"], 3.0)
		close_dialogs()
	shot("04_route32_walked")
	save_state("state_route32_walked")
	for i in range(12):
		s = close_dialogs()
		if s.get("story", {}).get("rootReached"): break
		key(VK["F5"], 3.5)
		print("f5", i, s.get("player", {}).get("pos"), flush=True)
	close_dialogs()
	time.sleep(5)
	shot("05_great_tree")
	save_state("state_great_tree")
	key(VK["M"], 2.0)
	shot("06_hayul_map")
	key(VK["M"], 1.0)
finally:
	proc.kill()
	log.close()

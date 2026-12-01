# Finishes the opening cinema's rendered frames (Art/cinema/frames) into what the game plays and a film to watch.
# Frames are film frames; the looks below are timed in story frames, as the shots are (timing.py).
#   python Art/cinema/post.py            game frames (SimpleGame/Assets/Cinema/f0001.jpg ...) and Art/cinema/opening.mp4
#   python Art/cinema/post.py --frames 160-200 --no-mp4
# Bloom from the glowing spores, the grade from violet dawn to spore teal, a soft vignette, film grain, the fade in
# from black and the swell of mist into the title. Each spore that lands on someone gets a breath of light.
import os
import shutil
import subprocess
import sys

import numpy as np
from PIL import Image, ImageDraw, ImageFont
from scipy import ndimage

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import timing

ROOT = os.path.dirname(os.path.dirname(HERE))
FRAMES = os.path.join(HERE, "frames")
GAME_OUT = os.path.join(ROOT, "SimpleGame", "Assets", "Cinema")
FILM_DIR = os.path.join(HERE, "film")
AUDIO = os.path.join(ROOT, "SimpleGame", "Assets", "Audio", "bgm_opening.ogg")
FONT = os.path.join(ROOT, "SimpleGame", "Fonts", "NanumGothic-Bold.ttf")
LAST = timing.FILM_LAST
STORY_LAST = timing.STORY_LAST
FPS = 24

# The subtitles, as GameCinema.cpp shows them (seconds of film), for the film copy.
SUBTITLES = [
	(0.6, 4.6, "", "스물일곱 해, 저수지의 물안개가 마을을 지켜 주었다."),
	(5.6, 9.7, "할머니", "아이고... 물이 또 줄었네."),
	(13.8, 16.4, "할머니", "...별거 아니다."),
	(18.8, 23.6, "", "그해 봄, 포자가 처음으로 산을 넘어왔다."),
	(31.4, 36.0, "하율", "할머니, 이것 봐요. 예쁘다..."),
]

# Story frames (timing.py) where a spore lands on someone: grandmother's hand, the sleeper's cheek, Hayul's palm.
LANDINGS = [(170, 0.9), (280, 0.6), (326, 0.8)]


def smooth(a, b, x):
	t = min(1.0, max(0.0, (x - a) / (b - a)))
	return t * t * (3 - 2 * t)


def bloom(img, strength):
	# Bright parts spread at three widths, at half size to keep it quick.
	lum = img @ np.array([0.2126, 0.7152, 0.0722], dtype=np.float32)
	k = np.clip((lum - 0.62) / 0.38, 0.0, 1.0)[..., None]
	bright = img * k
	small = bright[::2, ::2]
	glow = np.zeros_like(small)
	for sigma, w in ((3.0, 0.5), (9.0, 0.35), (26.0, 0.25)):
		glow += w * ndimage.gaussian_filter(small, (sigma, sigma, 0))
	glow = np.repeat(np.repeat(glow, 2, 0), 2, 1)[:img.shape[0], :img.shape[1]]
	return img + glow * strength


def grade(img, f):
	t = (f - 1) / (STORY_LAST - 1)
	# Contrast: a gentle S about mid grey.
	x = np.clip(img, 0.0, 1.5)
	x = x + 0.22 * (x - 0.5) * (1.0 - np.abs(2 * np.clip(x, 0, 1) - 1)) * 1.0
	# Lifted shadows tinted violet at the dawn, teal as the spores come.
	shadow_tint = np.array([0.045, 0.030, 0.070]) * (1 - smooth(220, 340, f)) + np.array([0.015, 0.055, 0.050]) * smooth(220, 340, f)
	x = x + shadow_tint * (1.0 - np.clip(x, 0, 1)) ** 2
	# Saturation a little up; the end a touch further toward the spores' colour.
	lum = (x @ np.array([0.2126, 0.7152, 0.0722]))[..., None]
	sat = 1.10 + 0.08 * smooth(250, 340, f)
	x = lum + (x - lum) * sat
	x = x * (np.array([1.0, 1.0, 1.0]) * (1 - 0.06 * t) + np.array([0.0, 0.03, 0.025]) * t)
	return x


def vignette(img, amount):
	h, w = img.shape[:2]
	y, x = np.ogrid[:h, :w]
	d = ((x - w / 2) / (w / 2)) ** 2 * 0.8 + ((y - h / 2) / (h / 2)) ** 2
	v = 1.0 - amount * np.clip(d - 0.25, 0, None) / 1.5
	return img * v[..., None]


def grain(img, f):
	rnd = np.random.default_rng(1000 + f)
	n = rnd.normal(0.0, 1.0, img.shape[:2]).astype(np.float32)
	n = ndimage.gaussian_filter(n, 0.6)
	lum = (img @ np.array([0.2126, 0.7152, 0.0722], dtype=np.float32))[..., None]
	# Most in the mid tones, as film has it.
	return img + n[..., None] * 0.014 * (0.4 + 0.6 * (1 - np.abs(2 * np.clip(lum, 0, 1) - 1)))


def finish(film):
	src = os.path.join(FRAMES, "f%04d.png" % film)
	img = np.asarray(Image.open(src).convert("RGB"), dtype=np.float32) / 255.0
	f = timing.story(film)
	pulse = sum(s * smooth(l - 4, l, f) * (1 - smooth(l + 2, l + 20, f)) for l, s in LANDINGS)
	img = bloom(img, 0.55 + 0.9 * pulse + 0.35 * smooth(260, 350, f))
	img = grade(img, f)
	img = vignette(img, 0.32 - 0.12 * smooth(330, 360, f))
	img = grain(img, film)
	# In from black; at the end the spore mist swells and the title's morning will take over from it.
	img = img * smooth(1, 16, f)
	mist = np.array([0.80, 0.93, 0.90], dtype=np.float32)
	k = 0.62 * smooth(LAST - 60, LAST, film)
	img = img * (1 - k) + mist * k
	return (np.clip(img, 0.0, 1.0) * 255.0 + 0.5).astype(np.uint8)


def film_frame(pix, f, font, small):
	# The film copy: the picture letterboxed into 1920x1080 with the subtitles in the band below.
	canvas = Image.new("RGB", (1920, 1080), (0, 0, 0))
	canvas.paste(Image.fromarray(pix), (0, (1080 - pix.shape[0]) // 2))
	d = ImageDraw.Draw(canvas)
	t = (f - 1) / FPS
	for a, b, who, words in SUBTITLES:
		alpha = smooth(a, a + 0.35, t) * (1 - smooth(b - 0.45, b, t))
		if alpha <= 0:
			continue
		name = (who + "   ") if who else ""
		ink = (240, 210, 158) if who == "할머니" else ((178, 235, 214) if who else (220, 226, 216))
		wn = d.textlength(name, font=font)
		ww = d.textlength(words, font=font)
		x = 960 - (wn + ww) / 2
		y = 1080 - 132 // 2 - 20
		blend = lambda c: tuple(int(v * alpha) for v in c)
		if name:
			d.text((x, y), name, font=font, fill=blend(ink))
		d.text((x + wn, y), words, font=font, fill=blend((236, 238, 230) if who else ink))
	return canvas


def ffmpeg():
	found = shutil.which("ffmpeg")
	if found:
		return found
	base = os.path.expandvars(r"%LOCALAPPDATA%\Microsoft\WinGet\Packages")
	for root, _, files in os.walk(base):
		if "ffmpeg.exe" in files:
			return os.path.join(root, "ffmpeg.exe")
	sys.exit("ffmpeg not found")


def main():
	args = sys.argv[1:]
	spec = "1-%d" % LAST
	if "--frames" in args:
		spec = args[args.index("--frames") + 1]
	a, b = (spec.split("-") + [spec])[:2]
	frames = range(int(a), int(b) + 1)
	want_mp4 = "--no-mp4" not in args
	os.makedirs(GAME_OUT, exist_ok=True)
	os.makedirs(FILM_DIR, exist_ok=True)
	font = ImageFont.truetype(FONT, 34)
	for f in frames:
		pix = finish(f)
		Image.fromarray(pix).save(os.path.join(GAME_OUT, "f%04d.jpg" % f), quality=86, subsampling=1)
		if want_mp4:
			film_frame(pix, f, font, None).save(os.path.join(FILM_DIR, "f%04d.jpg" % f), quality=94)
		if f % 30 == 0:
			print("post %d" % f, flush=True)
	if want_mp4:
		out = os.path.join(HERE, "opening.mp4")
		cmd = [ffmpeg(), "-v", "error", "-y", "-framerate", str(FPS), "-i", os.path.join(FILM_DIR, "f%04d.jpg")]
		if os.path.exists(AUDIO):
			cmd += ["-i", AUDIO, "-c:a", "aac", "-b:a", "192k", "-shortest"]
		cmd += ["-c:v", "libx264", "-crf", "17", "-preset", "slow", "-pix_fmt", "yuv420p", out]
		subprocess.run(cmd, check=True)
		print("film", out)


main()

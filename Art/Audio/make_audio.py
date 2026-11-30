# Makes every sound the game plays with ACE-Step 1.5 (local, V:\tools\ACE-Step-1.5), then cuts, loops, levels and
# encodes it to SimpleGame/Assets/Audio/<name>.ogg. The script is the source: the same seeds give the same takes.
#   python Art/Audio/make_audio.py                 all, reusing takes already in Art/Audio/raw
#   python Art/Audio/make_audio.py hit deer        only these
#   python Art/Audio/make_audio.py --fresh hit     ask ACE-Step again for these
#
# ACE-Step makes music, not field recordings: asked for wind or a grunt it still plays notes. So every effect is
# written as an instrument played a certain way (brushes for steps, taiko for blows, contrabassoon for the boar),
# and only the moment that reads as the effect is cut out of the take.
import json
import os
import shutil
import subprocess
import sys
import time
import urllib.parse
import urllib.request

import numpy as np
import soundfile as sf
from scipy import signal

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
RAW = os.path.join(HERE, "raw")
OUT = os.path.join(ROOT, "SimpleGame", "Assets", "Audio")

ACE = r"V:\tools\ACE-Step-1.5"
API = "http://localhost:8001"
UV = os.path.expanduser(r"~\.local\bin\uv.exe")
SR = 44100

NO_MUSIC = "no melody, no other instruments"

# name: (kind, prompt, seconds asked, seed, how it is cut)
#   kind sfx: cut "onset" (the strongest attacks), "head" (from the first sound) or "chunks" (the loudest stretches);
#   cut = (mode, variants, seconds[, highpass, lowpass])
#   kind loop: cut = (seconds kept, crossfade[, highpass, lowpass])
#   kind music: cut = (crossfade,), bpm in the prompt tuple's fifth place
SPEC = {
	# the body
	"step_soft":   ("sfx", "solo brushes on snare drum, very soft single taps with space between, " + NO_MUSIC, 10, 101, ("onset", 6, 0.18, 150, 5000)),
	"step_hard":   ("sfx", "solo wood block and claves, dry single taps with space between, " + NO_MUSIC, 10, 102, ("onset", 6, 0.12, 200, 7000)),
	"step_snow":   ("sfx", "solo shaker, soft single crunchy shakes with space between, " + NO_MUSIC, 10, 103, ("onset", 6, 0.22, 300, 6000)),
	"step_wet":    ("sfx", "solo hand drum played with wet fingers, soft muted slaps with space between, " + NO_MUSIC, 10, 104, ("onset", 6, 0.20, 120, 4000)),
	"roll":        ("sfx", "solo ocean drum, one quick swell of rolling beads, " + NO_MUSIC, 10, 105, ("chunks", 2, 0.60, 100, 8000)),
	"swing":       ("sfx", "reverse cymbal whoosh, single fast swish of air, " + NO_MUSIC, 10, 106, ("chunks", 3, 0.32, 300, 9000)),
	"swing_hand":  ("sfx", "soft breathy flute air puff, single short whoosh, extended technique, " + NO_MUSIC, 10, 107, ("chunks", 3, 0.25, 300, 8000)),
	"hit":         ("sfx", "solo taiko drum, single heavy hits with long silences, " + NO_MUSIC, 10, 108, ("onset", 5, 0.35, 40, 6000)),
	"hit_final":   ("sfx", "solo bass drum and tam-tam, one huge hit, " + NO_MUSIC, 10, 109, ("onset", 2, 0.90, 30, 8000)),
	"release":     ("sfx", "ethereal glass harmonica and celesta, a rising shimmering arpeggio dissolving into air, dreamy", 10, 110, ("head", 2, 1.8)),
	"player_hurt": ("sfx", "solo low tom drum, single muffled thump with a short cello scrape, " + NO_MUSIC, 10, 111, ("onset", 3, 0.45, 40, 5000)),
	"sleep":       ("sfx", "slow descending celesta and soft pad, sinking into sleep, dreamy lullaby fragment", 10, 112, ("head", 1, 3.0)),
	"wake":        ("sfx", "soft rising harp glissando and wind chimes, waking up, gentle", 10, 113, ("head", 1, 2.5)),
	"eat":         ("sfx", "solo guiro, a few quick soft scrapes, crunchy, " + NO_MUSIC, 10, 114, ("chunks", 2, 0.8, 200, 7000)),
	"drink":       ("sfx", "solo water drum, soft gulping bubbling tones, " + NO_MUSIC, 10, 115, ("chunks", 2, 0.9, 80, 5000)),
	"herb":        ("sfx", "soft rustling shaker and a gentle wind chime, healing, " + NO_MUSIC, 10, 116, ("head", 1, 1.2)),
	"pickup":      ("sfx", "solo kalimba, two quick bright notes, short", 10, 117, ("onset", 3, 0.5)),
	"relic":       ("sfx", "music box and celesta, a warm short four-note motif, nostalgic, dreamy", 10, 118, ("head", 1, 2.2)),
	"torch":       ("sfx", "solo claves, single dry clicks with space between, " + NO_MUSIC, 10, 119, ("onset", 2, 0.10, 300, 9000)),
	"level_up":    ("sfx", "bright celesta and harp, short triumphant rising arpeggio, sparkling, dreamy", 10, 120, ("head", 1, 2.5)),
	"cold":        ("sfx", "solo flute breath tones, shivering trembling breath, extended technique, " + NO_MUSIC, 10, 121, ("chunks", 2, 1.2, 200, 6000)),
	# the creatures
	"mite_idle":   ("sfx", "solo violin col legno and sul ponticello, scratchy insect-like clicking, extended technique, " + NO_MUSIC, 10, 131, ("chunks", 4, 0.5, 400, 9000)),
	"mite_alert":  ("sfx", "solo violin, sharp rising tremolo screech, sul ponticello, short, extended technique", 10, 132, ("head", 1, 0.6, 300, 9000)),
	"mite_attack": ("sfx", "solo violin, quick scratchy col legno battuto burst, extended technique, " + NO_MUSIC, 10, 133, ("onset", 3, 0.45, 300, 9000)),
	"mite_hurt":   ("sfx", "solo violin pizzicato snap with a short squeak, extended technique", 10, 134, ("onset", 3, 0.30, 300, 9000)),
	"husk_idle":   ("sfx", "solo shakuhachi breath tones, airy hollow breathing, extended technique, " + NO_MUSIC, 10, 135, ("chunks", 3, 1.6, 150, 6000)),
	"husk_alert":  ("sfx", "solo bass flute, hollow sigh rising, breathy, extended technique", 10, 136, ("head", 1, 1.0, 100, 6000)),
	"husk_attack": ("sfx", "fast cloth flutter, flapping snare brush sweep and a breathy flute burst, " + NO_MUSIC, 10, 137, ("chunks", 3, 0.6, 150, 7000)),
	"husk_hurt":   ("sfx", "solo bass flute, short breathy gasp, extended technique", 10, 138, ("onset", 3, 0.5, 100, 6000)),
	"boar_idle":   ("sfx", "solo contrabassoon, slow low snoring breaths, extended technique, " + NO_MUSIC, 10, 139, ("chunks", 3, 1.5, 30, 3000)),
	"boar_alert":  ("sfx", "solo contrabassoon and tuba, sudden low grunting snort, extended technique, " + NO_MUSIC, 10, 140, ("onset", 2, 0.8, 30, 4000)),
	"boar_attack": ("sfx", "low tom drums galloping rumble and contrabassoon growl, charging, short, " + NO_MUSIC, 10, 141, ("chunks", 2, 1.2, 30, 5000)),
	"boar_hurt":   ("sfx", "solo contrabassoon, short low squealing grunt, extended technique", 10, 142, ("onset", 3, 0.5, 30, 4000)),
	"deer":        ("sfx", "soft tuned temple bells and wind chimes, a few gentle distant tones, dreamy", 10, 143, ("chunks", 3, 1.6)),
	# the hands
	"well":        ("sfx", "solo water drum and a wooden bucket knock, splashing bubbling tones, " + NO_MUSIC, 10, 151, ("head", 1, 1.5, 60, 6000)),
	"forage":      ("sfx", "solo shaker and soft rustle, leaves and soil, quick, " + NO_MUSIC, 10, 152, ("chunks", 3, 0.6, 200, 7000)),
	"paper":       ("sfx", "soft brush sweep on snare drum like paper, single gentle swish, " + NO_MUSIC, 10, 153, ("chunks", 2, 0.5, 300, 9000)),
	"pencil":      ("sfx", "solo snare brush, light scratchy scribbling strokes, " + NO_MUSIC, 10, 154, ("chunks", 2, 0.8, 500, 9000)),
	"place":       ("sfx", "single soft singing bowl tone, warm, gentle", 10, 155, ("head", 1, 2.0)),
	"dream":       ("sfx", "dreamy glass harmonica and reversed piano swell, nostalgic shimmer", 10, 156, ("head", 1, 2.5)),
	"roast":       ("sfx", "soft vinyl crackle texture and sizzling brushes, campfire, " + NO_MUSIC, 10, 157, ("chunks", 1, 1.5, 300, 8000)),
	"build":       ("sfx", "solo wood block and mallet, several hammering knocks, workshop, " + NO_MUSIC, 10, 158, ("chunks", 3, 1.2, 80, 7000)),
	"jar":         ("sfx", "ceramic clay pot udu drum, a hollow knock and soft pouring, " + NO_MUSIC, 10, 159, ("head", 1, 1.0, 60, 6000)),
	"climb":       ("sfx", "metal percussion, rusty metal clanks, steel pipe hits, " + NO_MUSIC, 10, 160, ("onset", 3, 0.6, 100, 8000)),
	# the screen
	"ui_open":     ("sfx", "soft woody kalimba note with a paper swish, short, gentle", 10, 171, ("head", 1, 0.35)),
	"ui_close":    ("sfx", "soft low kalimba note, short, gentle, descending", 10, 172, ("head", 1, 0.30)),
	"ui_move":     ("sfx", "solo marimba, single soft muted notes with space between", 10, 173, ("onset", 3, 0.12)),
	"ui_confirm":  ("sfx", "solo celesta, two soft notes rising, short", 10, 174, ("head", 1, 0.5)),
	"dialog":      ("sfx", "solo kalimba, single soft low muted notes with space between", 10, 175, ("onset", 3, 0.15)),
	"objective":   ("sfx", "solo glockenspiel, single soft bell tone, gentle", 10, 176, ("head", 1, 1.2)),
	"region":      ("sfx", "deep warm string swell and low gong, cinematic, opening onto a new place, dreamy", 10, 177, ("head", 1, 3.5)),

	# beds
	"amb_day":     ("loop", "ambient soundscape, soft high flute bird-like trills, gentle airy pad, morning countryside, sparse, no drums, no bass", 30, 201, (20.0, 2.0, 150, 9000)),
	"amb_night":   ("loop", "ambient soundscape, soft pizzicato cricket-like chirps, quiet night pad, sparse, no drums, no melody", 30, 202, (20.0, 2.0, 200, 9000)),
	"amb_rain":    ("loop", "solo rainstick, continuous gentle rattling, no melody, no drums, no other instruments", 30, 203, (20.0, 2.0, 400, 7000)),
	"amb_wind":    ("loop", "solo ocean drum and bowed cymbal, slow airy swells like wind, no melody, no other instruments", 30, 204, (20.0, 3.0, 100, 6000)),
	"amb_water":   ("loop", "solo water drum, soft gentle lapping tones, bubbling, ambient, no melody", 30, 205, (16.0, 2.0, 80, 6000)),
	"amb_fire":    ("loop", "soft crackling vinyl texture and tiny brush clicks, campfire, ambient, no melody", 30, 206, (12.0, 1.5, 200, 8000)),
	"amb_spore":   ("loop", "dark ambient drone, whispering choir pad, eerie shimmering, slow, no drums", 30, 207, (20.0, 3.0, 60, 8000)),
	"amb_city":    ("loop", "dark ambient, distant creaking metal, low drone, empty city, sparse, no drums, no melody", 30, 208, (20.0, 3.0, 40, 7000)),
	"amb_tree":    ("loop", "warm ambient drone, slow breathing pad, soft rustling shaker like leaves, peaceful, no drums", 30, 209, (20.0, 3.0, 60, 8000)),
	"heartbeat":   ("loop", "solo bass drum, slow heartbeat rhythm, two soft thumps repeating, 60 bpm, no melody", 12, 210, (8.0, 0.2, 30, 900)),

	# music: (kind, prompt, seconds, seed, (crossfade,), bpm)
	"bgm_village_day":   ("music", "gentle acoustic guitar and soft flute, Korean countryside morning, warm, peaceful, slow folk ambient, nostalgic, dreamy", 90, 301, (4.0,), 72),
	"bgm_village_night": ("music", "soft solo piano and distant gayageum, quiet evening, calm, nostalgic, sparse ambient", 90, 302, (4.0,), 60),
	"bgm_grief":         ("music", "slow solo cello and piano, quiet sorrow, tender, minimal, a grandmother who will not wake", 90, 303, (4.0,), 56),
	"bgm_road_day":      ("music", "ambient post-rock, soft electric guitar with delay, gentle pads, walking an overgrown highway, wonder and loss, dreamy", 120, 304, (5.0,), 80),
	"bgm_road_night":    ("music", "dark ambient, soft music box and warm pad, fireflies at night, lonely road, dreamy, sparse", 120, 305, (5.0,), 60),
	"bgm_town":          ("music", "warm melancholic piano and strings, golden ginkgo leaves, empty small town, nostalgic, slow", 90, 306, (4.0,), 66),
	"bgm_ridge":         ("music", "cinematic ambient, rising strings and choir pad, a view from a hill, awe, hopeful, slow", 90, 307, (4.0,), 70),
	"bgm_city":          ("music", "dark ambient drone, detuned celesta, whispering choir, sleeping city covered in moss, eerie but beautiful, slow", 120, 308, (5.0,), 50),
	"bgm_home":          ("music", "warm acoustic guitar, soft piano and gayageum, a home under a great tree, peaceful, hopeful, folk", 120, 309, (5.0,), 76),
	"bgm_ending":        ("music", "emotional orchestral ambient, piano and strings, lantern lights rising into a great tree, farewell and a new home, hopeful, tender", 120, 310, (5.0,), 64),
	"bgm_memory":        ("music", "dreamy reversed piano and soft tape-warped pads, a faded memory, sepia, lo-fi ambient, nostalgic", 75, 311, (4.0,), 60),
	"bgm_combat":        ("music", "tense ambient percussion, low taiko drums and pulsing strings, dark but dreamy, not aggressive, steady", 90, 312, (3.0,), 100),
	"bgm_title":         ("music", "slow dreamy ambient overture, soft felt piano and distant gayageum over a warm misty pad, morning fog over a sleeping Korean village, glowing spores drifting, tender, hopeful, quiet", 90, 313, (4.0,), 62),
}


# ---- ACE-Step -------------------------------------------------------------------------------------------------

def call(method, path, body=None, timeout=30):
	data = json.dumps(body).encode() if body is not None else None
	req = urllib.request.Request(API + path, data=data, method=method, headers={"Content-Type": "application/json"})
	with urllib.request.urlopen(req, timeout=timeout) as r:
		return r.read()


def healthy():
	try:
		return json.loads(call("GET", "/health", timeout=3))["data"]["status"] == "ok"
	except Exception:
		return False


def ensure_server():
	if healthy():
		return
	log = open(os.path.join(ACE, "api_server.log"), "ab")
	env = dict(os.environ, PYTHONUTF8="1", PYTHONIOENCODING="utf-8")
	subprocess.Popen([UV if os.path.exists(UV) else "uv", "run", "acestep-api"], cwd=ACE, stdout=log, stderr=log, env=env,
					 creationflags=subprocess.CREATE_NEW_PROCESS_GROUP | subprocess.DETACHED_PROCESS)
	t0 = time.time()
	while time.time() - t0 < 600:
		if healthy():
			return
		time.sleep(3)
	sys.exit("ACE-Step server did not start; see " + os.path.join(ACE, "api_server.log"))


def generate(prompt, seconds, seed, bpm, dest):
	body = {"prompt": prompt, "lyrics": "[Instrumental]", "audio_duration": seconds, "audio_format": "wav",
			"batch_size": 1, "thinking": False, "use_random_seed": False, "seed": seed}
	if bpm:
		body["bpm"] = bpm
	task = json.loads(call("POST", "/release_task", body))["data"]["task_id"]
	while True:
		res = json.loads(call("POST", "/query_result", {"task_id_list": [task]}))["data"][0]
		if res["status"] in (1, 2):
			break
		time.sleep(2)
	items = json.loads(res["result"])
	if res["status"] == 2:
		raise RuntimeError("generation failed: %s" % [i.get("error") for i in items])
	f = items[0]["file"]
	path = urllib.parse.parse_qs(urllib.parse.urlparse(f).query).get("path", [f])[0]
	url = f if f.startswith("/v1/audio") else "/v1/audio?path=" + urllib.parse.quote(path, safe="")
	with open(dest, "wb") as fh:
		fh.write(call("GET", url, timeout=180))


# ---- cutting ----------------------------------------------------------------------------------------------------

def load(path, mono):
	x, sr = sf.read(path, always_2d=True)
	if sr != SR:
		x = signal.resample_poly(x, SR, sr, axis=0)
	x = x - x.mean(axis=0)
	return x.mean(axis=1) if mono else x


def trim_silence(x, floor_db=-45.0):
	env = np.abs(x if x.ndim == 1 else x.mean(axis=1))
	loud = np.where(env > 10 ** (floor_db / 20))[0]
	if len(loud) == 0:
		return x
	return x[loud[0]:loud[-1] + 1]


def band(x, hp, lp):
	if hp:
		x = signal.sosfiltfilt(signal.butter(2, hp, "highpass", fs=SR, output="sos"), x, axis=0)
	if lp:
		x = signal.sosfiltfilt(signal.butter(2, lp, "lowpass", fs=SR, output="sos"), x, axis=0)
	return x


def envelope(x, fade_in, fade_out):
	n = len(x)
	a = min(int(fade_in * SR), n // 2)
	b = min(int(fade_out * SR), n - a)
	g = np.ones(n)
	if a > 0:
		g[:a] = np.linspace(0.0, 1.0, a) ** 2
	if b > 0:
		g[n - b:] = np.linspace(1.0, 0.0, b) ** 2
	return x * (g if x.ndim == 1 else g[:, None])


def frame_energy(x, hop):
	n = len(x) // hop
	return np.array([np.sqrt(np.mean(x[i * hop:(i + 1) * hop] ** 2)) for i in range(n)])


def pick_peaks(score, count, spacing):
	order = np.argsort(score)[::-1]
	chosen = []
	for i in order:
		if score[i] <= 0:
			break
		if all(abs(i - c) >= spacing for c in chosen):
			chosen.append(i)
		if len(chosen) == count:
			break
	return sorted(chosen)


def cut_sfx(x, mode, count, seconds):
	hop = SR // 100
	length = int(seconds * SR)
	if mode == "head":
		x = trim_silence(x, -40.0)
		return [envelope(x[:length], 0.004, seconds * 0.25)]
	energy = frame_energy(x, hop)
	span = max(1, length // hop)
	if mode == "onset":
		# The sharpest rises: where a tap or a blow lands.
		score = np.maximum(np.diff(np.log(energy + 1e-4), prepend=np.log(energy[0] + 1e-4)), 0.0) * (energy > energy.max() * 0.05)
		starts = [max(0, p * hop - SR // 200) for p in pick_peaks(score, count, span)]
		return [envelope(x[s:s + length], 0.003, seconds * 0.35) for s in starts]
	# chunks: the loudest stretches, each its own take
	window = np.convolve(energy, np.ones(span), "valid")
	starts = [p * hop for p in pick_peaks(window, count, span)]
	return [envelope(x[s:s + length], 0.02, seconds * 0.3) for s in starts]


def make_loop(x, seconds, crossfade):
	# Drop the take's first seconds (its opening gesture), keep a stretch, and fold its tail over its head.
	x = trim_silence(x, -50.0)
	length = int(seconds * SR)
	xf = int(crossfade * SR)
	start = min(int(2.0 * SR), max(0, len(x) - length - xf))
	seg = x[start:start + length + xf]
	length = min(length, len(seg) - xf)
	body = seg[:length].copy()
	t = np.linspace(0.0, 1.0, xf)
	fade_in, fade_out = np.sin(t * np.pi / 2), np.cos(t * np.pi / 2)
	if body.ndim > 1:
		fade_in, fade_out = fade_in[:, None], fade_out[:, None]
	body[:xf] = body[:xf] * fade_in + seg[length:length + xf] * fade_out
	return body


def level(x, rms_db=None, peak_db=-1.0):
	# Beds and music are levelled by loudness, held under the peak; a one-shot is brought to the peak itself.
	peak = np.abs(x).max() + 1e-9
	limit = 10 ** (peak_db / 20)
	if rms_db is None:
		return x * (limit / peak)
	rms = np.sqrt(np.mean(x ** 2)) + 1e-9
	x = x * (10 ** (rms_db / 20) / rms)
	peak = np.abs(x).max() + 1e-9
	if peak > limit:
		x = x * (limit / peak)
	return x


def keep_strong(takes):
	# A cut that caught only the tail of something is far quieter than the rest: brought up, it would be mostly hiss.
	peaks = [np.abs(t).max() for t in takes]
	loudest = max(peaks)
	return [t for t, p in zip(takes, peaks) if p >= loudest * 0.25]


# ---- encoding ---------------------------------------------------------------------------------------------------

def ffmpeg():
	found = shutil.which("ffmpeg")
	if found:
		return found
	base = os.path.expandvars(r"%LOCALAPPDATA%\Microsoft\WinGet\Packages")
	for root, _, files in os.walk(base):
		if "ffmpeg.exe" in files:
			return os.path.join(root, "ffmpeg.exe")
	sys.exit("ffmpeg not found")


def write_ogg(x, name, quality):
	tmp = os.path.join(RAW, "_encode.wav")
	sf.write(tmp, x.astype(np.float32), SR, subtype="FLOAT")
	dest = os.path.join(OUT, name + ".ogg")
	subprocess.run([ffmpeg(), "-v", "error", "-y", "-i", tmp, "-c:a", "libvorbis", "-q:a", str(quality), dest], check=True)
	os.remove(tmp)
	return dest


def clear_old(name):
	for f in os.listdir(OUT):
		if f == name + ".ogg" or (f.startswith(name + "_") and f[len(name) + 1:-4].isdigit() and f.endswith(".ogg")):
			os.remove(os.path.join(OUT, f))


def build(name, fresh):
	entry = SPEC[name]
	kind, prompt, seconds, seed, cut = entry[:5]
	bpm = entry[5] if len(entry) > 5 else None
	raw = os.path.join(RAW, "%s_%d.wav" % (name, seed))
	if fresh or not os.path.exists(raw):
		ensure_server()
		t0 = time.time()
		generate(prompt, seconds, seed, bpm, raw)
		print("  generated %s in %.0fs" % (name, time.time() - t0), flush=True)

	clear_old(name)
	if kind == "sfx":
		mode, count, length = cut[:3]
		hp, lp = (cut[3], cut[4]) if len(cut) > 3 else (None, None)
		x = band(load(raw, True), hp, lp)
		takes = keep_strong(cut_sfx(x, mode, count, length))
		for i, t in enumerate(takes):
			write_ogg(level(t, peak_db=-3.0), name if len(takes) == 1 else "%s_%d" % (name, i + 1), 4)
		return len(takes)
	if kind == "loop":
		length, crossfade = cut[:2]
		hp, lp = (cut[2], cut[3]) if len(cut) > 2 else (None, None)
		x = make_loop(band(load(raw, True), hp, lp), length, crossfade)
		write_ogg(level(x, rms_db=-22.0), name, 3)
		return 1
	x = load(raw, False)
	x = make_loop(x, len(trim_silence(x, -50.0)) / SR - 2.0 - cut[0] - 0.5, cut[0])
	write_ogg(level(x, rms_db=-19.0), name, 4)
	return 1


def main():
	args = sys.argv[1:]
	fresh = "--fresh" in args
	names = [a for a in args if not a.startswith("--")] or list(SPEC)
	unknown = [n for n in names if n not in SPEC]
	if unknown:
		sys.exit("unknown: " + " ".join(unknown))
	os.makedirs(RAW, exist_ok=True)
	os.makedirs(OUT, exist_ok=True)
	failed = []
	for n in names:
		try:
			files = build(n, fresh)
			print("ok    %-18s %d file(s)" % (n, files), flush=True)
		except Exception as e:
			failed.append(n)
			print("FAIL  %-18s %s" % (n, e), flush=True)
	print("GSE_AUDIO failed=%d %s" % (len(failed), " ".join(failed)))


main()

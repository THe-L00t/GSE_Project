# Cuts, levels and encodes the game's sound effects made with Stable Audio 3 (the local audio-studio MCP) into
# SimpleGame/Assets/Audio/<name>.ogg or <name>_1..6.ogg. Since 2026-11-30 these replace the ACE-Step takes, which
# came out as played notes; the screen sounds, the beds and the music stay in make_audio.py.
#
# The takes are not made by this script: each entry below is the audio-studio generate_audio call that made them
# (audio_type "sfx", cfg 1, steps 8, seed = the first variation's; the others are seed+1, seed+2, ...). Its output
# files <take>_v1.wav... are copied into Art/Audio/raw/sa3/ (gitignored), and this script cuts what is listed.
#   python Art/Audio/make_sfx.py              all
#   python Art/Audio/make_sfx.py swing hit    only these
import os
import shutil
import subprocess
import sys

import numpy as np
import soundfile as sf
from scipy import signal

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
RAW = os.path.join(HERE, "raw", "sa3")
OUT = os.path.join(ROOT, "SimpleGame", "Assets", "Audio")
SR = 44100

# name: (take, seed, seconds, (source, action, material, space), picks, cut)
#   picks: which variations to keep, 1-based
#   cut: (mode, seconds[, per take][, highpass, lowpass])
#     whole  from where the sound starts, up to seconds
#     chunk  the loudest stretch of seconds, `per take` of them from each pick
#     onset  footsteps: the sharpest rises across all picks, `per take` = how many in all
SFX = {
	# the body
	"step_soft": ("step_soft", 5101, 4, ("footsteps of a person in light shoes on a soft dirt and grass path", "slow walking, single footsteps clearly separated with pauses", "soft earth, grass and small pebbles, light and muffled", "outdoors, close, dry"), [1, 2], ("onset", 0.25, 6, 60, None)),
	"step_hard": ("step_hard", 5102, 4, ("footsteps of a person in sneakers on old cracked asphalt road", "slow walking, single footsteps clearly separated with pauses", "hard gritty asphalt, small grit scraping under the sole", "outdoors, close, dry"), [1, 2], ("onset", 0.22, 6, 60, None)),
	"step_snow": ("step_snow", 5103, 4, ("footsteps of a person in boots in fresh snow", "slow walking, single footsteps clearly separated with pauses", "crunchy compressing powder snow", "outdoors, quiet winter, close, dry"), [1, 2], ("onset", 0.30, 6, 60, None)),
	"step_wet": ("step_wet", 5104, 4, ("footsteps of a person in shoes on wet muddy ground", "slow walking, single footsteps clearly separated with pauses", "squelchy mud and shallow puddle water", "outdoors after rain, close, dry"), [1, 2], ("onset", 0.28, 6, 60, None)),
	"roll": ("roll", 5105, 1.5, ("a person doing a quick dodge roll on grassy ground", "one fast tumble, body and clothes brushing the ground, soft thud as they land on their feet", "fabric rustle, grass swish, soft body thump", "outdoors, close, dry"), [1, 2, 3], ("whole", 0.7)),
	"swing": ("swing", 5106, 2, ("a short rusty iron pipe swung by hand", "one fast swing through the air, quick whoosh rising and falling, very short", "airy swish with a faint metallic hum, no impact", "outdoors, close-up, dry"), [2, 3, 4], ("whole", 0.35)),
	# The first try ("a bare-handed punch swung through the air", seed 5107) came out as low thumps.
	"swing_hand": ("swing_hand_b", 6107, 1, ("a hand and arm swiping quickly through the air", "one fast swipe, a short airy whoosh passing by, nothing is hit", "thin breathy air swish, light cloth sleeve flutter, high and soft", "outdoors, close-up, dry"), [1, 2, 4], ("whole", 0.3)),
	"hit": ("hit", 5108, 1.5, ("a rusty iron pipe striking a moss-covered creature", "one solid impact, short punchy attack, quick decay", "dull meaty thud with a faint metallic clank, damp moss", "outdoors, close-up, dry"), [1, 2, 3, 4], ("whole", 0.35)),
	"hit_final": ("hit_final", 5109, 2, ("a heavy final blow of an iron pipe on a creature made of moss and spores", "one big impact with a deep boom, then the creature bursts into a puff of spores", "heavy thump, metallic ring, soft dusty burst", "outdoors, close, slight natural reverb"), [1, 2, 3], ("whole", 1.0)),
	"release": ("release", 5110, 3, ("a creature dissolving into glowing motes of light", "soft shimmering sparkle rising upward and fading away into the air", "airy glassy twinkles, gentle magical shimmer", "open air, soft reverb"), [1, 3], ("whole", 1.8)),
	"player_hurt": ("player_hurt", 5111, 1.5, ("a person being struck in the body by a creature", "one blunt hit to the torso, short and heavy", "heavy cloth thump, body impact, a little scrape of claws on fabric", "outdoors, close-up, dry"), [1, 2, 3], ("whole", 0.45)),
	"sleep": ("sleep", 5112, 4, ("falling into a deep enchanted sleep", "a slow soft whoosh sinking down, a gentle shimmer fading into silence", "airy, soft, dreamy, muffled", "wide soft reverb"), [2], ("whole", 3.0)),
	"wake": ("wake", 5113, 3, ("waking up at dawn, a soft breath of morning wind and small wind chimes", "gently rising and brightening, then settling", "airy breeze, light glassy chimes", "outdoors, soft natural reverb"), [2], ("whole", 2.2)),
	"eat": ("eat", 5114, 2, ("a person biting into a crisp radish and red berries", "two crunchy bites and a few quick chews", "crisp vegetable crunch, juicy", "close-up, dry"), [1, 2], ("chunk", 1.0, 1)),
	"drink": ("drink", 5115, 2, ("a person drinking water from a plastic bottle", "a few quick gulps, water sloshing in the bottle", "water gulps and plastic bottle slosh", "close-up, dry"), [1, 2], ("chunk", 1.0, 1)),
	"herb": ("herb", 5116, 2, ("fresh medicinal herb leaves crushed in a hand and chewed", "a soft leafy crumple, then a faint gentle healing shimmer", "fresh leaves rustle, soft glassy sparkle", "close, soft reverb"), [1], ("whole", 1.3)),
	"pickup": ("pickup", 5117, 1, ("picking up a small item from the ground and putting it in a cloth backpack", "a quick grab, a tiny rattle and a short bag rustle", "small object rattle, canvas bag", "outdoors, close-up, dry"), [1, 2, 3, 4], ("whole", 0.45)),
	"relic": ("relic", 5118, 3, ("finding a precious old keepsake from the lost world", "a warm soft magical chime swelling up and slowly fading", "music box sparkle, warm glassy bell shimmer, nostalgic", "soft reverb"), [1], ("whole", 2.2)),
	"torch": ("torch", 5119, 1, ("an old plastic flashlight push switch", "one single click", "small hard plastic switch click", "close-up, dry"), [1, 2], ("whole", 0.15)),
	"level_up": ("level_up", 5120, 3, ("a magical power-up of growing strength", "a bright shimmering sparkle rising quickly, blooming into a soft chime, then fading", "glassy twinkles, warm bell bloom, airy whoosh", "soft reverb"), [2], ("whole", 1.8)),
	"cold": ("cold", 5121, 2, ("a person shivering in freezing wind", "a gust of icy wind, chattering teeth and a shaky breath out", "cold wind, rapid teeth chatter, breathy", "outdoors in winter, close"), [1, 2], ("whole", 1.4)),
	# the creatures
	"mite_idle": ("mite_idle", 5131, 3, ("a cat-sized tick-like insect creature covered in spores, idling in the grass", "occasional soft clicking of mandibles and a little skittering of legs, with pauses", "dry chitin clicks, small leg taps on leaves", "outdoors in grass, close, dry"), [1, 2], ("chunk", 0.6, 2)),
	# The calmer, clickier two of four; a stricter try (cfg 4) clipped and came out tonal.
	"mite_alert": ("mite_alert", 5132, 2, ("a small spore-covered tick-like insect creature, the size of a cat", "notices someone and lets out one sudden short chittering hiss, rising clicking mandibles, then stops", "dry insect clicks and a wet raspy hiss, chitinous, creepy but small", "outdoors in grass, close, dry"), [4, 1], ("chunk", 0.7, 1, 150, 8000)),
	"mite_attack": ("mite_attack", 5133, 1.5, ("a cat-sized tick-like insect creature lunging at someone", "a quick scuttling burst forward and one sharp raspy strike", "fast chitin leg clicks, raspy insect hiss", "outdoors, close, dry"), [2, 3, 1], ("chunk", 0.5, 1, 150, 9000)),
	"mite_hurt": ("mite_hurt", 5134, 1, ("a cat-sized tick-like insect creature being struck", "a short crack of its shell and a quick squeaky chitter", "chitin crack, small squeak", "outdoors, close, dry"), [1, 4, 2], ("whole", 0.3)),
	"husk_idle": ("husk_idle", 5135, 3, ("an empty set of old clothes standing and swaying on its own, no one inside", "slow cloth rustling and a faint hollow wind blowing through the fabric", "old cotton coat rustle, hollow airy breath", "outdoors, quiet, close"), [1], ("chunk", 1.4, 2)),
	"husk_alert": ("husk_alert", 5136, 2, ("an empty old coat that suddenly turns toward someone", "a sharp cloth snap and a rising hollow airy whoosh, eerie", "fabric snap, hollow wind through cloth", "outdoors, close, slight reverb"), [1, 3], ("whole", 1.1)),
	"husk_attack": ("husk_attack", 5137, 1.5, ("an empty old coat lashing out at someone", "one fast heavy cloth whip and flap", "heavy fabric whoosh and snap", "outdoors, close-up, dry"), [1, 3, 4], ("chunk", 0.6, 1)),
	"husk_hurt": ("husk_hurt", 5138, 1, ("an empty old coat being struck by a pipe", "a dull cloth thump and a puff of dust and air escaping", "heavy fabric thud, dusty air puff", "outdoors, close-up, dry"), [1, 2, 3, 4], ("whole", 0.4)),
	"boar_idle": ("boar_idle", 5139, 4, ("a large moss-covered wild boar dozing", "slow deep snoring breaths with a soft snort", "low animal snore, nasal snort", "outdoors, close, dry"), [1, 2], ("chunk", 1.6, 1)),
	"boar_alert": ("boar_alert", 5140, 2, ("a large wild boar startled awake", "one loud sudden grunt and an angry snort", "deep pig grunt, nasal snort", "outdoors, close, dry"), [2, 3], ("whole", 0.9)),
	"boar_attack": ("boar_attack", 5141, 2, ("a heavy wild boar charging", "fast galloping hooves on dirt and an angry squealing grunt", "heavy hoof thuds, dirt, pig squeal", "outdoors, close, dry"), [1, 2, 3], ("whole", 1.2)),
	"boar_hurt": ("boar_hurt", 5142, 1.5, ("a wild boar being hit", "a short pained squeal and grunt", "pig squeal, low grunt", "outdoors, close, dry"), [2, 4, 1], ("chunk", 0.6, 1)),
	"deer": ("deer", 5143, 3, ("a gentle deer with small lanterns and bells hanging from its antlers, walking slowly at night", "soft hoof steps on moss and faint tinkling of small bells, sparse", "soft hooves, tiny brass bells, calm", "outdoors at night, a little distant, soft reverb"), [1], ("chunk", 1.6, 2)),
	# the hands
	"well": ("well", 5151, 3, ("drawing water from an old stone well with a wooden bucket", "the bucket splashes into the water, then is pulled up dripping", "water splash, wooden bucket knock, dripping, rope creak", "outdoors, slight stone echo"), [1, 2], ("whole", 1.8)),
	"forage": ("forage", 5152, 1.5, ("picking berries from a bush and pulling a radish from soft soil", "a quick leafy rustle and a short tug from the earth", "leaves, twigs, soil", "outdoors, close, dry"), [3, 1, 4], ("chunk", 0.7, 1)),
	"paper": ("paper", 5153, 1.5, ("unfolding an old paper letter", "one gentle paper rustle and unfold", "soft old paper", "indoors, close-up, dry"), [2, 3], ("chunk", 0.6, 1)),
	"pencil": ("pencil", 5154, 1.5, ("writing a short note with a pencil on paper", "a few quick scribbling strokes", "graphite on paper", "close-up, dry"), [1, 3], ("chunk", 0.9, 1)),
	"place": ("place", 5155, 3, ("a small brass singing bowl struck once softly", "one warm tone ringing out and slowly fading", "brass, warm, gentle", "soft reverb"), [1], ("whole", 2.0)),
	"dream": ("dream", 5156, 3, ("a faded dream memory drifting in", "a soft reversed shimmer swelling up, then dissolving", "glassy reversed sparkle, airy, dreamy", "wide soft reverb"), [1], ("whole", 2.0)),
	"roast": ("roast", 5157, 3, ("a piece of meat roasting over a small stone lantern fire", "sizzling fat and crackling embers", "sizzle, fire crackle", "outdoors, close, dry"), [1], ("chunk", 1.5, 1)),
	"build": ("build", 5158, 3, ("a person building a small shelter with a hammer, boards and sheet metal", "several hammer knocks on wood and nails, a board set down", "hammer on wood, nail tap, board clatter", "outdoors, close, dry"), [1, 2], ("chunk", 1.2, 1)),
	"jar": ("jar", 5159, 2, ("a large Korean clay storage jar with a ceramic lid", "lifting the lid with a hollow clink and pouring things inside", "thick glazed ceramic, hollow, grain pouring", "outdoors, close, dry"), [2], ("whole", 1.0)),
	"climb": ("climb", 5160, 2, ("climbing a rusty steel power pylon wrapped in vines", "hands and boots on old metal rungs, a few clanks and a creak", "rusty steel clank, metal creak", "outdoors, high and open, slight ring"), [1, 2], ("chunk", 0.6, 1)),
}


def load(path):
	x, sr = sf.read(path, always_2d=True)
	x = x.mean(axis=1)
	if sr != SR:
		x = signal.resample_poly(x, SR, sr)
	return x - x.mean()


def band(x, hp, lp):
	if hp:
		x = signal.sosfiltfilt(signal.butter(2, hp, "highpass", fs=SR, output="sos"), x)
	if lp:
		x = signal.sosfiltfilt(signal.butter(2, lp, "lowpass", fs=SR, output="sos"), x)
	return x


def frame_energy(x, hop):
	n = len(x) // hop
	return np.array([np.sqrt(np.mean(x[i * hop:(i + 1) * hop] ** 2)) for i in range(n)])


def envelope(x, fade_in, fade_out):
	n = len(x)
	a = min(int(fade_in * SR), n // 2)
	b = min(int(fade_out * SR), n - a)
	g = np.ones(n)
	if a > 0:
		g[:a] = np.linspace(0.0, 1.0, a) ** 2
	if b > 0:
		g[n - b:] = np.linspace(1.0, 0.0, b) ** 2
	return x * g


def first_sound(x, below_db=40.0):
	# Where the take starts to sound: the first frame within below_db of its loudest.
	hop = SR // 200
	e = frame_energy(x, hop)
	loud = np.where(e > e.max() * 10 ** (-below_db / 20))[0]
	return max(0, loud[0] * hop - SR // 200) if len(loud) else 0


def last_sound(x, below_db=50.0):
	hop = SR // 200
	e = frame_energy(x, hop)
	loud = np.where(e > e.max() * 10 ** (-below_db / 20))[0]
	return (loud[-1] + 1) * hop if len(loud) else len(x)


def cut_whole(x, seconds):
	s = first_sound(x)
	end = min(s + int(seconds * SR), last_sound(x))
	seg = x[s:end]
	# A sound that dies on its own keeps its tail; one cut short fades over the last quarter.
	natural = end - s < int(seconds * SR)
	return envelope(seg, 0.003, 0.03 if natural else seconds * 0.25)


def cut_chunks(x, seconds, count):
	hop = SR // 100
	span = max(1, int(seconds * SR) // hop)
	e = frame_energy(x, hop)
	window = np.convolve(e ** 2, np.ones(span), "valid")
	takes = []
	for _ in range(count):
		if len(window) == 0 or window.max() <= 0:
			break
		p = int(window.argmax())
		window[max(0, p - span):p + span] = 0
		# The loudest stretch can open on a pause; it starts where it first sounds, so the effect is not late.
		inside = e[p:p + span]
		lead = int(np.argmax(inside > inside.max() * 10 ** (-25 / 20)))
		s = max(0, (p + lead) * hop - SR // 200)
		takes.append(envelope(x[s:s + span * hop], 0.005, seconds * 0.3))
	return takes


def cut_onsets(takes, seconds, count):
	# Footsteps: each sharp rise is a step; the strongest, at least a step apart, from all takes together.
	hop = SR // 100
	length = int(seconds * SR)
	found = []
	for x in takes:
		e = frame_energy(x, hop)
		rise = np.maximum(np.diff(np.log(e + 1e-5), prepend=np.log(e[0] + 1e-5)), 0.0) * (e > e.max() * 0.1)
		taken = []
		for i in np.argsort(rise)[::-1]:
			if rise[i] <= 0:
				break
			if all(abs(i - t) >= length // hop for t in taken):
				taken.append(i)
		for i in taken:
			s = max(0, i * hop - SR // 200)
			seg = x[s:s + length]
			if len(seg) == length:
				found.append((rise[i] * np.abs(seg).max(), seg))
	found.sort(key=lambda f: -f[0])
	return [envelope(seg, 0.003, seconds * 0.4) for _, seg in found[:count]]


def level(x, loud_db=-16.0, peak_db=-1.5):
	# By how loud the sounding part is, as the ACE-Step takes were on average, so Audio.cpp's volumes still hold.
	# A sharp step, blow or crackle has peaks far above its body: up to 6 dB of them are rounded off softly
	# (tanh), and only past that is the whole take turned down.
	hop = SR // 100
	e = np.array([np.mean(x[i * hop:(i + 1) * hop] ** 2) for i in range(max(1, len(x) // hop))])
	loud = 10 * np.log10(e[e > e.max() * 1e-3].mean() + 1e-12)
	x = x * 10 ** ((loud_db - loud) / 20)
	ceiling = 10 ** (peak_db / 20)
	peak = np.abs(x).max() + 1e-9
	if peak > 2.0 * ceiling:
		x = x * (2.0 * ceiling / peak)
	return ceiling * np.tanh(x / ceiling) if peak > 0.5 * ceiling else x


def ffmpeg():
	found = shutil.which("ffmpeg")
	if found:
		return found
	base = os.path.expandvars(r"%LOCALAPPDATA%\Microsoft\WinGet\Packages")
	for root, _, files in os.walk(base):
		if "ffmpeg.exe" in files:
			return os.path.join(root, "ffmpeg.exe")
	sys.exit("ffmpeg not found")


def write_ogg(x, name):
	tmp = os.path.join(RAW, "_encode.wav")
	sf.write(tmp, x.astype(np.float32), SR, subtype="FLOAT")
	subprocess.run([ffmpeg(), "-v", "error", "-y", "-i", tmp, "-c:a", "libvorbis", "-q:a", "4", os.path.join(OUT, name + ".ogg")], check=True)
	os.remove(tmp)


def clear_old(name):
	for f in os.listdir(OUT):
		if f == name + ".ogg" or (f.startswith(name + "_") and f[len(name) + 1:-4].isdigit() and f.endswith(".ogg")):
			os.remove(os.path.join(OUT, f))


def build(name):
	take, seed, seconds, prompt, picks, cut = SFX[name]
	mode, length = cut[0], cut[1]
	per = cut[2] if len(cut) > 2 else 1
	hp, lp = (cut[3], cut[4]) if len(cut) > 4 else (None, None)
	raws = [band(load(os.path.join(RAW, "%s_v%d.wav" % (take, p))), hp, lp) for p in picks]
	if mode == "onset":
		outs = cut_onsets(raws, length, per)
	elif mode == "chunk":
		outs = [c for x in raws for c in cut_chunks(x, length, per)]
	else:
		outs = [cut_whole(x, length) for x in raws]
	clear_old(name)
	for i, x in enumerate(outs):
		write_ogg(level(x), name if len(outs) == 1 else "%s_%d" % (name, i + 1))
	return len(outs)


def main():
	names = sys.argv[1:] or list(SFX)
	unknown = [n for n in names if n not in SFX]
	if unknown:
		sys.exit("unknown: " + " ".join(unknown))
	for n in names:
		print("ok    %-12s %d file(s)" % (n, build(n)), flush=True)


main()

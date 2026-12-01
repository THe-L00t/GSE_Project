#include "stdafx.h"
#include "Audio.h"

#include <chrono>
#include <cstdio>
#include <string>

#include <fmod.hpp>

#include "Texture.h"

namespace
{
	struct SoundFile
	{
		const char* name;
		float volume;
		bool  ui;          // stays clear of the world's muffle and is not placed in space
	};

	const SoundFile kSounds[SND_COUNT] =
	{
		{ "step_soft",    0.30f, false },
		{ "step_hard",    0.41f, false },
		{ "step_snow",    0.32f, false },
		{ "step_wet",     0.44f, false },
		{ "roll",         0.55f, false },
		{ "swing",        0.50f, false },
		{ "swing_hand",   0.40f, false },
		{ "hit",          0.75f, false },
		{ "hit_final",    0.90f, false },
		{ "release",      0.70f, false },
		{ "player_hurt",  0.80f, false },
		{ "sleep",        0.80f, false },
		{ "wake",         0.70f, false },
		{ "eat",          0.60f, false },
		{ "drink",        0.60f, false },
		{ "herb",         0.85f, false },
		{ "pickup",       0.55f, false },
		{ "relic",        0.75f, false },
		{ "torch",        0.83f, false },
		{ "level_up",     0.85f, false },
		{ "cold",         0.45f, false },
		{ "mite_idle",    0.67f, false },
		{ "mite_alert",   0.60f, false },
		{ "mite_attack",  0.65f, false },
		{ "mite_hurt",    0.55f, false },
		{ "husk_idle",    0.40f, false },
		{ "husk_alert",   0.60f, false },
		{ "husk_attack",  0.65f, false },
		{ "husk_hurt",    0.55f, false },
		{ "boar_idle",    0.45f, false },
		{ "boar_alert",   0.75f, false },
		{ "boar_attack",  0.80f, false },
		{ "boar_hurt",    0.65f, false },
		{ "deer",         0.45f, false },
		{ "well",         0.65f, false },
		{ "forage",       0.55f, false },
		{ "paper",        0.55f, true },
		{ "pencil",       0.50f, true },
		{ "place",        0.55f, true },
		{ "dream",        0.60f, true },
		{ "roast",        1.00f, false },
		{ "build",        0.75f, false },
		{ "jar",          0.83f, false },
		{ "climb",        0.65f, false },
		{ "ui_open",      0.45f, true },
		{ "ui_close",     0.40f, true },
		{ "ui_move",      0.30f, true },
		{ "ui_confirm",   0.45f, true },
		{ "dialog",       0.35f, true },
		{ "objective",    0.45f, true },
		{ "region",       0.70f, true },
	};

	const char* kMusicNames[MUS_COUNT] =
	{
		"bgm_village_day", "bgm_village_night", "bgm_grief", "bgm_road_day", "bgm_road_night", "bgm_town",
		"bgm_ridge", "bgm_city", "bgm_home", "bgm_ending", "bgm_memory", "bgm_combat", "bgm_title", "bgm_opening",
	};

	struct LoopFile
	{
		const char* name;
		bool  placed;      // heard from a point in the world rather than all around
		float nearDist;
		float farDist;
	};

	const LoopFile kLoops[LOOP_COUNT] =
	{
		{ "amb_day",   false, 0.0f, 0.0f },
		{ "amb_night", false, 0.0f, 0.0f },
		{ "amb_rain",  false, 0.0f, 0.0f },
		{ "amb_wind",  false, 0.0f, 0.0f },
		{ "amb_water", false, 0.0f, 0.0f },
		{ "amb_fire",  true,  1.5f, 16.0f },
		{ "amb_spore", false, 0.0f, 0.0f },
		{ "amb_city",  false, 0.0f, 0.0f },
		{ "amb_tree",  false, 0.0f, 0.0f },
		{ "heartbeat", false, 0.0f, 0.0f },
	};

	// A quarter view sees about 20 m of ground top to bottom; a sound fades out a little past the screen's edge.
	const float kNear = 4.0f;
	const float kFar = 34.0f;
	const float kPanLevel = 0.75f;      // how far a placed sound swings to one side; full is too hard at this distance
	const float kMusicGain = 0.55f;
	const float kMusicFadeIn = 2.5f;
	const float kMusicFadeOut = 2.0f;
	const float kLoopFade = 1.5f;
	const FMOD_MODE kPlaced = FMOD_3D | FMOD_3D_LINEARSQUAREROLLOFF;

	const std::chrono::milliseconds kTick(10);
	const float kMaxStep = 0.1f;        // a thread held up for long must not snap every fade at once

	FMOD_VECTOR ToFmod(const Vec3& v)
	{
		FMOD_VECTOR f = { v.x, v.y, v.z };
		return f;
	}

	float EaseLevel(float level, float target, float fadeIn, float fadeOut, float dt)
	{
		if (target > level) return Minf(level + dt / fadeIn, target);
		return Maxf(level - dt / fadeOut, target);
	}

	bool Alive(FMOD::Channel* ch)
	{
		bool playing = false;
		return ch && ch->isPlaying(&playing) == FMOD_OK && playing;
	}
}

Audio::Audio()
{
	FMOD::System* s = nullptr;
	if (FMOD::System_Create(&s) != FMOD_OK || s == nullptr)
	{
		printf("Audio: FMOD could not start, playing silent\n");
		return;
	}
	if (s->init(64, FMOD_INIT_NORMAL | FMOD_INIT_3D_RIGHTHANDED, nullptr) != FMOD_OK)
	{
		s->release();
		printf("Audio: no output device, playing silent\n");
		return;
	}
	engine = s;
	engine->set3DSettings(1.0f, 1.0f, 1.0f);

	engine->createChannelGroup("world", &worldGroup);
	engine->createChannelGroup("music", &musicGroup);
	engine->createChannelGroup("loops", &loopGroup);
	engine->createChannelGroup("sfx", &sfxGroup);
	engine->createChannelGroup("ui", &uiGroup);
	worldGroup->addGroup(musicGroup);
	worldGroup->addGroup(loopGroup);
	worldGroup->addGroup(sfxGroup);

	if (engine->createDSPByType(FMOD_DSP_TYPE_LOWPASS_SIMPLE, &lowpass) == FMOD_OK)
	{
		worldGroup->addDSP(0, lowpass);
		lowpass->setBypass(true);
	}

	// Only the opening cue now, so it is there the moment the film starts; the rest comes in on the sound thread.
	LoadMusic(MUS_OPENING);

	running = true;
	worker = std::thread(&Audio::Run, this);
}

Audio::~Audio()
{
	if (worker.joinable())
	{
		{
			std::lock_guard<std::mutex> hold(lock);
			running = false;
		}
		wake.notify_one();
		worker.join();
	}
	if (engine) engine->release();
}

void Audio::LoadMusic(int i)
{
	std::string path;
	if (!FindDataFile(std::string("Assets/Audio/") + kMusicNames[i] + ".ogg", path)) return;
	FMOD_MODE loop = i == MUS_OPENING ? FMOD_LOOP_OFF : FMOD_LOOP_NORMAL;
	if (engine->createStream(path.c_str(), FMOD_2D | loop, nullptr, &musicSounds[i]) != FMOD_OK) musicSounds[i] = nullptr;
}

void Audio::LoadLoop(int i)
{
	std::string path;
	if (!FindDataFile(std::string("Assets/Audio/") + kLoops[i].name + ".ogg", path)) return;
	FMOD_MODE mode = (kLoops[i].placed ? kPlaced : FMOD_2D) | FMOD_LOOP_NORMAL | FMOD_CREATECOMPRESSEDSAMPLE;
	if (engine->createSound(path.c_str(), mode, nullptr, &loopSounds[i]) != FMOD_OK)
	{
		loopSounds[i] = nullptr;
		return;
	}
	if (kLoops[i].placed) loopSounds[i]->set3DMinMaxDistance(kLoops[i].nearDist, kLoops[i].farDist);
}

void Audio::LoadSound(int i)
{
	std::string path;
	std::string base = std::string("Assets/Audio/") + kSounds[i].name;
	for (int v = 0; v <= kMaxVariants && variants[i] < kMaxVariants; ++v)
	{
		std::string name = v == 0 ? base + ".ogg" : base + "_" + std::to_string(v) + ".ogg";
		FMOD::Sound* snd = nullptr;
		if (!FindDataFile(name, path) || engine->createSound(path.c_str(), kPlaced | FMOD_LOOP_OFF, nullptr, &snd) != FMOD_OK) continue;
		snd->set3DMinMaxDistance(kNear, kFar);
		sounds[i][variants[i]++] = snd;
	}
}

bool Audio::LoadNext()
{
	// Music first (the title's follows the film), then the beds, then the one-shots: a file or a set a pass.
	int step = loadStep++;
	if (step < MUS_COUNT)
	{
		if (step != MUS_OPENING) LoadMusic(step);
		return true;
	}
	step -= MUS_COUNT;
	if (step < LOOP_COUNT)
	{
		LoadLoop(step);
		return true;
	}
	step -= LOOP_COUNT;
	if (step < SND_COUNT)
	{
		LoadSound(step);
		return true;
	}

	int soundFiles = 0, musicFiles = 0, loopFiles = 0;
	for (int i = 0; i < SND_COUNT; ++i) soundFiles += variants[i];
	for (int i = 0; i < MUS_COUNT; ++i) musicFiles += musicSounds[i] ? 1 : 0;
	for (int i = 0; i < LOOP_COUNT; ++i) loopFiles += loopSounds[i] ? 1 : 0;
	printf("Audio: %d sound files, %d of %d music, %d of %d loops from Assets/Audio\n",
		   soundFiles, musicFiles, (int)MUS_COUNT, loopFiles, (int)LOOP_COUNT);
	return false;
}

FMOD::Channel* Audio::Start(int id, float volume, float pitch)
{
	if (!engine || id < 0 || id >= SND_COUNT || variants[id] == 0) return nullptr;

	// One sweep that lands on three mites is one blow to the ear, not three stacked into a clip.
	if (clock - lastPlayed[id] < 0.05f) return nullptr;
	lastPlayed[id] = clock;

	// Never the same take twice running: a repeated footstep or blow is what gives a loop away.
	int n = variants[id];
	int v = rng.RangeInt(0, n - 1);
	if (n > 1 && v == lastVariant[id]) v = (v + 1) % n;
	lastVariant[id] = v;

	FMOD::Channel* ch = nullptr;
	if (engine->playSound(sounds[id][v], kSounds[id].ui ? uiGroup : sfxGroup, true, &ch) != FMOD_OK || ch == nullptr) return nullptr;

	if (!kSounds[id].ui) pitch *= rng.Range(0.96f, 1.04f);
	ch->setVolume(volume * kSounds[id].volume);
	ch->setPitch(pitch);
	return ch;
}

void Audio::Post(const Shot& shot)
{
	if (!engine) return;
	{
		std::lock_guard<std::mutex> hold(lock);
		posted.push_back(shot);
	}
	wake.notify_one();
}

void Audio::Play(int id, float volume, float pitch)
{
	Shot s;
	s.id = id;
	s.volume = volume;
	s.pitch = pitch;
	Post(s);
}

void Audio::PlayAt(int id, const Vec3& pos, float volume, float pitch)
{
	Shot s;
	s.id = id;
	s.pos = pos;
	s.volume = volume;
	s.pitch = pitch;
	s.placed = true;
	Post(s);
}

void Audio::SetListener(const Vec3& listener, float viewYaw)
{
	std::lock_guard<std::mutex> hold(lock);
	asked.listener = listener;
	asked.viewYaw = viewYaw;
}

void Audio::SetMusic(int id)
{
	std::lock_guard<std::mutex> hold(lock);
	asked.music = (id >= 0 && id < MUS_COUNT) ? id : MUS_NONE;
}

void Audio::SetLoop(int id, float volume)
{
	if (id < 0 || id >= LOOP_COUNT) return;
	std::lock_guard<std::mutex> hold(lock);
	asked.loopTargets[id] = Saturatef(volume);
}

void Audio::SetLoopAt(int id, float volume, const Vec3& pos)
{
	if (id < 0 || id >= LOOP_COUNT) return;
	std::lock_guard<std::mutex> hold(lock);
	asked.loopTargets[id] = Saturatef(volume);
	asked.loopPos[id] = pos;
}

void Audio::SetMuffle(float amount)
{
	std::lock_guard<std::mutex> hold(lock);
	asked.muffle = Saturatef(amount);
}

void Audio::SetVolumes(float master, float musicVolume, float effects)
{
	std::lock_guard<std::mutex> hold(lock);
	asked.master = master;
	asked.musicVolume = musicVolume;
	asked.effects = effects;
}

void Audio::Run()
{
	typedef std::chrono::steady_clock Clock;

	std::vector<Shot> shots;
	Request want;
	Clock::time_point last = Clock::now();
	bool loading = true;

	std::unique_lock<std::mutex> hold(lock);
	while (running)
	{
		// A pass every tick for the fades, and at once when a sound is asked for, so a blow is not heard late.
		// While files are still coming in, the passes do not wait: one is loaded after each.
		wake.wait_until(hold, loading ? last : last + kTick, [this]() { return !running || !posted.empty(); });
		if (!running) break;
		shots.swap(posted);
		want = asked;
		hold.unlock();

		Clock::time_point now = Clock::now();
		float dt = Minf(std::chrono::duration<float>(now - last).count(), kMaxStep);
		last = now;
		Mix(dt, want, shots);
		shots.clear();
		if (loading) loading = LoadNext();

		hold.lock();
	}
}

void Audio::Mix(float dt, const Request& want, const std::vector<Shot>& shots)
{
	clock += dt;

	FMOD::ChannelGroup* top = nullptr;
	if (engine->getMasterChannelGroup(&top) == FMOD_OK && top) top->setVolume(want.master);
	musicGroup->setVolume(want.musicVolume * kMusicGain);
	loopGroup->setVolume(want.effects);
	sfxGroup->setVolume(want.effects);
	uiGroup->setVolume(want.effects);

	FMOD_VECTOR ear = ToFmod(want.listener + Vec3(0.0f, 1.0f, 0.0f));
	FMOD_VECTOR still = { 0.0f, 0.0f, 0.0f };
	FMOD_VECTOR forward = { -sinf(want.viewYaw), 0.0f, -cosf(want.viewYaw) };
	FMOD_VECTOR up = { 0.0f, 1.0f, 0.0f };
	engine->set3DListenerAttributes(0, &ear, &still, &forward, &up);

	for (size_t i = 0; i < shots.size(); ++i)
	{
		const Shot& s = shots[i];
		FMOD::Channel* ch = Start(s.id, s.volume, s.pitch);
		if (!ch) continue;
		if (s.placed)
		{
			FMOD_VECTOR p = ToFmod(s.pos + Vec3(0.0f, 1.0f, 0.0f));
			ch->set3DAttributes(&p, &still);
			ch->set3DLevel(kPanLevel);
		}
		else
		{
			ch->setMode(FMOD_2D);
		}
		ch->setPaused(false);
	}

	// Every track keeps its own place: one faded out and asked for again comes back where it was.
	for (int i = 0; i < MUS_COUNT; ++i)
	{
		// The opening cue is in time with the film: it comes in at full at once, and once over it is not begun again.
		bool once = i == MUS_OPENING;
		if (once && i == want.music)
			musicLevels[i] = 1.0f;
		else
			musicLevels[i] = EaseLevel(musicLevels[i], i == want.music ? 1.0f : 0.0f, kMusicFadeIn, kMusicFadeOut, dt);
		if (musicLevels[i] > 0.0f && !Alive(musicChannels[i]) && musicSounds[i] && !(once && openingPlayed))
		{
			musicChannels[i] = nullptr;
			if (engine->playSound(musicSounds[i], musicGroup, true, &musicChannels[i]) == FMOD_OK && musicChannels[i])
			{
				musicChannels[i]->setVolume(once ? 1.0f : 0.0f);
				musicChannels[i]->setPaused(false);
				if (once) openingPlayed = true;
			}
		}
		if (!musicChannels[i]) continue;

		if (musicLevels[i] <= 0.0f)
		{
			musicChannels[i]->stop();
			musicChannels[i] = nullptr;
		}
		else
		{
			float k = musicLevels[i];
			musicChannels[i]->setVolume(k * k * (3.0f - 2.0f * k));
		}
	}

	for (int i = 0; i < LOOP_COUNT; ++i)
	{
		loopLevels[i] = EaseLevel(loopLevels[i], want.loopTargets[i], kLoopFade, kLoopFade, dt);
		if (loopLevels[i] > 0.001f && !Alive(loopChannels[i]) && loopSounds[i])
		{
			loopChannels[i] = nullptr;
			if (engine->playSound(loopSounds[i], loopGroup, true, &loopChannels[i]) == FMOD_OK && loopChannels[i])
			{
				// Started somewhere along, so two beds that begin together do not breathe in step.
				unsigned int length = 0;
				if (loopSounds[i]->getLength(&length, FMOD_TIMEUNIT_MS) == FMOD_OK && length > 0)
					loopChannels[i]->setPosition((unsigned int)(rng.Unit() * (float)length), FMOD_TIMEUNIT_MS);
				loopChannels[i]->setVolume(0.0f);
				if (kLoops[i].placed) loopChannels[i]->set3DLevel(kPanLevel);
				loopChannels[i]->setPaused(false);
			}
		}
		if (!loopChannels[i]) continue;

		if (loopLevels[i] <= 0.001f)
		{
			loopChannels[i]->stop();
			loopChannels[i] = nullptr;
			continue;
		}
		loopChannels[i]->setVolume(loopLevels[i]);
		if (kLoops[i].placed)
		{
			FMOD_VECTOR p = ToFmod(want.loopPos[i] + Vec3(0.0f, 1.0f, 0.0f));
			loopChannels[i]->set3DAttributes(&p, &still);
		}
	}

	if (lowpass)
	{
		bool clear = want.muffle < 0.01f;
		lowpass->setBypass(clear);
		if (!clear) lowpass->setParameterFloat(FMOD_DSP_LOWPASS_SIMPLE_CUTOFF, 22000.0f * powf(600.0f / 22000.0f, want.muffle));
	}

	engine->update();
}

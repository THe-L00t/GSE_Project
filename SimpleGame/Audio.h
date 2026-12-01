#pragma once

#include <condition_variable>
#include <mutex>
#include <thread>
#include <vector>

#include "Math3D.h"
#include "Random.h"

namespace FMOD
{
	class System;
	class Sound;
	class Channel;
	class ChannelGroup;
	class DSP;
}

// One-shots. Files are Assets/Audio/<name>.ogg, or <name>_1.ogg, <name>_2.ogg ... picked at random.
enum SoundId
{
	SND_STEP_SOFT,
	SND_STEP_HARD,
	SND_STEP_SNOW,
	SND_STEP_WET,
	SND_ROLL,
	SND_SWING,
	SND_SWING_HAND,
	SND_HIT,
	SND_HIT_FINAL,
	SND_RELEASE,
	SND_PLAYER_HURT,
	SND_SLEEP,
	SND_WAKE,
	SND_EAT,
	SND_DRINK,
	SND_HERB,
	SND_PICKUP,
	SND_RELIC,
	SND_TORCH,
	SND_LEVEL_UP,
	SND_COLD,
	SND_MITE_IDLE,
	SND_MITE_ALERT,
	SND_MITE_ATTACK,
	SND_MITE_HURT,
	SND_HUSK_IDLE,
	SND_HUSK_ALERT,
	SND_HUSK_ATTACK,
	SND_HUSK_HURT,
	SND_BOAR_IDLE,
	SND_BOAR_ALERT,
	SND_BOAR_ATTACK,
	SND_BOAR_HURT,
	SND_DEER,
	SND_WELL,
	SND_FORAGE,
	SND_PAPER,
	SND_PENCIL,
	SND_PLACE,
	SND_DREAM,
	SND_ROAST,
	SND_BUILD,
	SND_JAR,
	SND_CLIMB,
	SND_UI_OPEN,
	SND_UI_CLOSE,
	SND_UI_MOVE,
	SND_UI_CONFIRM,
	SND_DIALOG,
	SND_OBJECTIVE,
	SND_REGION,
	SND_COUNT
};

enum MusicId
{
	MUS_NONE = -1,
	MUS_VILLAGE_DAY,
	MUS_VILLAGE_NIGHT,
	MUS_GRIEF,
	MUS_ROAD_DAY,
	MUS_ROAD_NIGHT,
	MUS_TOWN,
	MUS_RIDGE,
	MUS_CITY,
	MUS_HOME,
	MUS_ENDING,
	MUS_MEMORY,
	MUS_COMBAT,
	MUS_TITLE,
	MUS_OPENING,     // the cue under the opening cinema: starts at once, plays once
	MUS_COUNT
};

// Beds that run while asked for, each eased toward the level set every frame.
enum LoopId
{
	LOOP_DAY,
	LOOP_NIGHT,
	LOOP_RAIN,
	LOOP_WIND,
	LOOP_WATER,
	LOOP_FIRE,
	LOOP_SPORE,
	LOOP_CITY,
	LOOP_TREE,
	LOOP_HEART,
	LOOP_COUNT
};

// The engine starts with the opening cue alone; every other file is loaded on the sound thread while the film plays,
// a file a pass. After the constructor FMOD is touched only on that thread, and the calls below just leave word for
// it. A sound asked for before its file is in is not heard.
class Audio
{
public:
	Audio();
	~Audio();

	bool Ready() const { return engine != nullptr; }

	// Once a frame: the ear stands at the player and faces up the screen.
	void SetListener(const Vec3& listener, float viewYaw);

	void Play(int id, float volume = 1.0f, float pitch = 1.0f);
	void PlayAt(int id, const Vec3& pos, float volume = 1.0f, float pitch = 1.0f);

	void SetMusic(int id);
	int  Music() const { return asked.music; }

	void SetLoop(int id, float volume);
	void SetLoopAt(int id, float volume, const Vec3& pos);

	void SetMuffle(float amount);   // [0,1]: the world heard through sleep, the UI stays clear
	void SetVolumes(float master, float musicVolume, float effects);

private:
	static const int kMaxVariants = 6;

	struct Shot
	{
		int   id = 0;
		Vec3  pos;
		float volume = 1.0f;
		float pitch = 1.0f;
		bool  placed = false;
	};

	// What the game wants heard. The game writes it, the sound thread takes a copy each pass.
	struct Request
	{
		Vec3  listener;
		float viewYaw = 0.0f;
		int   music = MUS_NONE;
		float loopTargets[LOOP_COUNT] = {};
		Vec3  loopPos[LOOP_COUNT];
		float muffle = 0.0f;
		float master = 1.0f;
		float musicVolume = 1.0f;
		float effects = 1.0f;
	};

	void Post(const Shot& shot);
	void Run();
	void Mix(float dt, const Request& want, const std::vector<Shot>& shots);
	FMOD::Channel* Start(int id, float volume, float pitch);
	void LoadMusic(int i);
	void LoadLoop(int i);
	void LoadSound(int i);
	bool LoadNext();   // false once everything has been tried

	// ---- the sound thread's own, once it has started ----

	FMOD::System*       engine = nullptr;
	FMOD::ChannelGroup* worldGroup = nullptr;
	FMOD::ChannelGroup* musicGroup = nullptr;
	FMOD::ChannelGroup* loopGroup = nullptr;
	FMOD::ChannelGroup* sfxGroup = nullptr;
	FMOD::ChannelGroup* uiGroup = nullptr;
	FMOD::DSP*          lowpass = nullptr;

	FMOD::Sound* sounds[SND_COUNT][kMaxVariants] = {};
	int          variants[SND_COUNT] = {};
	int          lastVariant[SND_COUNT] = {};
	float        lastPlayed[SND_COUNT] = {};
	float        clock = 1.0f;

	FMOD::Sound*   musicSounds[MUS_COUNT] = {};
	FMOD::Channel* musicChannels[MUS_COUNT] = {};
	float          musicLevels[MUS_COUNT] = {};
	bool           openingPlayed = false;

	FMOD::Sound*   loopSounds[LOOP_COUNT] = {};
	FMOD::Channel* loopChannels[LOOP_COUNT] = {};
	float          loopLevels[LOOP_COUNT] = {};

	int loadStep = 0;
	Rng rng{ 0xA0D10ULL };

	// ---- shared with the game, under the lock ----

	std::mutex              lock;
	std::condition_variable wake;
	std::vector<Shot>       posted;
	Request                 asked;
	bool                    running = false;
	std::thread             worker;
};

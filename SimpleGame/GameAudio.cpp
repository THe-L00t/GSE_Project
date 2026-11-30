#include "stdafx.h"
#include "Game.h"

#include <cstring>

namespace
{
	const float kSinkTime = 2.2f;          // the long sleep's fade to dark (GameCombat.cpp)
	const float kFightRange = 18.0f;
	const float kFightHold = 4.0f;
	const float kChatterRange = 18.0f;
	const float kFireRange = 14.0f;
	const float kLowHealth = 1.0f / 3.0f;  // the red edge starts to pulse here too

	const int kIdleSound[ENEMY_TYPE_COUNT] = { SND_MITE_IDLE, SND_HUSK_IDLE, SND_BOAR_IDLE };

	bool Night(float timeOfDay)
	{
		return timeOfDay < 0.22f || timeOfDay > 0.78f;
	}

	// 1 in full day, 0 at night, eased through dawn and dusk.
	float Daylight(float timeOfDay)
	{
		return SmoothStep(0.18f, 0.28f, timeOfDay) * (1.0f - SmoothStep(0.74f, 0.84f, timeOfDay));
	}

	bool StartsWith(const std::string& s, const char* prefix)
	{
		return s.compare(0, strlen(prefix), prefix) == 0;
	}
}

bool Game::InFight() const
{
	if (level != LEVEL_ROUTE || deathTimer >= 0.0f) return false;
	std::vector<EnemyActor*> enemies = LiveEnemies();
	for (size_t i = 0; i < enemies.size(); ++i)
	{
		const EnemyActor& e = *enemies[i];
		if (!e.alive || e.state == ENEMY_IDLE) continue;
		if (DistXZ(e.Position(), player->Position()) < kFightRange) return true;
	}
	return false;
}

int Game::RegionMusic() const
{
	if (level == LEVEL_VILLAGE)
	{
		// The first day is hers; the morning she does not wake, and the leaving after it, are the letter's.
		if (day >= 2) return MUS_GRIEF;
		return (tutorial >= TUT_DUSK || Night(timeOfDay)) ? MUS_VILLAGE_NIGHT : MUS_VILLAGE_DAY;
	}

	// From the night the home is whole until its title has gone.
	if (settled && settleCardTimer != -1.0f) return MUS_ENDING;

	const StorySites& s = routeMap.Sites();
	const Vec3& pos = player->Position();
	if (DistXZ(pos, s.root) < kSanctuaryRadius + 10.0f) return MUS_HOME;
	if (SporeField(pos) > 1.15f) return MUS_CITY;
	if (DistXZ(pos, s.ridge) < 30.0f) return MUS_RIDGE;
	if (townReached && pos.z > kTownGateZ - 12.0f && pos.z < kTownGateZ + 60.0f) return MUS_TOWN;
	return Night(timeOfDay) ? MUS_ROAD_NIGHT : MUS_ROAD_DAY;
}

void Game::PlayStep()
{
	const Vec3& pos = player->Position();
	int id = SND_STEP_SOFT;
	if (snowCover > 0.3f) id = SND_STEP_SNOW;
	else if (wetness > 0.35f) id = SND_STEP_WET;
	else if (level == LEVEL_ROUTE && (UrbanAt(pos.x, pos.z) > 0.4f || fabsf(pos.x - RoadCenter(pos.z)) < kMainRoadHalf))
		id = SND_STEP_HARD;
	audio.Play(id);
}

void Game::PlayChatter()
{
	// Now and then one creature close by makes itself heard: mites tick, husks breathe, a boar asleep at its post snores.
	std::vector<EnemyActor*> enemies = LiveEnemies();
	std::vector<EnemyActor*> near;
	for (size_t i = 0; i < enemies.size(); ++i)
	{
		const EnemyActor& e = *enemies[i];
		if (!e.alive || DistXZ(e.Position(), player->Position()) > kChatterRange) continue;
		if (e.type == ENEMY_MOSS_BOAR && (e.state != ENEMY_IDLE || !(e.guarding || e.holdsPlace))) continue;
		near.push_back(enemies[i]);
	}
	if (near.empty()) return;

	const EnemyActor& e = *near[soundRng.RangeInt(0, (int)near.size() - 1)];
	audio.PlayAt(kIdleSound[e.type], e.Position(), e.state == ENEMY_IDLE ? 0.8f : 1.0f);
}

void Game::UpdateSound(float dt)
{
	if (!audio.Ready()) return;

	// Under the title the ear goes where the view drifts, so the pond swells as it passes over.
	Vec3 pos = onTitle ? camera->Position() : player->Position();
	bool paused = MenuOpen() || (level == LEVEL_ROUTE && DialogOpen()) || hitStop > 0.0f;
	bool awake = deathTimer < 0.0f;

	if (onTitle)
	{
		// Nothing has begun yet; the place's bell waits for play.
		heard.level = level;
		heard.tutorial = tutorial;
		heard.guide = guide;
	}
	else if (!heard.started)
	{
		heard.started = true;
		heard.level = level;
		heard.tutorial = tutorial;
		heard.guide = guide;
		heard.walkPhase = player->walkPhase;
		audio.Play(SND_REGION);
	}

	// ---- what changed -------------------------------------------------------------------------------------------

	if (level != heard.level)
	{
		heard.level = level;
		heard.guide = guide;
		audio.Play(SND_REGION);
	}
	if (townCardTimer >= 0.0f && heard.townCard < 0.0f) audio.Play(SND_REGION);
	if (settleCardTimer >= 0.0f && heard.settleCard < 0.0f) audio.Play(SND_REGION);
	heard.townCard = townCardTimer;
	heard.settleCard = settleCardTimer;

	if (level == LEVEL_VILLAGE && tutorial != heard.tutorial && tutorial != TUT_DONE) audio.Play(SND_OBJECTIVE);
	if (level == LEVEL_ROUTE && guide != heard.guide) audio.Play(SND_OBJECTIVE);
	heard.tutorial = tutorial;
	heard.guide = guide;

	// The village night: lying down, and the morning after.
	if (sleepTimer >= 0.0f && heard.sleep < 0.0f) audio.Play(SND_SLEEP);
	heard.sleep = sleepTimer;

	int panels = (bagOpen ? 1 : 0) + (journalOpen ? 1 : 0) + (mapOpen ? 1 : 0) + (optionsOpen ? 1 : 0)
			   + (statPanelOpen ? 1 : 0) + (packOpen ? 1 : 0) + (letterOpen ? 1 : 0);
	if (panels > heard.panels) audio.Play((mapOpen || letterOpen) ? SND_PAPER : SND_UI_OPEN);
	else if (panels < heard.panels) audio.Play(SND_UI_CLOSE);
	heard.panels = panels;
	if (journalPage != heard.journalPage) audio.Play(SND_UI_MOVE);
	heard.journalPage = journalPage;

	bool dialog = DialogOpen();
	if (dialog && !heard.dialog)
	{
		if (ReadingMemo())
		{
			// Her map slides in beside the note, and the place it names is ringed.
			audio.Play(SND_PAPER);
			if (memoMap > MEMO_ROAD) audio.Play(SND_PLACE);
		}
		else if (StartsWith(dialogSpeaker, "꿈 조각"))
			audio.Play(SND_DREAM);
		else
			audio.Play(SND_DIALOG);
	}
	else if (dialog && dialogIndex != heard.dialogIndex)
	{
		audio.Play(SND_DIALOG);
	}
	heard.dialog = dialog;
	heard.dialogIndex = dialogIndex;

	// A find held up mid-screen while its owner is told.
	if (showcaseRelic >= 0 && heard.showcase < 0) audio.Play(SND_DREAM, 0.8f);
	heard.showcase = showcaseRelic;

	// ---- the body and what is near it ----------------------------------------------------------------------------

	if (!paused && awake)
	{
		// Two steps to each turn of the walk; the roll carries its own sound.
		float step = kPi;
		if (player->walkPhase > heard.walkPhase && player->rollTimer <= 0.0f &&
			floorf(player->walkPhase / step) != floorf(heard.walkPhase / step))
			PlayStep();

		heard.chatter -= dt;
		if (heard.chatter <= 0.0f)
		{
			heard.chatter = soundRng.Range(2.5f, 5.5f);
			if (level == LEVEL_ROUTE) PlayChatter();
		}

		heard.deerChime -= dt;
		if (deer && heard.deerChime <= 0.0f)
		{
			heard.deerChime = soundRng.Range(2.2f, 3.6f);
			if (DistXZ(deer->Position(), pos) < 30.0f) audio.PlayAt(SND_DEER, deer->Position());
		}

		heard.shiver -= dt;
		if (heard.shiver <= 0.0f)
		{
			heard.shiver = soundRng.Range(5.0f, 8.0f);
			if (level == LEVEL_ROUTE && warmthActive && warmthMeter < 25.0f) audio.Play(SND_COLD);
		}
	}
	heard.walkPhase = player->walkPhase;

	// ---- music ---------------------------------------------------------------------------------------------------

	heard.combatHold = InFight() ? kFightHold : Maxf(heard.combatHold - dt, 0.0f);
	bool dreaming = dialog && StartsWith(dialogSpeaker, "꿈 조각");
	std::string voice = NarrationSpeaker();
	bool recalling = voice == "하율" || voice == "기억 속 할머니";

	int music = RegionMusic();
	if (onTitle)
	{
		// The film's own cue while it plays (and through its fade, unless skipped); silence while it loads.
		if (CinemaShown() && !cinemaSkipped)
			music = cinemaStarted ? MUS_OPENING : MUS_NONE;
		else
			music = MUS_TITLE;
	}
	else if (music != MUS_ENDING && music != MUS_HOME)
	{
		if (dreaming) music = MUS_MEMORY;
		else if (heard.combatHold > 0.0f) music = MUS_COMBAT;
		else if (recalling) music = MUS_MEMORY;
	}
	audio.SetMusic(music);

	// ---- beds ------------------------------------------------------------------------------------------------------

	float daylight = Daylight(timeOfDay);
	float field = level == LEVEL_ROUTE ? SporeField(pos) : 1.0f;
	float city = Saturatef((field - 1.0f) / 0.5f);
	float tree = level == LEVEL_ROUTE ? 1.0f - SmoothStep(kSanctuaryRadius - 6.0f, kSanctuaryRadius + 14.0f, DistXZ(pos, routeMap.Sites().root)) : 0.0f;
	float winter = seasonWeight[SEASON_WINTER];
	float open = (1.0f - city) * (1.0f - 0.6f * tree);

	audio.SetLoop(LOOP_DAY, daylight * (1.0f - rainLevel) * (1.0f - 0.5f * snowLevel) * open * 0.8f);
	audio.SetLoop(LOOP_NIGHT, (1.0f - daylight) * (1.0f - 0.7f * rainLevel) * (1.0f - winter) * open * 0.7f);
	audio.SetLoop(LOOP_RAIN, rainLevel * 0.9f);
	audio.SetLoop(LOOP_WIND, Saturatef(windLevel * 0.9f + snowLevel * 0.35f));

	const WaterActor* pond = level == LEVEL_VILLAGE ? water : reservoir;
	float shore = pond ? pond->ShoreDistance(pos) : 1000.0f;
	audio.SetLoop(LOOP_WATER, (1.0f - SmoothStep(1.0f, 14.0f, shore)) * 0.8f);

	Vec3 fireAt;
	bool fire = false;
	if (level == LEVEL_ROUTE)
	{
		fire = NearLantern(pos, kFireRange, &fireAt);
	}
	else
	{
		std::vector<LanternActor*> lanterns;
		SceneGraph::Collect(scene.Root(), ACTOR_LANTERN, lanterns);
		for (size_t i = 0; i < lanterns.size() && !fire; ++i)
		{
			if (!lanterns[i]->visible || DistXZ(lanterns[i]->WorldPosition(), pos) > kFireRange) continue;
			fireAt = lanterns[i]->WorldPosition();
			fire = true;
		}
	}
	audio.SetLoopAt(LOOP_FIRE, fire ? 0.8f : 0.0f, fireAt);

	audio.SetLoop(LOOP_SPORE, SmoothStep(0.35f, 0.9f, sporeExposure) * 0.7f);
	audio.SetLoop(LOOP_CITY, city * 0.8f);
	audio.SetLoop(LOOP_TREE, tree * 0.8f);

	float maxHealth = MaxHealth(stats);
	float low = (level == LEVEL_ROUTE && awake && health < maxHealth * kLowHealth) ? 1.0f - health / (maxHealth * kLowHealth) : 0.0f;
	audio.SetLoop(LOOP_HEART, low > 0.0f ? 0.4f + 0.6f * low : 0.0f);

	// Heard through sleep: thick spores close the ears, and sinking into the long sleep closes them most.
	float muffle = SmoothStep(0.6f, 1.0f, sporeExposure) * 0.6f;
	if (!awake) muffle = Maxf(muffle, Saturatef(deathTimer / kSinkTime));
	audio.SetMuffle(muffle);

	audio.SetListener(pos, camera->Yaw());
}

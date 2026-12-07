#include "stdafx.h"
#include "Game.h"

#include <algorithm>
#include <cstdio>
#include <ctime>

#include "Models.h"

namespace
{
	const float kWalkSpeed = 4.2f;
	const float kRollSpeed = 12.0f;
	const float kRollCooldown = 0.70f;
	const float kTitleDuration = 8.0f;
	const float kFarView = 20.0f;      // the usual quarter view, and the furthest out
	const float kNearView = 8.0f;
	const float kTreeView = 30.0f;     // the furthest the view draws back to take in the great tree
	const float kLoadBudgetMs = 4.0f;  // GPU uploads a frame while the opening film covers the loading
}

Game::Game(Renderer* r)
	: renderer(r)
{
	weatherRng = Rng(MixSeed((uint64_t)std::time(nullptr) ^ 0x5EA5011ULL));
	season = weatherRng.RangeInt(0, SEASON_COUNT - 1);
	for (int i = 0; i < SEASON_COUNT; ++i) seasonWeight[i] = i == season ? 1.0f : 0.0f;
	if (season == SEASON_WINTER) snowCover = 0.2f;

	LoadOptions();

	worldNode = scene.Root()->AddChild(new Actor(ACTOR_NODE));

	player = scene.Root()->AddChild(new PlayerActor());
	player->SetPosition(Vec3(2.0f, 0.0f, 1.5f));
	player->SetYaw(kPi);

	camera = scene.Root()->AddChild(new CameraActor());
	camera->SetPosition(player->Position());

	BuildVillage();

	// The opening film plays before the title when its frames are there; without it the title waits for the models.
	cinemaOn = cinema.Open("Assets/Cinema", 995, 24.0f);
	if (!cinemaOn) renderer->FinishLoading();
}

void Game::Update(float dt, const bool* keys)
{
	// The models come in under the film a little each frame; once it no longer covers the screen, the rest is
	// waited for.
	if (!renderer->Loaded())
	{
		if (CinemaPlaying()) renderer->PumpLoading(kLoadBudgetMs);
		else renderer->FinishLoading();
	}

	UpdateSound(dt);
	if (messageTimer > 0.0f) messageTimer -= dt;

	// Before play begins the village only breathes under the title.
	if (onTitle)
	{
		// The village behind the title already breathes under the film; its name waits for the film to end.
		UpdateCinema(dt);
		UpdateTitle(dt);
		if (!CinemaShown() && monitorAsk == 0) monitorAsk = 1;
		if (CinemaPlaying() || monitorAsk == 1) titleTime = 0.0f;
		return;
	}

	// Panels pause the world so choices can be made calmly. Behind her spread-out map, the scene still eases
	// into her pencil, and the mark where Hayul stands still pulses.
	if (MenuOpen())
	{
		if (mapOpen)
		{
			time += dt;
			UpdateScreenFx(dt);
		}
		return;
	}

	// On the road a story beat holds the world still like a panel; the dream on screen still eases in, and the
	// view still turns to the place a note names.
	if (level == LEVEL_ROUTE && DialogOpen())
	{
		time += dt;
		prompt = "[E]  계속";
		UpdateScreenFx(dt);
		UpdateCamera(dt);
		return;
	}

	// A landed blow holds the world still for a moment; drawing carries on, so the frozen frame reads.
	if (hitStop > 0.0f)
	{
		hitStop -= dt;
		return;
	}

	time += dt;
	levelTimer += dt;
	++tick;

	timeOfDay += (dt * timeScale) / dayLength;
	while (timeOfDay >= 1.0f)
	{
		timeOfDay -= 1.0f;
		AdvanceDay();
	}
	UpdateWeather(dt);

	if (level == LEVEL_VILLAGE)
		UpdateVillage(dt, keys);
	else
		UpdateRoute(dt, keys);

	// Before the effects, which read the pipe's tip off the posed hand.
	UpdateAnimations(dt);
	UpdateSurvival(dt);
	UpdateScreenFx(dt);
	UpdateFootprints();
	UpdateWorldFx(dt);
	UpdateWisps(dt);
	UpdateCamera(dt);
	scene.RemoveDestroyed();
}

void Game::UpdatePlayer(float dt, const bool* keys)
{
	PlayerActor& p = *player;

	// Camera relative: W always moves up the screen.
	float camYaw = camera->Yaw();
	Vec3 forward(-sinf(camYaw), 0.0f, -cosf(camYaw));
	Vec3 right(cosf(camYaw), 0.0f, -sinf(camYaw));

	Vec3 wish;
	if (keys['w']) wish = wish + forward;
	if (keys['s']) wish = wish - forward;
	if (keys['d']) wish = wish + right;
	if (keys['a']) wish = wish - right;

	float wishLen = Length(wish);
	if (wishLen > 0.001f) wish = wish * (1.0f / wishLen);
	walkDir = wishLen > 0.001f ? wish : Vec3();

	if (p.rollCooldown > 0.0f) p.rollCooldown -= dt;

	Vec3 pos = p.Position();
	if (p.rollTimer > 0.0f)
	{
		// The roll commits to its direction; steering during it would rob the weight.
		p.rollTimer -= dt;
		float k = Saturatef(p.rollTimer / kRollTime);
		float speed = kRollSpeed * (0.35f + 0.65f * k);
		pos = pos + p.rollDir * (speed * dt);
		p.rollAngle += dt / kRollTime * 2.0f * kPi;
		if (p.rollTimer <= 0.0f)
		{
			p.rollTimer = 0.0f;
			p.rollAngle = 0.0f;
		}
	}
	else if (wishLen > 0.001f)
	{
		float speed = kWalkSpeed * MoveSpeedScale(stats) * (p.swingTimer > 0.0f ? 0.7f : 1.0f) * (foodMeter <= 0.0f ? 0.85f : 1.0f);

		// Out on the road the weather pushes back: deep snow drags, a headwind holds you, a tailwind helps a little.
		if (level == LEVEL_ROUTE)
		{
			float against = WindAgainst(wish);
			if (against < 0.0f) against *= 0.5f;
			speed *= (1.0f - 0.2f * snowCover) * (1.0f - 0.3f * windLevel * against);
		}
		pos = pos + wish * (speed * dt);
		// Mid-swing the body keeps facing where the blow was aimed; only the feet go on the way they were going.
		if (p.swingTimer <= 0.0f) p.SetYaw(atan2f(wish.x, wish.z));
		p.walkPhase += dt * 9.0f;
	}
	else
	{
		p.walkPhase = Approach(p.walkPhase, 0.0f, 6.0f, dt);
	}

	pos.y = 0.0f;
	p.SetPosition(pos);
}

void Game::UpdateCamera(float dt)
{
	// A note naming a place turns the view to it, centred, while the note is read, then back to Hayul once it
	// closes; both ways eased, over about seven tenths of a second.
	bool reading = ReadingMemo() && memoMap > MEMO_ROAD;
	if (reading) panMemo = memoMap;
	placePan = Saturatef(placePan + (reading ? dt : -dt) * 1.4f);
	if (placePan <= 0.0f) panMemo = -1;

	Vec3 target = player->Position();
	float height = viewHeight;

	// The great tree stands far taller than the quarter view. Near it the view draws back and up until it takes
	// in the tree from its roots to its crown, with Hayul kept near the bottom; zoomed in close, it stays on Hayul.
	const Vec3& at = player->Position();
	bool nearTree = level == LEVEL_ROUTE && DistXZ(at, routeMap.Sites().root) < kSanctuaryRadius + 12.0f;
	treeView = Saturatef(treeView + (nearTree ? dt : -dt) * 0.6f);
	float pull = SmoothStep(0.0f, 1.0f, treeView) * SmoothStep(kNearView + 4.0f, kFarView, viewHeight);
	if (pull > 0.0f)
	{
		// Heights on screen, measured up from the tree's foot: the ground rises half a metre for each metre
		// away from the eye, and anything standing up by cos(elevation) per metre of its height.
		float yaw = camera->Yaw();
		Vec3 away(-sinf(yaw), 0.0f, -cosf(yaw));
		float sinEl = sinf(camera->elevation);
		Vec3 fromRoot = at - routeMap.Sites().root;
		float feet = sinEl * (fromRoot.x * away.x + fromRoot.z * away.z);
		float low = Minf(feet - 3.5f, -4.5f);
		float high = Maxf(feet + 3.0f, ModelOccluder(MODEL_GREAT_TREE).height * cosf(camera->elevation) + 1.0f);
		float span = Clampf(high - low, viewHeight, kTreeView);
		float middle = Minf((low + high) * 0.5f, low + span * 0.5f);
		target = LerpV(target, at + away * ((middle - feet) / sinEl), pull);
		height = Lerpf(viewHeight, span, pull);
	}

	if (panMemo >= 0) target = LerpV(target, MemoViewPoint(panMemo), SmoothStep(0.0f, 1.0f, placePan));

	// A beat that names someone lying there turns the view to them in the same way, and back once it closes.
	if (!DialogOpen()) beatLook = false;
	lookPan = Saturatef(lookPan + (beatLook ? dt : -dt) * 1.4f);
	if (lookPan > 0.0f)
	{
		// And comes in close, as Hayul would, to see who lies there.
		float k = SmoothStep(0.0f, 1.0f, lookPan);
		target = LerpV(target, beatLookAt, k);
		height = Lerpf(height, Minf(height, 10.0f), k);
	}
	camera->SetPosition(LerpV(camera->Position(), target, 1.0f - expf(-6.0f * dt)));
	camera->orthoHeight += (height - camera->orthoHeight) * (1.0f - expf(-10.0f * dt));
}

void Game::OnKeyDown(unsigned char key)
{
	if (key >= 'A' && key <= 'Z') key = key - 'A' + 'a';

	if (onTitle && CinemaPlaying())
	{
		SkipCinema();
		return;
	}

	if (onTitle && monitorAsk == 1)
	{
		HandleMonitorAskKey(key);
		return;
	}

	if (optionsOpen)
	{
		HandleOptionsKey(key);
		return;
	}

	if (slotOpen)
	{
		HandleSlotKey(key);
		return;
	}

	if (onTitle)
	{
		HandleTitleKey(key);
		return;
	}

	if (pauseOpen)
	{
		HandlePauseKey(key);
		return;
	}

	if (statPanelOpen)
	{
		HandleStatPanelKey(key);
		return;
	}

	if (packOpen)
	{
		HandlePackKey(key);
		return;
	}

	if (HandleMenuKey(key)) return;

	if (key == 27) // ESC
	{
		OpenPauseMenu();
		return;
	}

	if (key == 'e')
	{
		if (level == LEVEL_VILLAGE) TryInteract();
		else TryRouteInteract();
		return;
	}

	// While someone is talking or a letter is open, only E moves things on.
	if (DialogOpen() || letterOpen) return;

	if (key == 'm')
	{
		if (MapOwned())
		{
			mapOpen = true;
			mapUnread = false;
			ShowMapSheet(HayulSheetFirst() ? 1 : 0);
		}
		return;
	}

	if (key == 'i')
	{
		bagOpen = true;
		return;
	}
	if (key == 'b')
	{
		journalOpen = true;
		return;
	}
	if (key == 'l')
	{
		ToggleTorch();
		return;
	}
	if (key == 'f')
	{
		EatFood();
		return;
	}
	if (key == 'r')
	{
		DrinkWater();
		return;
	}

	if (key == ' ')
	{
		if (deathTimer >= 0.0f || sleepTimer >= 0.0f || transitionTimer >= 0.0f) return;
		if (player->rollTimer > 0.0f || player->rollCooldown > 0.0f) return;

		player->rollTimer = kRollTime;
		player->rollCooldown = kRollCooldown;
		player->rollAngle = 0.0f;
		// The way the feet are going, even while the body still faces an aimed blow; standing, the way it faces.
		player->rollDir = Length(walkDir) > 0.5f ? walkDir : Vec3(sinf(player->Yaw()), 0.0f, cosf(player->Yaw()));
		player->SetYaw(atan2f(player->rollDir.x, player->rollDir.z));
		audio.Play(SND_ROLL);
		return;
	}

	if (key == 't')
	{
		timeScale = (timeScale > 1.5f) ? 1.0f : 12.0f;
		ShowMessage(timeScale > 1.5f ? "시간: 빠르게" : "시간: 보통", 2.0f);
		return;
	}

	if (level != LEVEL_ROUTE) return;

	if (key == 'j') Attack();
	else if (key == 'q') UseHerb();
	else if (key == 'c') OpenStatPanel();
}

void Game::ZoomBy(float steps)
{
	// Scaled rather than stepped, so each notch feels the same near and far.
	viewHeight = Clampf(viewHeight * expf(-steps), kNearView, kFarView);
}

void Game::SkipToRoute()
{
	if (level == LEVEL_ROUTE || pauseOpen || slotOpen) return;
	onTitle = false;

	// Skipping the tutorial still sends you off with what the village would have given.
	if (tutorial < TUT_LEAVE)
	{
		if (inventory[ITEM_CLEAN_WATER] < 2) inventory[ITEM_CLEAN_WATER] = 2;
		if (inventory[ITEM_BERRIES] < 2) inventory[ITEM_BERRIES] = 2;
		if (inventory[ITEM_HERB] < 1) inventory[ITEM_HERB] = 1;
		torchOwned = true;
		relicFound[RELIC_TORCH] = true;
	}
	StartRoute();
}

void Game::ShowMessage(const char* text, float seconds)
{
	message = text;
	messageTimer = seconds;
}

void Game::Render()
{
	Vec3 view = camera->Position();

	renderer->BeginFrame();
	renderer->SetFrame(timeOfDay, sporeExposure, view, time);

	WeatherParams wp;
	wp.summer = seasonWeight[SEASON_SUMMER];
	wp.autumn = seasonWeight[SEASON_AUTUMN];
	wp.winter = seasonWeight[SEASON_WINTER];
	wp.snowCover = snowCover;
	wp.rain = rainLevel;
	wp.snow = snowLevel;
	wp.wind = windLevel;
	wp.wetness = wetness;
	wp.driftX = windDriftX;
	wp.driftZ = windDriftZ;
	renderer->SetWeather(wp);
	screenFx.tiltShift = SmoothStep(kFarView - 2.0f, kNearView, camera->orthoHeight);
	// The lens keeps Hayul sharp, or the place a note has turned the view to.
	screenFx.focus = player->Position() + Vec3(0.0f, 0.9f, 0.0f);
	Vec3 placeAt;
	float placeHeight;
	if (panMemo >= 0 && MemoPlace(panMemo, placeAt, placeHeight))
		screenFx.focus = LerpV(screenFx.focus, placeAt + Vec3(0.0f, placeHeight * 0.5f, 0.0f), SmoothStep(0.0f, 1.0f, placePan));
	if (lookPan > 0.0f) screenFx.focus = LerpV(screenFx.focus, beatLookAt + Vec3(0.0f, 0.4f, 0.0f), SmoothStep(0.0f, 1.0f, lookPan));
	renderer->SetScreenFx(screenFx);
	renderer->SetCutaway(player->Position(), cutaway);

	// Only the view shakes; the fog and the light gathering keep the steady position.
	camera->SetPosition(view + ShakeOffset());
	camera->Apply(renderer);
	camera->SetPosition(view);

	if (level == LEVEL_ROUTE)
	{
		PrepareChunkView();
		// The ring round whoever a beat looks at, and once it has faded, off again.
		if (lookPan > 0.0f || lookOutlined)
		{
			OutlineAround(beatLookAt, 2.5f, SmoothStep(0.0f, 1.0f, lookPan));
			lookOutlined = lookPan > 0.0f;
		}
		// While a find is held up, only it keeps its ring and its light; the place waits until the dialog closes.
		if (outlineMemo >= 0)
		{
			OutlineMemoPlace(outlineMemo, showcaseRelic >= 0 ? 0.0f : outlineStrength);
			if (outlineStrength < 0.01f)
			{
				OutlineMemoPlace(outlineMemo, 0.0f);
				outlineMemo = -1;
			}
		}
	}
	GatherLights(view);
	renderer->PlaceFireflyLights(Vec3(view.x, 0.0f, view.z));

	player->UpdatePose(deathTimer);

	// The same scene twice: once as depth from the sun, then lit with those shadows.
	if (renderer->ShadowsEnabled())
	{
		renderer->BeginShadowPass(view);
		scene.Draw(renderer, view);
	}
	renderer->EndShadowPass();

	scene.Draw(renderer, view);
	DrawWisps();
	DrawFootprints();
	DrawLevelUpRings();
	DrawRelicShowcase();

	// Spores last: additive, and they should sit over everything. Rain beats them down.
	renderer->DrawSpores(Vec3(view.x, 0.0f, view.z), Vec3(70.0f, 16.0f, 70.0f),
						 Vec3(0.55f, 0.95f, 0.80f), sporeVisual * (1.0f - 0.5f * rainLevel), 0.13f);
	renderer->DrawAmbientMotes(Vec3(view.x, 0.0f, view.z));
	renderer->DrawWeather(Vec3(view.x, 0.0f, view.z));

	renderer->EndScene();
	renderer->BeginUI();

	// Entering Route 32, the fog lifts off the road. Reaching town it swells for a breath, then lifts off the rooftops.
	float townHaze = 0.0f;
	if (townCardTimer >= 0.0f) townHaze = SmoothStep(0.0f, 0.8f, townCardTimer) * (1.0f - SmoothStep(0.8f, 5.0f, townCardTimer)) * 0.6f;
	// The title shows the village through a thicker morning mist, which lifts as play begins.
	float haze = 0.08f + sporeExposure * 0.34f + routeIntroHaze * 0.7f + townHaze + TitleMist() * 0.28f;
	float vignette = 0.28f + sporeExposure * 0.42f + TitleMist() * 0.12f;
	renderer->DrawAtmosphere(vignette, haze, Vec3(0.42f, 0.70f, 0.62f));

	hudLeftBottom = 0.0f;
	hudRightBottom = 0.0f;
	hudObjectiveRight = 0.0f;
	hotspots.clear();
	if (onTitle && CinemaShown())
	{
		// The film over everything; as it fades the title's morning shows through.
		DrawTitleScreen();
		DrawCinema();
		renderer->EndUI();
		return;
	}
	if (onTitle)
	{
		DrawTitleScreen();
		DrawMonitorAsk();
	}
	else if (level == LEVEL_VILLAGE)
		DrawVillageHud();
	else
		DrawRouteHud();

	DrawPauseMenu();
	DrawSlotPanel();
	DrawFpsOverlay();
	DrawOptionsPanel();
	renderer->EndUI();
}

void Game::GatherLights(const Vec3& view)
{
	struct Candidate
	{
		Vec3  pos;
		Vec3  color;
		float radius;
		float dist;
	};
	std::vector<Candidate> lights;

	// The torch is a cone aimed a few steps ahead. Where it lands, the ground throws a soft light back
	// up: a point light tinted by the ground, so walls and faces nearby pick up the spill.
	Vec3 facing(sinf(player->Yaw()), 0.0f, cosf(player->Yaw()));
	Vec3 torchFrom = player->Position() + facing * 0.45f + Vec3(0.0f, 1.15f, 0.0f);
	Vec3 torchDir = Normalize(facing + Vec3(0.0f, -0.38f, 0.0f));
	renderer->SetTorch(torchOn, torchFrom, torchDir);
	if (torchOn)
	{
		Vec3 hit = torchFrom + torchDir * (torchFrom.y / -torchDir.y);
		Vec3 ground = LerpV(Vec3(0.42f, 0.48f, 0.36f), Vec3(0.90f, 0.92f, 0.95f), snowCover);
		Vec3 bounce(1.00f * ground.x, 0.88f * ground.y, 0.68f * ground.z);
		lights.push_back({ hit + Vec3(0.0f, 0.5f, 0.0f), bounce * 1.1f, 7.0f, -1.0f });
	}

	// A find held up mid-screen hangs far above the ground lights; one warm light of its own goes first.
	if (showcaseRelic >= 0)
	{
		Vec3 toEye(sinf(camera->Yaw()), 0.6f, cosf(camera->Yaw()));
		lights.push_back({ ShowcasePosition() + toEye * 2.5f, Vec3(1.00f, 0.86f, 0.62f) * 1.6f * showcaseFade, 9.0f, -100.0f });
	}

	std::vector<LanternActor*> lanterns;
	SceneGraph::Collect(scene.Root(), ACTOR_LANTERN, lanterns);
	for (size_t i = 0; i < lanterns.size(); ++i)
	{
		Vec3 pos = lanterns[i]->WorldPosition() + Vec3(0.0f, 1.45f, 0.0f);
		lights.push_back({ pos, Vec3(1.00f, 0.70f, 0.38f) * 2.2f, 8.0f, DistXZ(pos, view) });
	}

	std::vector<SleeperActor*> sleepers;
	SceneGraph::Collect(scene.Root(), ACTOR_SLEEPER, sleepers);
	for (size_t i = 0; i < sleepers.size(); ++i)
	{
		if (sleepers[i]->mote == nullptr) continue;
		Vec3 pos = sleepers[i]->mote->WorldPosition() + Vec3(0.0f, 1.05f, 0.2f);
		lights.push_back({ pos, Vec3(0.45f, 0.95f, 0.78f) * 1.2f, 3.5f, DistXZ(pos, view) });
	}

	std::vector<DeerActor*> deers;
	SceneGraph::Collect(scene.Root(), ACTOR_DEER, deers);
	for (size_t i = 0; i < deers.size(); ++i)
	{
		Vec3 facing(sinf(deers[i]->Yaw()), 0.0f, cosf(deers[i]->Yaw()));
		Vec3 pos = deers[i]->WorldPosition() + facing * 0.7f + Vec3(0.0f, 2.4f, 0.0f);
		lights.push_back({ pos, Vec3(0.95f, 0.85f, 0.50f) * 1.6f, 6.0f, DistXZ(pos, view) });
		if (deers[i]->carriesGrandma)
			lights.push_back({ pos + Vec3(0.0f, 0.3f, 0.0f), Vec3(1.00f, 0.62f, 0.32f) * 1.2f, 4.0f, DistXZ(pos, view) + 0.01f });
	}

	std::vector<ItemActor*> items = LiveItems();
	for (size_t i = 0; i < items.size(); ++i)
	{
		if (!items[i]->visible) continue;
		Vec3 pos = items[i]->WorldPosition() + Vec3(0.0f, 0.5f, 0.0f);
		lights.push_back({ pos, Vec3(0.70f, 0.95f, 0.75f) * 0.6f, 2.5f, DistXZ(pos, view) });
	}

	// A creature coming apart lights the ground around it for a moment; it jumps the queue.
	std::vector<EnemyActor*> enemies;
	SceneGraph::Collect(scene.Root(), ACTOR_ENEMY, enemies);
	for (size_t i = 0; i < enemies.size(); ++i)
	{
		if (enemies[i]->alive) continue;
		float k = Saturatef(enemies[i]->stateTimer / kDyingTime);
		Vec3 pos = enemies[i]->WorldPosition() + Vec3(0.0f, 0.8f, 0.0f);
		lights.push_back({ pos, Vec3(0.55f, 0.95f, 0.80f) * (2.2f * k), 5.0f, DistXZ(pos, view) - 6.0f });
	}

	std::sort(lights.begin(), lights.end(), [](const Candidate& a, const Candidate& b) { return a.dist < b.dist; });

	renderer->ClearLights();
	for (size_t i = 0; i < lights.size(); ++i)
		renderer->AddLight(lights[i].pos, lights[i].color, lights[i].radius);
}

void Game::DrawObjective(const char* text)
{
	float boxW = Maxf(430.0f, (float)renderer->TextWidth(text, false) + 40.0f);
	renderer->DrawPanelPx(18.0f, 18.0f, boxW, 62.0f, UI_MIST, kHudPanel, 0.38f);
	renderer->DrawTexts(32, 40, "목표", kHudDim, false);
	renderer->DrawTexts(32, 64, text, kHudInk, false);
	hudLeftBottom = 18.0f + 62.0f;
	hudObjectiveRight = 18.0f + boxW;
}

void Game::DrawHudLine(const char* text, const Vec3& color)
{
	hudLeftBottom += 24.0f;
	if (UnderMemoMap(24.0f, hudLeftBottom - 18.0f, 360.0f, 24.0f)) return;
	renderer->DrawTexts(32, (int)hudLeftBottom, text, color, false);
}

bool Game::UnderMemoMap(float x, float y, float w, float h) const
{
	float mx, my, mw, mh;
	if (!MemoMapRect(mx, my, mw, mh)) return false;
	return x < mx + mw && mx < x + w && y < my + mh && my < y + h;
}

void Game::DrawCommonHud(const char* help)
{
	const int w = renderer->GetWidth();
	const int h = renderer->GetHeight();

	if (!UnderMemoMap(24.0f, (float)h - 78.0f, 220.0f, 38.0f))
	{
		renderer->DrawTexts(24, h - 62, "포자 노출", kHudDim, false);
		renderer->DrawBarPx(24.0f, (float)h - 54.0f, 220.0f, 12.0f, sporeExposure,
							Vec3(0.35f, 0.70f, 0.60f), Vec3(0.75f, 0.95f, 0.55f));
	}

	int helpWidth = renderer->TextWidth(help, false);
	renderer->DrawTexts(w - helpWidth - 24, h - 24, help, kHudDim, false);

	if (!prompt.empty())
	{
		// Under the dialog box, which moves aside for her map.
		int cx = w / 2;
		if (DialogOpen())
		{
			float dx, dy, dw, dh;
			DialogRect(dx, dy, dw, dh);
			cx = (int)(dx + dw * 0.5f);
		}
		int tw = renderer->TextWidth(prompt.c_str(), true);
		float tagX = (float)(cx - tw / 2 - 18);
		bool over = MouseOver(tagX, (float)(h - 150), (float)(tw + 36), 40.0f);
		renderer->DrawPanelPx(tagX, (float)(h - 150), (float)(tw + 36), 40.0f, UI_TAG, kHudPanel, over ? 0.7f : 0.45f);
		renderer->DrawTexts(cx - tw / 2, h - 123, prompt.c_str(), over ? kHudInk : kHudAccent, true);
		AddHotspot(tagX, (float)(h - 150), (float)(tw + 36), 40.0f, 'e');
	}

	if (messageTimer > 0.0f && !message.empty())
	{
		float alpha = Saturatef(messageTimer);
		int tw = renderer->TextWidth(message.c_str(), false);
		renderer->DrawPanelPx((float)(w / 2 - tw / 2 - 20), (float)(h - 100), (float)(tw + 40), 36.0f, UI_BAND,
							 Vec3(0.02f, 0.04f, 0.04f), 0.55f * alpha);
		renderer->DrawTexts(w / 2 - tw / 2, h - 77, message.c_str(), kHudInk, false);
	}
}

void Game::DrawTitleCard(const char* title, const char* subtitle)
{
	DrawTitleCardAt(title, subtitle, levelTimer);
}

void Game::DrawTitleCardAt(const char* title, const char* subtitle, float t)
{
	if (t < 0.0f || t >= kTitleDuration) return;

	const int w = renderer->GetWidth();
	const int h = renderer->GetHeight();

	float alpha = 1.0f;
	if (t < 1.0f) alpha = t;
	else if (t > kTitleDuration - 2.0f) alpha = Saturatef((kTitleDuration - t) * 0.5f);

	int w1 = renderer->TextWidth(title, true);
	int w2 = renderer->TextWidth(subtitle, false);

	renderer->DrawTexts(w / 2 - w1 / 2, h / 2 - 20, title, Vec3(0.92f, 0.95f, 0.92f) * alpha, true);
	renderer->DrawTexts(w / 2 - w2 / 2, h / 2 + 10, subtitle, Vec3(0.70f, 0.82f, 0.76f) * alpha, false);
}

#include "stdafx.h"
#include "Game.h"

#include <cstdio>
#include <cstdlib>
#include <ctime>

#include "Collision.h"
#include "Models.h"
#include "Random.h"

namespace
{
	// 0 grows a different Route 32 every run; any other value replays that world.
	const uint64_t kRouteSeed = 0;

	const int kStreamRadius = 2;   // chunks kept generated around the player
	const int kSimRadius = 1;      // chunks whose creatures and finds are live
	const int kAheadBuildsPerFrame = 1;   // chunks built ahead of need, per call, so a border crossing does not hitch

	const float kSleepDuration = 2.2f;
	const float kSporeDrain = 4.0f;  // health per second once exposure is full

	const int kGuideMites = 3;

	const float kBushRegrow = 180.0f;   // seconds until a picked bush fruits again

	// Share of the bushes that fruit in each season; under the snow only a few hold on.
	const float kBushShare[SEASON_COUNT] = { 0.6f, 1.0f, 0.9f, 0.15f };
}

void Game::StartRoute(uint64_t seed)
{
	level = LEVEL_ROUTE;
	levelTimer = 0.0f;
	transitionTimer = -1.0f;
	sleepTimer = -1.0f;
	dayCardTimer = -1.0f;
	routeIntroHaze = 1.0f;
	sporeVisual = 0.55f;
	timeScale = 1.0f;
	tutorial = TUT_DONE;
	letterOpen = false;
	packOpen = false;
	survivalShown = true;
	dialogLines.clear();
	dialogIndex = 0;
	dialogNext = -1;
	narration.clear();
	narrationTimer = 0.0f;
	outlineMemo = -1;
	outlineStrength = 0.0f;
	prompt.clear();

	levelNode->Destroy();
	water = nullptr;
	letter = nullptr;
	villageExit = nullptr;
	grandmaNpc = nullptr;
	grandmaSleeper = nullptr;
	deer = nullptr;
	targetSleeper = nullptr;
	targetForage = nullptr;
	targetSpot = SPOT_NONE;

	// Chunks first and creatures last: the order they are drawn in.
	levelNode = worldNode->AddChild(new Actor(ACTOR_NODE));
	chunkGroup = levelNode->AddChild(new Actor(ACTOR_NODE));
	lantern = levelNode->AddChild(new LanternActor());
	lantern->SetPosition(Vec3(2.5f, 0.0f, -8.5f));
	safePoint = levelNode->AddChild(new Actor(ACTOR_SAFE_POINT));
	safePoint->SetPosition(Vec3(0.0f, 0.0f, -7.0f));
	itemGroup = levelNode->AddChild(new Actor(ACTOR_NODE));
	enemyGroup = levelNode->AddChild(new Actor(ACTOR_NODE));
	forageGroup = levelNode->AddChild(new Actor(ACTOR_NODE));

	// The water has drawn back in the drought, and with it the mist: thinner than the village's own.
	reservoir = levelNode->AddChild(new WaterActor(kReservoirSizeX, kReservoirSizeZ, kReservoirDry, 0.55f));
	reservoir->SetPosition(Vec3(kReservoirCenter.x, 0.03f, kReservoirCenter.z));
	reservoir->SetYaw(kReservoirYaw);
	reservoirFound = false;
	townReached = false;
	townCardTimer = -1.0f;
	deerLeaveTimer = -1.0f;
	routeTime = 0.0f;
	warmthActive = false;

	// The finds the road is built around. They wait however long the player takes.
	if (!relicFound[RELIC_PEACHES])
	{
		ItemActor* can = DropItem(ITEM_CANNED_FOOD, Vec3(RoadCenter(kBusStopZ) - 3.7f, 0.0f, kBusStopZ), 0, 0, -1);
		can->landmark = true;
	}
	// Husks queue at the shelter, facing the road, for a bus that never came back.
	busQueueSeen = false;
	for (int i = 0; i < 3; ++i)
	{
		float z = kBusStopZ - 2.4f - 1.5f * (float)i;
		EnemyActor* husk = SpawnEnemy(ENEMY_HUSK, 1, Vec3(RoadCenter(z) - 4.6f, 0.0f, z), 0, kBusStopChunkZ, -1);
		husk->holdsPlace = true;
		husk->homeYaw = kPi * 0.5f;
		husk->SetYaw(husk->homeYaw);
	}

	if (!relicFound[RELIC_BADGE])
	{
		ItemActor* badge = DropItem(ITEM_RELIC, Vec3(RoadCenter(kTownGateZ) + 8.5f, 0.0f, kTownGateZ + 4.0f), 0, 0, -1);
		badge->relicId = RELIC_BADGE;
		badge->landmark = true;
	}

	if (seed == 0) seed = kRouteSeed != 0 ? kRouteSeed : MixSeed((uint64_t)std::time(nullptr));
	routeMap.Reset(seed);

	// Past the town, on the same map: the story's far places, and the home waiting under the great tree.
	townWallRead = false;
	ridgeClimbed = false;
	cityEntered = false;
	parentsFound = false;
	rootReached = false;
	for (int i = 0; i < kHomeProjects; ++i) homeBuilt[i] = false;
	for (int i = 0; i < ITEM_TYPE_COUNT; ++i) store[i] = 0;
	gardenReady = 0;
	gardenTimer = 0.0f;
	wellTimer = 0.0f;
	settled = false;
	settleCardTimer = -1.0f;
	lateSpot = -1;
	deerLate = false;
	for (int i = 0; i < kNeighborCount; ++i)
	{
		neighborMet[i] = false;
		neighborTalks[i] = 0;
	}
	neighborsSeen = false;
	yeoulStage = 0;
	yeoulTimer = 0.0f;
	yeoulTip = 0;
	npcStuck = 0.0f;
	for (int i = 0; i < PLACE_COUNT; ++i) placeSeen[i] = false;
	riceRecalled = false;
	yeoulGardenTold = false;
	yeoulGardenThanked = false;
	wifeStage = 0;
	wifeDreamSeen = false;
	for (int i = 0; i < HAYUL_SITE_COUNT; ++i) hayulSite[i] = 0;
	hayulUnread = false;
	sheetTaping = -1.0f;
	mapSheet = 0;
	f5Place = 0;
	beatLook = false;
	lookPan = 0.0f;
	BuildHome();
	chunkActors.clear();
	chunkStates.clear();
	popups.clear();
	wisps.clear();
	footprints.clear();

	player->SetPosition(safePoint->Position());
	player->SetYaw(0.0f);
	player->rollTimer = 0.0f;
	player->rollAngle = 0.0f;
	camera->SetPosition(player->Position());
	health = MaxHealth(stats);
	deathTimer = -1.0f;
	sporeExposure = Minf(sporeExposure, 0.3f);

	if (!player->weapon) DropItem(ITEM_RUSTY_PIPE, Vec3(0.5f, 0.0f, -3.0f), 0, 0, -1);
	SetGuide(GUIDE_TAKE_PIPE);

	StreamChunks();
	UpdateChunkActivation();
}

void Game::UpdateRoute(float dt, const bool* keys)
{
	routeIntroHaze = Maxf(routeIntroHaze - dt / 4.0f, 0.0f);

	if (deathTimer >= 0.0f)
	{
		deathTimer += dt;
		if (deathTimer > kSleepDuration) WakeAtSafePoint();
	}
	else
	{
		UpdatePlayer(dt, keys);
		Vec3 pos = player->Position();
		ResolveRouteCollisions(pos, player->collider.radius);
		player->SetPosition(pos);
	}

	StreamChunks();
	UpdateChunkActivation();
	UpdateEnemies(dt);
	UpdateItems();
	UpdateCombatTimers(dt);
	UpdateLandmarks(dt);
	UpdateRouteForage();
	UpdateRouteDeer(dt);
	UpdateHome(dt);
	UpdateGuide();
	UpdateHayulMap();
	UpdateStory(dt);

	// Deeper, more overgrown chunks carry thicker spores, and the sleeping city most, drawn toward the great tree.
	// Nature Insight slows it; thirst speeds it up.
	const ChunkActor* here = EnsureChunk(playerChunkX, playerChunkZ);
	float field = SporeField(player->Position());
	float rate = 0.0084f * (float)here->stage * Maxf(field, 0.0f) * NatureGuard(natureInsight) * (waterMeter <= 0.0f ? 1.6f : 1.0f);
	if (player->rollTimer > 0.0f) rate = 0.0f;

	// Rain washes the spores out of the air, and a gale scatters them; a spore wind brings more of them.
	rate *= weather == WEATHER_SPORES ? 1.6f : (1.0f - 0.7f * rainLevel) * (1.0f - 0.3f * windLevel);

	// Open water clears the air, as the reservoir did at home.
	if (reservoir->ShoreDistance(player->Position()) < reservoir->clearRange) rate = -0.075f;

	// A lantern clears the air and mends wounds.
	Vec3 lanternAt;
	if (NearLantern(player->Position(), lantern->zoneRadius, &lanternAt) && deathTimer < 0.0f)
	{
		rate = -0.08f;
		health = Minf(health + 3.0f * dt, MaxHealth(stats));

		if (!restLanternSeen && DistXZ(lanternAt, lantern->WorldPosition()) > 0.5f)
		{
			restLanternSeen = true;
			ShowMessage("길가 석등에 아직 불이 남아 있다. 짐승들은 이 불빛 안으로 들어오지 않는다.", 5.5f);
		}
	}

	// Under the great tree the spores are all drawn in: the air clears and wounds mend, as by a lantern.
	if (field < 0.0f && deathTimer < 0.0f)
	{
		rate = -0.10f;
		health = Minf(health + 2.0f * dt, MaxHealth(stats));
	}

	sporeExposure = Saturatef(sporeExposure + rate * dt);

	if (sporeExposure >= 1.0f && deathTimer < 0.0f)
	{
		health -= kSporeDrain * dt;
		if (health <= 0.0f) FallAsleep("포자가 온몸을 덮는다. 긴 잠에 빠져든다...");
	}
}

void Game::SetGuide(int next)
{
	guide = next;

	switch (next)
	{
	case GUIDE_TAKE_PIPE:
		ShowMessage("길 앞에서 뭔가 반짝인다. 위로 걸어가면 줍는다.", 5.0f);
		break;

	case GUIDE_FIGHT_MITES:
		guideBaseline = kills[ENEMY_SPORE_MITE];
		SpawnEnemy(ENEMY_SPORE_MITE, 1, Vec3(-3.5f, 0.0f, 3.0f), 0, 0, -1);
		SpawnEnemy(ENEMY_SPORE_MITE, 1, Vec3(3.5f, 0.0f, 4.5f), 0, 0, -1);
		SpawnEnemy(ENEMY_SPORE_MITE, 1, Vec3(0.0f, 0.0f, 8.0f), 0, 0, -1);
		ShowMessage("포자 진드기들이 꿈틀거린다. J 또는 마우스 왼쪽 버튼으로 공격하라.", 5.0f);
		break;

	case GUIDE_ASSIGN_STATS:
		guideBaseline = statConfirmations;
		ShowMessage("레벨 업: 능력치 3점과 체력 회복. C를 눌러 점수를 써라.", 6.0f);
		break;

	case GUIDE_FIGHT_BOAR:
		guideBaseline = kills[ENEMY_MOSS_BOAR];
		SpawnEnemy(ENEMY_MOSS_BOAR, 1, Vec3(RoadCenter(22.0f), 0.0f, 22.0f), 0, 1, -1);
		if (inventory[ITEM_HERB] == 0)
			DropItem(ITEM_HERB, player->Position() + Vec3(1.5f, 0.0f, 1.0f), 0, 0, -1);
		ShowMessage("이끼 멧돼지가 남쪽 길을 막고 있다. 붉게 빛나면 구르기로 돌진을 피하라.", 6.0f);
		break;

	case GUIDE_ASSIGN_AGAIN:
		guideBaseline = statConfirmations;
		ShowMessage("또 레벨 업. 이번 점수는 다른 곳에 넣어 보라.", 5.0f);
		break;

	case GUIDE_BUS_STOP:
		ShowMessage("길 아래 버스 정류장 지붕 밑에 뭔가 있다.", 5.0f);
		break;

	case GUIDE_FIND_WATER:
		ShowMessage("물병이 오래가지 않는다. 할머니는 등불 사슴이 물 있는 곳을 안다고 했다.", 6.0f);
		break;

	case GUIDE_REACH_TOWN:
		ShowMessage("은행나무 읍내는 더 남쪽에 있다. 남은 길을 따라가라.", 5.0f);
		break;

	case GUIDE_TOWN_WALL:
		ShowMessage("읍내는 텅 비었다. 학교 담벼락에 뭔가 적혀 있다.", 5.0f);
		break;

	case GUIDE_RIDGE:
		ShowMessage("엄마 글씨를 따라, 남쪽 송전탑 능선으로.", 5.0f);
		break;

	case GUIDE_ROOT:
		ShowMessage("포자가 흘러가는 쪽, 큰 나무를 향해. 잠든 도시는 포자가 짙다. 물을 넉넉히.", 6.0f);
		break;

	case GUIDE_HOME:
		ShowMessage("여기서 살자. 엄마 아빠가 시작한 집을 마저 짓는다.", 5.0f);
		break;

	case GUIDE_STOCK:
		ShowMessage("집이 다 됐다. 이제 장독을 채울 차례다.", 5.0f);
		break;

	case GUIDE_EXPLORE:
		ShowMessage("뿌리를 내렸다. 길은 여전히 사방으로 자란다. 원하는 만큼 걷고, 돌아와 살면 된다.", 6.0f);
		break;

	default:
		break;
	}
}

void Game::UpdateGuide()
{
	// Each step also clears when its goal is already met, so no order of play can stall it.
	switch (guide)
	{
	case GUIDE_TAKE_PIPE:
		if (player->weapon) SetGuide(GUIDE_FIGHT_MITES);
		break;

	case GUIDE_FIGHT_MITES:
		if (kills[ENEMY_SPORE_MITE] - guideBaseline >= kGuideMites)
			SetGuide(stats.unspentPoints > 0 ? GUIDE_ASSIGN_STATS : GUIDE_FIGHT_BOAR);
		break;

	case GUIDE_ASSIGN_STATS:
		if (statConfirmations > guideBaseline || stats.unspentPoints == 0) SetGuide(GUIDE_FIGHT_BOAR);
		break;

	case GUIDE_FIGHT_BOAR:
		if (kills[ENEMY_MOSS_BOAR] - guideBaseline >= 1)
			SetGuide(stats.unspentPoints > 0 ? GUIDE_ASSIGN_AGAIN : GUIDE_BUS_STOP);
		break;

	case GUIDE_ASSIGN_AGAIN:
		if (statConfirmations > guideBaseline || stats.unspentPoints == 0) SetGuide(GUIDE_BUS_STOP);
		break;

	case GUIDE_BUS_STOP:
		if (relicFound[RELIC_PEACHES] || reservoirFound || townReached) SetGuide(GUIDE_FIND_WATER);
		break;

	case GUIDE_FIND_WATER:
		if (reservoirFound || townReached) SetGuide(GUIDE_REACH_TOWN);
		break;

	case GUIDE_REACH_TOWN:
		if (townReached) SetGuide(GUIDE_TOWN_WALL);
		break;

	case GUIDE_TOWN_WALL:
		if (townWallRead || ridgeClimbed || rootReached) SetGuide(GUIDE_RIDGE);
		break;

	case GUIDE_RIDGE:
		if (ridgeClimbed || rootReached) SetGuide(GUIDE_ROOT);
		break;

	case GUIDE_ROOT:
		// The home's own words come first; its goal only once they are said.
		if (rootReached && !DialogOpen() && storyQueue.empty()) SetGuide(GUIDE_HOME);
		break;

	case GUIDE_HOME:
		if (HomeComplete()) SetGuide(GUIDE_STOCK);
		break;

	case GUIDE_STOCK:
		if (settled && settleCardTimer < 0.0f && !DialogOpen()) SetGuide(GUIDE_EXPLORE);
		break;

	default:
		break;
	}
}

void Game::GuideText(char* buf, size_t size) const
{
	switch (guide)
	{
	case GUIDE_TAKE_PIPE:
		sprintf_s(buf, size, "길에 떨어진 녹슨 파이프를 주워라.");
		break;
	case GUIDE_FIGHT_MITES:
		sprintf_s(buf, size, "포자 진드기를 쳐서 풀어 주어라 (%d/%d).  J 또는 클릭으로 공격.",
				  kills[ENEMY_SPORE_MITE] - guideBaseline, kGuideMites);
		break;
	case GUIDE_ASSIGN_STATS:
		sprintf_s(buf, size, "레벨 %d에 올랐다. C를 눌러 능력치 점수를 분배하라.", stats.level);
		break;
	case GUIDE_FIGHT_BOAR:
		sprintf_s(buf, size, "남쪽 길을 막은 이끼 멧돼지를 풀어 주어라. SPACE로 구르면 돌진을 피한다.");
		break;
	case GUIDE_ASSIGN_AGAIN:
		sprintf_s(buf, size, "레벨 %d. 새 점수를 써라 - 다른 능력치도 올려 보라.", stats.level);
		break;
	case GUIDE_BUS_STOP:
		sprintf_s(buf, size, "길 아래쪽 버스 정류장을 살펴라.");
		break;
	case GUIDE_FIND_WATER:
		if (timeOfDay < 0.22f || timeOfDay > 0.78f)
			sprintf_s(buf, size, "물을 찾아라. 등불 사슴이 나타나면 따라가라.");
		else
			sprintf_s(buf, size, "물을 찾아라. 등불 사슴은 어두워지면 나온다 (T로 시간 빠르게).");
		break;
	case GUIDE_REACH_TOWN:
		sprintf_s(buf, size, "길을 따라 남쪽의 은행나무 읍내에 닿아라.");
		break;
	case GUIDE_TOWN_WALL:
		sprintf_s(buf, size, "읍내 입구 동쪽, 무너진 학교 담벼락을 살펴라.");
		break;
	case GUIDE_RIDGE:
	{
		char way[64];
		WayTo(routeMap.Sites().ridge, way, sizeof(way));
		sprintf_s(buf, size, "송전탑 능선에 올라 큰 나무를 찾아라  (%s)", way);
		break;
	}
	case GUIDE_ROOT:
	{
		char way[64];
		WayTo(routeMap.Sites().root, way, sizeof(way));
		sprintf_s(buf, size, "잠든 도시를 지나 큰 나무 밑으로  (%s)", way);
		break;
	}
	case GUIDE_HOME:
		HomeGoalText(buf, size);
		break;
	case GUIDE_STOCK:
		sprintf_s(buf, size, "장독을 채워라  음식 %d/%d · 물 %d/%d · 약초 %d/%d", StoredFood(), kStockFood,
				  store[ITEM_CLEAN_WATER], kStockWater, store[ITEM_HERB], kStockHerb);
		break;
	default:
		sprintf_s(buf, size, "뿌리내린 곳. 원하는 만큼 더 걸어도, 머물러도 된다.");
		break;
	}
}

void Game::StreamChunks()
{
	ChunkMap::ChunkCoords(player->Position(), playerChunkX, playerChunkZ);

	// The rings the player can reach are built at once. The outer ring is only got ready ahead, one new
	// chunk an update, so stepping over a border does not build a whole row in one frame.
	int spare = kAheadBuildsPerFrame;
	for (int dz = -kStreamRadius; dz <= kStreamRadius; ++dz)
	{
		for (int dx = -kStreamRadius; dx <= kStreamRadius; ++dx)
		{
			bool ahead = abs(dx) == kStreamRadius || abs(dz) == kStreamRadius;
			if (ahead && !HasChunk(playerChunkX + dx, playerChunkZ + dz))
			{
				if (spare <= 0) continue;
				--spare;
			}
			EnsureChunk(playerChunkX + dx, playerChunkZ + dz);
		}
	}

	// Chunk actors nothing looked up last update go; the map rebuilds them when they are needed again.
	// Creatures far from the player keep the chunks around them alive.
	for (std::unordered_map<uint64_t, ChunkActor*>::iterator it = chunkActors.begin(); it != chunkActors.end();)
	{
		ChunkActor* chunk = it->second;
		if (chunk->lastTick < tick - 1)
		{
			chunk->Destroy();
			it = chunkActors.erase(it);
		}
		else
		{
			++it;
		}
	}
}

void Game::UpdateChunkActivation()
{
	// A chunk drops out of the simulation a ring beyond the live area; its living creatures
	// and untaken finds return when it comes back.
	for (std::unordered_map<uint64_t, ChunkState>::iterator it = chunkStates.begin(); it != chunkStates.end(); ++it)
	{
		ChunkState& state = it->second;
		if (!state.active) continue;
		if (abs(state.cx - playerChunkX) > kSimRadius + 1 || abs(state.cz - playerChunkZ) > kSimRadius + 1)
			DeactivateChunk(state);
	}

	for (int dz = -kSimRadius; dz <= kSimRadius; ++dz)
	{
		for (int dx = -kSimRadius; dx <= kSimRadius; ++dx)
			ActivateChunk(playerChunkX + dx, playerChunkZ + dz);
	}
}

void Game::ActivateChunk(int cx, int cz)
{
	const Chunk& chunk = routeMap.Get(cx, cz);
	ChunkState& state = chunkStates[ChunkMap::Key(cx, cz)];
	if (state.active) return;

	state.active = true;
	state.cx = cx;
	state.cz = cz;
	if (state.respawnAt.size() != chunk.spawns.size()) state.respawnAt.assign(chunk.spawns.size(), 0.0f);
	if (state.itemTaken.size() != chunk.items.size()) state.itemTaken.assign(chunk.items.size(), false);
	if (state.swarmCleared.size() != chunk.swarms.size()) state.swarmCleared.assign(chunk.swarms.size(), false);
	if (state.bushRegrowAt.size() != chunk.bushes.size()) state.bushRegrowAt.assign(chunk.bushes.size(), 0.0f);

	for (size_t i = 0; i < chunk.bushes.size(); ++i)
	{
		const ChunkBush& b = chunk.bushes[i];
		ForageActor* f = forageGroup->AddChild(new ForageActor(b.pale ? FORAGE_PALE_BERRY : FORAGE_RED_BERRY));
		f->SetPosition(b.pos);
		f->SetYaw(b.yaw);
		f->SetScale(Vec3(1.1f, 1.1f, 1.1f));
		f->phase = b.pos.x * 0.37f + b.pos.z * 0.21f;
		f->chunkX = cx;
		f->chunkZ = cz;
		f->spawnIndex = (int)i;
		f->bearing = b.bearing;
	}

	// In the sleeping city the creatures are as strong as Hayul has grown, a level either way and never below 5
	// (2026-12-01): its places must be visited, so neither one who fought the whole road nor one who slipped past
	// should find it a wall or a walk.
	bool city = DistXZ(ChunkMap::ChunkCenter(cx, cz), routeMap.Sites().root) < (float)kCityChunks * kChunkSize;
	for (size_t i = 0; i < chunk.spawns.size(); ++i)
	{
		if (state.respawnAt[i] > time) continue;
		const ChunkSpawn& spawn = chunk.spawns[i];
		int spawnLevel = spawn.level;
		if (city)
		{
			spawnLevel = stats.level + (int)(i % 3) - 1;
			if (spawnLevel < 5) spawnLevel = 5;
		}
		EnemyActor* e = SpawnEnemy(spawn.enemyType, spawnLevel, spawn.pos, cx, cz, (int)i);
		e->swarm = spawn.swarm;
		if (spawn.guardOf >= 0)
		{
			// The watcher lies still beside the one it keeps, facing them.
			const Vec3& keep = chunk.sleepers[spawn.guardOf].pos;
			e->guarding = true;
			e->guardPos = keep;
			e->holdsPlace = true;
			e->homeYaw = atan2f(keep.x - spawn.pos.x, keep.z - spawn.pos.z);
			e->SetYaw(e->homeYaw);
		}
	}

	for (size_t i = 0; i < chunk.items.size(); ++i)
	{
		if (state.itemTaken[i]) continue;
		ItemActor* item = DropItem(chunk.items[i].itemType, chunk.items[i].pos, cx, cz, (int)i);
		if (chunk.items[i].relicId >= 0) item->relicId = chunk.items[i].relicId;
	}
}

void Game::DeactivateChunk(ChunkState& state)
{
	state.active = false;

	std::vector<EnemyActor*> enemies = LiveEnemies();
	for (size_t i = 0; i < enemies.size(); ++i)
	{
		EnemyActor* e = enemies[i];
		if (e->spawnIndex >= 0 && e->chunkX == state.cx && e->chunkZ == state.cz) e->Destroy();
	}

	std::vector<ItemActor*> items = LiveItems();
	for (size_t i = 0; i < items.size(); ++i)
	{
		ItemActor* item = items[i];
		if (item->spawnIndex >= 0 && item->chunkX == state.cx && item->chunkZ == state.cz) item->Destroy();
	}

	std::vector<ForageActor*> bushes;
	SceneGraph::Collect(forageGroup, ACTOR_FORAGE, bushes);
	for (size_t i = 0; i < bushes.size(); ++i)
	{
		if (bushes[i]->chunkX == state.cx && bushes[i]->chunkZ == state.cz) bushes[i]->Destroy();
	}
}

bool Game::HasChunk(int cx, int cz) const
{
	return chunkActors.find(ChunkMap::Key(cx, cz)) != chunkActors.end();
}

ChunkActor* Game::EnsureChunk(int cx, int cz)
{
	uint64_t key = ChunkMap::Key(cx, cz);
	std::unordered_map<uint64_t, ChunkActor*>::iterator found = chunkActors.find(key);
	if (found != chunkActors.end())
	{
		found->second->lastTick = tick;
		return found->second;
	}

	ChunkActor* chunk = chunkGroup->AddChild(new ChunkActor(routeMap.Get(cx, cz)));
	chunk->lastTick = tick;
	chunkActors[key] = chunk;
	ShareSleeperPose(*chunk);
	return chunk;
}

void Game::PrepareChunkView()
{
	for (std::unordered_map<uint64_t, ChunkActor*>::iterator it = chunkActors.begin(); it != chunkActors.end(); ++it)
		it->second->inView = false;

	int cx, cz;
	ChunkMap::ChunkCoords(camera->Position(), cx, cz);

	int spare = kAheadBuildsPerFrame;
	for (int dz = -kChunkViewRange; dz <= kChunkViewRange; ++dz)
	{
		for (int dx = -kChunkViewRange; dx <= kChunkViewRange; ++dx)
		{
			// Only a chunk that could show is built; then its own props decide.
			if (!ChunkInView(cx + dx, cz + dz, kChunkPropReach, kChunkPropTop)) continue;

			// One whose ground is on screen is built now. One that only a tall prop might reach into from below
			// the edge is built ahead, a frame at a time; it is well before its ground comes into view.
			if (!HasChunk(cx + dx, cz + dz) && !ChunkInView(cx + dx, cz + dz, 0.0f, 0.0f))
			{
				if (spare <= 0) continue;
				--spare;
			}

			ChunkActor* c = EnsureChunk(cx + dx, cz + dz);
			c->inView = ChunkInView(c->cx, c->cz, c->reach, c->top);
			if (!c->inView || c->hasNeighborStages) continue;

			// The ground blends toward each neighbour's stage, so a chunk needs them before it is drawn.
			c->neighborStage[0] = (float)routeMap.Get(c->cx - 1, c->cz).stage;
			c->neighborStage[1] = (float)routeMap.Get(c->cx + 1, c->cz).stage;
			c->neighborStage[2] = (float)routeMap.Get(c->cx, c->cz - 1).stage;
			c->neighborStage[3] = (float)routeMap.Get(c->cx, c->cz + 1).stage;
			c->hasNeighborStages = true;
		}
	}
}

bool Game::ChunkInView(int cx, int cz, float reach, float top) const
{
	// The orthographic view shows a rectangle of ground, measured across the screen and away from the eye.
	// Anything standing up also shows from below the bottom edge, as far as its height lifts it on screen.
	float yaw = camera->Yaw();
	Vec3 away(-sinf(yaw), 0.0f, -cosf(yaw));
	Vec3 across(cosf(yaw), 0.0f, -sinf(yaw));
	float aspect = (float)renderer->GetWidth() / Maxf((float)renderer->GetHeight(), 1.0f);
	float hh = camera->orthoHeight * 0.5f;
	float halfAcross = hh * aspect + 1.0f;
	float farEdge = hh / sinf(camera->elevation) + 1.0f;
	float nearEdge = -(hh / sinf(camera->elevation) + top / tanf(camera->elevation) + 1.0f);

	// The chunk square, grown by its props' spread, against that rectangle: separating axes are the
	// rectangle's two and the world's two.
	Vec3 c = ChunkMap::ChunkCenter(cx, cz) - camera->Position();
	float half = kChunkSize * 0.5f + reach;

	float onAcross = c.x * across.x + c.z * across.z;
	float onAway = c.x * away.x + c.z * away.z;
	float spanAcross = half * (fabsf(across.x) + fabsf(across.z));
	float spanAway = half * (fabsf(away.x) + fabsf(away.z));
	if (onAcross + spanAcross < -halfAcross || onAcross - spanAcross > halfAcross) return false;
	if (onAway + spanAway < nearEdge || onAway - spanAway > farEdge) return false;

	float mid = (farEdge + nearEdge) * 0.5f;
	float halfAway = (farEdge - nearEdge) * 0.5f;
	float spanX = halfAcross * fabsf(across.x) + halfAway * fabsf(away.x);
	float spanZ = halfAcross * fabsf(across.z) + halfAway * fabsf(away.z);
	if (fabsf(c.x - away.x * mid) > half + spanX) return false;
	if (fabsf(c.z - away.z * mid) > half + spanZ) return false;
	return true;
}

void Game::ResolveRouteCollisions(Vec3& pos, float radius)
{
	int cx, cz;
	ChunkMap::ChunkCoords(pos, cx, cz);

	for (int dz = -1; dz <= 1; ++dz)
	{
		for (int dx = -1; dx <= 1; ++dx)
		{
			const ChunkActor* c = EnsureChunk(cx + dx, cz + dz);
			for (size_t i = 0; i < c->ChildCount(); ++i)
			{
				const Actor* prop = c->Child(i);
				if (prop->IsDestroyed()) continue;
				if (prop->collider.shape == COLLIDER_CIRCLE)
					PushOutOfCircle(pos, radius, prop->WorldPosition(), prop->collider.radius);
				else if (prop->collider.shape == COLLIDER_BOX)
					PushOutOfTurnedBox(pos, radius, prop->WorldPosition(), prop->Yaw(), prop->collider.halfX, prop->collider.halfZ);
			}
		}
	}

	PushOutOfCircle(pos, radius, lantern->WorldPosition(), lantern->collider.radius);
	reservoir->PushOut(pos, radius);

	// The home under the great tree, as far as it stands.
	for (int i = 0; i < HOME_SPOT_COUNT; ++i)
	{
		const PropActor* part = homeProps[i];
		if (!part || !part->visible || part->collider.shape != COLLIDER_BOX) continue;
		if (DistXZ(pos, part->WorldPosition()) > 6.0f) continue;
		PushOutOfTurnedBox(pos, radius, part->WorldPosition(), part->Yaw(), part->collider.halfX, part->collider.halfZ);
	}
	if (homeLantern && homeLantern->visible)
		PushOutOfCircle(pos, radius, homeLantern->WorldPosition(), homeLantern->collider.radius);
	for (int i = 0; i < kNeighborCount; ++i)
	{
		const NpcActor* n = neighborNpc[i];
		if (n && DistXZ(pos, n->WorldPosition()) < 3.0f)
			PushOutOfCircle(pos, radius, n->WorldPosition(), n->collider.radius);
	}
}

void Game::UpdateLandmarks(float dt)
{
	const Vec3& pos = player->Position();

	// Each note waits until its place is well inside the screen, so the words and the place arrive together.
	if (!busQueueSeen && DistXZ(pos, BusStopPos()) < 13.0f && PlaceInSight(BusStopPos(), 2.6f))
	{
		busQueueSeen = true;
		ShowMessage("정류장 앞에 허물들이 줄을 서 있다. 오지 않는 버스를 아직 기다리는 것처럼.", 5.0f);
		MarkMemo(MEMO_BUS_STOP);
	}

	if (!reservoirFound && reservoir->ShoreDistance(pos) < 3.0f)
	{
		reservoirFound = true;
		AddInsight(1, "땅이 움푹 꺼진 곳에 물이 숨어 있었다.");
		MarkMemo(MEMO_RESERVOIR);
	}

	if (!townReached && pos.z > kTownGateZ && fabsf(pos.x - RoadCenter(pos.z)) < 16.0f)
	{
		townReached = true;
		townCardTimer = 0.0f;
		ShowMessage("은행나무 읍내에 닿았다. 원한다면, 길은 계속된다.", 6.0f);
	}

	if (townCardTimer >= 0.0f)
	{
		townCardTimer += dt;
		if (townCardTimer > 8.0f) townCardTimer = -1.0f;
	}

	// The town's note waits for the haze that swells at the gate to lift off the two ginkgo trees.
	bool hazeLifting = townCardTimer < 0.0f || townCardTimer > 4.5f;
	if (townReached && !memoSeen[MEMO_TOWN] && hazeLifting && DistXZ(pos, TownGatePos()) < 22.0f && PlaceInSight(TownGatePos(), 8.0f))
		MarkMemo(MEMO_TOWN);

	if (!memoSeen[MEMO_TREE] && DistXZ(pos, OldTreePos()) < 14.0f && PlaceInSight(OldTreePos(), 7.0f))
		MarkMemo(MEMO_TREE);

	prompt.clear();
	restIndex = -1;
	if (deathTimer >= 0.0f) return;
	if (FindLateSpot()) return;
	if (NearLanternFire())
	{
		char buf[128];
		sprintf_s(buf, sizeof(buf), "[E]  석등 불에 고기 굽기 (%d)", inventory[ITEM_MEAT]);
		prompt = buf;
	}
	else if (reservoir->ShoreDistance(pos) < 1.8f)
	{
		prompt = "[E]  물 마시고 물병 채우기";
	}
	else if (FindRouteSleeper())
	{
		prompt = "[E]  잠든 이 곁에서 쉬기";
	}
}

void Game::UpdateRouteForage()
{
	targetForage = nullptr;

	std::vector<ForageActor*> bushes;
	SceneGraph::Collect(forageGroup, ACTOR_FORAGE, bushes);

	float best = kInteractRange;
	for (size_t i = 0; i < bushes.size(); ++i)
	{
		ForageActor& f = *bushes[i];
		const ChunkState& state = chunkStates[ChunkMap::Key(f.chunkX, f.chunkZ)];
		bool regrown = f.spawnIndex < (int)state.bushRegrowAt.size() && state.bushRegrowAt[f.spawnIndex] <= time;
		bool fruiting = regrown && f.bearing < kBushShare[season];

		f.picked = !fruiting;
		f.model = !fruiting ? MODEL_BUSH : (f.forage == FORAGE_PALE_BERRY ? MODEL_BERRY_PALE : MODEL_BERRY_RED);

		float d = DistXZ(player->Position(), f.Position());
		if (fruiting && d < best)
		{
			best = d;
			targetForage = &f;
		}
	}

	// The lantern and the water speak first; a bush only offers itself when nothing else does.
	if (targetForage && deathTimer < 0.0f && prompt.empty())
		prompt = targetForage->forage == FORAGE_PALE_BERRY ? "[E]  허연 열매 살펴보기" : "[E]  빨간 열매 따기";
	else
		targetForage = nullptr;
}

void Game::PickRouteBush(ForageActor& bush)
{
	if (bush.forage == FORAGE_PALE_BERRY)
	{
		ShowMessage("허연 열매다. 할머니 말대로 배가 뒤틀릴 테니 그냥 둔다.", 3.0f);
		return;
	}

	int room = kBagCapacity - BagCount();
	if (room <= 0)
	{
		ShowMessage("배낭이 가득 찼다. 먼저 먹거나 마시거나 써서 비워라.", 2.5f);
		return;
	}

	int take = room < 2 ? room : 2;
	inventory[ITEM_BERRIES] += take;
	PlayPlayerAction("pickup");
	audio.Play(SND_FORAGE);
	NoteFirstFind(ITEM_BERRIES);
	ChunkState& state = chunkStates[ChunkMap::Key(bush.chunkX, bush.chunkZ)];
	if (bush.spawnIndex < (int)state.bushRegrowAt.size()) state.bushRegrowAt[bush.spawnIndex] = time + kBushRegrow;

	// Past the town, some of what is picked is kept back as seed for a garden.
	bool seed = townReached && room > take && combatRng.Chance(0.25f);
	if (seed) ++inventory[ITEM_SEED];

	char buf[256];
	sprintf_s(buf, sizeof(buf), seed ? "빨간 열매를 %d줌 땄다. 씨앗도 한 봉투 받아 둔다." : "빨간 열매를 %d줌 땄다. 덤불은 몇 분 지나면 다시 열린다.", take);
	ShowMessage(buf, 3.0f);
}

bool Game::NearLanternFire() const
{
	return inventory[ITEM_MEAT] > 0 && NearLantern(player->Position(), 2.4f);
}

bool Game::NearLantern(const Vec3& pos, float range, Vec3* at) const
{
	if (lantern && DistXZ(pos, lantern->WorldPosition()) < range)
	{
		if (at) *at = lantern->WorldPosition();
		return true;
	}
	if (homeLantern && homeLantern->visible && DistXZ(pos, homeLantern->WorldPosition()) < range)
	{
		if (at) *at = homeLantern->WorldPosition();
		return true;
	}

	// Rest lanterns stand well inside their chunk, so the chunks around this one hold any that could reach.
	int cx, cz;
	ChunkMap::ChunkCoords(pos, cx, cz);
	for (int dz = -1; dz <= 1; ++dz)
	{
		for (int dx = -1; dx <= 1; ++dx)
		{
			const Chunk* chunk = routeMap.Find(cx + dx, cz + dz);
			if (!chunk) continue;
			for (size_t i = 0; i < chunk->lanterns.size(); ++i)
			{
				if (DistXZ(pos, chunk->lanterns[i]) >= range) continue;
				if (at) *at = chunk->lanterns[i];
				return true;
			}
		}
	}
	return false;
}

void Game::UpdateRouteDeer(float dt)
{
	bool night = timeOfDay < 0.22f || timeOfDay > 0.78f;

	// The deer carry their lights to the great tree. Past the town, one that comes at night leads that way, a
	// stretch at a time: to the ridge first, then to the tree itself.
	// While the home's lantern waits for the temple's ember, they lead there instead (ContentDesign.md 6.7).
	bool temple = guide == GUIDE_HOME && !homeBuilt[HOME_LANTERN] && inventory[ITEM_EMBER] == 0;
	bool late = guide == GUIDE_RIDGE || guide == GUIDE_ROOT || temple;
	Vec3 lateTarget = guide == GUIDE_RIDGE ? routeMap.Sites().ridge : (temple ? routeMap.Sites().place[PLACE_TEMPLE] : routeMap.Sites().root);

	if (!deer)
	{
		// Only while it is needed: after dark, with the water still unfound or the tree still to reach.
		bool water = guide == GUIDE_FIND_WATER && !reservoirFound;
		if (!(water || late) || !night || deathTimer >= 0.0f) return;

		Vec3 target = water ? kReservoirCenter : lateTarget;
		Vec3 toTarget(target.x - player->Position().x, 0.0f, target.z - player->Position().z);
		float len = Length(toTarget);
		Vec3 dir = len > 0.01f ? toTarget * (1.0f / len) : Vec3(0.0f, 0.0f, 1.0f);

		deer = levelNode->AddChild(new DeerActor());
		deer->SetPosition(player->Position() + dir * 6.0f);
		deer->SetYaw(atan2f(dir.x, dir.z));
		deer->speed = 2.4f;
		deer->leading = true;
		deer->carriesGrandma = true;
		deerLate = !water;
		if (water)
		{
			deer->goal = reservoir->EdgePoint(kPi, 1.5f);
			ShowMessage("등불 사슴이 어둠 속에서 걸어 나와 너를 기다린다. 뿔에 못 보던 따뜻한 불빛이 하나 늘어 있다.", 6.0f);
		}
		else
		{
			deer->goal = deer->Position() + dir * Minf(36.0f, Maxf(len - 12.0f, 0.5f));
			ShowMessage(temple ? "등불 사슴이 나타나 앞장선다. 오늘 밤은 나무가 아니라 옛 절 쪽으로." :
								 "등불 사슴이 나타나 앞장선다. 사슴들은 모두 같은 쪽, 큰 나무 쪽으로 걷는다.", 6.0f);
		}
		return;
	}

	Vec3 pos = deer->Position();

	// Its work done, or the night over, it walks off and is gone.
	bool done = deerLate ? !late : reservoirFound;
	if (deerLeaveTimer < 0.0f && (done || (!night && !deer->arrived)))
	{
		deerLeaveTimer = 0.0f;
		if (!done) ShowMessage("날이 밝자 사슴은 사라졌다.", 3.0f);
	}
	if (deerLeaveTimer >= 0.0f)
	{
		deerLeaveTimer += dt;
		deer->SetPosition(pos + Vec3(1.8f * dt, 0.0f, 0.6f * dt));
		deer->SetYaw(atan2f(1.8f, 0.6f));
		deer->stepPhase += dt * 4.0f;
		if (deerLeaveTimer > 6.0f)
		{
			deer->Destroy();
			deer = nullptr;
			deerLeaveTimer = -1.0f;
		}
		return;
	}

	Vec3 toGoal(deer->goal.x - pos.x, 0.0f, deer->goal.z - pos.z);
	float goalDist = Length(toGoal);
	float playerDist = DistXZ(pos, player->Position());

	if (goalDist < 0.5f)
	{
		// Leading to the tree, it walks on another stretch until the place is close.
		Vec3 onward(lateTarget.x - pos.x, 0.0f, lateTarget.z - pos.z);
		float left = Length(onward);
		if (deerLate && left > 14.0f)
		{
			deer->goal = pos + onward * (Minf(36.0f, left - 12.0f) / left);
			return;
		}
		deer->arrived = true;
		return;
	}

	// Leading: it keeps just ahead, and when the player falls behind it stops and looks back over its
	// shoulder. Only a deer without that pose turns right round to wait.
	if (playerDist > 9.0f)
	{
		if (deer->anim.GetSkeleton() == nullptr || deer->anim.GetSkeleton()->FindClip("wait") < 0)
		{
			Vec3 toPlayer = player->Position() - pos;
			deer->SetYaw(atan2f(toPlayer.x, toPlayer.z));
		}
		return;
	}

	float step = Minf(deer->speed * dt, goalDist);
	deer->SetPosition(pos + toGoal * (step / goalDist));
	deer->SetYaw(atan2f(toGoal.x, toGoal.z));
	deer->stepPhase += dt * 5.0f;
}

void Game::TryRouteInteract()
{
	if (DialogOpen())
	{
		AdvanceDialog();
		return;
	}
	if (deathTimer >= 0.0f) return;

	if (targetForage)
	{
		PickRouteBush(*targetForage);
		return;
	}

	if (lateSpot >= 0)
	{
		UseLateSpot();
		return;
	}

	// The lantern's flame roasts whatever raw meat is in the bag, all at once.
	if (NearLanternFire())
	{
		int count = inventory[ITEM_MEAT];
		inventory[ITEM_COOKED_MEAT] += count;
		inventory[ITEM_MEAT] = 0;
		audio.Play(SND_ROAST);

		char buf[256];
		sprintf_s(buf, sizeof(buf), "석등 불에 고기 %d덩이를 굽는다. 기름 냄새가 안개 속으로 번진다.", count);
		ShowMessage(buf, 3.5f);
		return;
	}

	if (restIndex >= 0)
	{
		RestBySleeper();
		return;
	}

	if (reservoir->ShoreDistance(player->Position()) >= 1.8f) return;

	waterMeter = 100.0f;
	audio.Play(SND_WELL);
	int room = kBagCapacity - BagCount();
	int fill = room < 3 ? room : 3;
	if (fill < 0) fill = 0;
	inventory[ITEM_CLEAN_WATER] += fill;

	char buf[256];
	sprintf_s(buf, sizeof(buf), "물을 실컷 마시고 물병 %d개를 채웠다.", fill);
	ShowMessage(buf, 3.0f);
}

void Game::DrawRouteHud()
{
	const int w = renderer->GetWidth();

	char objective[256];
	GuideText(objective, sizeof(objective));
	DrawObjective(objective);
	DrawCombatHud();
	DrawWeatherHud();

	// A note has come up on her map since it was last opened.
	if (mapUnread)
	{
		float pulse = 0.75f + 0.25f * sinf(time * 3.0f);
		DrawHudLine("[M] 할머니의 지도에 새 글씨", Vec3(0.93f, 0.86f, 0.66f) * pulse);
	}
	if (hayulUnread)
	{
		float pulse = 0.75f + 0.25f * sinf(time * 3.0f);
		DrawHudLine("[M] 하율의 지도에 새 표시", Vec3(0.93f, 0.86f, 0.66f) * pulse);
	}

	const ChunkActor* here = EnsureChunk(playerChunkX, playerChunkZ);
	char lines[5][128];
	sprintf_s(lines[0], sizeof(lines[0]), "시드  %016llX", (unsigned long long)routeMap.WorldSeed());
	sprintf_s(lines[1], sizeof(lines[1]), "청크 (%d, %d)  단계 %d", here->cx, here->cz, here->stage);
	sprintf_s(lines[2], sizeof(lines[2]), "청크 해시  %016llX", (unsigned long long)here->hash);
	sprintf_s(lines[3], sizeof(lines[3]), "생성된 청크  %d", routeMap.GeneratedCount());
	sprintf_s(lines[4], sizeof(lines[4]), "남은 옛 세상  %d%%", (int)(here->modernity * 100.0f + 0.5f));

	int boxW = 0;
	for (int i = 0; i < 5; ++i)
	{
		int tw = renderer->TextWidth(lines[i], false);
		if (tw > boxW) boxW = tw;
	}

	hudRightBottom = 18.0f + 116.0f;
	if (!UnderMemoMap((float)(w - boxW - 46), 18.0f, (float)(boxW + 28), 116.0f))
	{
		renderer->DrawPanelPx((float)(w - boxW - 46), 18.0f, (float)(boxW + 28), 116.0f, UI_MIST, kHudPanel, 0.38f);
		for (int i = 0; i < 5; ++i)
			renderer->DrawTexts(w - boxW - 32, 40 + i * 20, lines[i], i == 0 ? kHudInk : kHudDim, false);
	}

	DrawGuideCard();
	DrawPopups();
	DrawSurvivalHud();
	DrawCommonHud("WASD 이동  SPACE 구르기  J 공격  Q 약초  R 마시기  F 먹기  L 손전등  I 배낭  B 도감  M 지도  C 능력치  E 사용  F4 옵션");
	DrawTitleCard("32번 국도", "처음 나선 바깥");
	DrawTitleCardAt("은행나무 읍내", "첫 길의 끝", townCardTimer);
	DrawTitleCardAt("뿌리", "네가 살 곳", settleCardTimer);
	DrawNarration();
	DrawMemoMap();
	DrawDialog();
	DrawStatPanel();
	DrawBagPanel();
	DrawJournalPanel();
	DrawMapPanel();
}

void Game::DrawGuideCard()
{
	if (guide < GUIDE_ASSIGN_STATS || guide > GUIDE_ASSIGN_AGAIN) return;

	const int w = renderer->GetWidth();

	const char* lines[] =
	{
		"성장하는 법",
		"짐승과 유물은 경험치를 준다.",
		"경험치가 가득 차면 레벨이 오른다:",
		"  능력치 +3점, 체력 완전 회복.",
		"레벨마다 필요한 경험치가 늘어난다.",
		"C로 능력치 창을 열고 자유롭게 분배하라.",
	};
	const int lineCount = (int)(sizeof(lines) / sizeof(lines[0]));

	int boxW = 0;
	for (int i = 0; i < lineCount; ++i)
	{
		int tw = renderer->TextWidth(lines[i], false);
		if (tw > boxW) boxW = tw;
	}

	// Under the chunk box, not over its last line.
	float x = (float)(w - boxW - 46);
	float y = hudRightBottom + 10.0f;
	float boxH = 24.0f + 20.0f * (float)lineCount;
	hudRightBottom = y + boxH;
	if (UnderMemoMap(x, y, (float)(boxW + 28), boxH)) return;
	renderer->DrawPanelPx(x, y, (float)(boxW + 28), boxH, UI_MIST, kHudPanel, 0.45f);
	for (int i = 0; i < lineCount; ++i)
		renderer->DrawTexts((int)x + 14, (int)y + 26 + i * 20, lines[i], i == 0 ? kHudAccent : kHudInk, false);
}

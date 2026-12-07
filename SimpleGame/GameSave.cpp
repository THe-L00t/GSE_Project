#include "stdafx.h"
#include "Game.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <direct.h>
#include <fstream>
#include <sstream>

namespace
{
	const char* kSaveDir = "Saves";
	const int   kSaveVersion = 1;

	enum PauseItem
	{
		PAUSE_RESUME,
		PAUSE_SAVE,
		PAUSE_LOAD,
		PAUSE_OPTIONS,
		PAUSE_QUIT,
		PAUSE_ITEM_COUNT
	};

	const char* kPauseItems[PAUSE_ITEM_COUNT] = { "계속하기", "저장하기", "불러오기", "설정", "끝내기" };
	const char* kSeasonNames[SEASON_COUNT] = { "봄", "여름", "가을", "겨울" };

	typedef std::unordered_map<std::string, std::string> SaveFields;

	void SlotPath(int slot, char* buf, size_t size)
	{
		sprintf_s(buf, size, "%s/Slot%d.txt", kSaveDir, slot + 1);
	}

	// key=value lines; the chunk lines repeat their key, so they are kept apart in order.
	bool ReadSaveFile(int slot, SaveFields& fields, std::vector<std::string>* chunks)
	{
		char path[64];
		SlotPath(slot, path, sizeof(path));
		std::ifstream file(path);
		if (!file) return false;

		std::string line;
		while (std::getline(file, line))
		{
			if (!line.empty() && line.back() == '\r') line.pop_back();
			size_t eq = line.find('=');
			if (eq == std::string::npos) continue;
			std::string key = line.substr(0, eq);
			std::string value = line.substr(eq + 1);
			if (key == "chunk")
			{
				if (chunks) chunks->push_back(value);
			}
			else
			{
				fields[key] = value;
			}
		}
		return atoi(fields["version"].c_str()) == kSaveVersion;
	}

	const std::string* Field(const SaveFields& f, const char* key)
	{
		SaveFields::const_iterator found = f.find(key);
		return found == f.end() ? nullptr : &found->second;
	}

	int FieldInt(const SaveFields& f, const char* key, int fallback, int low, int high)
	{
		const std::string* v = Field(f, key);
		if (!v) return fallback;
		int n = atoi(v->c_str());
		return n < low ? low : (n > high ? high : n);
	}

	float FieldFloat(const SaveFields& f, const char* key, float fallback)
	{
		const std::string* v = Field(f, key);
		return v ? (float)atof(v->c_str()) : fallback;
	}

	bool FieldBool(const SaveFields& f, const char* key)
	{
		return FieldInt(f, key, 0, 0, 1) != 0;
	}

	void FieldInts(const SaveFields& f, const char* key, int* out, int count)
	{
		const std::string* v = Field(f, key);
		if (!v) return;
		std::istringstream in(*v);
		for (int i = 0; i < count; ++i)
		{
			if (!(in >> out[i])) break;
		}
	}

	void FieldBools(const SaveFields& f, const char* key, bool* out, int count)
	{
		const std::string* v = Field(f, key);
		if (!v) return;
		std::istringstream in(*v);
		int n = 0;
		for (int i = 0; i < count && (in >> n); ++i) out[i] = n != 0;
	}

	void WriteInts(FILE* file, const char* key, const int* values, int count)
	{
		fprintf(file, "%s=", key);
		for (int i = 0; i < count; ++i) fprintf(file, i == 0 ? "%d" : " %d", values[i]);
		fprintf(file, "\n");
	}

	void WriteBools(FILE* file, const char* key, const bool* values, int count)
	{
		fprintf(file, "%s=", key);
		for (int i = 0; i < count; ++i) fprintf(file, i == 0 ? "%d" : " %d", values[i] ? 1 : 0);
		fprintf(file, "\n");
	}

	void WriteList(FILE* file, const std::vector<float>& values)
	{
		fprintf(file, " %d", (int)values.size());
		for (size_t i = 0; i < values.size(); ++i) fprintf(file, " %.9g", values[i]);
	}

	void WriteList(FILE* file, const std::vector<bool>& values)
	{
		fprintf(file, " %d", (int)values.size());
		for (size_t i = 0; i < values.size(); ++i) fprintf(file, " %d", values[i] ? 1 : 0);
	}

	bool ReadList(std::istringstream& in, std::vector<float>& values)
	{
		int count = 0;
		if (!(in >> count) || count < 0 || count > 4096) return false;
		values.assign(count, 0.0f);
		for (int i = 0; i < count; ++i)
		{
			if (!(in >> values[i])) return false;
		}
		return true;
	}

	bool ReadList(std::istringstream& in, std::vector<bool>& values)
	{
		int count = 0;
		if (!(in >> count) || count < 0 || count > 4096) return false;
		values.assign(count, false);
		for (int i = 0; i < count; ++i)
		{
			int n = 0;
			if (!(in >> n)) return false;
			values[i] = n != 0;
		}
		return true;
	}

	const char* PlaceName(int guide)
	{
		switch (guide)
		{
		case GUIDE_TOWN_WALL: return "은행나무 읍내";
		case GUIDE_RIDGE:     return "송전탑 능선 가는 길";
		case GUIDE_ROOT:      return "잠든 도시";
		case GUIDE_HOME:
		case GUIDE_STOCK:     return "큰 나무 밑";
		case GUIDE_EXPLORE:   return "뿌리내린 곳";
		default:              return "32번 국도";
		}
	}
}

void Game::OpenPauseMenu()
{
	pauseOpen = true;
	pauseCursor = 0;
	pauseNote.clear();
	audio.Play(SND_UI_OPEN);
}

void Game::HandlePauseKey(unsigned char key)
{
	switch (key)
	{
	case 'w':
		pauseCursor = (pauseCursor + PAUSE_ITEM_COUNT - 1) % PAUSE_ITEM_COUNT;
		pauseNote.clear();
		audio.Play(SND_UI_MOVE);
		break;
	case 's':
		pauseCursor = (pauseCursor + 1) % PAUSE_ITEM_COUNT;
		pauseNote.clear();
		audio.Play(SND_UI_MOVE);
		break;
	case 27:
		pauseOpen = false;
		audio.Play(SND_UI_CLOSE);
		break;
	case 'e':
	case ' ':
	case '\r':
		switch (pauseCursor)
		{
		case PAUSE_RESUME:
			pauseOpen = false;
			audio.Play(SND_UI_CLOSE);
			break;
		case PAUSE_SAVE:
		{
			const char* why = nullptr;
			if (CanSave(&why)) OpenSlots(true);
			else pauseNote = why;
			break;
		}
		case PAUSE_LOAD:
			OpenSlots(false);
			break;
		case PAUSE_OPTIONS:
			ToggleOptions();
			break;
		default:
			quit = true;
			break;
		}
		break;
	default:
		break;
	}
}

bool Game::CanSave(const char** why) const
{
	if (level != LEVEL_ROUTE) *why = "물안개 마을을 떠난 뒤부터 저장할 수 있다.";
	else if (deathTimer >= 0.0f) *why = "긴 잠에서 깬 뒤에 저장할 수 있다.";
	else if (DialogOpen() || !storyQueue.empty() || settleCardTimer != -1.0f) *why = "이야기가 끝난 뒤에 저장할 수 있다.";
	else return true;
	return false;
}

void Game::OpenSlots(bool saving)
{
	slotOpen = true;
	slotSaving = saving;
	slotConfirm = false;
	slotNote.clear();
	ReadSlotInfo();

	// Loading starts on the newest save; saving on the first empty slot, or the newest when all are used.
	slotCursor = 0;
	int newest = -1;
	for (int i = 0; i < kSaveSlots; ++i)
	{
		if (slotInfo[i].used && (newest < 0 || strcmp(slotInfo[i].savedAt, slotInfo[newest].savedAt) > 0)) newest = i;
	}
	if (newest >= 0) slotCursor = newest;
	if (saving)
	{
		for (int i = 0; i < kSaveSlots; ++i)
		{
			if (!slotInfo[i].used)
			{
				slotCursor = i;
				break;
			}
		}
	}
	audio.Play(SND_UI_OPEN);
}

void Game::ReadSlotInfo()
{
	for (int i = 0; i < kSaveSlots; ++i)
	{
		SaveSlotInfo& info = slotInfo[i];
		info = SaveSlotInfo();
		SaveFields f;
		if (!ReadSaveFile(i, f, nullptr)) continue;
		info.used = true;
		info.level = FieldInt(f, "level", 1, 1, 999);
		info.guide = FieldInt(f, "guide", 0, 0, GUIDE_STOCK);
		info.season = FieldInt(f, "season", 0, 0, SEASON_COUNT - 1);
		info.playTime = FieldFloat(f, "time", 0.0f);
		const std::string* at = Field(f, "saved");
		if (at) strncpy_s(info.savedAt, sizeof(info.savedAt), at->c_str(), _TRUNCATE);
	}
}

void Game::HandleSlotKey(unsigned char key)
{
	switch (key)
	{
	case 'w':
	case 's':
		slotCursor = (slotCursor + (key == 's' ? 1 : kSaveSlots - 1)) % kSaveSlots;
		slotConfirm = false;
		slotNote.clear();
		audio.Play(SND_UI_MOVE);
		break;
	case 27:
		if (slotConfirm)
		{
			slotConfirm = false;
			slotNote.clear();
		}
		else
		{
			slotOpen = false;
		}
		audio.Play(SND_UI_CLOSE);
		break;
	case 'e':
	case ' ':
	case '\r':
	{
		const SaveSlotInfo& info = slotInfo[slotCursor];
		char buf[128];
		if (slotSaving)
		{
			if (info.used && !slotConfirm)
			{
				slotConfirm = true;
				sprintf_s(buf, sizeof(buf), "슬롯 %d에 덮어쓸까?  E 덮어쓰기 · ESC 취소", slotCursor + 1);
				slotNote = buf;
				audio.Play(SND_UI_MOVE);
				break;
			}
			slotConfirm = false;
			bool saved = SaveToSlot(slotCursor);
			ReadSlotInfo();
			sprintf_s(buf, sizeof(buf), saved ? "슬롯 %d에 저장했다." : "슬롯 %d에 저장하지 못했다.", slotCursor + 1);
			slotNote = buf;
			audio.Play(SND_UI_CONFIRM);
			break;
		}

		if (!info.used)
		{
			slotNote = "빈 슬롯이다.";
			break;
		}
		// From play, what has not been saved goes with it; the title has nothing to lose.
		if (!onTitle && !slotConfirm)
		{
			slotConfirm = true;
			slotNote = "저장하지 않은 진행은 사라진다.  E 불러오기 · ESC 취소";
			audio.Play(SND_UI_MOVE);
			break;
		}
		slotConfirm = false;
		if (LoadFromSlot(slotCursor))
		{
			slotOpen = false;
			pauseOpen = false;
			audio.Play(SND_UI_CONFIRM);
		}
		else
		{
			slotNote = "이 슬롯을 읽지 못했다.";
		}
		break;
	}
	default:
		break;
	}
}

bool Game::SaveToSlot(int slot)
{
	_mkdir(kSaveDir);
	char path[64];
	SlotPath(slot, path, sizeof(path));
	FILE* file = nullptr;
	if (fopen_s(&file, path, "w") != 0 || !file) return false;

	char stamp[20] = "";
	time_t now = std::time(nullptr);
	tm local;
	if (localtime_s(&local, &now) == 0) strftime(stamp, sizeof(stamp), "%Y-%m-%d %H:%M", &local);

	fprintf(file, "version=%d\n", kSaveVersion);
	fprintf(file, "saved=%s\n", stamp);
	fprintf(file, "seed=%llu\n", (unsigned long long)routeMap.WorldSeed());
	fprintf(file, "time=%.9g\n", time);
	fprintf(file, "guide=%d\n", guide);

	fprintf(file, "level=%d\nxp=%d\npoints=%d\n", stats.level, stats.xp, stats.unspentPoints);
	WriteInts(file, "stat", stats.stat, STAT_COUNT);
	fprintf(file, "health=%.9g\n", health);
	fprintf(file, "weapon=%d\n", player->weapon ? 1 : 0);
	const Vec3& pos = player->Position();
	fprintf(file, "x=%.9g\nz=%.9g\nyaw=%.9g\n", pos.x, pos.z, player->Yaw());

	WriteInts(file, "inventory", inventory, ITEM_TYPE_COUNT);
	fprintf(file, "water=%.9g\nfood=%.9g\nwarmth=%.9g\nwarmthActive=%d\n", waterMeter, foodMeter, warmthMeter, warmthActive ? 1 : 0);
	fprintf(file, "spores=%.9g\nrouteTime=%.9g\ninsight=%d\n", sporeExposure, routeTime, natureInsight);
	fprintf(file, "torchOwned=%d\ntorchOn=%d\nbattery=%.9g\n", torchOwned ? 1 : 0, torchOn ? 1 : 0, torchBattery);
	fprintf(file, "meals=%d\nherbsUsed=%d\nstatConfirms=%d\n", mealsEaten, herbsUsed, statConfirmations);
	WriteBools(file, "relics", relicFound, kRelicCount);
	WriteBools(file, "enemySeen", enemySeen, ENEMY_TYPE_COUNT);
	WriteInts(file, "kills", kills, ENEMY_TYPE_COUNT);
	WriteInts(file, "pickups", pickups, ITEM_TYPE_COUNT);

	WriteBools(file, "memos", memoSeen, MEMO_COUNT);
	fprintf(file, "mapUnread=%d\nnextRecall=%d\nrelicsTold=%d\nroadDreams=%d\n", mapUnread ? 1 : 0, nextRecall, relicsTold, roadDreams);
	WriteBools(file, "firstFound", firstFound, ITEM_TYPE_COUNT);
	fprintf(file, "restLanternSeen=%d\nbusQueueSeen=%d\nreservoirFound=%d\ntownReached=%d\n",
			restLanternSeen ? 1 : 0, busQueueSeen ? 1 : 0, reservoirFound ? 1 : 0, townReached ? 1 : 0);
	fprintf(file, "townWallRead=%d\nridgeClimbed=%d\ncityEntered=%d\nparentsFound=%d\nrootReached=%d\n",
			townWallRead ? 1 : 0, ridgeClimbed ? 1 : 0, cityEntered ? 1 : 0, parentsFound ? 1 : 0, rootReached ? 1 : 0);

	WriteBools(file, "homeBuilt", homeBuilt, kHomeProjects);
	WriteInts(file, "store", store, ITEM_TYPE_COUNT);
	fprintf(file, "gardenReady=%d\ngardenTimer=%.9g\nwellTimer=%.9g\nsettled=%d\n", gardenReady, gardenTimer, wellTimer, settled ? 1 : 0);
	WriteBools(file, "neighborMet", neighborMet, kNeighborCount);
	WriteInts(file, "neighborTalks", neighborTalks, kNeighborCount);
	fprintf(file, "neighborsSeen=%d\n", neighborsSeen ? 1 : 0);
	fprintf(file, "yeoulStage=%d\nyeoulTip=%d\n", yeoulStage, yeoulTip);
	WriteBools(file, "placeSeen", placeSeen, PLACE_COUNT);
	fprintf(file, "riceRecalled=%d\nyeoulGardenTold=%d\nyeoulGardenThanked=%d\nwifeStage=%d\nwifeDreamSeen=%d\n", riceRecalled ? 1 : 0,
			yeoulGardenTold ? 1 : 0, yeoulGardenThanked ? 1 : 0, wifeStage, wifeDreamSeen ? 1 : 0);
	WriteInts(file, "hayulMap", hayulSite, HAYUL_SITE_COUNT);
	fprintf(file, "hayulUnread=%d\n", hayulUnread ? 1 : 0);

	fprintf(file, "timeOfDay=%.9g\nseason=%d\nseasonDay=%d\nweather=%d\nweatherTimer=%.9g\n", timeOfDay, season, seasonDay, weather, weatherTimer);
	fprintf(file, "snowCover=%.9g\nwetness=%.9g\nforecast=%d\n", snowCover, wetness, forecast);

	// What each visited chunk has given up: finds taken, creatures waiting to come back, bushes picked, dreams seen.
	for (std::unordered_map<uint64_t, ChunkState>::const_iterator it = chunkStates.begin(); it != chunkStates.end(); ++it)
	{
		const ChunkState& s = it->second;
		fprintf(file, "chunk=%d %d", s.cx, s.cz);
		WriteList(file, s.respawnAt);
		WriteList(file, s.itemTaken);
		WriteList(file, s.swarmCleared);
		WriteList(file, s.bushRegrowAt);
		WriteList(file, s.sleeperRested);
		fprintf(file, "\n");
	}

	bool ok = ferror(file) == 0;
	fclose(file);
	return ok;
}

bool Game::LoadFromSlot(int slot)
{
	SaveFields f;
	std::vector<std::string> chunkLines;
	if (!ReadSaveFile(slot, f, &chunkLines)) return false;
	const std::string* seedText = Field(f, "seed");
	uint64_t seed = seedText ? strtoull(seedText->c_str(), nullptr, 10) : 0;
	if (seed == 0) return false;

	// Whatever was open or under way goes.
	onTitle = false;
	titleLeave = -1.0f;
	bagOpen = journalOpen = mapOpen = statPanelOpen = packOpen = false;
	for (int i = 0; i < STAT_COUNT; ++i) pendingPoints[i] = 0;
	storyQueue.clear();
	showcaseRelic = -1;
	showcaseFade = 0.0f;
	memoMap = -1;
	panMemo = -1;
	placePan = 0.0f;
	hitStop = 0.0f;
	levelUpTimer = 0.0f;
	hurtFlash = 0.0f;
	shake = 0.0f;
	message.clear();
	messageTimer = 0.0f;

	// What StartRoute reads: the landmark finds already taken, and whether the pipe is in hand.
	stats.level = FieldInt(f, "level", 1, 1, 999);
	stats.xp = FieldInt(f, "xp", 0, 0, 1000000);
	stats.unspentPoints = FieldInt(f, "points", 0, 0, 999);
	FieldInts(f, "stat", stats.stat, STAT_COUNT);
	FieldBools(f, "relics", relicFound, kRelicCount);
	if (FieldBool(f, "weapon"))
	{
		EquipWeapon();
	}
	else if (player->weapon)
	{
		player->weapon->Destroy();
		player->weapon = nullptr;
	}

	time = FieldFloat(f, "time", 0.0f);
	StartRoute(seed);

	// StartRoute begins the road afresh; what was saved goes back over it.
	health = Clampf(FieldFloat(f, "health", MaxHealth(stats)), 1.0f, MaxHealth(stats));
	FieldInts(f, "inventory", inventory, ITEM_TYPE_COUNT);
	waterMeter = Clampf(FieldFloat(f, "water", waterMeter), 0.0f, 100.0f);
	foodMeter = Clampf(FieldFloat(f, "food", foodMeter), 0.0f, 100.0f);
	warmthMeter = Clampf(FieldFloat(f, "warmth", warmthMeter), 0.0f, 100.0f);
	warmthActive = FieldBool(f, "warmthActive");
	sporeExposure = Saturatef(FieldFloat(f, "spores", sporeExposure));
	routeTime = FieldFloat(f, "routeTime", 0.0f);
	natureInsight = FieldInt(f, "insight", 0, 0, 1000);
	torchOwned = FieldBool(f, "torchOwned");
	torchOn = torchOwned && FieldBool(f, "torchOn");
	torchBattery = Clampf(FieldFloat(f, "battery", 100.0f), 0.0f, 100.0f);
	mealsEaten = FieldInt(f, "meals", 0, 0, 1000000);
	herbsUsed = FieldInt(f, "herbsUsed", 0, 0, 1000000);
	statConfirmations = FieldInt(f, "statConfirms", 0, 0, 1000000);
	FieldBools(f, "enemySeen", enemySeen, ENEMY_TYPE_COUNT);
	FieldInts(f, "kills", kills, ENEMY_TYPE_COUNT);
	FieldInts(f, "pickups", pickups, ITEM_TYPE_COUNT);

	FieldBools(f, "memos", memoSeen, MEMO_COUNT);
	mapUnread = FieldBool(f, "mapUnread");
	nextRecall = FieldInt(f, "nextRecall", 4, 0, 999);
	relicsTold = FieldInt(f, "relicsTold", 0, 0, 999);
	roadDreams = FieldInt(f, "roadDreams", 0, 0, 999);
	FieldBools(f, "firstFound", firstFound, ITEM_TYPE_COUNT);
	restLanternSeen = FieldBool(f, "restLanternSeen");
	busQueueSeen = FieldBool(f, "busQueueSeen");
	reservoirFound = FieldBool(f, "reservoirFound");
	townReached = FieldBool(f, "townReached");
	townWallRead = FieldBool(f, "townWallRead");
	ridgeClimbed = FieldBool(f, "ridgeClimbed");
	cityEntered = FieldBool(f, "cityEntered");
	parentsFound = FieldBool(f, "parentsFound");
	rootReached = FieldBool(f, "rootReached");
	if (rootReached) PlaceHomeSafePoint();

	FieldBools(f, "homeBuilt", homeBuilt, kHomeProjects);
	FieldInts(f, "store", store, ITEM_TYPE_COUNT);
	gardenReady = FieldInt(f, "gardenReady", 0, 0, (int)(sizeof(gardenCrops) / sizeof(gardenCrops[0])));
	gardenTimer = FieldFloat(f, "gardenTimer", 0.0f);
	wellTimer = FieldFloat(f, "wellTimer", 0.0f);
	settled = FieldBool(f, "settled");
	FieldBools(f, "neighborMet", neighborMet, kNeighborCount);
	FieldInts(f, "neighborTalks", neighborTalks, kNeighborCount);
	neighborsSeen = FieldBool(f, "neighborsSeen");
	// Saves from before Yeoul was met in the city (v0.11 until 11-30) have no stage: under the tree if it was reached.
	yeoulStage = FieldInt(f, "yeoulStage", rootReached ? 4 : 0, 0, 4);
	if (rootReached) yeoulStage = 4;
	yeoulTip = FieldInt(f, "yeoulTip", 0, 0, 16);
	FieldBools(f, "placeSeen", placeSeen, PLACE_COUNT);
	riceRecalled = FieldBool(f, "riceRecalled");
	yeoulGardenTold = FieldBool(f, "yeoulGardenTold");
	yeoulGardenThanked = FieldBool(f, "yeoulGardenThanked");
	wifeStage = FieldInt(f, "wifeStage", 0, 0, 3);
	wifeDreamSeen = FieldBool(f, "wifeDreamSeen");
	// Saves from before her own map (12-07) have none: the next frame marks and draws what the story has reached.
	FieldInts(f, "hayulMap", hayulSite, HAYUL_SITE_COUNT);
	for (int i = 0; i < HAYUL_SITE_COUNT; ++i) hayulSite[i] = hayulSite[i] < 0 ? 0 : (hayulSite[i] > 2 ? 2 : hayulSite[i]);
	hayulUnread = FieldBool(f, "hayulUnread");
	if (memoSeen[MEMO_TREE] && hayulSite[HAYUL_LONE_TREE] == 0) hayulSite[HAYUL_LONE_TREE] = 2;
	sheetTaping = -1.0f;
	yeoulTimer = 0.0f;
	RefreshHomeLooks();

	timeOfDay = Clampf(FieldFloat(f, "timeOfDay", timeOfDay), 0.0f, 0.999f);
	season = FieldInt(f, "season", season, 0, SEASON_COUNT - 1);
	for (int i = 0; i < SEASON_COUNT; ++i) seasonWeight[i] = i == season ? 1.0f : 0.0f;
	seasonDay = FieldInt(f, "seasonDay", 0, 0, 1000);
	weather = FieldInt(f, "weather", WEATHER_CLEAR, 0, WEATHER_COUNT - 1);
	forecast = FieldInt(f, "forecast", -1, -1, WEATHER_COUNT - 1);
	weatherTimer = FieldFloat(f, "weatherTimer", 60.0f);
	snowCover = Saturatef(FieldFloat(f, "snowCover", 0.0f));
	wetness = Saturatef(FieldFloat(f, "wetness", 0.0f));

	// The chunks StartRoute woke around the start go back to sleep, so they wake again with what was saved.
	for (std::unordered_map<uint64_t, ChunkState>::iterator it = chunkStates.begin(); it != chunkStates.end(); ++it)
	{
		if (it->second.active) DeactivateChunk(it->second);
	}
	chunkStates.clear();
	for (size_t i = 0; i < chunkLines.size(); ++i)
	{
		std::istringstream in(chunkLines[i]);
		ChunkState s;
		if (!(in >> s.cx >> s.cz)) continue;
		if (!ReadList(in, s.respawnAt) || !ReadList(in, s.itemTaken) || !ReadList(in, s.swarmCleared) ||
			!ReadList(in, s.bushRegrowAt) || !ReadList(in, s.sleeperRested)) continue;
		chunkStates[ChunkMap::Key(s.cx, s.cz)] = s;
	}
	scene.RemoveDestroyed();

	player->SetPosition(Vec3(FieldFloat(f, "x", 0.0f), 0.0f, FieldFloat(f, "z", -7.0f)));
	player->SetYaw(FieldFloat(f, "yaw", 0.0f));
	camera->SetPosition(player->Position());
	camera->orthoHeight = viewHeight;
	PlaceYeoul();
	StreamChunks();
	UpdateChunkActivation();

	// The step's own setup again: the mites or the boar it waits on come back, counted from now.
	SetGuide(FieldInt(f, "guide", GUIDE_TAKE_PIPE, GUIDE_TAKE_PIPE, GUIDE_STOCK));

	char buf[64];
	sprintf_s(buf, sizeof(buf), "슬롯 %d에서 이어 간다.", slot + 1);
	ShowMessage(buf, 3.0f);
	return true;
}

void Game::DrawPauseMenu()
{
	if (!pauseOpen || slotOpen || optionsOpen) return;

	const int w = renderer->GetWidth();
	const int h = renderer->GetHeight();
	renderer->DrawFade(Vec3(0.02f, 0.03f, 0.04f), 0.5f);
	HoldClicks();

	float pw = 380.0f, ph = 380.0f;
	float px = (float)w * 0.5f - pw * 0.5f;
	float py = (float)h * 0.5f - ph * 0.5f;
	renderer->DrawPanelPx(px, py, pw, ph, UI_WINDOW, Vec3(0.10f, 0.11f, 0.10f), 0.94f);
	renderer->DrawPanelPx(px, py, pw, 3.0f, UI_RULE, Vec3(0.45f, 0.60f, 0.50f), 0.8f);

	const char* title = "잠시 멈춤";
	renderer->DrawTexts(w / 2 - renderer->TextWidth(title, true) / 2, (int)py + 48, title, kHudInk, true);

	int y = (int)py + 108;
	for (int i = 0; i < PAUSE_ITEM_COUNT; ++i)
	{
		bool chosen = i == pauseCursor;
		if (chosen)
			renderer->DrawPanelPx(px + 40.0f, (float)y - 27.0f, pw - 80.0f, 38.0f, UI_SELECT, Vec3(0.25f, 0.40f, 0.34f), 0.5f);
		int tw = renderer->TextWidth(kPauseItems[i], true);
		renderer->DrawTexts(w / 2 - tw / 2, y, kPauseItems[i], chosen ? kHudAccent : kHudInk, true, chosen ? 1.0f : 0.7f);
		AddHotspot(px + 40.0f, (float)y - 27.0f, pw - 80.0f, 38.0f, 'e', 0, &pauseCursor, i);
		y += 44;
	}

	if (!pauseNote.empty())
	{
		int tw = renderer->TextWidth(pauseNote.c_str(), false);
		renderer->DrawTexts(w / 2 - tw / 2, (int)(py + ph) - 46, pauseNote.c_str(), kHudAccent, false);
	}
	const KeyHint help[] = { { "W/S 고르기", 0 }, { "E 선택", 'e' }, { "ESC 돌아가기", 27 } };
	DrawKeyHints(w / 2 - KeyHintsWidth(help, 3) / 2, (int)(py + ph) - 18, help, 3, kHudDim);
}

void Game::DrawSlotPanel()
{
	if (!slotOpen || optionsOpen) return;

	const int w = renderer->GetWidth();
	const int h = renderer->GetHeight();
	renderer->DrawFade(Vec3(0.02f, 0.03f, 0.04f), 0.55f);
	HoldClicks();

	float pw = 620.0f, ph = 500.0f;
	float px = (float)w * 0.5f - pw * 0.5f;
	float py = (float)h * 0.5f - ph * 0.5f;
	renderer->DrawPanelPx(px, py, pw, ph, UI_WINDOW, Vec3(0.10f, 0.11f, 0.10f), 0.94f);
	renderer->DrawPanelPx(px, py, pw, 3.0f, UI_RULE, Vec3(0.45f, 0.60f, 0.50f), 0.8f);

	int x = (int)px + 36;
	renderer->DrawTexts(x, (int)py + 44, slotSaving ? "저장하기" : "불러오기", kHudInk, true);

	const float rowH = 64.0f;
	float rowTop = py + 72.0f;
	char line[160];
	for (int i = 0; i < kSaveSlots; ++i)
	{
		const SaveSlotInfo& info = slotInfo[i];
		bool chosen = i == slotCursor;
		float top = rowTop + rowH * (float)i;
		if (chosen)
			renderer->DrawPanelPx(px + 20.0f, top, pw - 40.0f, rowH - 6.0f, UI_SELECT, Vec3(0.25f, 0.40f, 0.34f), slotConfirm ? 0.7f : 0.45f);
		AddHotspot(px + 20.0f, top, pw - 40.0f, rowH - 6.0f, 'e', 0, &slotCursor, i);

		// An empty slot only dims while loading; saving into it is as good as any.
		bool dim = !info.used && !slotSaving;
		Vec3 head = chosen ? kHudAccent : (dim ? kHudDim : kHudInk);
		sprintf_s(line, sizeof(line), "슬롯 %d", i + 1);
		renderer->DrawTexts(x + 8, (int)top + 25, line, head, false);
		if (!info.used)
		{
			renderer->DrawTexts(x + 120, (int)top + 25, "비어 있음", kHudDim, false);
			continue;
		}
		renderer->DrawTexts(x + 120, (int)top + 25, PlaceName(info.guide), chosen ? kHudInk : kHudDim, false);
		int stampWidth = renderer->TextWidth(info.savedAt, false);
		renderer->DrawTexts((int)(px + pw) - 44 - stampWidth, (int)top + 25, info.savedAt, kHudDim, false);
		sprintf_s(line, sizeof(line), "레벨 %d  ·  %s  ·  플레이 %d분", info.level, kSeasonNames[info.season], (int)(info.playTime / 60.0f));
		renderer->DrawTexts(x + 120, (int)top + 49, line, kHudDim, false);
	}

	if (!slotNote.empty())
		renderer->DrawTexts(x, (int)(py + ph) - 48, slotNote.c_str(), kHudAccent, false);
	const KeyHint help[] = { { "W/S 고르기", 0 }, { slotSaving ? "E·클릭 저장" : "E·클릭 불러오기", 'e' }, { "ESC·오른쪽 클릭 돌아가기", 27 } };
	DrawKeyHints(x, (int)(py + ph) - 20, help, 3, kHudDim);
}

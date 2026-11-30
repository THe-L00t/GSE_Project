#include "stdafx.h"
#include "Game.h"

#include <cstdarg>
#include <cstdio>

namespace
{
	const char* kTutorialNames[] =
	{
		"WAKE", "FETCH_WATER", "BRING_WATER", "FORAGE", "BRING_FOOD", "EAT", "FETCH_TORCH", "BRING_TORCH",
		"DUSK", "WATCH_DEER", "BEDTIME", "FIND_GRANDMOTHER", "READ_LETTER", "PACK", "LEAVE", "DONE"
	};

	const char* kGuideNames[] =
	{
		"TAKE_PIPE", "FIGHT_MITES", "ASSIGN_STATS", "FIGHT_BOAR", "ASSIGN_AGAIN", "BUS_STOP", "FIND_WATER", "REACH_TOWN", "EXPLORE",
		"TOWN_WALL", "RIDGE", "ROOT", "HOME", "STOCK"
	};

	const char* kEnemyStateNames[] =
	{
		"IDLE", "CHASE", "WINDUP", "STRIKE", "RECOVER", "DYING"
	};

	template <size_t N>
	const char* NameAt(const char* (&names)[N], int index)
	{
		return (index >= 0 && index < (int)N) ? names[index] : "?";
	}

	void Append(std::string& out, const char* format, ...)
	{
		char buf[512];
		va_list args;
		va_start(args, format);
		vsnprintf(buf, sizeof(buf), format, args);
		va_end(args);
		out += buf;
	}

	// A line of the story as a JSON string: some quote what was said.
	std::string JsonText(const std::string& s)
	{
		std::string out = "\"";
		for (size_t i = 0; i < s.size(); ++i)
		{
			char c = s[i];
			if (c == '"' || c == '\\') out += '\\';
			if ((unsigned char)c < 0x20) continue;
			out += c;
		}
		return out + "\"";
	}

	void AppendVec(std::string& out, const char* key, const Vec3& v)
	{
		Append(out, "\"%s\":[%.2f,%.2f,%.2f]", key, v.x, v.y, v.z);
	}
}

std::string Game::MonitorJson() const
{
	std::string out;
	out.reserve(4096);

	int minutes = (int)(timeOfDay * 24.0f * 60.0f);
	Append(out, "{\"world\":{\"level\":\"%s\",\"day\":%d,\"clock\":\"%02d:%02d\",\"timeOfDay\":%.3f,\"timeScale\":%.1f,"
				"\"time\":%.1f,\"tick\":%d,\"sporeExposure\":%.3f,\"tutorial\":\"%s\",\"guide\":\"%s\",\"chunk\":[%d,%d],\"paused\":%s},",
		   level == LEVEL_VILLAGE ? "VILLAGE" : "ROUTE", day, minutes / 60, minutes % 60, timeOfDay, timeScale,
		   time, tick, sporeExposure, NameAt(kTutorialNames, tutorial), NameAt(kGuideNames, guide),
		   playerChunkX, playerChunkZ, MenuOpen() ? "true" : "false");

	static const char* kSeasonIds[SEASON_COUNT] = { "SPRING", "SUMMER", "AUTUMN", "WINTER" };
	static const char* kWeatherIds[WEATHER_COUNT] = { "CLEAR", "RAIN", "SNOW", "WIND", "SPORES" };
	Append(out, "\"weather\":{\"season\":\"%s\",\"seasonDay\":%d,\"weather\":\"%s\",\"next\":%.0f,\"forecast\":\"%s\","
				"\"rain\":%.2f,\"snow\":%.2f,\"wind\":%.2f,\"snowCover\":%.2f,\"wetness\":%.2f},",
		   kSeasonIds[season], seasonDay + 1, kWeatherIds[weather], weatherTimer, forecast >= 0 ? kWeatherIds[forecast] : "",
		   rainLevel, snowLevel, windLevel, snowCover, wetness);

	const StorySites& sites = routeMap.Sites();
	int built = 0;
	for (int i = 0; i < kHomeProjects; ++i) built += homeBuilt[i] ? 1 : 0;
	Append(out, "\"story\":{\"root\":[%.0f,%.0f],\"ridge\":[%.0f,%.0f],\"parents\":[%.0f,%.0f],\"wallRead\":%s,\"ridgeClimbed\":%s,"
				"\"cityEntered\":%s,\"parentsFound\":%s,\"rootReached\":%s,\"homeBuilt\":%d,\"settled\":%s,\"yeoulStage\":%d,\"yeoul\":[%.1f,%.1f]},",
		   sites.root.x, sites.root.z, sites.ridge.x, sites.ridge.z, sites.parents.x, sites.parents.z,
		   townWallRead ? "true" : "false", ridgeClimbed ? "true" : "false", cityEntered ? "true" : "false",
		   parentsFound ? "true" : "false", rootReached ? "true" : "false", built, settled ? "true" : "false", yeoulStage,
		   neighborNpc[1] ? neighborNpc[1]->Position().x : 0.0f, neighborNpc[1] ? neighborNpc[1]->Position().z : 0.0f);

	Append(out, "\"places\":[");
	for (int i = 0; i < PLACE_COUNT; ++i)
		Append(out, "%s{\"pos\":[%.0f,%.0f],\"seen\":%s,\"key\":%d}", i ? "," : "", sites.place[i].x, sites.place[i].z,
			   placeSeen[i] ? "true" : "false", inventory[ITEM_TOOLBOX + i]);
	Append(out, "],\"wife\":{\"pos\":[%.0f,%.0f],\"stage\":%d},", sites.wife.x, sites.wife.z, wifeStage);

	Append(out, "\"dialog\":{\"open\":%s,\"speaker\":\"%s\",\"line\":%d,\"lines\":%d,\"queued\":%d,\"narration\":%d,",
		   DialogOpen() ? "true" : "false", DialogOpen() ? dialogSpeaker.c_str() : "", (int)dialogIndex, (int)dialogLines.size(),
		   (int)storyQueue.size(), (int)narration.size());
	out += "\"text\":" + JsonText(DialogOpen() ? dialogLines[dialogIndex] : std::string());
	out += ",\"said\":" + JsonText(narration.empty() ? std::string() : narration.front().speaker + ": " + narration.front().text);
	out += "},";

	Append(out, "\"perf\":{\"fps\":%.1f,\"lowFps\":%.1f,\"worstMs\":%.1f,\"updateMs\":%.2f,\"renderMs\":%.2f,"
				"\"gpuShadow\":%.2f,\"gpuScene\":%.2f,\"gpuPost\":%.2f,\"gpuUi\":%.2f,\"drawCalls\":%d,\"spikes\":%d},",
		   perf.fps, perf.lowFps, perf.worstMs, perf.updateMs, perf.renderMs,
		   perf.gpu.shadow, perf.gpu.scene, perf.gpu.post, perf.gpu.ui, perf.drawCalls, perf.spikes);

	const Vec3 playerPos = player->Position();
	out += "\"player\":{";
	AppendVec(out, "pos", playerPos);
	Append(out, ",\"health\":%.1f,\"maxHealth\":%.1f,\"level\":%d,\"xp\":%d,\"xpNext\":%d,"
				"\"water\":%.1f,\"food\":%.1f,\"warmth\":%.1f,\"warmthActive\":%s},",
		   health, MaxHealth(stats), stats.level, stats.xp, XpToNextLevel(stats.level),
		   waterMeter, foodMeter, warmthMeter, warmthActive ? "true" : "false");

	// Growth, for the balance: what the points went to, what a blow does, what has been learned and released.
	int relics = 0;
	for (int i = 0; i < kRelicCount; ++i) relics += relicFound[i] ? 1 : 0;
	Append(out, "\"growth\":{\"stats\":[%d,%d,%d,%d],\"unspent\":%d,\"attack\":%.1f,\"cooldown\":%.2f,\"insight\":%d,\"sporeGuard\":%.2f,"
				"\"relics\":%d,\"kills\":[%d,%d,%d],\"meals\":%d,\"routeTime\":%.0f},",
		   stats.stat[STAT_STRENGTH], stats.stat[STAT_VITALITY], stats.stat[STAT_AGILITY], stats.stat[STAT_SENSES], stats.unspentPoints,
		   AttackPower(stats, player->weapon ? player->weapon->power : 0.0f), AttackCooldown(stats), natureInsight, NatureGuard(natureInsight),
		   relics, kills[ENEMY_SPORE_MITE], kills[ENEMY_HUSK], kills[ENEMY_MOSS_BOAR], mealsEaten, routeTime);

	// The bag, and the home's jars against what the ending asks of them.
	Append(out, "\"bag\":{\"used\":%d,\"capacity\":%d,\"water\":%d,\"herb\":%d,\"berries\":%d,\"vegetable\":%d,\"canned\":%d,"
				"\"meat\":%d,\"cooked\":%d,\"scrap\":%d,\"seed\":%d,\"torch\":%.0f,\"torchOn\":%s},",
		   BagCount(), kBagCapacity, inventory[ITEM_CLEAN_WATER], inventory[ITEM_HERB], inventory[ITEM_BERRIES], inventory[ITEM_VEGETABLE],
		   inventory[ITEM_CANNED_FOOD], inventory[ITEM_MEAT], inventory[ITEM_COOKED_MEAT], inventory[ITEM_SCRAP], inventory[ITEM_SEED],
		   torchOwned ? torchBattery : -1.0f, torchOn ? "true" : "false");
	Append(out, "\"home\":{\"built\":[%s,%s,%s,%s],\"food\":%d,\"foodGoal\":%d,\"water\":%d,\"waterGoal\":%d,\"herb\":%d,\"herbGoal\":%d,"
				"\"scrap\":%d,\"seed\":%d,\"garden\":%d,\"settled\":%s},",
		   homeBuilt[0] ? "true" : "false", homeBuilt[1] ? "true" : "false", homeBuilt[2] ? "true" : "false", homeBuilt[3] ? "true" : "false",
		   StoredFood(), kStockFood, store[ITEM_CLEAN_WATER], kStockWater, store[ITEM_HERB], kStockHerb, store[ITEM_SCRAP], store[ITEM_SEED],
		   gardenReady, settled ? "true" : "false");

	// Only one of the two grandmothers is shown at a time; neither exists past the village.
	out += "\"grandma\":";
	if (grandmaNpc && grandmaNpc->visible)
	{
		out += "{\"state\":\"AWAKE\",";
		AppendVec(out, "pos", grandmaNpc->WorldPosition());
		out += "},";
	}
	else if (grandmaSleeper && grandmaSleeper->visible)
	{
		out += "{\"state\":\"ASLEEP\",";
		AppendVec(out, "pos", grandmaSleeper->WorldPosition());
		Append(out, ",\"visited\":%s},", grandmaSleeper->visited ? "true" : "false");
	}
	else
	{
		out += "null,";
	}

	out += "\"deer\":";
	if (deer)
	{
		out += "{";
		AppendVec(out, "pos", deer->WorldPosition());
		out += ",";
		AppendVec(out, "goal", deer->goal);
		Append(out, ",\"leading\":%s,\"arrived\":%s,\"distance\":%.1f},",
			   deer->leading ? "true" : "false", deer->arrived ? "true" : "false", DistXZ(deer->WorldPosition(), playerPos));
	}
	else
	{
		out += "null,";
	}

	out += "\"enemies\":[";
	std::vector<EnemyActor*> enemies = LiveEnemies();
	for (size_t i = 0; i < enemies.size(); ++i)
	{
		const EnemyActor& e = *enemies[i];
		if (i > 0) out += ",";
		Append(out, "{\"type\":\"%s\",\"level\":%d,\"state\":\"%s\",\"health\":%.1f,\"maxHealth\":%.1f,\"provoked\":%s,\"distance\":%.1f,",
			   GetEnemyInfo(e.type).name, e.level, NameAt(kEnemyStateNames, e.state), e.health, e.maxHealth,
			   e.provoked ? "true" : "false", DistXZ(e.WorldPosition(), playerPos));
		AppendVec(out, "pos", e.WorldPosition());
		out += "}";
	}
	out += "]}";

	return out;
}

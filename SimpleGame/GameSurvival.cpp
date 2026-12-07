#include "stdafx.h"
#include "Game.h"

#include <cstdio>

namespace
{
	const float kWaterDrain = 100.0f / 360.0f;    // per second on the road
	const float kFoodDrain = 100.0f / 540.0f;
	const float kColdDrain = 100.0f / 200.0f;     // at night, away from the lantern
	const float kWarmRecover = 100.0f / 60.0f;
	const float kTorchDrain = 100.0f / 150.0f;
	const float kFlaskWater = 35.0f;
	const float kFlaskClear = 0.45f;
	const float kLowMark = 25.0f;

	// Smallest first; raw meat waits behind roasted, so it is kept for the lantern fire as long as possible.
	const int kEatOrder[] = { ITEM_BERRIES, ITEM_VEGETABLE, ITEM_COOKED_MEAT, ITEM_MEAT, ITEM_CANNED_FOOD };
	const int kEatOrderCount = (int)(sizeof(kEatOrder) / sizeof(kEatOrder[0]));

	bool Crossed(float before, float after, float mark)
	{
		return before >= mark && after < mark;
	}
}

bool Game::MenuOpen() const
{
	return statPanelOpen || bagOpen || journalOpen || packOpen || optionsOpen || mapOpen || pauseOpen || slotOpen;
}

void Game::UpdateSurvival(float dt)
{
	if (torchOn)
	{
		torchBattery = Maxf(torchBattery - kTorchDrain * dt, 0.0f);
		if (torchBattery <= 0.0f)
		{
			torchOn = false;
			audio.Play(SND_TORCH, 1.0f, 0.85f);
			ShowMessage("손전등이 깜빡이다 꺼진다. 배터리가 다 됐다.", 3.5f);
		}
	}

	// The village asks nothing of the body; the meters move only with what you do there.
	if (level != LEVEL_ROUTE || deathTimer >= 0.0f) return;

	routeTime += dt;

	float oldWater = waterMeter;
	float oldFood = foodMeter;
	// Rain on the face: thirst comes slower while it falls.
	waterMeter = Maxf(waterMeter - kWaterDrain * (1.0f - 0.5f * rainLevel) * dt, 0.0f);
	foodMeter = Maxf(foodMeter - kFoodDrain * dt, 0.0f);

	if (Crossed(oldWater, waterMeter, kLowMark)) ShowMessage("입이 바짝 마른다. 물을 마시거나(R) 물을 찾아라.", 4.0f);
	if (Crossed(oldWater, waterMeter, 0.01f)) ShowMessage("목이 타들어 간다. 포자가 더 빨리 스며든다.", 4.0f);
	if (Crossed(oldFood, foodMeter, kLowMark)) ShowMessage("배가 꼬르륵거린다. 뭘 좀 먹어라(F).", 4.0f);
	if (Crossed(oldFood, foodMeter, 0.01f)) ShowMessage("허기 때문에 걸음도 휘두르기도 느려진다.", 4.0f);

	// Warmth only starts to matter once a whole day has passed out on the road, or at once in winter.
	if (!warmthActive && (routeTime > dayLength || season == SEASON_WINTER))
	{
		warmthActive = true;
		warmthMeter = 100.0f;
		ShowMessage(season == SEASON_WINTER ? "겨울 길은 춥다. 눈과 밤을 조심하고 불빛 가까이 있어라."
											: "밤이 점점 추워진다. 어두워지면 불빛 가까이 있어라.", 6.0f);
	}
	if (!warmthActive) return;

	bool night = timeOfDay < 0.22f || timeOfDay > 0.78f;
	bool nearLantern = lantern && NearLantern(player->Position(), lantern->zoneRadius);

	// Rain and snow chill you even by day; wind makes any cold bite harder.
	float chill = (night ? 1.0f + 0.5f * snowLevel : 0.5f * rainLevel + 0.8f * snowLevel) * (1.0f + 0.5f * windLevel);
	if (!night && chill < 0.05f) chill = 0.0f;

	float oldWarmth = warmthMeter;
	if (chill > 0.0f && !nearLantern)
		warmthMeter = Maxf(warmthMeter - kColdDrain * chill * dt, 0.0f);
	else
		warmthMeter = Minf(warmthMeter + kWarmRecover * dt, 100.0f);

	if (Crossed(oldWarmth, warmthMeter, kLowMark)) ShowMessage("몸이 덜덜 떨린다. 석등을 찾거나 해가 뜨길 기다려라.", 4.0f);

	if (warmthMeter <= 0.0f)
	{
		health -= dt;
		if (health <= 0.0f) FallAsleep("추위에 정신이 아득해진다. 긴 잠에 빠져든다...");
	}
}

void Game::EatFood()
{
	if (deathTimer >= 0.0f) return;

	// At home, with the bag empty, a meal comes out of the jars.
	int* source = inventory;
	int pick = -1;
	for (int i = 0; i < kEatOrderCount && pick < 0; ++i)
	{
		if (inventory[kEatOrder[i]] > 0) pick = kEatOrder[i];
	}
	if (pick < 0 && AtHome())
	{
		source = store;
		for (int i = 0; i < kEatOrderCount && pick < 0; ++i)
		{
			if (store[kEatOrder[i]] > 0) pick = kEatOrder[i];
		}
	}

	if (pick < 0)
	{
		ShowMessage("먹을 것이 없다.", 2.0f);
		return;
	}
	if (foodMeter >= 98.0f)
	{
		ShowMessage("배고프지 않다.", 1.5f);
		return;
	}

	--source[pick];
	foodMeter = Minf(foodMeter + FoodValue(pick), 100.0f);
	PlayPlayerAction("eat");
	audio.Play(SND_EAT);
	++mealsEaten;

	char buf[256];
	sprintf_s(buf, sizeof(buf), "%s을(를) 먹었다.  음식 +%d", GetItemInfo(pick).name, (int)FoodValue(pick));
	ShowMessage(buf, 2.5f);
}

void Game::DrinkWater()
{
	if (deathTimer >= 0.0f) return;

	// At home, with no flask in the bag, a cup comes out of the jars.
	int* source = inventory;
	if (inventory[ITEM_CLEAN_WATER] <= 0 && AtHome() && store[ITEM_CLEAN_WATER] > 0) source = store;
	if (source[ITEM_CLEAN_WATER] <= 0)
	{
		ShowMessage("남은 물병이 없다.", 2.0f);
		return;
	}

	--source[ITEM_CLEAN_WATER];
	waterMeter = Minf(waterMeter + kFlaskWater, 100.0f);
	sporeExposure = Maxf(sporeExposure - kFlaskClear, 0.0f);
	audio.Play(SND_DRINK);
	ShowMessage("물을 마신다. 물이 포자를 씻어 낸다.", 2.5f);
}

void Game::ToggleTorch()
{
	if (!torchOwned) return;

	if (torchBattery <= 0.0f)
	{
		ShowMessage("손전등이 죽었다. 배터리는 다시 채울 수 없다.", 2.5f);
		return;
	}

	torchOn = !torchOn;
	audio.Play(SND_TORCH, 1.0f, torchOn ? 1.0f : 0.85f);
}

int Game::BagCount() const
{
	int count = torchOwned ? 1 : 0;
	for (int i = 0; i < ITEM_TYPE_COUNT; ++i)
	{
		if (TakesBagSlot(i)) count += inventory[i];
	}
	return count;
}

int Game::UnfoundRelic()
{
	int open[kRelicCount];
	int count = 0;
	for (int i = RELIC_WATCH; i <= RELIC_PHONE; ++i)
	{
		// The watch and the phone wait beside the two who carried them.
		if (i == RELIC_WATCH || i == RELIC_PHONE) continue;
		if (!relicFound[i]) open[count++] = i;
	}
	return count > 0 ? open[combatRng.RangeInt(0, count - 1)] : -1;
}

void Game::FindRelic(int id)
{
	if (id < 0) id = UnfoundRelic();

	if (id >= 0 && !relicFound[id])
	{
		relicFound[id] = true;
		audio.Play(SND_RELIC);
		char buf[256];
		sprintf_s(buf, sizeof(buf), "유물 도감에 새 기록: %s  (B로 읽기)", RelicName(id));
		ShowMessage(buf, 4.5f);
		TellRelicOwner(id);
	}
	else
	{
		ShowMessage("또 하나의 옛 세상 잡동사니. 새로 적을 것은 없다.", 3.0f);
	}

	if (level == LEVEL_ROUTE) GrantXp(12);
}

void Game::AddInsight(int amount, const char* text)
{
	natureInsight += amount;
	audio.Play(SND_OBJECTIVE);

	char buf[256];
	sprintf_s(buf, sizeof(buf), "%s  자연 이해도 %d", text, natureInsight);
	ShowMessage(buf, 5.0f);
}

bool Game::HandleMenuKey(unsigned char key)
{
	if (bagOpen)
	{
		if (key == 'i' || key == 27) bagOpen = false;
		return true;
	}
	if (journalOpen)
	{
		if (key == 'b' || key == 27) journalOpen = false;
		else if (key == '\t')
		{
			journalPage = journalPage == 0 ? 1 : (journalPage == 1 && HayulMapStarted() ? 2 : 0);
			if (journalPage > 0 && JournalSheet() == 1) hayulUnread = false;
		}
		else if (key == 'm' && MapOwned())
		{
			journalOpen = false;
			mapOpen = true;
			mapUnread = false;
			ShowMapSheet(journalPage > 0 ? JournalSheet() : (HayulSheetFirst() ? 1 : 0));
		}
		return true;
	}
	if (mapOpen)
	{
		if (key == 'm' || key == 27) mapOpen = false;
		else if (key == '\t' && HayulMapStarted()) ShowMapSheet(1 - mapSheet);
		return true;
	}
	return false;
}

void Game::DrawSurvivalHud()
{
	if (!survivalShown) return;

	const int h = renderer->GetHeight();

	struct Row
	{
		const char* label;
		float value;
		Vec3  low;
		Vec3  high;
	};

	Row rows[3] =
	{
		{ "물", waterMeter, Vec3(0.55f, 0.35f, 0.25f), Vec3(0.40f, 0.70f, 0.85f) },
		{ "음식", foodMeter, Vec3(0.55f, 0.35f, 0.25f), Vec3(0.85f, 0.75f, 0.40f) },
		{ "체온", warmthMeter, Vec3(0.35f, 0.45f, 0.75f), Vec3(0.95f, 0.65f, 0.40f) },
	};
	int rowCount = warmthActive ? 3 : 2;

	int y = h - 92 - 30 * (rowCount - 1);
	if (UnderMemoMap(24.0f, (float)y - 16.0f, 220.0f, 30.0f * (float)rowCount)) return;
	for (int i = 0; i < rowCount; ++i)
	{
		bool low = rows[i].value < kLowMark;
		float pulse = low ? 0.6f + 0.4f * sinf(time * 6.0f) : 1.0f;
		renderer->DrawTexts(24, y, rows[i].label, low ? kHudAccent * pulse : kHudDim, false);
		renderer->DrawBarPx(100.0f, (float)y - 9.0f, 144.0f, 9.0f, rows[i].value / 100.0f, rows[i].low, rows[i].high);
		y += 30;
	}
}

void Game::DrawBagPanel()
{
	if (!bagOpen) return;

	const int w = renderer->GetWidth();
	const int h = renderer->GetHeight();

	renderer->DrawFade(Vec3(0.02f, 0.03f, 0.04f), 0.55f);
	HoldClicks();

	float pw = 560.0f, ph = 390.0f;
	float px = (float)w * 0.5f - pw * 0.5f;
	float py = (float)h * 0.5f - ph * 0.5f;
	renderer->DrawPanelPx(px, py, pw, ph, UI_WINDOW, Vec3(0.10f, 0.11f, 0.10f), 0.94f);
	renderer->DrawPanelPx(px, py, pw, 3.0f, UI_RULE, Vec3(0.45f, 0.60f, 0.50f), 0.8f);

	int x = (int)px + 36;
	int y = (int)py + 44;
	char buf[256];

	sprintf_s(buf, sizeof(buf), "배낭   %d / %d", BagCount(), kBagCapacity);
	renderer->DrawTexts(x, y, buf, kHudInk, true);
	y += 38;

	const int shown[] = { ITEM_CLEAN_WATER, ITEM_BERRIES, ITEM_VEGETABLE, ITEM_COOKED_MEAT, ITEM_MEAT, ITEM_CANNED_FOOD, ITEM_HERB };
	const char* keys[] = { "[R] 마시기", "[F] 먹기", "[F] 먹기", "[F] 먹기", "석등에서 [E] 굽기", "[F] 먹기", "[Q] 치료" };
	for (int i = 0; i < 7; ++i)
	{
		int type = shown[i];
		Vec3 color = inventory[type] > 0 ? kHudInk : kHudDim;
		sprintf_s(buf, sizeof(buf), "x%d", inventory[type]);
		renderer->DrawTexts(x, y, GetItemInfo(type).name, color, false);
		renderer->DrawTexts(x + 150, y, buf, color, false);
		renderer->DrawTexts(x + 260, y, keys[i], kHudDim, false);
		y += 26;
	}

	if (torchOwned)
	{
		sprintf_s(buf, sizeof(buf), "배터리 %d%%", (int)(torchBattery + 0.5f));
		renderer->DrawTexts(x, y, "손전등", kHudInk, false);
		renderer->DrawTexts(x + 150, y, buf, kHudInk, false);
		renderer->DrawTexts(x + 260, y, torchOn ? "[L] 켜짐" : "[L] 꺼짐", kHudDim, false);
		y += 26;
	}

	// Past the town: what the home under the great tree is built and sown with.
	if (townReached || inventory[ITEM_SCRAP] > 0 || inventory[ITEM_SEED] > 0)
	{
		Vec3 color = inventory[ITEM_SCRAP] + inventory[ITEM_SEED] > 0 ? kHudInk : kHudDim;
		sprintf_s(buf, sizeof(buf), "x%d · x%d", inventory[ITEM_SCRAP], inventory[ITEM_SEED]);
		renderer->DrawTexts(x, y, "자재 · 씨앗", color, false);
		renderer->DrawTexts(x + 150, y, buf, color, false);
		renderer->DrawTexts(x + 260, y, "큰 나무 밑 집 짓기", kHudDim, false);
		y += 26;
	}

	y += 12;
	int relics = 0;
	for (int i = 0; i < kRelicCount; ++i) relics += relicFound[i] ? 1 : 0;
	sprintf_s(buf, sizeof(buf), "자연 이해도 %d     유물 %d / %d", natureInsight, relics, kRelicCount);
	renderer->DrawTexts(x, y, buf, kHudAccent, false);

	const KeyHint help[] = { { "[I] 닫기", 'i' } };
	DrawKeyHints(x, (int)(py + ph) - 22, help, 1, kHudAccent);
}

void Game::DrawJournalPanel()
{
	if (!journalOpen) return;

	const int w = renderer->GetWidth();
	const int h = renderer->GetHeight();

	renderer->DrawFade(Vec3(0.02f, 0.03f, 0.04f), 0.55f);
	HoldClicks();

	float pw = 760.0f, ph = 470.0f;
	float px = (float)w * 0.5f - pw * 0.5f;
	float py = (float)h * 0.5f - ph * 0.5f;
	renderer->DrawPanelPx(px, py, pw, ph, UI_WINDOW, Vec3(0.11f, 0.10f, 0.09f), 0.95f);
	renderer->DrawPanelPx(px, py, pw, 3.0f, UI_RULE, Vec3(0.70f, 0.60f, 0.40f), 0.8f);

	int x = (int)px + 36;
	int y = (int)py + 44;
	const KeyHint closeHint[] = { { "[B] 닫기", 'b' } };
	DrawKeyHints(x, (int)(py + ph) - 18, closeHint, 1, kHudAccent);
	int sheet = JournalSheet();
	const char* next = "[Tab] 유물 도감";
	if (journalPage == 0) next = HayulSheetFirst() ? "[Tab] 하율의 지도" : "[Tab] 할머니의 지도";
	else if (journalPage == 1 && HayulMapStarted()) next = sheet == 1 ? "[Tab] 할머니의 지도" : "[Tab] 하율의 지도";
	const KeyHint page[] = { { next, '\t' } };
	DrawKeyHints(x + 120, (int)(py + ph) - 18, page, 1, kHudDim);

	if (journalPage > 0 && sheet == 1)
	{
		// Her own sheet on the left; where she is to go and where she has been on the right.
		renderer->DrawTexts(x, y, "하율의 지도", kHudInk, true);
		renderer->DrawTexts(x + 250, y, "할머니 지도 너머   [M] 크게 펼치기", kHudDim, false);
		float mh = ph - 110.0f;
		float mw = mh * 0.62f;
		DrawHayulMap((float)x, (float)y + 22.0f, mw, mh);
		int listX = x + (int)mw + 28;
		DrawHayulList(listX, y + 50, (int)(px + pw) - listX - 30);
		return;
	}
	if (journalPage > 0)
	{
		// Her map on the left, as she drew it; the notes read so far on the right.
		renderer->DrawTexts(x, y, "할머니의 지도", kHudInk, true);
		renderer->DrawTexts(x + 250, y, "여백에 남긴 메모들   [M] 크게 펼치기", kHudDim, false);
		float mh = ph - 110.0f;
		float mw = mh * 0.62f;
		DrawGrandmaMap((float)x, (float)y + 22.0f, mw, mh, false);
		int listX = x + (int)mw + 28;
		DrawMemoPage(listX, y + 50, (int)(px + pw) - listX - 30);
		return;
	}

	renderer->DrawTexts(x, y, "유물 도감", kHudInk, true);
	renderer->DrawTexts(x + 250, y, "옛 세상이 남기고 간 것들", kHudDim, false);
	y += 36;

	for (int i = 0; i < kRelicCount; ++i)
	{
		if (relicFound[i])
		{
			renderer->DrawTexts(x, y, RelicName(i), Vec3(0.92f, 0.84f, 0.62f), false);
			renderer->DrawTexts(x + 16, y + 20, RelicText(i), kHudInk, false);
		}
		else
		{
			renderer->DrawTexts(x, y, "? ? ?", kHudDim, false);
		}
		y += 44;
	}
}

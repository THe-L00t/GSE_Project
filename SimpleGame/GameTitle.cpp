#include "stdafx.h"
#include "Game.h"

namespace
{
	const char* kGameName = "네가 살 곳";
	const char* kGameLine = "물안개 마을에서, 뿌리까지";

	const float kRevealTime = 3.0f;    // the name gathers out of the mist
	const float kLineAt = 1.8f;
	const float kMenuAt = 2.6f;        // the menu comes in as the name settles
	const float kMenuFull = 3.4f;
	const float kLeaveTime = 2.4f;     // from choosing to start until the view is down on Hayul
	const float kTitleView = 26.0f;    // wider than play's 20, to take in the village

	enum TitleItem
	{
		TITLE_START,
		TITLE_CONTINUE,
		TITLE_OPTIONS,
		TITLE_QUIT,
		TITLE_ITEM_COUNT
	};

	const char* kTitleItems[TITLE_ITEM_COUNT] = { "시작", "이어하기", "설정", "종료" };

	// The view drifts over the village while the title shows, from the pond's mist toward grandmother's yard and
	// back, slow enough to read as a held breath.
	Vec3 TitleViewPoint(float t)
	{
		float k = 0.5f - 0.5f * cosf(t * 0.11f);
		return LerpV(Vec3(-10.0f, 0.0f, -12.0f), Vec3(4.0f, 0.0f, -5.0f), k);
	}
}

void Game::UpdateTitle(float dt)
{
	time += dt;
	titleTime += dt;
	if (titleLeave >= 0.0f) titleLeave += dt;

	// Down out of the drift onto Hayul, where play picks the view up.
	float k = titleLeave >= 0.0f ? SmoothStep(0.0f, kLeaveTime, titleLeave) : 0.0f;
	camera->SetPosition(LerpV(TitleViewPoint(time), player->Position(), k));
	camera->orthoHeight = Lerpf(kTitleView, viewHeight, k);
	if (titleLeave >= kLeaveTime) onTitle = false;

	UpdateAnimations(dt);
}

void Game::HandleTitleKey(unsigned char key)
{
	if (titleLeave >= 0.0f) return;
	if (key == 27)
	{
		quit = true;
		return;
	}

	// A key while the name is still gathering only hurries it to the menu.
	if (titleTime < kMenuFull)
	{
		titleTime = kMenuFull;
		return;
	}

	switch (key)
	{
	case 'w':
		titleCursor = (titleCursor + TITLE_ITEM_COUNT - 1) % TITLE_ITEM_COUNT;
		audio.Play(SND_UI_MOVE);
		break;
	case 's':
		titleCursor = (titleCursor + 1) % TITLE_ITEM_COUNT;
		audio.Play(SND_UI_MOVE);
		break;
	case 'e':
	case ' ':
	case '\r':
		if (titleCursor == TITLE_START)
		{
			titleLeave = 0.0f;
			audio.Play(SND_UI_CONFIRM);
		}
		else if (titleCursor == TITLE_CONTINUE)
		{
			OpenSlots(false);
		}
		else if (titleCursor == TITLE_OPTIONS)
		{
			ToggleOptions();
		}
		else
		{
			quit = true;
		}
		break;
	default:
		break;
	}
}

float Game::TitleMist() const
{
	if (!onTitle) return 0.0f;
	if (titleLeave < 0.0f) return 1.0f;
	return 1.0f - SmoothStep(0.0f, kLeaveTime, titleLeave);
}

void Game::DrawTitleScreen()
{
	// The options panel and the slot list stand where the title would.
	if (optionsOpen || slotOpen) return;

	const int w = renderer->GetWidth();
	const int h = renderer->GetHeight();

	// Choosing to start lets the words go in the first second, while the view is still on its way down.
	float away = titleLeave >= 0.0f ? SmoothStep(0.0f, 1.0f, titleLeave) : 0.0f;
	float reveal = SmoothStep(0.3f, kRevealTime, titleTime) * (1.0f - away);
	float line = SmoothStep(kLineAt, kLineAt + 1.4f, titleTime) * (1.0f - away);
	float menu = SmoothStep(kMenuAt, kMenuFull, titleTime) * (1.0f - away);

	// A soft shade behind the name, so the bright morning does not wash it out.
	int nameWidth = renderer->TitleTextWidth(kGameName);
	int baseline = (int)((float)h * 0.38f);
	renderer->DrawPanelPx((float)(w / 2 - nameWidth / 2) - 140.0f, (float)baseline - 120.0f, (float)nameWidth + 280.0f, 190.0f,
						 UI_BAND, Vec3(0.02f, 0.04f, 0.04f), 0.42f * Maxf(reveal, line));
	renderer->DrawTitleText(w / 2 - nameWidth / 2, baseline, kGameName, Vec3(0.93f, 0.95f, 0.90f), reveal);

	int lineWidth = renderer->TextWidth(kGameLine, false);
	renderer->DrawTexts(w / 2 - lineWidth / 2, baseline + 46, kGameLine, Vec3(0.72f, 0.84f, 0.78f), false, line);

	if (menu <= 0.0f) return;

	int rowY = (int)((float)h * 0.62f);
	for (int i = 0; i < TITLE_ITEM_COUNT; ++i)
	{
		bool chosen = i == titleCursor;
		int itemWidth = renderer->TextWidth(kTitleItems[i], true);
		int y = rowY + 46 * i;
		if (chosen)
			renderer->DrawPanelPx((float)w * 0.5f - 120.0f, (float)y - 27.0f, 240.0f, 38.0f, UI_SELECT, Vec3(0.25f, 0.40f, 0.34f), 0.5f * menu);
		renderer->DrawTexts(w / 2 - itemWidth / 2, y, kTitleItems[i], chosen ? kHudAccent : kHudInk, true, menu * (chosen ? 1.0f : 0.7f));
		if (titleLeave < 0.0f) AddHotspot((float)w * 0.5f - 120.0f, (float)y - 27.0f, 240.0f, 38.0f, 'e', 0, &titleCursor, i);
	}

	const KeyHint help[] = { { "W/S·마우스 고르기", 0 }, { "E·클릭 선택", 'e' }, { "ESC 끝내기", 27 } };
	int helpWidth = KeyHintsWidth(help, 3);
	DrawKeyHints(w / 2 - helpWidth / 2, h - 32, help, 3, kHudDim, menu);
}

bool Game::TakeMonitorRequest()
{
	bool wanted = monitorWanted;
	monitorWanted = false;
	return wanted;
}

void Game::HandleMonitorAskKey(unsigned char key)
{
	bool yes = key == 'y' || key == '\r' || key == 'e';
	bool no = key == 'n' || key == 27;
	if (!yes && !no) return;
	monitorAsk = 2;
	monitorWanted = yes;
	audio.Play(yes ? SND_UI_CONFIRM : SND_UI_MOVE);
}

void Game::DrawMonitorAsk()
{
	if (monitorAsk != 1 || CinemaShown()) return;

	// Asked once the film is over, before the name gathers, so the browser never comes up over the game unasked.
	const int w = renderer->GetWidth();
	const int h = renderer->GetHeight();
	HoldClicks();
	float pw = 460.0f, ph = 150.0f;
	float px = (float)w * 0.5f - pw * 0.5f;
	float py = (float)h * 0.5f - ph * 0.5f;
	renderer->DrawPanelPx(px, py, pw, ph, UI_WINDOW, Vec3(0.11f, 0.10f, 0.09f), 0.95f);

	const char* question = "상태 모니터 창을 띄울까요?";
	const char* note = "브라우저에 열립니다. 나중에 F3 으로도 켤 수 있습니다.";
	renderer->DrawTexts(w / 2 - renderer->TextWidth(question, true) / 2, (int)py + 50, question, kHudInk, true);
	renderer->DrawTexts(w / 2 - renderer->TextWidth(note, false) / 2, (int)py + 80, note, kHudDim, false);
	const KeyHint answers[] = { { "[Y] 예", 'y' }, { "[N] 아니오", 'n' } };
	int answersWidth = KeyHintsWidth(answers, 2);
	DrawKeyHints(w / 2 - answersWidth / 2, (int)(py + ph) - 22, answers, 2, kHudAccent);
}

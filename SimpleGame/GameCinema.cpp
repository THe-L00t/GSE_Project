#include "stdafx.h"
#include "Game.h"

namespace
{
	const int   kCinemaFrames = 360;
	const float kCinemaFps = 24.0f;
	const float kFadeOff = 1.4f;      // the film's last frame dissolving into the title's morning
	const float kSkipFade = 0.6f;
	const float kHintAt = 1.5f;       // the skip hint comes in once the film has begun

	// What is said over the film, in seconds of it. A speaker's name goes before the words; narration has none.
	struct Subtitle
	{
		float from;
		float to;
		const char* speaker;
		const char* words;
	};

	const Subtitle kSubtitles[] =
	{
		{ 0.35f,  2.75f, "",       "스물일곱 해, 저수지의 물안개가 마을을 지켜 주었다." },
		{ 3.35f,  5.85f, "할머니", "아이고... 물이 또 줄었네." },
		{ 8.10f,  9.70f, "할머니", "...별거 아니다." },
		{ 9.85f, 11.95f, "",       "그해 봄, 포자가 처음으로 산을 넘어왔다." },
		{ 12.5f, 14.70f, "하율",   "할머니, 이것 봐요. 예쁘다..." },
	};

	Vec3 SpeakerInk(const char* speaker)
	{
		if (speaker[0] == '\0') return Vec3(0.86f, 0.89f, 0.85f);
		if (std::string(speaker) == "할머니") return Vec3(0.95f, 0.82f, 0.62f);
		return Vec3(0.70f, 0.92f, 0.84f);
	}
}

void Game::UpdateCinema(float dt)
{
	if (!cinemaOn) return;

	if (cinemaLeave >= 0.0f)
	{
		cinemaLeave += dt;
		if (cinemaLeave >= (cinemaSkipped ? kSkipFade : kFadeOff))
		{
			cinemaOn = false;
			cinema.Close();
		}
		return;
	}

	// The clock waits for the first frame, so the music and the picture begin together.
	if (!cinemaStarted)
	{
		if (!cinema.FirstFrameReady()) return;
		cinemaStarted = true;
	}
	cinemaTime += dt;
	if (cinemaTime >= cinema.Duration()) cinemaLeave = 0.0f;
}

void Game::SkipCinema()
{
	if (!CinemaPlaying()) return;
	cinemaSkipped = true;
	cinemaLeave = 0.0f;
}

void Game::DrawCinema()
{
	if (!cinemaOn) return;

	const float w = (float)renderer->GetWidth();
	const float h = (float)renderer->GetHeight();
	float fade = 1.0f;
	if (cinemaLeave >= 0.0f) fade = 1.0f - SmoothStep(0.0f, cinemaSkipped ? kSkipFade : kFadeOff, cinemaLeave);

	// Black round the picture, the picture fitted to the window's width (or height, in a narrow window).
	renderer->DrawRectPx(0.0f, 0.0f, w, h, Vec3(0.0f, 0.0f, 0.0f), fade);
	GLuint frame = cinemaStarted ? cinema.FrameAt(cinemaTime) : 0;
	float aspect = cinema.Height() > 0 ? (float)cinema.Width() / (float)cinema.Height() : 1920.0f / 816.0f;
	float vw = w;
	float vh = w / aspect;
	if (vh > h)
	{
		vh = h;
		vw = h * aspect;
	}
	float vx = (w - vw) * 0.5f;
	float vy = (h - vh) * 0.5f;
	if (frame) renderer->DrawImagePx(frame, vx, vy, vw, vh, fade);

	// Subtitles in the black band under the picture, or over its foot when there is no band to speak of.
	float band = h - (vy + vh);
	int baseline = band >= 60.0f ? (int)(vy + vh + band * 0.5f + 9.0f) : (int)(vy + vh - 34.0f);
	for (const Subtitle& s : kSubtitles)
	{
		float a = SmoothStep(s.from, s.from + 0.35f, cinemaTime) * (1.0f - SmoothStep(s.to - 0.45f, s.to, cinemaTime)) * fade;
		if (a <= 0.0f || !cinemaStarted) continue;
		bool named = s.speaker[0] != '\0';
		std::string name = named ? std::string(s.speaker) + "   " : std::string();
		int nameWidth = named ? renderer->TextWidth(name.c_str(), true) : 0;
		int wordsWidth = renderer->TextWidth(s.words, true);
		int x = (int)(w * 0.5f) - (nameWidth + wordsWidth) / 2;
		if (band < 60.0f)
			renderer->DrawPanelPx((float)x - 40.0f, (float)baseline - 34.0f, (float)(nameWidth + wordsWidth) + 80.0f, 48.0f, UI_BAND,
								 Vec3(0.0f, 0.0f, 0.0f), 0.5f * a);
		if (named) renderer->DrawTexts(x, baseline, name.c_str(), SpeakerInk(s.speaker), true, a);
		renderer->DrawTexts(x + nameWidth, baseline, s.words, named ? Vec3(0.93f, 0.94f, 0.90f) : SpeakerInk(s.speaker), true, a);
	}

	if (cinemaLeave < 0.0f && cinemaTime > kHintAt)
	{
		const char* hint = "아무 키나 누르면 건너뜁니다";
		int hw = renderer->TextWidth(hint, false);
		float a = 0.45f * SmoothStep(kHintAt, kHintAt + 0.8f, cinemaTime);
		renderer->DrawTexts((int)w - hw - 28, (int)h - 22, hint, Vec3(0.75f, 0.80f, 0.77f), false, a);
	}
}

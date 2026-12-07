#include "stdafx.h"
#include "Game.h"

namespace
{
	const int kHintGap = 30;   // between the parts of a key help line, about the four spaces it had
}

void Game::AddHotspot(float x, float y, float w, float h, unsigned char key, unsigned char altKey, int* cursor, int row)
{
	UiHotspot spot;
	spot.x = x;
	spot.y = y;
	spot.w = w;
	spot.h = h;
	spot.key = key;
	spot.altKey = altKey;
	spot.cursor = cursor;
	spot.row = row;
	hotspots.push_back(spot);
}

void Game::HoldClicks()
{
	AddHotspot(0.0f, 0.0f, (float)renderer->GetWidth(), (float)renderer->GetHeight(), 0);
}

const UiHotspot* Game::HotspotAt(float x, float y) const
{
	for (size_t i = hotspots.size(); i-- > 0;)
	{
		const UiHotspot& s = hotspots[i];
		if (x >= s.x && x < s.x + s.w && y >= s.y && y < s.y + s.h) return &s;
	}
	return nullptr;
}

bool Game::MouseOver(float x, float y, float w, float h) const
{
	return mouseX >= x && mouseX < x + w && mouseY >= y && mouseY < y + h;
}

void Game::CursorMoved(const int* cursor)
{
	// A slot waiting for a second press, or a note on why a row cannot be done, belongs to the row it was for.
	if (cursor == &slotCursor)
	{
		slotConfirm = false;
		slotNote.clear();
	}
	if (cursor == &pauseCursor) pauseNote.clear();
}

void Game::PressHotspot(UiHotspot spot, unsigned char key)
{
	if (spot.cursor && *spot.cursor != spot.row)
	{
		*spot.cursor = spot.row;
		CursorMoved(spot.cursor);
	}
	OnKeyDown(key);
}

void Game::OnMouseMove(float x, float y)
{
	mouseX = x;
	mouseY = y;

	// The chosen row follows the pointer, but only when it moves, so the keys still steer under a resting mouse.
	const UiHotspot* spot = HotspotAt(x, y);
	if (spot == nullptr || spot->cursor == nullptr || *spot->cursor == spot->row) return;
	*spot->cursor = spot->row;
	CursorMoved(spot->cursor);
	audio.Play(SND_UI_MOVE);
}

void Game::OnMouseDown(int button)
{
	if (onTitle && CinemaPlaying())
	{
		SkipCinema();
		return;
	}

	const UiHotspot* found = HotspotAt(mouseX, mouseY);
	UiHotspot spot;
	if (found) spot = *found;

	// The right button steps a row back, or goes back out of whatever window is open.
	if (button == 1)
	{
		if (found && spot.altKey)
		{
			PressHotspot(spot, spot.altKey);
			return;
		}
		if (slotOpen || optionsOpen || (!onTitle && MenuOpen())) OnKeyDown(27);
		return;
	}

	if (found)
	{
		if (spot.key) PressHotspot(spot, spot.key);
		return;
	}

	// While the name is still gathering, a click hurries it to the menu, as a key does.
	if (onTitle)
	{
		if (monitorAsk == 1) return;
		if (!slotOpen && !optionsOpen) HandleTitleKey(0);
		return;
	}

	if (MenuOpen() || letterOpen || DialogOpen()) return;
	if (level != LEVEL_ROUTE) return;
	Vec3 at;
	Attack(ScreenToGround(mouseX, mouseY, at) ? &at : nullptr);
}

bool Game::ScreenToGround(float sx, float sy, Vec3& at) const
{
	// The view is orthographic, so the ground maps to the screen by an affine map: three ground points around
	// Hayul give its two axes, and the click is solved back through them.
	Vec3 o = player->Position();
	o.y = 0.0f;
	float ox, oy, xx, xy, zx, zy;
	if (!renderer->WorldToScreen(o, ox, oy) || !renderer->WorldToScreen(o + Vec3(1.0f, 0.0f, 0.0f), xx, xy) ||
		!renderer->WorldToScreen(o + Vec3(0.0f, 0.0f, 1.0f), zx, zy))
		return false;
	float ax = xx - ox, ay = xy - oy;
	float bx = zx - ox, by = zy - oy;
	float det = ax * by - bx * ay;
	if (fabsf(det) < 1e-6f) return false;
	float dx = sx - ox, dy = sy - oy;
	at = o + Vec3((dx * by - bx * dy) / det, 0.0f, (ax * dy - dx * ay) / det);
	return true;
}

int Game::KeyHintsWidth(const KeyHint* hints, int count) const
{
	int width = 0;
	for (int i = 0; i < count; ++i) width += renderer->TextWidth(hints[i].text, false) + (i > 0 ? kHintGap : 0);
	return width;
}

void Game::DrawKeyHints(int x, int y, const KeyHint* hints, int count, const Vec3& color, float alpha)
{
	for (int i = 0; i < count; ++i)
	{
		int tw = renderer->TextWidth(hints[i].text, false);
		if (hints[i].key)
		{
			float bx = (float)x - 8.0f, by = (float)y - 19.0f, bw = (float)tw + 16.0f, bh = 27.0f;
			bool over = MouseOver(bx, by, bw, bh);
			if (over) renderer->DrawPanelPx(bx, by, bw, bh, UI_SELECT, Vec3(0.25f, 0.40f, 0.34f), 0.5f * alpha);
			renderer->DrawTexts(x, y, hints[i].text, over ? kHudInk : color, false, alpha);
			AddHotspot(bx, by, bw, bh, hints[i].key);
		}
		else
		{
			renderer->DrawTexts(x, y, hints[i].text, color, false, alpha);
		}
		x += tw + kHintGap;
	}
}

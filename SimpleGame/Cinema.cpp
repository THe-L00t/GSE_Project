#include "stdafx.h"

#define NOMINMAX
#include <windows.h>
#include <wincodec.h>

#include "Cinema.h"
#include "Texture.h"

#include <cstdio>

namespace
{
	std::wstring Widen(const std::string& s)
	{
		int len = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, nullptr, 0);
		std::wstring w(len > 0 ? len : 1, L'\0');
		if (len > 0) MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, &w[0], len);
		return w;
	}

	bool Decode(IWICImagingFactory* factory, const std::string& path, std::vector<unsigned char>& pixels, int& w, int& h)
	{
		IWICBitmapDecoder* decoder = nullptr;
		IWICBitmapFrameDecode* frame = nullptr;
		IWICFormatConverter* converter = nullptr;
		bool ok = false;
		std::wstring wide = Widen(path);
		if (SUCCEEDED(factory->CreateDecoderFromFilename(wide.c_str(), nullptr, GENERIC_READ, WICDecodeMetadataCacheOnDemand, &decoder)) &&
			SUCCEEDED(decoder->GetFrame(0, &frame)) &&
			SUCCEEDED(factory->CreateFormatConverter(&converter)) &&
			SUCCEEDED(converter->Initialize(frame, GUID_WICPixelFormat32bppRGBA, WICBitmapDitherTypeNone, nullptr, 0.0, WICBitmapPaletteTypeCustom)))
		{
			UINT uw = 0, uh = 0;
			converter->GetSize(&uw, &uh);
			pixels.resize((size_t)uw * uh * 4);
			if (uw > 0 && uh > 0 && SUCCEEDED(converter->CopyPixels(nullptr, uw * 4, (UINT)pixels.size(), &pixels[0])))
			{
				w = (int)uw;
				h = (int)uh;
				ok = true;
			}
		}
		if (converter) converter->Release();
		if (frame) frame->Release();
		if (decoder) decoder->Release();
		return ok;
	}

	std::string FramePath(const std::string& prefix, int frame)
	{
		char name[32];
		sprintf_s(name, "f%04d.jpg", frame + 1);
		return prefix + name;
	}
}

Cinema::~Cinema()
{
	Close();
}

bool Cinema::Open(const char* folder, int frames, float framesPerSecond)
{
	Close();
	std::string first;
	std::string want = std::string(folder) + "/f0001.jpg";
	if (!FindDataFile(want, first)) return false;
	prefix = first.substr(0, first.size() - 9);
	frameCount = frames;
	fps = framesPerSecond;
	quit = false;
	wantFrom = 0;
	shown = -1;
	for (int i = 0; i < kAhead; ++i) slots[i].frame = -1;
	open = true;
	worker = std::thread(&Cinema::Run, this);
	return true;
}

void Cinema::Close()
{
	if (worker.joinable())
	{
		{
			std::lock_guard<std::mutex> hold(lock);
			quit = true;
		}
		wake.notify_all();
		worker.join();
	}
	if (texture)
	{
		glDeleteTextures(1, &texture);
		texture = 0;
	}
	for (int i = 0; i < kAhead; ++i)
	{
		slots[i].frame = -1;
		std::vector<unsigned char>().swap(slots[i].pixels);
	}
	open = false;
}

void Cinema::Run()
{
	// WIC on this thread needs COM of its own, and a factory of its own.
	CoInitializeEx(nullptr, COINIT_MULTITHREADED);
	IWICImagingFactory* factory = nullptr;
	if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&factory))))
		factory = nullptr;

	std::vector<unsigned char> pixels;
	for (;;)
	{
		int next = -1;
		int into = -1;
		{
			std::unique_lock<std::mutex> hold(lock);
			for (;;)
			{
				if (quit) break;
				// The first frame from the one wanted on that is not decoded yet, into a slot holding one already passed.
				next = -1;
				into = -1;
				for (int f = wantFrom; f < wantFrom + kAhead && f < frameCount; ++f)
				{
					bool have = false;
					for (int i = 0; i < kAhead; ++i) have = have || slots[i].frame == f;
					if (!have)
					{
						next = f;
						break;
					}
				}
				if (next >= 0)
				{
					for (int i = 0; i < kAhead && into < 0; ++i)
						if (slots[i].frame < wantFrom) into = i;
				}
				if (next >= 0 && into >= 0) break;
				wake.wait(hold);
			}
			if (quit) break;
			slots[into].frame = -2;   // being filled
		}

		int w = 0, h = 0;
		bool ok = factory && Decode(factory, FramePath(prefix, next), pixels, w, h);
		{
			std::lock_guard<std::mutex> hold(lock);
			if (ok)
			{
				slots[into].pixels.swap(pixels);
				slots[into].width = w;
				slots[into].height = h;
				slots[into].frame = next;
			}
			else
			{
				// A missing frame holds its place empty: it is skipped rather than waited for or tried again.
				slots[into].frame = next;
				slots[into].pixels.clear();
				slots[into].width = 0;
				slots[into].height = 0;
			}
		}
	}

	if (factory) factory->Release();
	CoUninitialize();
}

bool Cinema::FirstFrameReady()
{
	if (!open) return false;
	std::lock_guard<std::mutex> hold(lock);
	for (int i = 0; i < kAhead; ++i)
		if (slots[i].frame == 0 && !slots[i].pixels.empty()) return true;
	return false;
}

GLuint Cinema::FrameAt(float t)
{
	if (!open) return 0;
	int want = (int)(t * fps);
	if (want < 0) want = 0;
	if (want > frameCount - 1) want = frameCount - 1;

	{
		std::lock_guard<std::mutex> hold(lock);
		wantFrom = want;
		// The newest decoded frame not past the clock: late frames are dropped, never waited on.
		int best = -1;
		for (int i = 0; i < kAhead; ++i)
			if (slots[i].frame >= 0 && slots[i].frame <= want && !slots[i].pixels.empty() && (best < 0 || slots[i].frame > slots[best].frame)) best = i;
		if (best >= 0 && slots[best].frame > shown)
		{
			Slot& s = slots[best];
			if (!texture || s.width != width || s.height != height)
			{
				if (!texture) glGenTextures(1, &texture);
				glBindTexture(GL_TEXTURE_2D, texture);
				glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
				glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, s.width, s.height, 0, GL_RGBA, GL_UNSIGNED_BYTE, &s.pixels[0]);
				glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
				glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
				glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
				glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
				width = s.width;
				height = s.height;
			}
			else
			{
				glBindTexture(GL_TEXTURE_2D, texture);
				glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
				glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, s.width, s.height, GL_RGBA, GL_UNSIGNED_BYTE, &s.pixels[0]);
			}
			glBindTexture(GL_TEXTURE_2D, 0);
			shown = s.frame;
		}
		// Frames already passed free their slots for the decoder.
		for (int i = 0; i < kAhead; ++i)
			if (slots[i].frame >= 0 && slots[i].frame < want) slots[i].frame = -1;
	}
	wake.notify_all();
	return texture;
}

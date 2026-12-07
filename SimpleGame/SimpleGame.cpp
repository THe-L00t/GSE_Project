/*
Copyright 2022 Lee Taek Hee (Tech University of Korea)

This program is free software: you can redistribute it and/or modify
it under the terms of the What The Hell License. Do it plz.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY.
*/

#include "stdafx.h"
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <iostream>
#include <vector>
#include <GL/glew.h>
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <shellapi.h>
#pragma comment(lib, "shell32.lib")
#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#define GLFW_EXPOSE_NATIVE_WIN32
#include <GLFW/glfw3native.h>

#include "Renderer.h"
#include "Game.h"
#include "DebugMonitor.h"

// Laptops with two GPUs otherwise hand an OpenGL program to the integrated one.
extern "C"
{
	__declspec(dllexport) unsigned long NvOptimusEnablement = 0x00000001;
	__declspec(dllexport) int AmdPowerXpressRequestHighPerformance = 1;
}

GLFWwindow* g_Window = NULL;
Renderer* g_Renderer = NULL;
Game*     g_Game = NULL;
DebugMonitor g_Monitor;

const int    kMonitorPort = 8080;
const double kSpikeMs = 33.4;
const double kReclaimMs = 5000.0;   // after opening the monitor page, how long the game takes the front back from it

double g_ReclaimUntil = 0.0;

bool   g_Keys[256] = { false };
double g_PrevTime = 0.0;

double g_StatsStart = 0.0;
double g_PrevFrame = 0.0;
double g_UpdateMs = 0.0;      // the last update, so a spike can say which half was slow
double g_UpdateSum = 0.0;
double g_RenderSum = 0.0;
int    g_StatsDrawCalls = 0;
int    g_Spikes = 0;
std::vector<float> g_FrameMs;

static double NowMs()
{
	return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

void RenderScene(void)
{
	double start = NowMs();
	if (g_Game) g_Game->Render();
	if (g_Renderer) g_Renderer->EndFrame();
	double renderMs = NowMs() - start;
	glfwSwapBuffers(g_Window);
	// Wait until the frame has really gone out. Left alone, the driver queues frames ahead and hands control
	// back at uneven moments (frames 26 to 35 ms apart while one takes about 2 ms to make): the world moved in
	// uneven steps and the counter filled with spikes that no work of ours caused.
	glFinish();
	double swapMs = NowMs() - start - renderMs;

	if (g_Renderer == NULL) return;

	double now = NowMs();
	double frameMs = now - g_PrevFrame;
	g_PrevFrame = now;
	g_FrameMs.push_back((float)frameMs);
	g_RenderSum += renderMs;
	g_StatsDrawCalls += g_Renderer->TakeDrawCalls();

	if (frameMs > kSpikeMs && g_FrameMs.size() > 1)
	{
		// Only the first few each second, so a bad patch does not flood the console.
		if (++g_Spikes <= 3)
			printf("Spike %.1f ms (update %.1f, draw %.1f, swap %.1f)\n", frameMs, g_UpdateMs, renderMs, swapMs);
	}

	// One line per second; drawing to the console every frame would cost frames itself.
	double elapsed = now - g_StatsStart;
	if (elapsed >= 1000.0)
	{
		int frames = (int)g_FrameMs.size();
		std::vector<float> sorted = g_FrameMs;
		std::sort(sorted.begin(), sorted.end());
		float worst = sorted.back();
		float p99 = sorted[(size_t)((float)(frames - 1) * 0.99f)];

		PerfStats stats;
		stats.fps = (float)(frames * 1000.0 / elapsed);
		stats.lowFps = p99 > 0.0f ? 1000.0f / p99 : 0.0f;
		stats.worstMs = worst;
		stats.updateMs = (float)(g_UpdateSum / frames);
		stats.renderMs = (float)(g_RenderSum / frames);
		stats.gpu = g_Renderer->LastGpuTimes();
		stats.drawCalls = (g_StatsDrawCalls + frames / 2) / frames;
		stats.spikes = g_Spikes;
		if (g_Game) g_Game->SetPerf(stats);

		printf("FPS %.0f | 1%% low %.0f | worst %.1f ms | CPU update %.2f draw %.2f | GPU shadow %.2f scene %.2f post %.2f ui %.2f | calls %d | spikes %d\n",
			   stats.fps, stats.lowFps, stats.worstMs, stats.updateMs, stats.renderMs,
			   stats.gpu.shadow, stats.gpu.scene, stats.gpu.post, stats.gpu.ui, stats.drawCalls, stats.spikes);

		g_StatsStart = now;
		g_FrameMs.clear();
		g_UpdateSum = 0.0;
		g_RenderSum = 0.0;
		g_StatsDrawCalls = 0;
		g_Spikes = 0;
	}
}

static bool StartMonitor();
static void OpenMonitorPage();
static void ReclaimFront();

void Idle(void)
{
	double now = NowMs();
	float dt = (float)((now - g_PrevTime) / 1000.0);
	g_PrevTime = now;

	// A long stall (window drag, breakpoint) must not teleport the player.
	if (dt < 0.0f) dt = 0.0f;
	if (dt > 0.05f) dt = 0.05f;

	if (g_Game)
	{
		g_Game->Update(dt, g_Keys);
		g_UpdateMs = NowMs() - now;
		g_UpdateSum += g_UpdateMs;
		if (g_Game->WantsQuit())
		{
			glfwSetWindowShouldClose(g_Window, GLFW_TRUE);
			return;
		}
		g_Monitor.Poll([]() { return g_Game->MonitorJson(); });
		if (g_Game->TakeMonitorRequest() && (g_Monitor.IsRunning() || StartMonitor())) OpenMonitorPage();
		ReclaimFront();
	}
}

void Reshape(GLFWwindow* window, int w, int h)
{
	// Minimised, the framebuffer is 0 x 0; the targets wait until the window comes back.
	if (w <= 0) return;
	if (h <= 0) h = 1;
	if (g_Renderer) g_Renderer->Resize(w, h);
}

bool g_WheelDrag = false;
int  g_DragY = 0;

void MouseInput(GLFWwindow* window, int button, int action, int mods)
{
	if (button == GLFW_MOUSE_BUTTON_LEFT && action == GLFW_PRESS && g_Game)
		g_Game->OnMouseDown(0);
	if (button == GLFW_MOUSE_BUTTON_RIGHT && action == GLFW_PRESS && g_Game)
		g_Game->OnMouseDown(1);
	if (button == GLFW_MOUSE_BUTTON_MIDDLE)
	{
		double x, y;
		glfwGetCursorPos(window, &x, &y);
		g_WheelDrag = action == GLFW_PRESS;
		g_DragY = (int)y;
	}
}

// Holding the wheel down and dragging up brings the view in close; dragging down sends it back out.
void MotionInput(GLFWwindow* window, double x, double y)
{
	if (g_Game) g_Game->OnMouseMove((float)x, (float)y);
	if (!g_WheelDrag || !g_Game) return;
	g_Game->ZoomBy((float)(g_DragY - (int)y) * 0.005f);
	g_DragY = (int)y;
}

void WheelInput(GLFWwindow* window, double dx, double dy)
{
	if (g_Game) g_Game->ZoomBy((float)dy * 0.12f);
}

void KeyInput(unsigned char key)
{
	g_Keys[key] = true;
	if (g_Game) g_Game->OnKeyDown(key);
}

void KeyUpInput(unsigned char key)
{
	g_Keys[key] = false;
}

// GLFW reports keys rather than characters; the game still takes the lowercase characters freeglut sent.
static unsigned char KeyToChar(int key)
{
	if (key >= GLFW_KEY_A && key <= GLFW_KEY_Z) return (unsigned char)('a' + (key - GLFW_KEY_A));
	if (key >= GLFW_KEY_0 && key <= GLFW_KEY_9) return (unsigned char)('0' + (key - GLFW_KEY_0));
	switch (key)
	{
	case GLFW_KEY_SPACE:     return ' ';
	case GLFW_KEY_ESCAPE:    return 27;
	case GLFW_KEY_TAB:       return '\t';
	case GLFW_KEY_ENTER:     return '\r';
	case GLFW_KEY_BACKSPACE: return '\b';
	default:                 return 0;
	}
}

// Arrow keys drive the same state as WASD.
static unsigned char SpecialToKey(int key)
{
	switch (key)
	{
	case GLFW_KEY_UP:    return 'w';
	case GLFW_KEY_DOWN:  return 's';
	case GLFW_KEY_LEFT:  return 'a';
	case GLFW_KEY_RIGHT: return 'd';
	default:             return 0;
	}
}

static bool StartMonitor()
{
	if (g_Monitor.Start(kMonitorPort))
	{
		std::cout << "Monitor on: http://localhost:" << kMonitorPort << "\n";
		return true;
	}
	std::cout << "Monitor could not listen on port " << kMonitorPort << "\n";
	return false;
}

// The page opens in the default browser, which comes up in front whatever it is asked; for a few seconds the
// game takes the front back each time the browser does.
static void OpenMonitorPage()
{
	wchar_t url[64];
	swprintf_s(url, L"http://localhost:%d", kMonitorPort);
	ShellExecuteW(NULL, L"open", url, NULL, NULL, SW_SHOWNOACTIVATE);
	g_ReclaimUntil = NowMs() + kReclaimMs;
}

static void ReclaimFront()
{
	if (NowMs() > g_ReclaimUntil) return;
	HWND mine = glfwGetWin32Window(g_Window);
	HWND front = GetForegroundWindow();
	if (front == NULL || front == mine) return;

	// Windows lets a window take the front only from the thread that holds it, so borrow that thread's input.
	DWORD theirs = GetWindowThreadProcessId(front, NULL);
	DWORD ours = GetCurrentThreadId();
	AttachThreadInput(ours, theirs, TRUE);
	BringWindowToTop(mine);
	SetForegroundWindow(mine);
	AttachThreadInput(ours, theirs, FALSE);
}

static void ToggleMonitor()
{
	if (g_Monitor.IsRunning())
	{
		g_Monitor.Stop();
		std::cout << "Monitor off\n";
	}
	else if (StartMonitor()) OpenMonitorPage();
}

void SpecialKeyInput(int key)
{
	if (key == GLFW_KEY_F2)
	{
		if (g_Game) g_Game->SkipToRoute();
		return;
	}
	if (key == GLFW_KEY_F3)
	{
		ToggleMonitor();
		return;
	}
	if (key == GLFW_KEY_F4)
	{
		if (g_Game) g_Game->ToggleOptions();
		return;
	}
	if (key == GLFW_KEY_F5)
	{
		if (g_Game) g_Game->SkipToNextSite();
		return;
	}

	unsigned char k = SpecialToKey(key);
	if (k) g_Keys[k] = true;
}

void SpecialKeyUpInput(int key)
{
	unsigned char k = SpecialToKey(key);
	if (k) g_Keys[k] = false;
}

void KeyCallback(GLFWwindow* window, int key, int scancode, int action, int mods)
{
	// One key press per physical press, so SPACE cannot auto-repeat into a chain of rolls.
	if (action == GLFW_REPEAT) return;

	unsigned char ch = KeyToChar(key);
	if (ch)
	{
		if (action == GLFW_PRESS) KeyInput(ch);
		else KeyUpInput(ch);
	}
	else if (action == GLFW_PRESS) SpecialKeyInput(key);
	else SpecialKeyUpInput(key);
}

// GLFW makes the process DPI aware, so on a scaled display the window would shrink or draw more pixels.
// Settling the awareness first keeps what freeglut did: 1280 x 720 pixels that Windows scales up.
static void KeepDpiUnaware()
{
	typedef BOOL(WINAPI* SetAwarenessFn)(DPI_AWARENESS_CONTEXT);
	SetAwarenessFn setAwareness = (SetAwarenessFn)GetProcAddress(GetModuleHandleW(L"user32.dll"), "SetProcessDpiAwarenessContext");
	if (setAwareness) setAwareness(DPI_AWARENESS_CONTEXT_UNAWARE);
}

static void PrintGlfwError(int code, const char* description)
{
	printf("GLFW error %d: %s\n", code, description);
}

int main(int argc, char **argv)
{
	KeepDpiUnaware();

	glfwSetErrorCallback(PrintGlfwError);
	if (!glfwInit()) return 1;

	// The framebuffer freeglut asked for with GLUT_DEPTH | GLUT_DOUBLE | GLUT_RGBA: no alpha, no stencil.
	glfwWindowHint(GLFW_ALPHA_BITS, 0);
	glfwWindowHint(GLFW_DEPTH_BITS, 24);
	glfwWindowHint(GLFW_STENCIL_BITS, 0);
	glfwWindowHint(GLFW_POSITION_X, 80);
	glfwWindowHint(GLFW_POSITION_Y, 40);
	g_Window = glfwCreateWindow(1280, 720, "네가 살 곳", NULL, NULL);
	if (g_Window == NULL)
	{
		glfwTerminate();
		return 1;
	}
	glfwMakeContextCurrent(g_Window);

	glewInit();
	if (glewIsSupported("GL_VERSION_3_0"))
	{
		std::cout << " GLEW Version is 3.0\n ";
	}
	else
	{
		std::cout << "GLEW 3.0 not supported\n ";
	}

	g_Renderer = new Renderer(1280, 720);
	if (!g_Renderer->IsInitialized())
	{
		std::cout << "Renderer could not be initialized.. \n";
		std::cout << "Check that the working directory contains the Shaders folder.\n";
	}

	g_Game = new Game(g_Renderer);

	std::cout << "\n=== Mulangae Village - prototype ===\n";
	std::cout << " WASD / arrows : move\n";
	std::cout << " SPACE         : roll (dash)\n";
	std::cout << " E             : interact\n";
	std::cout << " T             : toggle fast time of day\n";
	std::cout << " F2            : skip to Route 32\n";
	std::cout << " F5            : on the road, jump to the next story place (demo)\n";
	std::cout << " F3            : state monitor (browser) on/off; asked once after the opening film\n";
	std::cout << " F4            : graphics options\n";
	std::cout << " wheel drag    : zoom toward the player\n";
	std::cout << " ESC           : menu (save, load, options, quit)\n\n";

	glfwSetFramebufferSizeCallback(g_Window, Reshape);
	glfwSetKeyCallback(g_Window, KeyCallback);
	glfwSetMouseButtonCallback(g_Window, MouseInput);
	glfwSetCursorPosCallback(g_Window, MotionInput);
	glfwSetScrollCallback(g_Window, WheelInput);

	// freeglut reshaped once before the first frame.
	int width, height;
	glfwGetFramebufferSize(g_Window, &width, &height);
	Reshape(g_Window, width, height);

	g_PrevTime = NowMs();
	g_StatsStart = g_PrevTime;
	g_PrevFrame = g_PrevTime;

	// freeglut's pass: window events, then the frame, then the idle update. A minimised window is not drawn.
	for (;;)
	{
		glfwPollEvents();
		if (glfwWindowShouldClose(g_Window)) break;
		if (!glfwGetWindowAttrib(g_Window, GLFW_ICONIFIED)) RenderScene();
		Idle();
	}

	g_Monitor.Stop();
	delete g_Game;
	delete g_Renderer;

	glfwDestroyWindow(g_Window);
	glfwTerminate();
	return 0;
}

#pragma once

#include <condition_variable>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include <GL/glew.h>

// A film made of numbered JPEG frames (Assets/Cinema/f0001.jpg ...), played back in step with the clock.
// A thread of its own decodes a few frames ahead; the game only uploads the one the clock has reached.
class Cinema
{
public:
	~Cinema();

	// Finds the frames and starts decoding. False when there is no film to play.
	bool Open(const char* folder, int frames, float fps);
	void Close();

	bool  IsOpen() const { return open; }
	bool  FirstFrameReady();           // the clock should not run before there is something to show
	float Duration() const { return (float)frameCount / fps; }

	// The frame for time t, uploaded if it is newer than the one shown. 0 before any frame has arrived.
	GLuint FrameAt(float t);
	int    Width() const { return width; }
	int    Height() const { return height; }

private:
	static const int kAhead = 10;

	struct Slot
	{
		int frame = -1;
		int width = 0;
		int height = 0;
		std::vector<unsigned char> pixels;
	};

	void Run();

	std::string prefix;
	int   frameCount = 0;
	float fps = 24.0f;
	bool  open = false;

	std::thread             worker;
	std::mutex              lock;
	std::condition_variable wake;
	Slot  slots[kAhead];
	int   wantFrom = 0;
	bool  quit = false;

	GLuint texture = 0;
	int    shown = -1;
	int    width = 0;
	int    height = 0;
};

#pragma once

#include <string>
#include <vector>

#include <GL/glew.h>

// Finds a data file the way shaders are found: the working directory differs between
// running from Visual Studio and running the built exe.
bool FindDataFile(const std::string& relative, std::string& found);

// PNG and JPEG through the Windows Imaging Component, as top-down RGBA8 rows. Any thread may decode.
bool LoadImageRGBA(const std::string& path, std::vector<unsigned char>& pixels, int& width, int& height);
// The same, found the way FindDataFile finds it; says so when it is missing.
bool LoadImageFile(const std::string& relative, std::vector<unsigned char>& pixels, int& width, int& height);
// Every layer of an array decoded; false if one is missing or differs in size.
bool LoadImageLayers(const std::vector<std::string>& relatives, std::vector<std::vector<unsigned char>>& layers, int& width, int& height);

// Mipmapped, repeating, read as-is: colours are display values like the rest of the palette.
GLuint LoadTexture2D(const std::string& relative);
// The GL half, for a picture decoded on another thread. Only on the thread that owns the context.
GLuint UploadTexture2D(const std::vector<unsigned char>& pixels, int width, int height);

// Every layer must share one size. Returns 0 if any layer is missing.
GLuint LoadTextureArray(const std::vector<std::string>& relatives);
GLuint UploadTextureArray(const std::vector<std::vector<unsigned char>>& layers, int width, int height);

// A 1x1 texture of one colour, standing in for a missing map.
GLuint SolidTexture(unsigned char r, unsigned char g, unsigned char b, unsigned char a);

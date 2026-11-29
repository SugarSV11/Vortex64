#pragma once
// The OpenGL window of a video plugin inside the window that the frontend gives it (GFX_INFO::hWnd, an X11 window).
//
// SDL_CreateWindowFrom() on the frontend's window is not enough: for a context with a profile (Core for GLideN64,
// Compatibility for Vortex64-video) SDL takes the first GLXFBConfig that matches its attributes, without looking at
// the visual of that window. On Mesa/AMD the two are usually the same; on NVIDIA and Intel they are often not, and
// then making the context current fails (Vortex64-video opened a window of its own, GLideN64 closed the emulator).
// Here SDL creates the window itself, with the visual of the GLXFBConfig it will use, and the window is put inside
// the frontend's one and kept at its size. It takes no input: mouse and keyboard go on to the frontend's window.
//
// Compiled into each video plugin (EmbeddedGLWindow.cpp). The functions are called from the thread of the context.

struct SDL_Window;

namespace PJ64Embed
{
// A hidden-from-the-window-manager OpenGL SDL window inside Parent (SDL_GL_* attributes set before), or nullptr when
// it cannot be made (no X11, Parent gone): the caller falls back to something else then.
SDL_Window * Create(void * Parent);

// Keeps the window the size of its parent (once per frame, before the size of the drawable is read).
void Follow(SDL_Window * Window);

// SDL_DestroyWindow() that does not end the process when the frontend destroyed its window first.
void Destroy(SDL_Window * Window);

// true when Window was made by Create()
bool IsEmbedded(SDL_Window * Window);
} // namespace PJ64Embed

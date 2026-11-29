// See EmbeddedGLWindow.h. Kept apart from the renderers: Xlib defines macros (None, Bool, Status, ...) that the
// headers of the plugins do not expect.
#include "EmbeddedGLWindow.h"

#include <SDL.h>
#include <SDL_syswm.h>
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <dlfcn.h>
#include <stdint.h>
#include <stdio.h>

namespace
{
const char * const DataKey = "pj64-embed";

struct Embedded
{
    Display * XDisplay;
    Window Child;
    Window Parent;
    int Width;
    int Height;
};

// The errors of the X server while the frontend's window is looked at are answered here instead of by the default
// handler of Xlib, which ends the process (the frontend may have destroyed its window already).
bool g_XFailed = false;

int CatchXError(Display *, XErrorEvent *)
{
    g_XFailed = true;
    return 0;
}

class CatchErrors
{
public:
    explicit CatchErrors(Display * XDisplay) :
        m_Display(XDisplay)
    {
        XSync(m_Display, False); // (the errors of what came before are not ours)
        g_XFailed = false;
        m_Previous = XSetErrorHandler(CatchXError);
    }
    ~CatchErrors()
    {
        XSync(m_Display, False);
        XSetErrorHandler(m_Previous);
    }
    bool Failed()
    {
        XSync(m_Display, False);
        return g_XFailed;
    }

private:
    Display * m_Display;
    int (*m_Previous)(Display *, XErrorEvent *);
};

// SDL also selects XInput2 events (XI_Motion and touch) on its windows; the server gives an event to the window
// where some client selected it, so those would stop at this window instead of going on to the frontend's. They
// are cleared with an empty mask. libXi is loaded as SDL loads it (at run time), so the plugins need no more
// libraries to build; without it SDL selected nothing either.
void ClearXInput2(Display * XDisplay, Window Child)
{
    struct XIEventMaskLite
    {
        int deviceid;
        int mask_len;
        unsigned char * mask;
    };
    typedef int (*XISelectEventsFn)(Display *, Window, XIEventMaskLite *, int);
    static XISelectEventsFn Select = []() -> XISelectEventsFn {
        void * Lib = dlopen("libXi.so.6", RTLD_NOW | RTLD_LOCAL);
        return Lib != nullptr ? (XISelectEventsFn)dlsym(Lib, "XISelectEvents") : nullptr;
    }();
    if (Select == nullptr)
    {
        return;
    }
    unsigned char Bits[8] = {}; // (XIMaskLen(XI_LASTEVENT): every event, none set)
    XIEventMaskLite Masks[2] = {{0 /*XIAllDevices*/, (int)sizeof(Bits), Bits}, {1 /*XIAllMasterDevices*/, (int)sizeof(Bits), Bits}};
    Select(XDisplay, Child, Masks, 2);
}
} // namespace

namespace PJ64Embed
{
SDL_Window * Create(void * Parent)
{
    if (Parent == nullptr)
    {
        return nullptr;
    }
    // hidden: SDL does not map it, so the window manager never sees it as a window of its own
    SDL_Window * Window_ = SDL_CreateWindow("Vortex64", 0, 0, 64, 64, SDL_WINDOW_OPENGL | SDL_WINDOW_HIDDEN | SDL_WINDOW_BORDERLESS);
    if (Window_ == nullptr)
    {
        fprintf(stderr, "[Vortex64] embedded GL window: SDL_CreateWindow failed: %s\n", SDL_GetError());
        return nullptr;
    }
    SDL_SysWMinfo Info;
    SDL_VERSION(&Info.version);
    if (!SDL_GetWindowWMInfo(Window_, &Info) || Info.subsystem != SDL_SYSWM_X11)
    {
        fprintf(stderr, "[Vortex64] embedded GL window: not an X11 window (SDL_VIDEODRIVER must be x11)\n");
        SDL_DestroyWindow(Window_);
        return nullptr;
    }
    Display * XDisplay = Info.info.x11.display;
    const Window Child = Info.info.x11.window;
    const Window ParentWindow = (Window)(uintptr_t)Parent;

    bool Ok = false;
    int Width = 1, Height = 1;
    {
        CatchErrors Catch(XDisplay);
        XWindowAttributes Attributes;
        if (XGetWindowAttributes(XDisplay, ParentWindow, &Attributes) != 0 && !Catch.Failed())
        {
            Width = Attributes.width > 0 ? Attributes.width : 1;
            Height = Attributes.height > 0 ? Attributes.height : 1;
            // no input: the mouse and the keys go on to the frontend's window (its shortcuts, its cursor, its input
            // plugin), as they did when the game was drawn in that window itself
            XSelectInput(XDisplay, Child, ExposureMask | StructureNotifyMask);
            XReparentWindow(XDisplay, Child, ParentWindow, 0, 0);
            XResizeWindow(XDisplay, Child, (unsigned)Width, (unsigned)Height);
            XMapWindow(XDisplay, Child);
            Ok = !Catch.Failed();
            if (Ok)
            {
                ClearXInput2(XDisplay, Child); // (a server without XInput2 answers with an error: nothing to clear then)
            }
        }
    }
    if (!Ok)
    {
        fprintf(stderr, "[Vortex64] embedded GL window: the window of the frontend cannot be used\n");
        Destroy(Window_);
        return nullptr;
    }
    Embedded * Data = new Embedded{XDisplay, Child, ParentWindow, Width, Height};
    SDL_SetWindowData(Window_, DataKey, Data);
    return Window_;
}

void Follow(SDL_Window * Window_)
{
    Embedded * Data = Window_ != nullptr ? static_cast<Embedded *>(SDL_GetWindowData(Window_, DataKey)) : nullptr;
    if (Data == nullptr)
    {
        return;
    }
    ::Window Root;
    int X, Y;
    unsigned W = 0, H = 0, Border, Depth;
    Status Got;
    {
        CatchErrors Catch(Data->XDisplay);
        Got = XGetGeometry(Data->XDisplay, Data->Parent, &Root, &X, &Y, &W, &H, &Border, &Depth);
        if (Catch.Failed())
        {
            Got = 0;
        }
    }
    if (Got == 0 || W == 0 || H == 0 || ((int)W == Data->Width && (int)H == Data->Height))
    {
        return;
    }
    Data->Width = (int)W;
    Data->Height = (int)H;
    XResizeWindow(Data->XDisplay, Data->Child, W, H);
    // (the drawable has the new size before the size is read for this frame)
    XSync(Data->XDisplay, False);
}

void Destroy(SDL_Window * Window_)
{
    if (Window_ == nullptr)
    {
        return;
    }
    Embedded * Data = static_cast<Embedded *>(SDL_SetWindowData(Window_, DataKey, nullptr));
    if (Data == nullptr)
    {
        SDL_DestroyWindow(Window_);
        return;
    }
    {
        // the window went with the frontend's one when that one was destroyed first: no error for it
        CatchErrors Catch(Data->XDisplay);
        SDL_DestroyWindow(Window_);
    }
    delete Data;
}

bool IsEmbedded(SDL_Window * Window_)
{
    return Window_ != nullptr && SDL_GetWindowData(Window_, DataKey) != nullptr;
}
} // namespace PJ64Embed

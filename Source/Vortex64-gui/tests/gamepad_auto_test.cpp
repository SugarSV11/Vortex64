// Gamepads without any setup: a pad that was never bound in the input dialog drives Player 1 (SdlInputBackend.cpp,
// automatic configuration), whether SDL knows its layout or not, while an SDL window without the focus exists (the video
// plugin's: SDL dropped the presses of joysticks then). The pads are SDL's virtual joysticks, which the plugin opens and
// reads like real ones, so no hardware is needed; the directories of the settings are temporary ones.
//
//   gamepad-auto-test
#include <Common/path.h>
#include <Vortex64-cli/LinuxNotification.h>
#include <Vortex64-core/AppInit.h>
#include <Vortex64-core/N64System/SystemGlobals.h>
#include <Vortex64-core/Notification.h>
#include <Vortex64-core/Plugins/ControllerPlugin.h>
#include <Vortex64-core/Plugins/Plugin.h>
#include <Vortex64-core/Settings.h>
#include <SDL2/SDL.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <unistd.h>

class DummyRenderWindow : public RenderWindow
{
public:
    void * GetWindowHandle(void) const override { return nullptr; }
};

static int g_Failures = 0;
#define CHECK(cond)                                                \
    do                                                             \
    {                                                              \
        if (!(cond))                                               \
        {                                                          \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
            g_Failures++;                                          \
        }                                                          \
    } while (0)

static BUTTONS Read()
{
    BUTTONS Keys = {};
    // (twice: a pad plugged in is listed by the first call, which then maps the devices again)
    g_Plugins->Control()->GetKeys(0, &Keys);
    Keys = {};
    g_Plugins->Control()->GetKeys(0, &Keys);
    return Keys;
}

static void Settle()
{
    for (int i = 0; i < 5; i++)
    {
        SDL_PumpEvents();
        usleep(5000);
    }
}

static std::string MakeTempDir(const char * Name)
{
    char Template[256];
    snprintf(Template, sizeof(Template), "/tmp/vortex64-%s-XXXXXX", Name);
    const char * Dir = mkdtemp(Template);
    return Dir != nullptr ? Dir : "/tmp";
}

static SDL_Joystick * AttachPad(SDL_JoystickType Type, int Axes, int Buttons, int Hats, const char * Name)
{
    SDL_VirtualJoystickDesc Desc;
    memset(&Desc, 0, sizeof(Desc));
    Desc.version = SDL_VIRTUAL_JOYSTICK_DESC_VERSION;
    Desc.type = (Uint16)Type;
    Desc.naxes = (Uint16)Axes;
    Desc.nbuttons = (Uint16)Buttons;
    Desc.nhats = (Uint16)Hats;
    Desc.name = Name;
    if (Type == SDL_JOYSTICK_TYPE_GAMECONTROLLER)
    {
        Desc.button_mask = (1u << SDL_CONTROLLER_BUTTON_MAX) - 1;
        Desc.axis_mask = (1u << SDL_CONTROLLER_AXIS_MAX) - 1;
    }
    const int Index = SDL_JoystickAttachVirtualEx(&Desc);
    CHECK(Index >= 0);
    if (Index < 0)
    {
        printf("SDL: %s\n", SDL_GetError());
        return nullptr;
    }
    SDL_Joystick * Joy = SDL_JoystickOpen(Index);
    CHECK(Joy != nullptr);
    // a real pad reports where its axes rest when it is opened: the sticks in the middle, the triggers of a known pad
    // at their end (-32768 raw, released)
    for (int Axis = 0; Joy != nullptr && Axis < Axes; Axis++)
    {
        const bool Trigger = Type == SDL_JOYSTICK_TYPE_GAMECONTROLLER && (Axis == SDL_CONTROLLER_AXIS_TRIGGERLEFT || Axis == SDL_CONTROLLER_AXIS_TRIGGERRIGHT);
        SDL_JoystickSetVirtualAxis(Joy, Axis, Trigger ? -32768 : 0);
    }
    Settle();
    return Joy;
}

static void SetButton(SDL_Joystick * Joy, int Button, bool Down)
{
    SDL_JoystickSetVirtualButton(Joy, Button, Down ? SDL_PRESSED : SDL_RELEASED);
    Settle();
}

static void SetAxis(SDL_Joystick * Joy, int Axis, Sint16 Value)
{
    SDL_JoystickSetVirtualAxis(Joy, Axis, Value);
    Settle();
}

static void SetHat(SDL_Joystick * Joy, Uint8 Value)
{
    SDL_JoystickSetVirtualHat(Joy, 0, Value);
    Settle();
}

int main(int argc, char ** argv)
{
    setvbuf(stdout, nullptr, _IOLBF, 0);
    // nothing of the person's: settings, saves and caches in temporary directories; SDL draws nowhere
    const std::string Config = MakeTempDir("config"), Data = MakeTempDir("data"), Cache = MakeTempDir("cache");
    setenv("XDG_CONFIG_HOME", Config.c_str(), 1);
    setenv("XDG_DATA_HOME", Data.c_str(), 1);
    setenv("XDG_CACHE_HOME", Cache.c_str(), 1);
    setenv("SDL_VIDEODRIVER", "offscreen", 1);
    unsetenv("SDL_GAMECONTROLLERCONFIG");

    // the window of the video plugin: SDL has a window, and it has not the focus of the keyboard
    CHECK(SDL_Init(SDL_INIT_VIDEO | SDL_INIT_JOYSTICK | SDL_INIT_GAMECONTROLLER) == 0);
    SDL_Window * Video = SDL_CreateWindow("video", 0, 0, 320, 240, SDL_WINDOW_HIDDEN);
    CHECK(Video != nullptr);
    printf("SDL %s, keyboard focus: %p\n", SDL_GetCurrentVideoDriver(), (void *)SDL_GetKeyboardFocus());
    CHECK(SDL_GetKeyboardFocus() == nullptr);

    static CLinuxNotification Notify;
    const std::string Base = CPath(CPath::MODULE_DIRECTORY).GetDirectory();
    if (!AppInit(&Notify, Base.c_str(), 1, argv))
    {
        printf("AppInit failed\n");
        return 2;
    }
    static DummyRenderWindow Render;
    g_Plugins->SetRenderWindows(&Render, &Render);
    g_Plugins->CreatePlugins();
    CHECK(g_Plugins->Control() != nullptr && g_Plugins->Control()->GetKeys != nullptr);
    if (g_Plugins->Control() == nullptr)
    {
        return 2;
    }
    CHECK(g_Plugins->Control()->Initiate(nullptr, &Render));

    CHECK(Read().Value == 0);

    // ---- a pad SDL knows (the layout of an Xbox pad), never set up
    {
        SDL_Joystick * Pad = AttachPad(SDL_JOYSTICK_TYPE_GAMECONTROLLER, SDL_CONTROLLER_AXIS_MAX, SDL_CONTROLLER_BUTTON_MAX, 0, "Virtual Xbox-style pad");
        CHECK(SDL_IsGameController(0));
        CHECK(Read().Value == 0);

        struct ButtonCase
        {
            const char * Name;
            int Button;
            uint32_t (*Get)(const BUTTONS &);
        };
        const ButtonCase Cases[] = {
            {"A -> A", SDL_CONTROLLER_BUTTON_A, [](const BUTTONS & K) -> uint32_t { return K.A_BUTTON; }},
            {"X -> B", SDL_CONTROLLER_BUTTON_X, [](const BUTTONS & K) -> uint32_t { return K.B_BUTTON; }},
            {"B -> B", SDL_CONTROLLER_BUTTON_B, [](const BUTTONS & K) -> uint32_t { return K.B_BUTTON; }},
            {"Y -> C Up", SDL_CONTROLLER_BUTTON_Y, [](const BUTTONS & K) -> uint32_t { return K.U_CBUTTON; }},
            {"Start -> Start", SDL_CONTROLLER_BUTTON_START, [](const BUTTONS & K) -> uint32_t { return K.START_BUTTON; }},
            {"LB -> L", SDL_CONTROLLER_BUTTON_LEFTSHOULDER, [](const BUTTONS & K) -> uint32_t { return K.L_TRIG; }},
            {"RB -> R", SDL_CONTROLLER_BUTTON_RIGHTSHOULDER, [](const BUTTONS & K) -> uint32_t { return K.R_TRIG; }},
            {"Up -> D Up", SDL_CONTROLLER_BUTTON_DPAD_UP, [](const BUTTONS & K) -> uint32_t { return K.U_DPAD; }},
            {"Down -> D Down", SDL_CONTROLLER_BUTTON_DPAD_DOWN, [](const BUTTONS & K) -> uint32_t { return K.D_DPAD; }},
            {"Left -> D Left", SDL_CONTROLLER_BUTTON_DPAD_LEFT, [](const BUTTONS & K) -> uint32_t { return K.L_DPAD; }},
            {"Right -> D Right", SDL_CONTROLLER_BUTTON_DPAD_RIGHT, [](const BUTTONS & K) -> uint32_t { return K.R_DPAD; }},
        };
        for (const ButtonCase & C : Cases)
        {
            SetButton(Pad, C.Button, true);
            const BUTTONS Down = Read();
            SetButton(Pad, C.Button, false);
            const BUTTONS Up = Read();
            const bool Ok = C.Get(Down) != 0 && Up.Value == 0;
            printf("%s known pad: %s\n", Ok ? "ok  " : "FAIL", C.Name);
            CHECK(C.Get(Down) != 0);
            CHECK(Up.Value == 0);
        }

        // the triggers: Z the left one, R also the right one
        SetAxis(Pad, SDL_CONTROLLER_AXIS_TRIGGERLEFT, 32767);
        CHECK(Read().Z_TRIG != 0);
        SetAxis(Pad, SDL_CONTROLLER_AXIS_TRIGGERLEFT, -32768);
        SetAxis(Pad, SDL_CONTROLLER_AXIS_TRIGGERRIGHT, 32767);
        CHECK(Read().R_TRIG != 0);
        SetAxis(Pad, SDL_CONTROLLER_AXIS_TRIGGERRIGHT, -32768);
        CHECK(Read().Value == 0);

        // the left stick: full right / full up, and a touch inside the dead zone
        SetAxis(Pad, SDL_CONTROLLER_AXIS_LEFTX, 32767);
        BUTTONS K = Read();
        printf("stick right: X %d Y %d\n", (int)K.X_AXIS, (int)K.Y_AXIS);
        CHECK(K.X_AXIS > 100 && K.Y_AXIS == 0);
        SetAxis(Pad, SDL_CONTROLLER_AXIS_LEFTX, 0);
        SetAxis(Pad, SDL_CONTROLLER_AXIS_LEFTY, -32768);
        K = Read();
        printf("stick up: X %d Y %d\n", (int)K.X_AXIS, (int)K.Y_AXIS);
        CHECK(K.Y_AXIS > 100 && K.X_AXIS == 0);
        SetAxis(Pad, SDL_CONTROLLER_AXIS_LEFTY, 3000);
        CHECK(Read().Value == 0);
        SetAxis(Pad, SDL_CONTROLLER_AXIS_LEFTY, 0);

        // the right stick: the C buttons
        SetAxis(Pad, SDL_CONTROLLER_AXIS_RIGHTX, -32768);
        CHECK(Read().L_CBUTTON != 0);
        SetAxis(Pad, SDL_CONTROLLER_AXIS_RIGHTX, 32767);
        CHECK(Read().R_CBUTTON != 0);
        SetAxis(Pad, SDL_CONTROLLER_AXIS_RIGHTX, 0);
        SetAxis(Pad, SDL_CONTROLLER_AXIS_RIGHTY, 32767);
        CHECK(Read().D_CBUTTON != 0);
        SetAxis(Pad, SDL_CONTROLLER_AXIS_RIGHTY, 0);
        CHECK(Read().Value == 0);

        // unplugged: nothing left pressed
        SetButton(Pad, SDL_CONTROLLER_BUTTON_A, true);
        SDL_JoystickClose(Pad);
        SDL_JoystickDetachVirtual(0);
        Settle();
        CHECK(Read().Value == 0);
    }

    // ---- a pad SDL does not know (a cheap USB pad: 12 buttons, 4 axes, a hat)
    {
        SDL_Joystick * Pad = AttachPad(SDL_JOYSTICK_TYPE_UNKNOWN, 4, 12, 1, "Generic USB Joystick");
        printf("generic pad is a game controller for SDL: %d\n", (int)SDL_IsGameController(0));
        CHECK(Read().Value == 0);
        SetButton(Pad, 2, true);
        CHECK(Read().A_BUTTON != 0);
        SetButton(Pad, 2, false);
        SetButton(Pad, 3, true);
        CHECK(Read().B_BUTTON != 0);
        SetButton(Pad, 3, false);
        SetButton(Pad, 9, true);
        CHECK(Read().START_BUTTON != 0);
        SetButton(Pad, 9, false);
        SetButton(Pad, 6, true);
        CHECK(Read().Z_TRIG != 0);
        SetButton(Pad, 6, false);
        SetHat(Pad, SDL_HAT_UP);
        CHECK(Read().U_DPAD != 0);
        SetHat(Pad, SDL_HAT_CENTERED);
        SetAxis(Pad, 0, -32768);
        BUTTONS K = Read();
        printf("generic stick left: X %d Y %d\n", (int)K.X_AXIS, (int)K.Y_AXIS);
        CHECK(K.X_AXIS < -100);
        SetAxis(Pad, 0, 0);
        SetAxis(Pad, 3, -32768);
        CHECK(Read().U_CBUTTON != 0);
        SetAxis(Pad, 3, 0);
        CHECK(Read().Value == 0);
        SDL_JoystickClose(Pad);
        SDL_JoystickDetachVirtual(0);
        Settle();
        CHECK(Read().Value == 0);
    }

    AppCleanup();
    SDL_DestroyWindow(Video);
    SDL_Quit();
    printf(g_Failures == 0 ? "PASS\n" : "FAILED\n");
    return g_Failures == 0 ? 0 : 1;
}

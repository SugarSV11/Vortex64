#include "SdlInputBackend.h"
#include "Win32KeyboardScan.h"
#include "LinuxScancodes.h"
#include "CProject64Input.h"
#include <Common/StdString.h>
#include <cstddef>
#include <cmath>
#include <cstring>
#include <set>
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <vector>

// Match dinput.h device type low bytes used by existing scan routing.
static const uint32_t kDevTypeKeyboard = 0x13;
static const uint32_t kDevTypeMouse = 0x12;
static const uint32_t kDevTypeJoystick = 0x15;

void CSdlInput::MakeKeyboardMouseGuids(GUID * outKeyboard, GUID * outMouse)
{
    // Stable virtual GUIDs for SDL keyboard/mouse (not tied to DirectInput).
    static const GUID kb = { 0xA15C6E10, 0x0000, 0x4000, { 0x80, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x01 } };
    static const GUID ms = { 0xA15C6E10, 0x0000, 0x4000, { 0x80, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x02 } };
    *outKeyboard = kb;
    *outMouse = ms;
}

GUID CSdlInput::GuidFromSdlJoystick(SDL_JoystickID id)
{
    SDL_Joystick * j = SDL_JoystickFromInstanceID(id);
    if (j == nullptr)
    {
        return GUID{};
    }
    SDL_JoystickGUID g = SDL_JoystickGetGUID(j);
    GUID out{};
    static_assert(sizeof(g.data) == 16, "SDL GUID size");
    std::memcpy(&out, g.data, 16);
    return out;
}

CSdlInput::CSdlInput(HINSTANCE hinst) :
    m_hinst(hinst),
    m_hWnd(nullptr),
    m_PumpHwnd(nullptr),
    m_SdlInited(false),
    m_ConfigDialogOpen(false),
    m_ScanActive(false),
    m_RomOpen(false),
    m_MouseAccumX(0),
    m_MouseAccumY(0),
    m_MouseAccumZ(0)
{
    MakeKeyboardMouseGuids(&m_GuidKeyboard, &m_GuidMouse);
    // SDL drops the presses of joysticks while it has windows and none of them has the focus of the keyboard. The video
    // plugins draw through an SDL window that never gets that focus (the focus is the main window's, Qt's), so without
    // this not one button of a gamepad reached the game. Whether the game takes input without the focus is the
    // frontend's call (it pauses when its window is left, Settings: pause when inactive).
    // (with priority over the environment: SDL_JOYSTICK_ALLOW_BACKGROUND_EVENTS=0 set for other programs must not
    // take the gamepads away from the game)
    SDL_SetHintWithPriority(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1", SDL_HINT_OVERRIDE);
    if (SDL_InitSubSystem(SDL_INIT_JOYSTICK | SDL_INIT_GAMECONTROLLER | SDL_INIT_EVENTS) == 0)
    {
        m_SdlInited = true;
        // SDL knows the layout of most gamepads (its own list, SDL_GAMECONTROLLERCONFIG, Steam); a pad it does not know
        // is described in <config>/vortex64/gamecontrollerdb.txt (the format of the community list of SDL)
        {
            const char * Xdg = getenv("XDG_CONFIG_HOME");
            const char * Home = getenv("HOME");
            std::string Db = Xdg != nullptr && Xdg[0] == '/' ? std::string(Xdg) : std::string(Home != nullptr ? Home : "") + "/.config";
            Db += "/vortex64/gamecontrollerdb.txt";
            if (FILE * File = fopen(Db.c_str(), "r"))
            {
                fclose(File);
                const int Added = SDL_GameControllerAddMappingsFromFile(Db.c_str());
                fprintf(stderr, "[Vortex64-input] %s: %d gamepad mappings\n", Db.c_str(), Added);
            }
        }
        SDL_GameControllerEventState(SDL_ENABLE);
        SDL_JoystickEventState(SDL_ENABLE);
        for (std::atomic<uint32_t> & Until : m_WheelUntil)
        {
            Until = 0;
        }
        for (std::atomic<uint8_t> & Key : m_ExtKeys)
        {
            Key = 0;
        }
        for (std::atomic<uint8_t> & Button : m_ExtButtons)
        {
            Button = 0;
        }
        SDL_AddEventWatch(WatchEvents, this);
        RefreshDeviceList();
    }
}

void CSdlInput::CloseJoystickDevices(void)
{
    for (DEVICE_MAP::iterator itr = m_Devices.begin(); itr != m_Devices.end(); ++itr)
    {
        DEVICE_ENTRY & d = itr->second;
        if (d.gamecontroller != nullptr)
        {
            SDL_GameControllerClose(d.gamecontroller);
            d.gamecontroller = nullptr;
            d.joystick = nullptr;
        }
        else if (d.joystick != nullptr)
        {
            SDL_JoystickClose(d.joystick);
            d.joystick = nullptr;
        }
    }
}

// Called by SDL when an event is added, in the thread that adds it, before anybody polls it: the wheel (it is a
// movement, not a state) and the connection of controllers are noted here
int SDLCALL CSdlInput::WatchEvents(void * Data, SDL_Event * Event)
{
    CSdlInput * This = static_cast<CSdlInput *>(Data);
    switch (Event->type)
    {
    case SDL_MOUSEWHEEL:
    {
        const uint32_t Until = SDL_GetTicks() + 90;
        // natural scrolling: SDL asks the application to negate the axes
        const int Sign = Event->wheel.direction == SDL_MOUSEWHEEL_FLIPPED ? -1 : 1;
        const int X = Sign * Event->wheel.x, Y = Sign * Event->wheel.y;
        if (Y > 0) This->m_WheelUntil[0] = Until;
        if (Y < 0) This->m_WheelUntil[1] = Until;
        if (X < 0) This->m_WheelUntil[2] = Until;
        if (X > 0) This->m_WheelUntil[3] = Until;
        break;
    }
    case SDL_JOYDEVICEADDED:
    case SDL_JOYDEVICEREMOVED:
    case SDL_CONTROLLERDEVICEADDED:
    case SDL_CONTROLLERDEVICEREMOVED:
    case SDL_CONTROLLERDEVICEREMAPPED:
        This->m_HotPlugEvent = true;
        break;
    }
    return 0;
}

CSdlInput::~CSdlInput()
{
    DestroyPumpWindow();
    if (!m_SdlInited)
    {
        return;
    }
    SDL_DelEventWatch(WatchEvents, this);
    CloseJoystickDevices();
    m_Devices.clear();
    SDL_QuitSubSystem(SDL_INIT_JOYSTICK | SDL_INIT_GAMECONTROLLER | SDL_INIT_EVENTS);
}

void CSdlInput::Initiate(CONTROL_INFO * ControlInfo)
{
    m_hWnd = (HWND)ControlInfo->hWnd;
    EnsurePumpWindow();
}

// On Linux there is no message-pump window: UpdateDeviceData() and
// ScanDevices() already call SDL_PumpEvents() directly (see ScanDevices'
// `m_PumpHwnd == nullptr` fast path, which is always true here), so the
// pump window itself is unnecessary and these are no-ops.
void CSdlInput::EnsurePumpWindow(void)
{
}

void CSdlInput::DestroyPumpWindow(void)
{
}

void CSdlInput::ApplyPumpTimerInterval(void)
{
}

void CSdlInput::NotifyConfigDialogOpen(bool open)
{
    m_ConfigDialogOpen = open;
    ApplyPumpTimerInterval();
}

void CSdlInput::NotifyScanActive(bool active)
{
    m_ScanActive = active;
    ApplyPumpTimerInterval();
}

void CSdlInput::NotifyRomOpen(bool open)
{
    m_RomOpen = open;
    ApplyPumpTimerInterval();
}

void CSdlInput::MapControllerDevice(N64CONTROLLER & Controller)
{
    BUTTON * Buttons[] =
    {
        &Controller.U_DPAD,
        &Controller.D_DPAD,
        &Controller.L_DPAD,
        &Controller.R_DPAD,
        &Controller.A_BUTTON,
        &Controller.B_BUTTON,
        &Controller.U_CBUTTON,
        &Controller.D_CBUTTON,
        &Controller.L_CBUTTON,
        &Controller.R_CBUTTON,
        &Controller.START_BUTTON,
        &Controller.Z_TRIG,
        &Controller.R_TRIG,
        &Controller.L_TRIG,
        &Controller.U_ANALOG,
        &Controller.D_ANALOG,
        &Controller.L_ANALOG,
        &Controller.R_ANALOG,
    };

    CGuard Guard(m_DeviceCS);
    for (size_t i = 0, n = sizeof(Buttons) / sizeof(Buttons[0]); i < n; i++)
    {
        DEVICE_MAP::iterator itr = m_Devices.find(Buttons[i]->DeviceGuid);
        if (itr != m_Devices.end())
        {
            Buttons[i]->Device = &itr->second;
        }
        else
        {
            Buttons[i]->Device = nullptr;
        }
    }
}

void CSdlInput::MapShortcutDevice(SHORTCUTS& Shortcuts)
{
    BUTTON* Buttons[] =
    {
        &Shortcuts.LOCKMOUSE,
    };

    CGuard Guard(m_DeviceCS);
    for (size_t i = 0, n = sizeof(Buttons) / sizeof(Buttons[0]); i < n; i++)
    {
        DEVICE_MAP::iterator itr = m_Devices.find(Buttons[i]->DeviceGuid);
        if (itr != m_Devices.end())
        {
            Buttons[i]->Device = &itr->second;
        }
        else
        {
            Buttons[i]->Device = nullptr;
        }
    }
}

void CSdlInput::RefreshDeviceList(void)
{
    CloseJoystickDevices();
    m_Devices.clear();

    DEVICE_ENTRY k{};
    k.dwDevType = kDevTypeKeyboard;
    k.joystick = nullptr;
    k.gamecontroller = nullptr;
    k.sdlJoystickIndex = -1;
    k.ProductName = "Keyboard";
    k.InstanceName = "Keyboard";
    std::memset(k.State.Keyboard, 0, sizeof(k.State.Keyboard));
    m_Devices.insert(DEVICE_MAP::value_type(m_GuidKeyboard, k));

    DEVICE_ENTRY m{};
    m.dwDevType = kDevTypeMouse;
    m.joystick = nullptr;
    m.gamecontroller = nullptr;
    m.sdlJoystickIndex = -1;
    m.ProductName = "Mouse";
    m.InstanceName = "Mouse";
    std::memset(&m.State.Mouse, 0, sizeof(m.State.Mouse));
    m_Devices.insert(DEVICE_MAP::value_type(m_GuidMouse, m));

    const int nj = SDL_NumJoysticks();
    for (int i = 0; i < nj; ++i)
    {
        char guidstr[64];
        SDL_JoystickGUID jg = SDL_JoystickGetDeviceGUID(i);
        SDL_GUIDToString(jg, guidstr, sizeof(guidstr));

        DEVICE_ENTRY d{};
        d.dwDevType = kDevTypeJoystick;
        d.sdlJoystickIndex = i;

        if (SDL_IsGameController(i))
        {
            d.gamecontroller = SDL_GameControllerOpen(i);
            if (d.gamecontroller == nullptr)
            {
                continue;
            }
            d.joystick = SDL_GameControllerGetJoystick(d.gamecontroller);
        }
        else
        {
            d.joystick = SDL_JoystickOpen(i);
            if (d.joystick == nullptr)
            {
                continue;
            }
        }

        const SDL_JoystickID jid = SDL_JoystickInstanceID(d.joystick);
        const GUID devGuid = GuidFromSdlJoystick(jid);
        d.InstanceName = SDL_JoystickName(d.joystick) ? SDL_JoystickName(d.joystick) : "Joystick";
        d.ProductName = d.InstanceName;

        std::memset(&d.State.Joy, 0, sizeof(d.State.Joy));
        m_Devices.insert(DEVICE_MAP::value_type(devGuid, d));
        if (g_InputPlugin != nullptr)
        {
            g_InputPlugin->DeviceAdded();
        }
    }
}

static int32_t ScaleSdlAxis(Sint16 v)
{
    const int32_t x = (int32_t)v + 32768;
    if (x < 0)
        return 0;
    if (x > 65535)
        return 65535;
    return x;
}

void CSdlInput::FillJoyState(const DEVICE_ENTRY & dev, DIJOYSTATE_COMPAT & j)
{
    std::memset(&j, 0, sizeof(j));

    if (dev.gamecontroller != nullptr)
    {
        SDL_GameController * gc = dev.gamecontroller;
        j.lX = ScaleSdlAxis(SDL_GameControllerGetAxis(gc, SDL_CONTROLLER_AXIS_LEFTX));
        j.lY = ScaleSdlAxis(SDL_GameControllerGetAxis(gc, SDL_CONTROLLER_AXIS_LEFTY));
        j.lZ = ScaleSdlAxis(SDL_GameControllerGetAxis(gc, SDL_CONTROLLER_AXIS_TRIGGERLEFT));
        j.lRx = ScaleSdlAxis(SDL_GameControllerGetAxis(gc, SDL_CONTROLLER_AXIS_RIGHTX));
        j.lRy = ScaleSdlAxis(SDL_GameControllerGetAxis(gc, SDL_CONTROLLER_AXIS_RIGHTY));
        j.lRz = ScaleSdlAxis(SDL_GameControllerGetAxis(gc, SDL_CONTROLLER_AXIS_TRIGGERRIGHT));
        j.rglSlider[0] = j.lZ;
        j.rglSlider[1] = j.lRz;

        const Uint8 hat = SDL_JoystickGetHat(dev.joystick, 0);
        if ((hat & SDL_HAT_UP) != 0)
            j.rgdwPOV[0] = 0;
        else if ((hat & SDL_HAT_RIGHT) != 0)
            j.rgdwPOV[0] = 9000;
        else if ((hat & SDL_HAT_DOWN) != 0)
            j.rgdwPOV[0] = 18000;
        else if ((hat & SDL_HAT_LEFT) != 0)
            j.rgdwPOV[0] = 27000;
        else
            j.rgdwPOV[0] = 0xFFFF;

        for (int b = 0; b < 32 && b < SDL_JoystickNumButtons(dev.joystick); ++b)
        {
            j.rgbButtons[b] = SDL_JoystickGetButton(dev.joystick, b) ? 0x80 : 0;
        }
        return;
    }

    if (dev.joystick == nullptr)
    {
        return;
    }

    const int nax = SDL_JoystickNumAxes(dev.joystick);
    if (nax > 0)
        j.lX = ScaleSdlAxis(SDL_JoystickGetAxis(dev.joystick, 0));
    if (nax > 1)
        j.lY = ScaleSdlAxis(SDL_JoystickGetAxis(dev.joystick, 1));
    if (nax > 2)
        j.lZ = ScaleSdlAxis(SDL_JoystickGetAxis(dev.joystick, 2));
    if (nax > 3)
        j.lRx = ScaleSdlAxis(SDL_JoystickGetAxis(dev.joystick, 3));
    if (nax > 4)
        j.lRy = ScaleSdlAxis(SDL_JoystickGetAxis(dev.joystick, 4));
    if (nax > 5)
        j.lRz = ScaleSdlAxis(SDL_JoystickGetAxis(dev.joystick, 5));

    const int nh = SDL_JoystickNumHats(dev.joystick);
    if (nh > 0)
    {
        const Uint8 hat = SDL_JoystickGetHat(dev.joystick, 0);
        if ((hat & SDL_HAT_UP) != 0)
            j.rgdwPOV[0] = 0;
        else if ((hat & SDL_HAT_RIGHT) != 0)
            j.rgdwPOV[0] = 9000;
        else if ((hat & SDL_HAT_DOWN) != 0)
            j.rgdwPOV[0] = 18000;
        else if ((hat & SDL_HAT_LEFT) != 0)
            j.rgdwPOV[0] = 27000;
        else
            j.rgdwPOV[0] = 0xFFFF;
    }

    for (int b = 0; b < 32 && b < SDL_JoystickNumButtons(dev.joystick); ++b)
    {
        j.rgbButtons[b] = SDL_JoystickGetButton(dev.joystick, b) ? 0x80 : 0;
    }
}

void CSdlInput::SyncJoystickState(DEVICE_ENTRY & dev)
{
    FillJoyState(dev, dev.State.Joy);
}

void CSdlInput::ExternalEvent(int Kind, int Code, int Value)
{
    switch (Kind)
    {
    case 0:
        if (Code >= 0 && Code < (int)(sizeof(linux_scancode_table) / sizeof(linux_scancode_table[0])))
        {
            const int Scancode = (int)linux_scancode_table[Code];
            if (Scancode > 0 && Scancode < (int)(sizeof(m_ExtKeys) / sizeof(m_ExtKeys[0])))
            {
                m_ExtKeys[Scancode] = Value != 0 ? 1 : 0;
            }
        }
        break;
    case 1:
        if (Code >= 0 && Code < 32)
        {
            m_ExtButtons[Code] = Value != 0 ? 1 : 0;
        }
        break;
    case 2:
        if (Code >= 0 && Code < 4)
        {
            m_WheelUntil[Code] = SDL_GetTicks() + 90;
        }
        break;
    case 3:
        m_ExtMotionX += Code;
        m_ExtMotionY += Value;
        break;
    case 4:
        for (std::atomic<uint8_t> & Key : m_ExtKeys)
        {
            Key = 0;
        }
        for (std::atomic<uint8_t> & Button : m_ExtButtons)
        {
            Button = 0;
        }
        break;
    }
}

void CSdlInput::UpdateDeviceData(void)
{
    CGuard Guard(m_DeviceCS);
    SDL_PumpEvents();
    if (m_HotPlugEvent.exchange(false))
    {
        // (the list is made again by the owner, which maps the buttons to the new devices: see TakeHotPlug)
        m_HotPlugPending = true;
    }

    DEVICE_MAP::iterator kit = m_Devices.find(m_GuidKeyboard);
    if (kit != m_Devices.end())
    {
        int numkeys = 0;
        const Uint8 * state = SDL_GetKeyboardState(&numkeys);
        const int n = (int)sizeof(kit->second.State.Keyboard);
        std::memset(kit->second.State.Keyboard, 0, n);
        const int copy = (numkeys < n) ? numkeys : n;
        for (int i = 0; i < copy; ++i)
        {
            kit->second.State.Keyboard[i] = state[i] ? 0xFF : 0;
        }
        // what the window of the application received (ExternalEvent)
        for (int i = 0; i < n && i < (int)(sizeof(m_ExtKeys) / sizeof(m_ExtKeys[0])); ++i)
        {
            if (m_ExtKeys[i] != 0)
            {
                kit->second.State.Keyboard[i] = 0xFF;
            }
        }
        Win32MergeKeyboardOrInto(kit->second.State.Keyboard, sizeof(kit->second.State.Keyboard));
    }

    DEVICE_MAP::iterator mit = m_Devices.find(m_GuidMouse);
    if (mit != m_Devices.end())
    {
        int x = 0, y = 0;
        const Uint32 btn = SDL_GetRelativeMouseState(&x, &y);
        x += m_ExtMotionX.exchange(0);
        y += m_ExtMotionY.exchange(0);
        mit->second.State.Mouse.lX = (LONG)(x * 10);
        mit->second.State.Mouse.lY = (LONG)(y * 10);
        mit->second.State.Mouse.lZ = 0;
        for (int b = 0; b < 32; ++b)
        {
            mit->second.State.Mouse.rgbButtons[b] = ((btn & (1u << b)) || m_ExtButtons[b] != 0) ? 0x80 : 0;
        }
        const uint32_t Now = SDL_GetTicks();
        for (int w = 0; w < 4; ++w)
        {
            mit->second.State.Mouse.rgbButtons[32 + w] = (int32_t)(m_WheelUntil[w] - Now) > 0 ? 0x80 : 0;
        }
    }

    for (DEVICE_MAP::iterator itr = m_Devices.begin(); itr != m_Devices.end(); ++itr)
    {
        if (itr->first == m_GuidKeyboard || itr->first == m_GuidMouse)
            continue;
        SyncJoystickState(itr->second);
    }
}

CSdlInput::ScanResult CSdlInput::ScanDevices(BUTTON & Button)
{
    if (m_PumpHwnd == nullptr)
    {
        SDL_PumpEvents();
    }

    ScanResult Result = SCAN_FAILED;

    CGuard Guard(m_DeviceCS);

    for (DEVICE_MAP::iterator itr = m_Devices.begin(); itr != m_Devices.end(); itr++)
    {
        DEVICE_ENTRY & device = itr->second;
        uint8_t DeviceType = (uint8_t)(device.dwDevType & 0xFF);
        if (DeviceType == kDevTypeKeyboard)
        {
            Result = ScanKeyboard(itr->first, device.State.Keyboard, Button);
        }
        else if (DeviceType != kDevTypeMouse)
        {
            Result = ScanGamePad(itr->first, device.State.Joy, Button);
        }

        if (Result != SCAN_FAILED)
        {
            return Result;
        }
    }

    for (DEVICE_MAP::iterator itr = m_Devices.begin(); itr != m_Devices.end(); itr++)
    {
        DEVICE_ENTRY & device = itr->second;
        uint8_t DeviceType = (uint8_t)(device.dwDevType & 0xFF);
        if (DeviceType == kDevTypeMouse)
        {
            Result = ScanMouse(itr->first, device.State.Mouse, Button);
        }
        if (Result != SCAN_FAILED)
        {
            return Result;
        }
    }
    return Result;
}

std::wstring CSdlInput::ButtonAssignment(BUTTON & Button)
{
    static const char * iGamepad[] =
    {
        "X-axis", "Y-axis", "Z-axis", "X-rotation", "Y-rotation", "Z-rotation",
        "Slider", "Slider", "PoV", "PoV", "PoV", "PoV", "Button"
    };
    static const char * AxeID[] = { " +", " -", " /\\", " >", " \\/", " <" };
    static const char* iMouse[] = { "X-axis", "Y-axis", "Z-axis", "Button" };

    if (Button.BtnType == BTNTYPE_JOYBUTTON)
    {
        return stdstr_f("Button %u", (unsigned)Button.Offset).ToUTF16();
    }
    if (Button.BtnType == BTNTYPE_JOYAXE)
    {
        stdstr_f Offset("%u", (unsigned)Button.Offset);
        if (Button.Offset < (sizeof(iGamepad) / sizeof(iGamepad[0])))
        {
            Offset = iGamepad[Button.Offset];
        }
        stdstr_f AxisId(" %u", Button.AxisID);
        if (Button.AxisID < (sizeof(AxeID) / sizeof(AxeID[0])))
        {
            AxisId = AxeID[Button.AxisID];
        }
        return stdstr_f("%s%s", Offset.c_str(), AxisId.c_str()).ToUTF16();
    }
    if (Button.BtnType == BTNTYPE_JOYPOV)
    {
        stdstr_f Offset("%u", (unsigned)Button.Offset);
        if (Button.Offset < (sizeof(iGamepad) / sizeof(iGamepad[0])))
        {
            Offset = iGamepad[Button.Offset];
        }
        stdstr_f AxisId(" %u", Button.AxisID);
        if ((Button.AxisID + 2) < (sizeof(AxeID) / sizeof(AxeID[0])))
        {
            AxisId = AxeID[Button.AxisID + 2];
        }
        return stdstr_f("%s%s", Offset.c_str(), AxisId.c_str()).ToUTF16();
    }
    if (Button.BtnType == BTNTYPE_KEYBUTTON)
    {
        const char * name = SDL_GetScancodeName((SDL_Scancode)Button.Offset);
        if (name && name[0])
        {
            return stdstr(name).ToUTF16();
        }
        return stdstr_f("Key %u", (unsigned)Button.Offset).ToUTF16();
    }
    if (Button.BtnType == BTNTYPE_MOUSEAXE)
    {
        stdstr_f Offset("%u", (unsigned)Button.Offset);
        if (Button.Offset < (sizeof(iMouse) / sizeof(iMouse[0])))
        {
            Offset = iMouse[Button.Offset];
        }
        stdstr_f AxisId(" %u", Button.AxisID);
        if (Button.AxisID < (sizeof(AxeID) / sizeof(AxeID[0])))
        {
            AxisId = AxeID[Button.AxisID];
        }
        return stdstr_f("%s%s", Offset.c_str(), AxisId.c_str()).ToUTF16();
    }
    if (Button.BtnType == BTNTYPE_MOUSEBUTTON)
    {
        static const char * Names[] = {"Mouse Left", "Mouse Middle", "Mouse Right", "Mouse 4 (Back)", "Mouse 5 (Forward)"};
        static const char * Wheel[] = {"Mouse Wheel Up", "Mouse Wheel Down", "Mouse Wheel Left", "Mouse Wheel Right"};
        if (Button.Offset < sizeof(Names) / sizeof(Names[0]))
        {
            return stdstr(Names[Button.Offset]).ToUTF16();
        }
        if (Button.Offset >= 32 && Button.Offset < 32 + sizeof(Wheel) / sizeof(Wheel[0]))
        {
            return stdstr(Wheel[Button.Offset - 32]).ToUTF16();
        }
        return stdstr_f("Mouse %u", (unsigned)Button.Offset + 1).ToUTF16();
    }
    if (Button.BtnType == BTNTYPE_UNASSIGNED)
    {
        return L"";
    }
    return L"Unknown";
}

std::wstring CSdlInput::ControllerDevices(const N64CONTROLLER & Controller)
{
    const BUTTON * Buttons[] =
    {
        &Controller.U_DPAD, &Controller.D_DPAD, &Controller.L_DPAD, &Controller.R_DPAD,
        &Controller.A_BUTTON, &Controller.B_BUTTON, &Controller.U_CBUTTON, &Controller.D_CBUTTON,
        &Controller.L_CBUTTON, &Controller.R_CBUTTON, &Controller.START_BUTTON, &Controller.Z_TRIG,
        &Controller.R_TRIG, &Controller.L_TRIG, &Controller.U_ANALOG, &Controller.D_ANALOG,
        &Controller.L_ANALOG, &Controller.R_ANALOG,
    };
    typedef std::set<GUID, GUIDComparer> GUID_LIST;
    GUID_LIST DeviceGuids;
    GUID EmptyGuid = { 0 };

    for (size_t i = 0, n = sizeof(Buttons) / sizeof(Buttons[0]); i < n; i++)
    {
        if (DeviceGuids.find(Buttons[i]->DeviceGuid) != DeviceGuids.end())
        {
            continue;
        }
        if (memcmp(&Buttons[i]->DeviceGuid, &EmptyGuid, sizeof(EmptyGuid)) == 0)
        {
            continue;
        }
        DeviceGuids.insert(Buttons[i]->DeviceGuid);
    }

    std::wstring DeviceList;
    CGuard Guard(m_DeviceCS);
    bool UnknownDevice = false;
    for (GUID_LIST::iterator itr = DeviceGuids.begin(); itr != DeviceGuids.end(); itr++)
    {
        DEVICE_MAP::iterator DeviceItr = m_Devices.find(*itr);
        if (DeviceItr == m_Devices.end())
        {
            UnknownDevice = true;
            continue;
        }
        if (!DeviceList.empty())
        {
            DeviceList += L", ";
        }
        DeviceList += stdstr(DeviceItr->second.ProductName).ToUTF16();
    }
    if (UnknownDevice)
    {
        if (!DeviceList.empty())
        {
            DeviceList += L", ";
        }
        DeviceList += L"Unknown Device";
    }
    return DeviceList;
}

bool CSdlInput::IsButtonPressed(BUTTON & Button)
{
    if (Button.Device == nullptr)
    {
        return false;
    }
    DEVICE_ENTRY & Device = *(DEVICE_ENTRY *)Button.Device;
    switch (Button.BtnType)
    {
    case BTNTYPE_KEYBUTTON:
        return Button.Offset < sizeof(Device.State.Keyboard) && (Device.State.Keyboard[Button.Offset] & 0x80) != 0;
    case BTNTYPE_JOYBUTTON:
        return Button.Offset < sizeof(Device.State.Joy.rgbButtons) && (Device.State.Joy.rgbButtons[Button.Offset] & 0x80) != 0;
    case BTNTYPE_MOUSEBUTTON:
        return Button.Offset < sizeof(Device.State.Mouse.rgbButtons) && (Device.State.Mouse.rgbButtons[Button.Offset] & 0x80) != 0;
    case BTNTYPE_JOYPOV:
        return JoyPadPovPressed((AI_POV)Button.AxisID, (int32_t)((uint32_t *)&Device.State.Joy)[Button.Offset]);
    case BTNTYPE_JOYSLIDER:
    case BTNTYPE_JOYAXE:
        return Button.AxisID ? ((uint32_t*)&Device.State.Joy)[Button.Offset] > (uint32_t)AXIS_BOTTOM_VALUE
                             : ((uint32_t *)&Device.State.Joy)[Button.Offset] < (uint32_t)AXIS_TOP_VALUE;
    case BTNTYPE_MOUSEAXE:
        return Button.AxisID ? ((uint32_t*)&Device.State.Mouse)[Button.Offset] > (uint32_t)AXIS_BOTTOM_VALUE
                             : ((uint32_t*)&Device.State.Mouse)[Button.Offset] < (uint32_t)AXIS_TOP_VALUE;
    }
    return false;
}

void CSdlInput::GetAxis(N64CONTROLLER & Controller, BUTTONS * Keys)
{
    enum { N64DIVIDER = 258 };
    Keys->X_AXIS = 0;
    Keys->Y_AXIS = 0;

    bool b_Value;
    long l_Value = 0;
    long lAxisValueX = 0;
    long lAxisValueY = 0;

    // (100 % would divide by zero below: the whole range cannot be a dead zone)
    uint8_t bPadDeadZone = Controller.DeadZone > 99 ? 99 : Controller.DeadZone;
    long lDeadZoneValue = bPadDeadZone * RANGE_RELATIVE / 100;
    float fDeadZoneRelation = (float)RANGE_RELATIVE / (float)(RANGE_RELATIVE - lDeadZoneValue);

    struct AxisBind
    {
        BUTTON & Button;
        bool Negative;
    }
    Buttons[] =
    {
        { Controller.R_ANALOG, false },
        { Controller.L_ANALOG, true },
        { Controller.D_ANALOG, true },
        { Controller.U_ANALOG, false },
    };

    for (size_t i = 0, n = sizeof(Buttons) / sizeof(Buttons[0]); i < n; i++)
    {
        bool fNegInput = Buttons[i].Negative;
        BUTTON & Btn = Buttons[i].Button;
        if (Btn.Device == nullptr)
        {
            continue;
        }
        DEVICE_ENTRY & Dev = *(DEVICE_ENTRY *)Btn.Device;
        LPLONG plRawState = (LPLONG)&Dev.State.Joy;
        LPLONG plRawStateMouse = (LPLONG)&Dev.State.Mouse;

        switch (Btn.BtnType)
        {
        case BTNTYPE_JOYSLIDER:
        case BTNTYPE_JOYAXE:
            l_Value = (plRawState[Btn.Offset] - MAX_AXIS_VALUE) * -1;
            if (Btn.AxisID == AI_AXE_NEGATIVE)
            {
                fNegInput = !fNegInput;
                b_Value = (l_Value < 0);
            }
            else
            {
                b_Value = (l_Value > 0);
            }
            break;
        case BTNTYPE_MOUSEAXE:
            l_Value = (plRawStateMouse[Btn.Offset]) * -1;
            l_Value *= Controller.Sensitivity * MOUSESCALEVALUE;
            if (Btn.AxisID == AI_AXE_NEGATIVE)
            {
                fNegInput = !fNegInput;
                b_Value = (l_Value < 0);
            }
            else
            {
                b_Value = (l_Value > 0);
            }
            break;
        case BTNTYPE_KEYBUTTON:
            b_Value = (Dev.State.Keyboard[Btn.Offset] & 0x80) != 0;
            if (b_Value)
            {
                l_Value = MAX_AXIS_VALUE;
            }
            break;
        case BTNTYPE_JOYBUTTON:
            b_Value = Btn.Offset < sizeof(Dev.State.Joy.rgbButtons) && (Dev.State.Joy.rgbButtons[Btn.Offset] & 0x80) != 0;
            if (b_Value)
            {
                l_Value = MAX_AXIS_VALUE;
            }
            break;
        case BTNTYPE_MOUSEBUTTON:
            b_Value = Btn.Offset < sizeof(Dev.State.Mouse.rgbButtons) && (Dev.State.Mouse.rgbButtons[Btn.Offset] & 0x80) != 0;
            if (b_Value)
            {
                l_Value = MAX_AXIS_VALUE;
            }
            break;
        case BTNTYPE_JOYPOV:
            b_Value = JoyPadPovPressed((AI_POV)Btn.AxisID, ((uint32_t *)&Dev.State.Joy)[Btn.Offset]);
            if (b_Value)
            {
                l_Value = MAX_AXIS_VALUE;
            }
            break;
        default:
            b_Value = false;
        }

        if (b_Value)
        {
            if (fNegInput)
            {
                l_Value = -l_Value;
            }
            if (i < 2)
            {
                lAxisValueX += l_Value;
            }
            else
            {
                lAxisValueY += l_Value;
            }
        }
    }

    long lAbsoluteX = (lAxisValueX > 0) ? lAxisValueX : -lAxisValueX;
    long lAbsoluteY = (lAxisValueY > 0) ? lAxisValueY : -lAxisValueY;

    if (lAbsoluteX * lAbsoluteX + lAbsoluteY * lAbsoluteY > lDeadZoneValue * lDeadZoneValue)
    {
        double dMagnitudeDiagonal = sqrt((double)lAbsoluteX * lAbsoluteX + (double)lAbsoluteY * lAbsoluteY);
        double dRel = ((dMagnitudeDiagonal - lDeadZoneValue) / dMagnitudeDiagonal * fDeadZoneRelation);
        lAxisValueX = (long)(lAxisValueX * dRel);
        lAxisValueY = (long)(lAxisValueY * dRel);
    }
    else
    {
        lAxisValueX = lAxisValueY = 0;
    }

    if (Controller.RealN64Range && (lAxisValueX || lAxisValueY))
    {
        long lRangeX = lAbsoluteX > lAbsoluteY ? MAX_AXIS_VALUE : MAX_AXIS_VALUE * lAbsoluteX / (lAbsoluteY ? lAbsoluteY : 1);
        long lRangeY = lAbsoluteX > lAbsoluteY ? MAX_AXIS_VALUE * lAbsoluteY / (lAbsoluteX ? lAbsoluteX : 1) : MAX_AXIS_VALUE;

        double dRangeDiagonal = sqrt((double)(lRangeX * lRangeX + lRangeY * lRangeY));
        double dRel = MAX_AXIS_VALUE / dRangeDiagonal;
        lAxisValueX = (long)(lAxisValueX * dRel);
        lAxisValueY = (long)(lAxisValueY * dRel);
    }
    if (lAxisValueX > MAX_AXIS_VALUE)
    {
        lAxisValueX = MAX_AXIS_VALUE;
    }
    if (lAxisValueX < MIN_AXIS_VALUE)
    {
        lAxisValueX = MIN_AXIS_VALUE;
    }
    if (lAxisValueY > MAX_AXIS_VALUE)
    {
        lAxisValueY = MAX_AXIS_VALUE;
    }
    if (lAxisValueY < MIN_AXIS_VALUE)
    {
        lAxisValueY = MIN_AXIS_VALUE;
    }
    Keys->X_AXIS = (int8_t)(lAxisValueX / N64DIVIDER);
    Keys->Y_AXIS = (int8_t)(lAxisValueY / N64DIVIDER);
}

// ---------------------------------------------------------------------------------------------------------------------
// Automatic configuration of gamepads
//
// A binding names one device by its GUID (the model of the pad): a pad that was never set up in the dialog drove
// nothing, and neither did another model plugged in later. Here every N64 controller whose bindings name no pad that is
// connected gets the next connected pad that no binding names, in the order SDL lists them, and the pad is read with the
// layout of an N64 pad on a modern one. The keyboard (and whatever the bindings give) keeps working at the same time; a
// pad bound in the dialog is the dialog's alone.
//
// Pads SDL knows (Xbox, PlayStation, Switch and most others, see the constructor for the rest) are read by their
// position on an Xbox-style pad; a pad it does not know by the numbers that cheap USB pads use.
// ---------------------------------------------------------------------------------------------------------------------

namespace
{
BUTTON * const * ControllerButtons(N64CONTROLLER & C, size_t & Count)
{
    static thread_local BUTTON * List[18];
    BUTTON * Buttons[] = {&C.U_DPAD, &C.D_DPAD, &C.L_DPAD, &C.R_DPAD, &C.A_BUTTON, &C.B_BUTTON, &C.U_CBUTTON, &C.D_CBUTTON, &C.L_CBUTTON,
                          &C.R_CBUTTON, &C.START_BUTTON, &C.Z_TRIG, &C.R_TRIG, &C.L_TRIG, &C.U_ANALOG, &C.D_ANALOG, &C.L_ANALOG, &C.R_ANALOG};
    Count = sizeof(Buttons) / sizeof(Buttons[0]);
    for (size_t i = 0; i < Count; i++)
    {
        List[i] = Buttons[i];
    }
    return List;
}

bool IsJoystickBinding(enum BtnType Type)
{
    return Type == BTNTYPE_JOYBUTTON || Type == BTNTYPE_JOYAXE || Type == BTNTYPE_JOYPOV || Type == BTNTYPE_JOYSLIDER;
}

// an axis of SDL (-32768..32767) as -1..1
float Unit(Sint16 Value)
{
    return Value < 0 ? Value / 32768.0f : Value / 32767.0f;
}
} // namespace

void CSdlInput::ApplyAutoPad(uint32_t Port, N64CONTROLLER * Controllers, const bool * Present, uint32_t Count, BUTTONS * Keys)
{
    if (Port >= Count || Port >= sizeof(m_AutoPadName) / sizeof(m_AutoPadName[0]) || !Present[Port])
    {
        return;
    }
    CGuard Guard(m_DeviceCS);

    // the pads the bindings name (connected ones: a bound pad that is not there leaves its controller to the automatic one)
    std::set<const DEVICE_ENTRY *> Claimed;
    bool Bound[4] = {false, false, false, false};
    for (uint32_t c = 0; c < Count && c < 4; c++)
    {
        size_t n = 0;
        BUTTON * const * Buttons = ControllerButtons(Controllers[c], n);
        for (size_t b = 0; b < n; b++)
        {
            const DEVICE_ENTRY * Device = static_cast<const DEVICE_ENTRY *>(Buttons[b]->Device);
            if (Device != nullptr && IsJoystickBinding(Buttons[b]->BtnType) && (Device->dwDevType & 0xFF) == kDevTypeJoystick)
            {
                Claimed.insert(Device);
                Bound[c] = true;
            }
        }
    }
    if (Bound[Port])
    {
        m_AutoPadName[Port].clear();
        return;
    }
    // the place of this controller among those that take an automatic pad
    size_t Slot = 0;
    for (uint32_t c = 0; c < Port; c++)
    {
        if (Present[c] && !Bound[c])
        {
            Slot++;
        }
    }
    std::vector<const DEVICE_ENTRY *> Free;
    for (DEVICE_MAP::const_iterator itr = m_Devices.begin(); itr != m_Devices.end(); ++itr)
    {
        const DEVICE_ENTRY & Device = itr->second;
        if ((Device.dwDevType & 0xFF) == kDevTypeJoystick && Device.joystick != nullptr && Claimed.count(&Device) == 0)
        {
            Free.push_back(&Device);
        }
    }
    std::sort(Free.begin(), Free.end(), [](const DEVICE_ENTRY * A, const DEVICE_ENTRY * B) { return A->sdlJoystickIndex < B->sdlJoystickIndex; });
    if (Slot >= Free.size())
    {
        m_AutoPadName[Port].clear();
        return;
    }
    const DEVICE_ENTRY & Pad = *Free[Slot];
    if (m_AutoPadName[Port] != Pad.InstanceName)
    {
        m_AutoPadName[Port] = Pad.InstanceName;
        fprintf(stderr, "[Vortex64-input] controller %u: %s (automatic, %s)\n", Port + 1, Pad.InstanceName.c_str(),
                Pad.gamecontroller != nullptr ? "known layout" : "generic layout");
    }
    ReadAutoPad(Pad, Controllers[Port], Keys);
}

void CSdlInput::ReadAutoPad(const DEVICE_ENTRY & Pad, const N64CONTROLLER & Controller, BUTTONS * Keys)
{
    bool A = false, B = false, Z = false, L = false, R = false, Start = false;
    bool DUp = false, DDown = false, DLeft = false, DRight = false;
    float X = 0, Y = 0, CX = 0, CY = 0; // sticks, -1..1, up negative (as SDL)

    if (Pad.gamecontroller != nullptr)
    {
        SDL_GameController * Gc = Pad.gamecontroller;
        auto Button = [Gc](SDL_GameControllerButton Which) { return SDL_GameControllerGetButton(Gc, Which) != 0; };
        auto Axis = [Gc](SDL_GameControllerAxis Which) { return Unit(SDL_GameControllerGetAxis(Gc, Which)); };
        // the big buttons: A at the bottom, B at the left (and at the right: the second big button of most pads)
        A = Button(SDL_CONTROLLER_BUTTON_A);
        B = Button(SDL_CONTROLLER_BUTTON_X) || Button(SDL_CONTROLLER_BUTTON_B);
        // Z is the trigger under the N64 pad: the left trigger; L and R the shoulders (and R also the right trigger)
        Z = Axis(SDL_CONTROLLER_AXIS_TRIGGERLEFT) > 0.3f;
        L = Button(SDL_CONTROLLER_BUTTON_LEFTSHOULDER);
        R = Button(SDL_CONTROLLER_BUTTON_RIGHTSHOULDER) || Axis(SDL_CONTROLLER_AXIS_TRIGGERRIGHT) > 0.3f;
        Start = Button(SDL_CONTROLLER_BUTTON_START);
        DUp = Button(SDL_CONTROLLER_BUTTON_DPAD_UP);
        DDown = Button(SDL_CONTROLLER_BUTTON_DPAD_DOWN);
        DLeft = Button(SDL_CONTROLLER_BUTTON_DPAD_LEFT);
        DRight = Button(SDL_CONTROLLER_BUTTON_DPAD_RIGHT);
        X = Axis(SDL_CONTROLLER_AXIS_LEFTX);
        Y = Axis(SDL_CONTROLLER_AXIS_LEFTY);
        CX = Axis(SDL_CONTROLLER_AXIS_RIGHTX);
        CY = Axis(SDL_CONTROLLER_AXIS_RIGHTY);
        // Y (the top button) is C Up as well: games that use one C button often (the camera, the ocarina) have it at hand
        if (Button(SDL_CONTROLLER_BUTTON_Y))
        {
            CY = -1;
        }
    }
    else
    {
        // a pad SDL does not know: what most cheap USB pads are (buttons 1-4 the face ones from the top, clockwise; 5-8
        // L1 R1 L2 R2; 9-10 Select Start; the left stick on axes 0-1, the right one on 2-3, the cross on the hat)
        SDL_Joystick * Joy = Pad.joystick;
        const int Buttons = SDL_JoystickNumButtons(Joy);
        auto Button = [Joy, Buttons](int Which) { return Which >= 0 && Which < Buttons && SDL_JoystickGetButton(Joy, Which) != 0; };
        const int Axes = SDL_JoystickNumAxes(Joy);
        // an axis that rests at one end is a trigger, not half of a stick
        auto StickAxis = [Joy, Axes](int Which) -> float {
            if (Which >= Axes)
            {
                return 0;
            }
            Sint16 Rest = 0;
            if (SDL_JoystickGetAxisInitialState(Joy, Which, &Rest) && (Rest > 16000 || Rest < -16000))
            {
                return 0;
            }
            return Unit(SDL_JoystickGetAxis(Joy, Which));
        };
        if (Buttons >= 10)
        {
            A = Button(2);
            B = Button(3) || Button(1);
            L = Button(4);
            R = Button(5) || Button(7);
            Z = Button(6);
            Start = Button(9);
        }
        else
        {
            // few buttons (a retro pad): the first two, the last one is Start
            A = Button(0);
            B = Button(1);
            Z = Button(2);
            R = Button(3);
            L = Buttons > 5 && Button(4);
            Start = Buttons > 4 && Button(Buttons - 1);
        }
        X = StickAxis(0);
        Y = StickAxis(1);
        CX = StickAxis(2);
        CY = StickAxis(3);
        if (SDL_JoystickNumHats(Joy) > 0)
        {
            const Uint8 Hat = SDL_JoystickGetHat(Joy, 0);
            DUp = (Hat & SDL_HAT_UP) != 0;
            DDown = (Hat & SDL_HAT_DOWN) != 0;
            DLeft = (Hat & SDL_HAT_LEFT) != 0;
            DRight = (Hat & SDL_HAT_RIGHT) != 0;
        }
    }

    Keys->A_BUTTON |= A;
    Keys->B_BUTTON |= B;
    Keys->Z_TRIG |= Z;
    Keys->L_TRIG |= L;
    Keys->R_TRIG |= R;
    Keys->START_BUTTON |= Start;
    Keys->U_DPAD |= DUp;
    Keys->D_DPAD |= DDown;
    Keys->L_DPAD |= DLeft;
    Keys->R_DPAD |= DRight;
    // the right stick as the four C buttons (half way)
    Keys->U_CBUTTON |= CY < -0.5f;
    Keys->D_CBUTTON |= CY > 0.5f;
    Keys->L_CBUTTON |= CX < -0.5f;
    Keys->R_CBUTTON |= CX > 0.5f;

    // the left stick: the dead zone of the controller (round, as GetAxis), then the whole range of the N64 stick; it
    // replaces what the bindings gave only when it is pushed further
    const float DeadZone = (Controller.DeadZone > 99 ? 99 : Controller.DeadZone) / 100.0f;
    const float Magnitude = std::sqrt(X * X + Y * Y);
    if (Magnitude > DeadZone && Magnitude > 0)
    {
        const float Scale = (std::min(Magnitude, 1.0f) - DeadZone) / (1.0f - DeadZone) / Magnitude;
        const int PadX = (int)std::lround(X * Scale * 127.0f);
        const int PadY = (int)std::lround(-Y * Scale * 127.0f); // (N64: up is positive)
        if (std::abs(PadX) > std::abs((int)Keys->X_AXIS))
        {
            Keys->X_AXIS = (int8_t)std::max(-127, std::min(127, PadX));
        }
        if (std::abs(PadY) > std::abs((int)Keys->Y_AXIS))
        {
            Keys->Y_AXIS = (int8_t)std::max(-127, std::min(127, PadY));
        }
    }
}

void CSdlInput::PollHotPlug(void)
{
    CGuard Guard(m_DeviceCS);
    SDL_PumpEvents();
    if (m_HotPlugEvent.exchange(false))
    {
        m_HotPlugPending = true;
    }
}

bool CSdlInput::TakeHotPlug(void)
{
    CGuard Guard(m_DeviceCS);
    const bool Pending = m_HotPlugPending;
    m_HotPlugPending = false;
    return Pending;
}

void CSdlInput::DevicesChanged(void)
{
    CGuard Guard(m_DeviceCS); // (the polls and the scans read the list under this lock)
    RefreshDeviceList();
}

CSdlInput::ScanResult CSdlInput::ScanKeyboard(const GUID & DeviceGuid, uint8_t * KeyboardState, BUTTON & pButton)
{
    (void)DeviceGuid;
    int numkeys = 0;
    const Uint8 * cKeys = SDL_GetKeyboardState(&numkeys);
    uint8_t tmp[512];
    std::memset(tmp, 0, sizeof(tmp));
    const int lim = (numkeys < (int)sizeof(tmp)) ? numkeys : (int)sizeof(tmp);
    for (int i = 0; i < lim; ++i)
    {
        tmp[i] = cKeys[i] ? 0xFF : 0;
    }
    Win32MergeKeyboardOrInto(tmp, sizeof(tmp));

    for (size_t i = 0, n = sizeof(tmp) / sizeof(tmp[0]); i < n; i++)
    {
        if (KeyboardState[i] == tmp[i])
        {
            continue;
        }
        KeyboardState[i] = tmp[i];
        if ((tmp[i] & 0x80) == 0)
        {
            continue;
        }
        if (i == (size_t)SDL_SCANCODE_ESCAPE) // was DIK_ESCAPE
        {
            return SCAN_ESCAPE;
        }
        pButton.Offset = (uint16_t)i;
        pButton.AxisID = 0;
        pButton.BtnType = BTNTYPE_KEYBUTTON;
        pButton.DeviceGuid = m_GuidKeyboard;
        pButton.Device = nullptr;
        return SCAN_SUCCEED;
    }
    return SCAN_FAILED;
}

CSdlInput::ScanResult CSdlInput::ScanGamePad(const GUID & DeviceGuid, DIJOYSTATE_COMPAT & BaseState, BUTTON & pButton)
{
    DIJOYSTATE_COMPAT JoyState = {};
    DEVICE_MAP::iterator itr = m_Devices.find(DeviceGuid);
    if (itr == m_Devices.end())
    {
        return SCAN_FAILED;
    }
    FillJoyState(itr->second, JoyState);

    uint32_t JoyPad[][2] =
    {
        { (uint32_t)(offsetof(DIJOYSTATE_COMPAT, lX) / sizeof(uint32_t)), BTNTYPE_JOYAXE },
        { (uint32_t)(offsetof(DIJOYSTATE_COMPAT, lY) / sizeof(uint32_t)), BTNTYPE_JOYAXE },
        { (uint32_t)(offsetof(DIJOYSTATE_COMPAT, lZ) / sizeof(uint32_t)), BTNTYPE_JOYAXE },
        { (uint32_t)(offsetof(DIJOYSTATE_COMPAT, lRx) / sizeof(uint32_t)), BTNTYPE_JOYAXE },
        { (uint32_t)(offsetof(DIJOYSTATE_COMPAT, lRy) / sizeof(uint32_t)), BTNTYPE_JOYAXE },
        { (uint32_t)(offsetof(DIJOYSTATE_COMPAT, lRz) / sizeof(uint32_t)), BTNTYPE_JOYAXE },
        { (uint32_t)(offsetof(DIJOYSTATE_COMPAT, rglSlider[0]) / sizeof(uint32_t)), BTNTYPE_JOYSLIDER },
        { (uint32_t)(offsetof(DIJOYSTATE_COMPAT, rglSlider[1]) / sizeof(uint32_t)), BTNTYPE_JOYSLIDER },
        { (uint32_t)(offsetof(DIJOYSTATE_COMPAT, rgdwPOV) / sizeof(uint32_t)), BTNTYPE_JOYPOV },
        { (uint32_t)(offsetof(DIJOYSTATE_COMPAT, rgdwPOV) / sizeof(uint32_t)) + 1, BTNTYPE_JOYPOV },
        { (uint32_t)(offsetof(DIJOYSTATE_COMPAT, rgdwPOV) / sizeof(uint32_t)) + 2, BTNTYPE_JOYPOV },
        { (uint32_t)(offsetof(DIJOYSTATE_COMPAT, rgdwPOV) / sizeof(uint32_t)) + 3, BTNTYPE_JOYPOV }
    };

    uint8_t bAxeDirection = 0;
    int32_t foundJoyPad = -1;

    for (int32_t i = 0, n = (int32_t)(sizeof(JoyPad) / sizeof(JoyPad[0])); i < n; i++)
    {
        uint32_t lValue = ((uint32_t*)&JoyState)[JoyPad[i][0]];
        uint32_t BaseValue = ((uint32_t*)&BaseState)[JoyPad[i][0]];

        if ((JoyPad[i][1] == BTNTYPE_JOYAXE) || (JoyPad[i][1] == BTNTYPE_JOYSLIDER))
        {
            if ((lValue < (uint32_t)AXIS_TOP_VALUE && BaseValue < (uint32_t)AXIS_TOP_VALUE) ||
                (lValue > (uint32_t)AXIS_BOTTOM_VALUE && BaseValue > (uint32_t)AXIS_BOTTOM_VALUE))
            {
                continue;
            }
            ((uint32_t*)&(BaseState))[JoyPad[i][0]] = lValue;
            if (lValue < (uint32_t)AXIS_TOP_VALUE)
            {
                bAxeDirection = AI_AXE_POSITIVE;
                foundJoyPad = i;
                break;
            }
            else if (lValue > (uint32_t)AXIS_BOTTOM_VALUE)
            {
                bAxeDirection = AI_AXE_NEGATIVE;
                foundJoyPad = i;
                break;
            }
        }
        else
        {
            if (lValue == BaseValue)
            {
                continue;
            }
            ((uint32_t*)&(BaseState))[JoyPad[i][0]] = lValue;
        }
        if (JoyPad[i][1] == BTNTYPE_JOYPOV)
        {
            AI_POV pov[] = { AI_POV_UP, AI_POV_DOWN, AI_POV_LEFT, AI_POV_RIGHT };
            for (size_t p = 0; p < (sizeof(pov) / sizeof(pov[0])); p++)
            {
                if (JoyPadPovPressed(pov[p], (int32_t)lValue) && !JoyPadPovPressed(pov[p], (int32_t)BaseValue))
                {
                    bAxeDirection = (uint8_t)pov[p];
                    foundJoyPad = i;
                    break;
                }
            }
            if (foundJoyPad >= 0)
            {
                break;
            }
        }
    }

    if (foundJoyPad >= 0)
    {
        pButton.Offset = (uint16_t)JoyPad[foundJoyPad][0];
        pButton.AxisID = bAxeDirection;
        pButton.BtnType = (BtnType)JoyPad[foundJoyPad][1];
        pButton.DeviceGuid = DeviceGuid;
        pButton.Device = nullptr;
        return SCAN_SUCCEED;
    }

    for (uint16_t i = 0, n = (uint16_t)(sizeof(JoyState.rgbButtons) / sizeof(JoyState.rgbButtons[0])); i < n; i++)
    {
        if (BaseState.rgbButtons[i] == JoyState.rgbButtons[i])
        {
            continue;
        }
        BaseState.rgbButtons[i] = JoyState.rgbButtons[i];

        if ((JoyState.rgbButtons[i] & 0x80) == 0)
        {
            continue;
        }
        pButton.Offset = i;
        pButton.AxisID = 0;
        pButton.BtnType = BTNTYPE_JOYBUTTON;
        pButton.DeviceGuid = DeviceGuid;
        pButton.Device = nullptr;
        return SCAN_SUCCEED;
    }
    return SCAN_FAILED;
}

CSdlInput::ScanResult CSdlInput::ScanMouse(const GUID& DeviceGuid, DIMOUSESTATE2_COMPAT& BaseState, BUTTON& pButton)
{
    (void)DeviceGuid;
    DIMOUSESTATE2_COMPAT MouseState = {};
    int x = 0, y = 0;
    SDL_GetRelativeMouseState(&x, &y);
    MouseState.lX = (LONG)(x * 10);
    MouseState.lY = (LONG)(y * 10);
    MouseState.lZ = 0;
    const Uint32 btn = SDL_GetMouseState(nullptr, nullptr);
    for (int b = 0; b < 32; ++b)
    {
        MouseState.rgbButtons[b] = (btn & (1u << b)) ? 0x80 : 0;
    }

    uint32_t Mouse[][2] =
    {
        { (uint32_t)(offsetof(DIMOUSESTATE2_COMPAT, lX) / sizeof(uint32_t)), BTNTYPE_MOUSEAXE },
        { (uint32_t)(offsetof(DIMOUSESTATE2_COMPAT, lY) / sizeof(uint32_t)), BTNTYPE_MOUSEAXE },
        { (uint32_t)(offsetof(DIMOUSESTATE2_COMPAT, lZ) / sizeof(uint32_t)), BTNTYPE_MOUSEAXE }
    };

    uint8_t bAxeDirection = 0;
    int32_t foundJoyPad = -1;

    for (int32_t i = 0, n = (int32_t)(sizeof(Mouse) / sizeof(Mouse[0])); i < n; i++)
    {
        uint32_t lValue = ((uint32_t*)&MouseState)[Mouse[i][0]];
        uint32_t BaseValue = ((uint32_t*)&BaseState)[Mouse[i][0]];

        if (Mouse[i][1] == BTNTYPE_MOUSEAXE)
        {
            if ((lValue < (uint32_t)AXIS_TOP_VALUE && BaseValue < (uint32_t)AXIS_TOP_VALUE) ||
                (lValue > (uint32_t)AXIS_BOTTOM_VALUE && BaseValue > (uint32_t)AXIS_BOTTOM_VALUE))
            {
                continue;
            }
            ((uint32_t*)&(BaseState))[Mouse[i][0]] = lValue;
            if (lValue < (uint32_t)AXIS_TOP_VALUE)
            {
                bAxeDirection = AI_AXE_POSITIVE;
                foundJoyPad = i;
                break;
            }
            else if (lValue > (uint32_t)AXIS_BOTTOM_VALUE)
            {
                bAxeDirection = AI_AXE_NEGATIVE;
                foundJoyPad = i;
                break;
            }
        }
        else
        {
            if (lValue == BaseValue)
            {
                continue;
            }
            ((uint32_t*)&(BaseState))[Mouse[i][0]] = lValue;
        }
    }

    if (foundJoyPad >= 0)
    {
        pButton.Offset = (uint16_t)Mouse[foundJoyPad][0];
        pButton.AxisID = bAxeDirection;
        pButton.BtnType = (BtnType)Mouse[foundJoyPad][1];
        pButton.DeviceGuid = m_GuidMouse;
        pButton.Device = nullptr;
        return SCAN_SUCCEED;
    }

    for (uint8_t i = 0, n = (uint8_t)(sizeof(MouseState.rgbButtons) / sizeof(MouseState.rgbButtons[0])); i < n; i++)
    {
        if (BaseState.rgbButtons[i] == MouseState.rgbButtons[i])
        {
            continue;
        }
        BaseState.rgbButtons[i] = MouseState.rgbButtons[i];

        if ((MouseState.rgbButtons[i] & 0x80) == 0)
        {
            continue;
        }
        pButton.Offset = i;
        pButton.AxisID = 0;
        pButton.BtnType = BTNTYPE_MOUSEBUTTON;
        pButton.DeviceGuid = m_GuidMouse;
        pButton.Device = nullptr;
        return SCAN_SUCCEED;
    }
    return SCAN_FAILED;
}

bool CSdlInput::JoyPadPovPressed(AI_POV Pov, int32_t Angle)
{
    enum { POV_ANGLE_THRESH = 5675 };
    if (LOWORD(Angle) == 0xFFFF)
    {
        return false;
    }
    switch (Pov)
    {
    case AI_POV_UP:
        return ((Angle >= 36000 - POV_ANGLE_THRESH) || (Angle <= 0 + POV_ANGLE_THRESH));
    case AI_POV_RIGHT:
        return ((Angle >= 9000 - POV_ANGLE_THRESH) && (Angle <= 9000 + POV_ANGLE_THRESH));
    case AI_POV_DOWN:
        return ((Angle >= 18000 - POV_ANGLE_THRESH) && (Angle <= 18000 + POV_ANGLE_THRESH));
    case AI_POV_LEFT:
        return ((Angle >= 27000 - POV_ANGLE_THRESH) && (Angle <= 27000 + POV_ANGLE_THRESH));
    }
    return false;
}

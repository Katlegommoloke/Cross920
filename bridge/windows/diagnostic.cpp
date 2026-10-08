#define DIRECTINPUT_VERSION 0x0800
#include <dinput.h>
#include <windows.h>
#include <cstdio>
#include <type_traits>
#include <cstring>
#include <cstdlib>

namespace {
unsigned g920_w = 0;
unsigned g920_a = 0;
unsigned failures = 0;
unsigned watch_seconds = 0;

template<class Device>
void verify_device(Device* device) {
    DIDEVCAPS caps{}; caps.dwSize = sizeof(caps);
    if (FAILED(device->GetCapabilities(&caps)) || !(caps.dwFlags & DIDC_ATTACHED) ||
        !(caps.dwFlags & DIDC_FORCEFEEDBACK) || caps.dwAxes != 4 || caps.dwButtons != 32 || caps.dwPOVs != 1) {
        ++failures; wprintf(L"  FAIL: attached wheel capabilities\n");
    }
    DIPROPDWORD vidpid{};
    vidpid.diph.dwSize = sizeof(vidpid); vidpid.diph.dwHeaderSize = sizeof(vidpid.diph);
    vidpid.diph.dwHow = DIPH_DEVICE;
    if (FAILED(device->GetProperty(DIPROP_VIDPID, &vidpid.diph)) || vidpid.dwData != 0xc262046d) {
        ++failures; wprintf(L"  FAIL: G920 VID/PID property\n");
    }
    if (FAILED(device->SetDataFormat(&c_dfDIJoystick2))) { ++failures; return; }
    using ObjectInfo = std::conditional_t<std::is_same_v<Device, IDirectInputDevice8W>,
                                         DIDEVICEOBJECTINSTANCEW, DIDEVICEOBJECTINSTANCEA>;
    ObjectInfo object{}; object.dwSize = sizeof(object);
    if (FAILED(device->GetObjectInfo(&object, DIJOFS_RZ, DIPH_BYOFFSET)) ||
        std::memcmp(&object.guidType, &GUID_RzAxis, sizeof(GUID)) != 0 ||
        DIDFT_GETINSTANCE(object.dwType) != 2) {
        ++failures; wprintf(L"  FAIL: brake object identity\n");
    }
    object.dwSize = sizeof(object);
    if (FAILED(device->GetObjectInfo(&object, DIDFT_ABSAXIS | DIDFT_MAKEINSTANCE(0), DIPH_BYID)) ||
        std::memcmp(&object.guidType, &GUID_XAxis, sizeof(GUID)) != 0 || !(object.dwFlags & DIDOI_FFACTUATOR)) {
        ++failures; wprintf(L"  FAIL: steering actuator identity\n");
    }
    DIPROPRANGE range{};
    range.diph.dwSize = sizeof(range); range.diph.dwHeaderSize = sizeof(range.diph);
    range.diph.dwHow = DIPH_DEVICE; range.lMin = -10000; range.lMax = 10000;
    if (FAILED(device->SetProperty(DIPROP_RANGE, &range.diph))) { ++failures; return; }
    range.diph.dwHow = DIPH_BYOFFSET; range.diph.dwObj = DIJOFS_X;
    range.lMin = 0; range.lMax = 0;
    if (FAILED(device->GetProperty(DIPROP_RANGE, &range.diph)) || range.lMin != -10000 || range.lMax != 10000) {
        ++failures; wprintf(L"  FAIL: signed axis range round trip\n");
    }
    if (FAILED(device->Acquire())) { ++failures; return; }
    DIJOYSTATE2 state{};
    const HRESULT input = device->GetDeviceState(sizeof(state), &state);
    if (FAILED(input) || state.lX < -10000 || state.lX > 10000 || state.lZ < -10000 || state.lZ > 10000 ||
        state.lRz < -10000 || state.lRz > 10000 || state.rglSlider[0] < -10000 || state.rglSlider[0] > 10000) {
        ++failures; wprintf(L"  FAIL: live signed input (0x%08lx)\n", static_cast<unsigned long>(input));
    }
    device->Unacquire();
    range.diph.dwHow = DIPH_DEVICE; range.diph.dwObj = 0; range.lMin = 0; range.lMax = 65535;
    device->SetProperty(DIPROP_RANGE, &range.diph);
}

BOOL CALLBACK verify_ansi(LPCDIDEVICEINSTANCEA instance, LPVOID context) {
    if (instance->guidProduct.Data1 != 0xc262046d) return DIENUM_CONTINUE;
    ++g920_a;
    auto* input = static_cast<IDirectInput8A*>(context);
    IDirectInputDevice8A* device = nullptr;
    if (FAILED(input->CreateDevice(instance->guidInstance, &device, nullptr)) || !device) {
        ++failures; return DIENUM_CONTINUE;
    }
    verify_device(device);
    device->Release();
    return DIENUM_CONTINUE;
}
BOOL CALLBACK list_object(LPCDIDEVICEOBJECTINSTANCEW object, LPVOID) {
    wprintf(L"    %-24ls offset=%lu type=0x%08lx flags=0x%08lx\n", object->tszName,
                 static_cast<unsigned long>(object->dwOfs), static_cast<unsigned long>(object->dwType),
                 static_cast<unsigned long>(object->dwFlags));
    return DIENUM_CONTINUE;
}

BOOL CALLBACK list_device(LPCDIDEVICEINSTANCEW instance, LPVOID context) {
    auto* direct_input = static_cast<IDirectInput8W*>(context);
    wprintf(L"\nDevice: %ls\nProduct: %ls\nType: 0x%08lx\n", instance->tszInstanceName,
                 instance->tszProductName, static_cast<unsigned long>(instance->dwDevType));
    IDirectInputDevice8W* device = nullptr;
    if (FAILED(direct_input->CreateDevice(instance->guidInstance, &device, nullptr)) || !device) {
        ++failures;
        wprintf(L"  Could not open device.\n");
        return DIENUM_CONTINUE;
    }
    if (instance->guidProduct.Data1 == 0xc262046d) {
        ++g920_w;
        verify_device(device);
    }
    DIDEVCAPS caps{}; caps.dwSize = sizeof(caps);
    if (SUCCEEDED(device->GetCapabilities(&caps))) {
        wprintf(L"  Axes=%lu Buttons=%lu POVs=%lu ForceFeedback=%ls\n",
                     static_cast<unsigned long>(caps.dwAxes), static_cast<unsigned long>(caps.dwButtons),
                     static_cast<unsigned long>(caps.dwPOVs), (caps.dwFlags & DIDC_FORCEFEEDBACK) ? L"yes" : L"no");
    }
    device->EnumObjects(list_object, nullptr, DIDFT_ALL);
    DIJOYSTATE2 state{};
    const HRESULT format_result = device->SetDataFormat(&c_dfDIJoystick2);
    DIPROPDWORD buffer_size{};
    buffer_size.diph.dwSize = sizeof(buffer_size);
    buffer_size.diph.dwHeaderSize = sizeof(buffer_size.diph);
    buffer_size.diph.dwHow = DIPH_DEVICE;
    buffer_size.dwData = 64;
    const HRESULT buffer_result = SUCCEEDED(format_result) ?
        device->SetProperty(DIPROP_BUFFERSIZE, &buffer_size.diph) : format_result;
    const HRESULT acquire_result = SUCCEEDED(buffer_result) ? device->Acquire() : buffer_result;
    const HRESULT state_result = SUCCEEDED(acquire_result) ?
        device->GetDeviceState(sizeof(state), &state) : acquire_result;
    if (SUCCEEDED(state_result)) {
        unsigned long buttons = 0;
        for (unsigned index = 0; index < 32; ++index) {
            if (state.rgbButtons[index] & 0x80) buttons |= (1UL << index);
        }
        wprintf(L"  Live input: steer=%ld gas=%ld brake=%ld clutch=%ld buttons=0x%08lx POV=%ld\n",
                state.lX, state.lZ, state.lRz, state.rglSlider[0], buttons,
                static_cast<long>(state.rgdwPOV[0]));
        LARGE_INTEGER frequency{}, start{}, finish{};
        QueryPerformanceFrequency(&frequency);
        QueryPerformanceCounter(&start);
        for (unsigned sample = 0; sample < 100; ++sample) {
            if (FAILED(device->GetDeviceState(sizeof(state), &state))) {
                ++failures;
                wprintf(L"  FAIL: repeated live input\n");
                break;
            }
        }
        QueryPerformanceCounter(&finish);
        wprintf(L"  Mean game-thread input read: %.6f ms (100 reads)\n",
                static_cast<double>(finish.QuadPart - start.QuadPart) * 10.0 / frequency.QuadPart);
    } else {
        ++failures;
        wprintf(L"  Live input failed: 0x%08lx\n", static_cast<unsigned long>(state_result));
    }
    DIDEVICEOBJECTDATA events[64]{};
    DWORD event_count = 64;
    const HRESULT buffered_result = SUCCEEDED(acquire_result) ?
        device->GetDeviceData(sizeof(DIDEVICEOBJECTDATA), events, &event_count, 0) : acquire_result;
    if (SUCCEEDED(buffered_result)) {
        wprintf(L"  Buffered input: %lu event(s) available\n",
                static_cast<unsigned long>(event_count));
    } else {
        wprintf(L"  Buffered input failed: 0x%08lx\n",
                static_cast<unsigned long>(buffered_result));
    }
    if (SUCCEEDED(state_result) && watch_seconds) {
        wprintf(L"\nPress/release paddles, LSB, RSB and face buttons now. No force effects are started.\n");
        fflush(stdout);
        const ULONGLONG end = GetTickCount64() + watch_seconds * 1000ULL;
        DWORD previous_buttons = 0;
        DWORD previous_pov = 0xFFFFFFFFu;
        while (GetTickCount64() < end) {
            if (FAILED(device->GetDeviceState(sizeof(state), &state))) {
                ++failures; wprintf(L"  FAIL: watched live input\n"); break;
            }
            DWORD buttons = 0;
            for (DWORD index = 0; index < 32; ++index)
                if (state.rgbButtons[index] & 0x80) buttons |= 1UL << index;
            for (DWORD index = 0; index < 32; ++index)
                if ((buttons ^ previous_buttons) & (1UL << index))
                    wprintf(L"  Button %lu %ls (immediate)\n", static_cast<unsigned long>(index + 1),
                            (buttons & (1UL << index)) ? L"pressed" : L"released");
            if (state.rgdwPOV[0] != previous_pov)
                wprintf(L"  D-pad: %ld\n", static_cast<long>(state.rgdwPOV[0]));
            previous_buttons = buttons; previous_pov = state.rgdwPOV[0];
            event_count = 64;
            if (FAILED(device->GetDeviceData(sizeof(DIDEVICEOBJECTDATA), events, &event_count, 0))) {
                ++failures; wprintf(L"  FAIL: watched buffered input\n"); break;
            }
            for (DWORD index = 0; index < event_count; ++index)
                if (events[index].dwOfs >= DIJOFS_BUTTON(0) && events[index].dwOfs <= DIJOFS_BUTTON(31))
                    wprintf(L"  Button %lu %ls (buffered)\n",
                            static_cast<unsigned long>(events[index].dwOfs - DIJOFS_BUTTON(0) + 1),
                            events[index].dwData & 0x80 ? L"pressed" : L"released");
            fflush(stdout);
            Sleep(20);
        }
    }
    device->Unacquire();
    device->Release();
    return DIENUM_CONTINUE;
}
}  // namespace

int wmain(int argc, wchar_t** argv) {
    if (argc != 1) {
        if (argc != 3 || wcscmp(argv[1], L"--watch") != 0) return 2;
        wchar_t* end = nullptr;
        const long seconds = wcstol(argv[2], &end, 10);
        if (!end || *end || seconds < 1 || seconds > 60) return 2;
        watch_seconds = static_cast<unsigned>(seconds);
    }
    const HINSTANCE instance = GetModuleHandleW(nullptr);
    wprintf(L"Cross920 Windows diagnostics\n================================\n");
    IDirectInput8W* direct_input = nullptr;
    const HRESULT result = DirectInput8Create(instance, DIRECTINPUT_VERSION, IID_IDirectInput8W,
                                              reinterpret_cast<void**>(&direct_input), nullptr);
    if (FAILED(result) || !direct_input) {
        wprintf(L"DirectInput8Create failed: 0x%08lx\n", static_cast<unsigned long>(result));
        return 1;
    }
    if (FAILED(direct_input->EnumDevices(DI8DEVCLASS_GAMECTRL, list_device, direct_input, DIEDFL_ATTACHEDONLY))) ++failures;
    direct_input->Release();
    IDirectInput8A* ansi = nullptr;
    if (FAILED(DirectInput8Create(instance, DIRECTINPUT_VERSION, IID_IDirectInput8A,
                                 reinterpret_cast<void**>(&ansi), nullptr)) || !ansi) return 1;
    if (FAILED(ansi->EnumDevices(DI8DEVCLASS_GAMECTRL, verify_ansi, ansi,
                                DIEDFL_ATTACHEDONLY | DIEDFL_FORCEFEEDBACK))) ++failures;
    ansi->Release();
    wprintf(L"\nG920 devices: Unicode=%u ANSI=%u; failures=%u\n", g920_w, g920_a, failures);
    wprintf(L"No motor effect was started.\n");
    return g920_w == 1 && g920_a == 1 && failures == 0 ? 0 : 1;
}

#define DIRECTINPUT_VERSION 0x0800
#include "synthetic_format.hpp"
#include <cstdio>
#include <stdexcept>

void expect(bool ok) { if (!ok) throw std::runtime_error("DirectInput format regression"); }
int main() {
    cross920::SyntheticFormat resolved{};
    for (const auto* format : {&c_dfDIJoystick, &c_dfDIJoystick2}) {
        expect(SUCCEEDED(cross920::resolve_synthetic_format(format, resolved)));
        DWORD axes = 0, buttons = 0, povs = 0;
        for (DWORD index = 0; index < resolved.count; ++index) {
            const auto& object = resolved.objects[index];
            const auto type = DIDFT_GETTYPE(object.dwType);
            const auto instance = DIDFT_GETINSTANCE(object.dwType);
            if (type & DIDFT_BUTTON) {
                expect(instance == buttons && object.dwOfs == DIJOFS_BUTTON(buttons));
                ++buttons;
            } else if (type & DIDFT_AXIS) ++axes;
            else if (type & DIDFT_POV) { expect(instance == 0); ++povs; }
        }
        expect(axes == 4 && buttons == 32 && povs == 1);
        expect(resolved.neutral_pov_count == 3);
    }
    DIOBJECTDATAFORMAT objects[] = {
        {&GUID_Button, 0, DIDFT_BUTTON | DIDFT_MAKEINSTANCE(15), 0},
        {&GUID_Button, 1, DIDFT_BUTTON | DIDFT_ANYINSTANCE, 0},
        {&GUID_Button, 2, DIDFT_BUTTON | DIDFT_MAKEINSTANCE(31), 0},
        {&GUID_XAxis, 4, DIDFT_AXIS | DIDFT_ANYINSTANCE, DIDOI_ASPECTPOSITION},
    };
    DIDATAFORMAT custom{sizeof(DIDATAFORMAT), sizeof(DIOBJECTDATAFORMAT), DIDF_ABSAXIS, 8, 4, objects};
    expect(SUCCEEDED(cross920::resolve_synthetic_format(&custom, resolved)));
    expect(DIDFT_GETINSTANCE(resolved.objects[0].dwType) == 15);
    expect(DIDFT_GETINSTANCE(resolved.objects[1].dwType) == 0);
    expect(DIDFT_GETINSTANCE(resolved.objects[2].dwType) == 31);
    objects[2].dwType = DIDFT_BUTTON | DIDFT_MAKEINSTANCE(32);
    expect(FAILED(cross920::resolve_synthetic_format(&custom, resolved)));
    objects[2].dwType |= DIDFT_OPTIONAL;
    expect(SUCCEEDED(cross920::resolve_synthetic_format(&custom, resolved)) && resolved.count == 3);
    objects[3].dwOfs = 6;
    expect(FAILED(cross920::resolve_synthetic_format(&custom, resolved)));
    objects[3].dwOfs = 0;
    expect(FAILED(cross920::resolve_synthetic_format(&custom, resolved)));
    custom.dwObjSize = 1;
    expect(FAILED(cross920::resolve_synthetic_format(&custom, resolved)));
    expect(FAILED(cross920::resolve_synthetic_format(nullptr, resolved)));
    std::puts("DirectInput standard/custom wildcard button, axis, POV and malformed-format tests passed.");
}

#pragma once
#include <dinput.h>
#include <array>
#include <cstring>

namespace cross920 {
inline constexpr DWORD kSyntheticFormatCapacity = 256;
struct SyntheticFormat {
    std::array<DIOBJECTDATAFORMAT, kSyntheticFormatCapacity> objects{};
    DWORD count = 0;
    std::array<DWORD, kSyntheticFormatCapacity> neutral_pov_offsets{};
    DWORD neutral_pov_count = 0;
};

// Bind wildcard requests to distinct real objects, as DirectInput does. Store
// canonical GUIDs with static lifetime, not pointers into the caller's format.
inline HRESULT resolve_synthetic_format(LPCDIDATAFORMAT format, SyntheticFormat& resolved) {
    if (!format || format->dwSize < sizeof(DIDATAFORMAT) ||
        format->dwObjSize < sizeof(DIOBJECTDATAFORMAT) ||
        format->dwNumObjs > kSyntheticFormatCapacity ||
        (format->dwNumObjs && !format->rgodf)) return DIERR_INVALIDPARAM;
    SyntheticFormat next{};
    std::array<bool, 37> used{};
    const GUID* axes[] = {&GUID_XAxis, &GUID_ZAxis, &GUID_RzAxis, &GUID_Slider};
    for (DWORD index = 0; index < format->dwNumObjs; ++index) {
        DIOBJECTDATAFORMAT requested{};
        std::memcpy(&requested, reinterpret_cast<const unsigned char*>(format->rgodf) +
                    static_cast<std::size_t>(index) * format->dwObjSize, sizeof(requested));
        const auto type = DIDFT_GETTYPE(requested.dwType);
        const auto instance = DIDFT_GETINSTANCE(requested.dwType);
        const bool wildcard = instance == DIDFT_GETINSTANCE(DIDFT_ANYINSTANCE);
        int selected = -1;
        for (unsigned candidate = 0; candidate < used.size(); ++candidate) {
            if (used[candidate]) continue;
            const bool axis = candidate < 4;
            const bool pov = candidate == 4;
            const DWORD real_type = axis ? DIDFT_ABSAXIS : pov ? DIDFT_POV : DIDFT_PSHBUTTON;
            const DWORD real_instance = axis ? candidate : pov ? 0 : candidate - 5;
            const GUID* guid = axis ? axes[candidate] : pov ? &GUID_POV : &GUID_Button;
            if (!(type & real_type) || (!wildcard && instance != real_instance)) continue;
            if (requested.pguid && std::memcmp(requested.pguid, guid, sizeof(GUID)) != 0) continue;
            if ((requested.dwType & DIDFT_FFACTUATOR) && candidate != 0) continue;
            const DWORD aspect = requested.dwFlags & DIDOI_ASPECTMASK;
            if (axis && aspect && aspect != DIDOI_ASPECTPOSITION) continue;
            selected = static_cast<int>(candidate);
            requested.dwType = real_type | DIDFT_MAKEINSTANCE(real_instance);
            requested.pguid = guid;
            break;
        }
        // Unsupported optional entries (extra axes/POVs/buttons) remain neutral.
        if (selected < 0) {
            if (!(requested.dwType & DIDFT_OPTIONAL)) return DIERR_INVALIDPARAM;
            if (type & DIDFT_POV) {
                if (requested.dwOfs > format->dwDataSize || sizeof(DWORD) > format->dwDataSize - requested.dwOfs)
                    return DIERR_INVALIDPARAM;
                next.neutral_pov_offsets[next.neutral_pov_count++] = requested.dwOfs;
            }
            continue;
        }
        const DWORD bytes = (DIDFT_GETTYPE(requested.dwType) & DIDFT_BUTTON) ? 1 : sizeof(DWORD);
        if (requested.dwOfs > format->dwDataSize || bytes > format->dwDataSize - requested.dwOfs ||
            (bytes == sizeof(DWORD) && requested.dwOfs % sizeof(DWORD))) return DIERR_INVALIDPARAM;
        for (DWORD previous = 0; previous < next.count; ++previous) {
            const auto& object = next.objects[previous];
            const DWORD width = (DIDFT_GETTYPE(object.dwType) & DIDFT_BUTTON) ? 1 : sizeof(DWORD);
            if (requested.dwOfs < object.dwOfs + width && object.dwOfs < requested.dwOfs + bytes)
                return DIERR_INVALIDPARAM;
        }
        used[selected] = true;
        next.objects[next.count++] = requested;
    }
    resolved = next;
    return DI_OK;
}
}

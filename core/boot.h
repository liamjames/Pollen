// Pollen core: the state power-up starts from (UX.md, The saved state, and power-up;
// ARCHITECTURE.md, Storage). Platform-free; app/main.cpp calls it before the audio starts.
//
//   safe boot (left encoder held)   defaults; the ring isn't read, nothing is erased
//   ring has a valid record         that record, then SYSTEM -> BOOT:
//                                     LAST     as saved
//                                     INIT     the sound to defaults, the rest as saved
//                                     F1-F8    that factory preset's sound, the rest as saved
//                                     U1-U16   that user preset's sound (an empty slot: as saved)
//   ring blank (a new module)       defaults, quietly
//   ring damaged, nothing valid     defaults, and the SETTINGS RESET notice
#pragma once
#include <cstdint>
#include "core/params.h"
#include "core/presets.h"
#include "core/settings.h"

namespace pollen::core
{
enum class BootFrom : uint8_t
{
    kLast,
    kInit,
    kPreset,
    kPresetEmpty, // BOOT names a user slot with nothing in it: the last state instead
    kDefaults,
    kSafe,
};

// The boot screen's line for each (at most 14 characters: 4x6 font from x 70).
inline const char* BootText(BootFrom f)
{
    static const char* const kText[] = {"LAST STATE", "INIT", "BOOT PRESET", "PRESET EMPTY", "DEFAULTS", "SAFE BOOT"};
    return kText[static_cast<int>(f)];
}

struct BootResult
{
    BootFrom    from   = BootFrom::kDefaults;
    const char* notice = nullptr; // shown over the first page, or none
};

template <typename Flash>
BootResult PowerUp(Storage<Flash>& storage, bool safe, ParamSet& out)
{
    BootResult r;
    if(safe)
    {
        out.Defaults();
        r.from = BootFrom::kSafe;
        return r;
    }
    const BootState st = storage.Boot(out);
    if(st != BootState::kRestored)
    {
        r.from   = BootFrom::kDefaults;
        r.notice = st == BootState::kReset ? "SETTINGS RESET" : nullptr;
        return r;
    }

    const int32_t boot  = out.Get(ParamId::kBoot);
    constexpr int kF1   = 2;                    // kBoot: LAST, INIT, F1-F8, U1-U16
    constexpr int kU1   = kF1 + kFactoryPresets;
    auto          fresh = [&out](int32_t preset_slot) {
        out.Set(ParamId::kUiPreset, preset_slot);
        out.Set(ParamId::kUiEdited, 0);
    };
    if(boot == 1)
    {
        PresetDefaults(out);
        fresh(0);
        r.from = BootFrom::kInit;
    }
    else if(boot >= kF1 && boot < kU1)
    {
        LoadFactory(boot - kF1, out);
        fresh(boot - kF1 + 1);
        r.from = BootFrom::kPreset;
    }
    else if(boot >= kU1)
    {
        const int slot = boot - kU1;
        if(storage.LoadPreset(slot, out))
        {
            fresh(1 + kFactoryPresets + slot);
            r.from = BootFrom::kPreset;
        }
        else
            r.from = BootFrom::kPresetEmpty;
    }
    else
        r.from = BootFrom::kLast;
    return r;
}

} // namespace pollen::core

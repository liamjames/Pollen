// Power-up: what core::PowerUp starts from (UX.md, The saved state, and power-up).
#include "core/boot.h"
#include "core/presets.h"
#include "core/settings.h"
#include "fake_flash.h"
#include "test.h"
#include "ui/canvas.h"

using namespace pollen;
using core::BootFrom;
using core::ParamId;
using test::FakeFlash;

namespace
{
FakeFlash& Flash()
{
    static FakeFlash f;
    return f;
}

// A saved state: brightness 3, LOW +4 dB, F3 loaded and edited, BOOT as given.
core::ParamSet Saved(int32_t boot)
{
    core::ParamSet p;
    p.Defaults();
    p.Set(ParamId::kBrightness, 3);
    p.SetPhysical(ParamId::kLowGain, 4.0f);
    p.Set(ParamId::kUiPreset, 3);
    p.Set(ParamId::kUiEdited, 1);
    p.Set(ParamId::kBoot, boot);
    return p;
}

bool Same(const core::ParamSet& a, const core::ParamSet& b, uint16_t flags)
{
    for(int i = 0; i < core::kNumParams; ++i)
        if((core::Def(i).flags & flags) && a.raw[i] != b.raw[i])
            return false;
    return true;
}

core::BootResult Up(int32_t boot, core::ParamSet& out, bool safe = false)
{
    FakeFlash& f = Flash();
    f            = FakeFlash();
    core::Storage<FakeFlash> s(f);
    core::ParamSet           tmp;
    s.Boot(tmp);
    s.SaveSettings(Saved(boot));
    core::ParamSet user;
    user.Defaults();
    user.SetPhysical(ParamId::kLowGain, -2.0f);
    s.SavePreset(1, user, 0); // U2
    core::Storage<FakeFlash> fresh(f); // as after a power cycle
    return core::PowerUp(fresh, safe, out);
}
} // namespace

TEST(boot_restores_the_last_state)
{
    core::ParamSet p;
    const core::BootResult r = Up(0, p);
    CHECK(r.from == BootFrom::kLast && r.notice == nullptr);
    CHECK(Same(p, Saved(0), 0xFFFF));
}

TEST(boot_setting_replaces_only_the_sound)
{
    core::ParamSet p, f3;
    CHECK(Up(1, p).from == BootFrom::kInit);
    CHECK(p.Get(ParamId::kBrightness) == 3 && p.Get(ParamId::kBoot) == 1);
    CHECK(p.Get(ParamId::kLowGain) == core::Def(ParamId::kLowGain).def);
    CHECK(p.Get(ParamId::kUiPreset) == 0 && p.Get(ParamId::kUiEdited) == 0);

    CHECK(Up(4, p).from == BootFrom::kPreset); // F3
    f3 = Saved(4);
    core::LoadFactory(2, f3);
    CHECK(Same(p, f3, core::flag::kPreset));
    CHECK(p.Get(ParamId::kBrightness) == 3);
    CHECK(p.Get(ParamId::kUiPreset) == 3 && p.Get(ParamId::kUiEdited) == 0);

    CHECK(Up(11, p).from == BootFrom::kPreset); // U2
    CHECK(p.Physical(ParamId::kLowGain) == -2.0f && p.Get(ParamId::kBrightness) == 3);
    CHECK(p.Get(ParamId::kUiPreset) == 10 && p.Get(ParamId::kUiEdited) == 0);

    CHECK(Up(14, p).from == BootFrom::kPresetEmpty); // U5: nothing saved there
    CHECK(Same(p, Saved(14), 0xFFFF));
}

TEST(boot_safe_and_damaged)
{
    core::ParamSet p, d;
    d.Defaults();
    const core::BootResult safe = Up(4, p, true);
    CHECK(safe.from == BootFrom::kSafe && safe.notice == nullptr);
    CHECK(Same(p, d, 0xFFFF));
    {
        core::Storage<FakeFlash> s(Flash()); // nothing was erased: the next power-up restores
        CHECK(core::PowerUp(s, false, p).from == BootFrom::kPreset);
    }

    Flash() = FakeFlash();
    {
        core::Storage<FakeFlash> s(Flash());
        const core::BootResult   r = core::PowerUp(s, false, p);
        CHECK(r.from == BootFrom::kDefaults && r.notice == nullptr); // a new module: quietly
        CHECK(Same(p, d, 0xFFFF));
        s.SaveSettings(Saved(0));
    }
    for(int i = 0; i < 4; ++i)
        Flash().mem[24 + i] ^= 0x5A; // inside the only record: its CRC fails
    {
        core::Storage<FakeFlash> s(Flash());
        const core::BootResult   r = core::PowerUp(s, false, p);
        CHECK(r.from == BootFrom::kDefaults && r.notice != nullptr && std::strcmp(r.notice, "SETTINGS RESET") == 0);
    }
}

TEST(boot_screen_text_fits)
{
    int widest = 0;
    for(int f = 0; f <= static_cast<int>(BootFrom::kSafe); ++f)
    {
        const int w = ui::Canvas::Width(core::BootText(static_cast<BootFrom>(f)), ui::kFont4x6);
        widest      = w > widest ? w : widest;
    }
    CHECK(70 + widest <= ui::kWidth);
    METRIC("boot screen: the longest 'from' line is %d of %d px", widest, ui::kWidth - 70);
}

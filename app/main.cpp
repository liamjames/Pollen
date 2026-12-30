// Pollen firmware: power-up, then the main loop.
//
// Power-up (UX.md, The saved state, and power-up; ARCHITECTURE.md, Storage):
//   1. Bring up the board, and see whether the left encoder is held (safe boot).
//   2. core::PowerUp: the saved state, SYSTEM -> BOOT, safe boot (core/boot.h).
//   3. The store gets that state before the first block; the audio then fades in.
//   4. The splash (ui/splash.h, 3.6 s at 30 frames a second) while the audio fades in; any
//      encoder turn or press ends it early. After a safe boot it runs on until the left
//      encoder is let go. Then the page that was saved, with the boot notice if there is one.
//
// The main loop: encoder turns and presses -> ui::InputModel -> ui::Ui; meters and knobs
// every 33 ms, a frame as often as the page needs (Ui::FrameMs: 33 or 100 ms); brightness; autosave 3 s after the last edit.
// After SYSTEM -> SAVER minutes untouched, the screen saver (ui/saver.h) at a third of the brightness.
#include <cmath>
#include <cstring>
#include "app/app.h"
#include "core/boot.h"
#include "core/settings.h"
#include "ui/input.h"
#include "ui/ui.h"

namespace pollen::app
{
kali::Kali                  hw;
core::ParamStore            store;
core::ShiftLayer            shift;
core::CommandQueue<4>       commands;
core::Seqlock<core::Meters> meters;
volatile uint8_t            overload_level = 0;
volatile bool               reset_cpu_peaks = false;

namespace
{
    using core::ParamId;
    using daisy::System;

    constexpr uint32_t kFrameMs = 33;

    QspiFlash                 flash;
    core::Storage<QspiFlash>  storage(flash);
    core::Autosave            autosave;
    ui::InputModel            input;
    ui::Canvas                canvas;
    core::ParamSet            boot_set, save_set; // big: kept off the stack
    core::ParamSet            load_set;           // a preset read for its target only

    struct Host : ui::UiHost
    {
        void InitAll() override
        {
            core::Command* c = commands.Begin();
            if(c == nullptr)
                return; // the callback drains the queue every block: only if it has stopped
            c->values.Defaults();
            c->mask        = 0;
            c->preset_slot = 0;
            commands.Commit();
            SetTarget(core::Target(), 0);
            midi_in.map.Clear(); // the learnt CCs are the rig's, and the whole rig resets
        }
        // TAKE (TARGETS.md, Presets carry their target): ALL the sound and its target, SOUND
        // the sound with the target kept, TARGET the target with the sound kept. Factory
        // presets carry no target until M9 tunes theirs.
        bool LoadPreset(int slot, int take) override
        {
            core::Target t;
            if(take == kTakeTarget)
            {
                if(slot <= core::kFactoryPresets || !storage.LoadPreset(slot - core::kFactoryPresets - 1, load_set, &t)
                   || !t.valid)
                    return false;
                SetTarget(t, slot);
                store.Edit(ParamId::kUiEdited, 1);
                FitBands(); // a new reference with the sound kept: the bands drift to fit it
                return true;
            }
            core::Command* c = commands.Begin();
            if(c == nullptr)
                return false;
            c->values.Defaults();
            if(slot >= 1 && slot <= core::kFactoryPresets)
                core::LoadFactory(slot - 1, c->values);
            else if(!storage.LoadPreset(slot - core::kFactoryPresets - 1, c->values, &t))
                return false; // an empty user slot: nothing committed
            c->mask        = core::flag::kPreset;
            c->preset_slot = static_cast<int8_t>(slot);
            commands.Commit();
            if(take == kTakeAll)
                SetTarget(t, slot);
            return true;
        }
        bool PresetHasTarget(int slot) const override
        {
            core::Target t;
            return slot > core::kFactoryPresets && storage.LoadPreset(slot - core::kFactoryPresets - 1, load_set, &t)
                   && t.valid;
        }
        bool SavePreset(int slot) override
        {
            // what the sound started from: the loaded factory preset, or the loaded user
            // slot's own origin
            const int32_t from   = store.Get(ParamId::kUiPreset);
            int           origin = from >= 1 && from <= core::kFactoryPresets ? from : 0;
            if(from > core::kFactoryPresets)
                UserSlot(from, origin);
            store.Snapshot(save_set);
            const core::Target& t = CurrentTarget();
            if(!storage.SavePreset(slot - core::kFactoryPresets - 1, save_set, static_cast<uint8_t>(origin),
                                   t.valid ? &t : nullptr))
                return false;
            if(t.valid)
                store.Edit(ParamId::kUiTarget, slot); // the target is the preset's now
            return true;
        }
        void ResetCpuPeaks() override { reset_cpu_peaks = true; }

        bool ChooseTarget(int ref) override { return ChooseRefTarget(ref); }

        // MIDI learn: the map is the main loop's to write; Touch() has the autosave keep it.
        bool LearnCc(int channel, int cc, ParamId id) override
        {
            if(!midi_in.map.Learn(channel, cc, id))
                return false;
            store.Touch();
            return true;
        }
        void ClearLearnt() override
        {
            midi_in.map.Clear();
            store.Touch();
        }
        int  LearntCount() const override { return midi_in.map.Count(); }
        void LearnWaiting(bool on) override { midi_in.Learning(on); }

        bool UserSlot(int slot, int& origin) const override
        {
            core::RecordInfo info;
            if(!storage.PresetInfo(slot - core::kFactoryPresets - 1, info))
                return false;
            origin = info.origin;
            return true;
        }
    };
    Host                 host;
    POLLEN_D2_BSS ui::Ui ui_main(store, host); // DTCM is full

    // Safe boot: the left encoder held at power-up. The encoders are only debounced in
    // the audio callback, so debounce by hand here (one sample a millisecond).
    bool LeftHeldAtPowerUp()
    {
        for(int i = 0; i < 20; ++i)
        {
            hw.encoder[kali::ENC_LEFT].Debounce();
            System::Delay(1);
        }
        return hw.encoder[kali::ENC_LEFT].Pressed();
    }
    // The power-up splash, a frame every 33 ms (only the changed screen pages are sent).
    // Any encoder turn or press ends it at once; after a safe boot, the left encoder's hold
    // isn't a press, and the splash runs on until it's let go. The turns and presses are
    // dropped, and a press is waited out so its release isn't a click on the first page.
    // The encoders are debounced in the audio callback, which is running by now.
    void Splash(bool safe)
    {
        auto&          left    = hw.encoder[kali::ENC_LEFT];
        auto&          right   = hw.encoder[kali::ENC_RIGHT];
        bool           left_up = !safe; // a press of the left counts once it has been up
        const uint32_t start   = System::GetNow();
        uint32_t       drawn   = start - kFrameMs;
        for(;;)
        {
            const uint32_t now = System::GetNow();
            left_up            = left_up || !left.Pressed();
            const bool turned  = hw.TakeEncoderTurns(kali::ENC_LEFT) != 0 || hw.TakeEncoderTurns(kali::ENC_RIGHT) != 0;
            const bool pressed = right.Pressed() || (left_up && left.Pressed());
            if(turned || pressed || (now - start >= ui::splash::kDurationMs && left_up))
                break;
            if(now - drawn >= kFrameMs)
            {
                drawn = now;
                ui::Ui::DrawBoot(canvas, now - start);
                ShowFrame(canvas);
            }
        }
        while(left.Pressed() || right.Pressed()) {}
        hw.TakeEncoderTurns(kali::ENC_LEFT);
        hw.TakeEncoderTurns(kali::ENC_RIGHT);
    }

#ifdef POLLEN_DIAG
    // Bring-up: each power-up stage shows a letter for 1.5 s. A is sent a byte at a time
    // (kali-blank's way), B as whole pages (Pollen's burst transport), the rest a byte at a
    // time so they show whatever B does. The last letter seen is where power-up stopped.
    // Hex and decimal without printf.
    char* Hex(char* p, uint32_t v)
    {
        for(int i = 7; i >= 0; --i)
            *p++ = "0123456789ABCDEF"[(v >> (4 * i)) & 15];
        *p = 0;
        return p;
    }
    char* Dec(char* p, uint32_t v)
    {
        char t[11];
        int  n = 0;
        do
            t[n++] = static_cast<char>('0' + v % 10);
        while((v /= 10) != 0);
        while(n > 0)
            *p++ = t[--n];
        *p = 0;
        return p;
    }
    char* Put(char* p, const char* s)
    {
        while(*s)
            *p++ = *s++;
        *p = 0;
        return p;
    }

    // Waits on TIM2 (a free-running hardware counter, no interrupt needed) and redraws
    // every 250 ms with the SysTick count: if T stops moving while the screen still
    // updates, the SysTick interrupt has stopped; if the whole screen freezes, the CPU is
    // stuck (a fault shows its own screen).
    void Stage(const char* label, bool burst = false, const char* sub = "POLLEN DIAG", uint32_t ms = 1500)
    {
        const uint32_t per_ms = System::GetTickFreq() / 1000;
        uint32_t       waited = 0;
        do
        {
            canvas.Clear();
            canvas.Text(2, 2, label, ui::kFont11x18);
            canvas.Text(2, 23, sub, ui::kFont6x8);
            char t[16], *q = Put(t, "T");
            Dec(q, HAL_GetTick());
            canvas.Text(98, 2, t, ui::kFont4x6);
            if(burst)
                ShowFrame(canvas);
            else
                ShowFrameBytewise(canvas);
            const uint32_t t0 = System::GetTick();
            while(System::GetTick() - t0 < 250 * per_ms) {}
            waited += 250;
        } while(waited < ms);
    }

    // The storage area before core::PowerUp touches it: a map of the 16 sectors
    // ('.' blank, 'P' a Pollen record, 'X' anything else), then the erase PowerUp would
    // do on a non-blank spare sector, step by step.
    void ProbeStorage()
    {
        Stage("D0 READ", false, "READING QSPI");
        char map[17];
        for(int s = 0; s < 16; ++s)
        {
            const uint8_t* d     = flash.Read(s);
            bool           blank = true;
            for(int i = 0; i < QspiFlash::kSectorSize && blank; ++i)
                blank = d[i] == 0xFF;
            uint32_t magic;
            std::memcpy(&magic, d, 4);
            map[s] = blank ? '.' : magic == core::kRecordMagic ? 'P' : 'X';
        }
        map[16] = 0;
        Stage("D1 MAP", false, map, 4000);
        // Each kind of read on its own, then the steps of Storage::Boot one at a time.
        auto show = [](const char* label, uint32_t v) {
            char t[24], *q = Put(t, "VALUE ");
            Hex(q, v);
            Stage(label, false, t, 1000);
        };
        Stage("S1 BYTE", false, "READING", 500);
        show("S1 BYTE", *reinterpret_cast<volatile const uint8_t*>(0x90000000u + QspiFlash::kBase));
        Stage("S2 HALF", false, "READING", 500);
        show("S2 HALF", *reinterpret_cast<volatile const uint16_t*>(0x90000004u + QspiFlash::kBase));
        Stage("S3 WORD", false, "READING", 500);
        show("S3 WORD", *reinterpret_cast<volatile const uint32_t*>(0x90000008u + QspiFlash::kBase));
        Stage("S4 IMAGE", false, "READING", 500);
        show("S4 IMAGE", *reinterpret_cast<volatile const uint32_t*>(0x90040000u));
        Stage("S5 DEFLT", false, "DEFAULTS", 500);
        boot_set.Defaults();
        Stage("S6 CHECK", false, "SECTOR 0", 500);
        core::RecordInfo info;
        const bool       rec = core::Check(flash.Read(0), QspiFlash::kSectorSize, info);
        Stage("S7 DONE", false, rec ? "RECORD" : "NO RECORD");
        Stage("D5 BOOT", false, "STORAGE BOOT");
        const auto st = storage.Boot(boot_set);
        Stage("D6 DONE", false, st == core::BootState::kBlank ? "BLANK" : st == core::BootState::kReset ? "RESET" : "RESTORED");
        if(map[15] == '.')
            return;
        Stage("D2 ERASE", false, "SECTOR 15");
        const bool ok = flash.Erase(15);
        Stage(ok ? "D3 OK" : "D3 FAIL", false, "ERASE RETURNED");
        const uint8_t* d     = flash.Read(15);
        bool           blank = true;
        for(int i = 0; i < QspiFlash::kSectorSize && blank; ++i)
            blank = d[i] == 0xFF;
        Stage(blank ? "D4 BLANK" : "D4 NOT", false, "SECTOR 15 READ");
    }
#else
    void InstallTrap() {}
    void Stage(const char*, bool = false) {}
    void ProbeStorage() {}
#endif
} // namespace
} // namespace pollen::app

#ifdef POLLEN_DIAG
extern "C" void  Default_Handler();
extern "C" void* g_pfnVectors[0xa6];

// Any fault or unhandled interrupt: what, where, then stop.
extern "C" __attribute__((used)) void DiagTrapC(const uint32_t* frame)
{
    using namespace pollen::app;
    const uint32_t vec = SCB->ICSR & 0x1FFu;
    char           l1[32], l2[32], l3[32], l4[32], *p;
    p = Put(l1, "TRAP VEC ");
    p = Dec(p, vec);
    p = Put(p, " CFSR ");
    Hex(p, SCB->CFSR);
    p = Put(l2, "PC ");
    p = Hex(p, frame[6]);
    p = Put(p, " LR ");
    Hex(p, frame[5]);
    p = Put(l3, "HFSR ");
    p = Hex(p, SCB->HFSR);
    p = Put(p, " BFAR ");
    Hex(p, SCB->BFAR);
    p = Put(l4, "MMFAR ");
    p = Hex(p, SCB->MMFAR);
    p = Put(p, " SP ");
    Hex(p, reinterpret_cast<uint32_t>(frame));
    canvas.Clear();
    canvas.Text(0, 1, l1, pollen::ui::kFont4x6);
    canvas.Text(0, 9, l2, pollen::ui::kFont4x6);
    canvas.Text(0, 17, l3, pollen::ui::kFont4x6);
    canvas.Text(0, 25, l4, pollen::ui::kFont4x6);
    ShowFrameBytewise(canvas);
    for(;;) {}
}

extern "C" __attribute__((naked)) void DiagTrap()
{
    __asm volatile("tst lr, #4\n"
                   "ite eq\n"
                   "mrseq r0, msp\n"
                   "mrsne r0, psp\n"
                   "b DiagTrapC\n");
}

namespace pollen::app
{
namespace
{
    // Every vector that goes to libDaisy's Default_Handler (an endless loop, which also
    // stands in for HardFault and the other faults) now goes to DiagTrap.
    void InstallTrap()
    {
        const auto def = reinterpret_cast<uintptr_t>(&Default_Handler);
        for(int i = 2; i < 0xa6; ++i)
            if((reinterpret_cast<uintptr_t>(g_pfnVectors[i]) & ~1u) == (def & ~1u))
                g_pfnVectors[i] = reinterpret_cast<void*>(&DiagTrap);
        SCB_CleanDCache();
        __DSB();
        __ISB();
    }
} // namespace
} // namespace pollen::app
#endif

int main()
{
    using namespace pollen;
    using namespace pollen::app;
    using core::ParamId;
    using daisy::System;

    InstallTrap();
    hw.Init(48);
#ifdef POLLEN_PROBE
    RunProbe();
#endif
    Stage("A BYTE");
    Stage("B BURST", true);
    const bool safe = LeftHeldAtPowerUp();
    Stage("C SAFE");
    ProbeStorage();

    InitMatch();
    const core::BootResult boot = core::PowerUp(storage, safe, boot_set, &CurrentTarget(), &midi_in.map);
    Stage("D FLASH");
    store.Defaults();
    store.Apply(boot_set);
    InitScope(hw.AudioSampleRate());
    BootTarget(); // the target that came with the state: the scope's slot 0 (R1-R4 retired, M7)
    autosave.Reset(store.Edits()); // nothing to save until something is edited
    StartAudio(); // silent first, then a 100 ms fade-in
    Stage("E AUDIO");

    ui::Ui& ui         = ui_main;
    int32_t brightness = store.Get(ParamId::kBrightness);
    SetBrightness(brightness);
    Splash(safe);
    if(boot.notice != nullptr)
        ui.Notice(boot.notice, System::GetNow());

    uint32_t           last_frame = System::GetNow() - kFrameMs;
    uint32_t           last_draw  = last_frame;
    core::OverloadGuard overload;
    core::Meters m;
    uint32_t     taps_seen = 0;
    uint32_t     locks_seen = 0;
    for(;;)
    {
        const uint32_t now = System::GetNow();

        ui::RawInput in;
        in.left_down   = hw.encoder[kali::ENC_LEFT].Pressed();
        in.right_down  = hw.encoder[kali::ENC_RIGHT].Pressed();
        in.left_steps  = static_cast<int>(hw.TakeEncoderTurns(kali::ENC_LEFT));
        in.right_steps = static_cast<int>(hw.TakeEncoderTurns(kali::ENC_RIGHT));
        ui.Wake(in.left_down || in.right_down, in.left_steps != 0 || in.right_steps != 0, now); // the saver
        shift.SetDown(in.left_down); // SHIFT: from the moment it goes down (TARGETS.md)
        ui.Shift(in.left_down);      // the header's SHIFT, the touch view, SHIFT + turn to HOME
        ui::Event events[ui::InputModel::kMaxEvents];
        const int n = input.Poll(now, in, events);
        for(int i = 0; i < n; ++i)
            ui.Input(events[i], now);

        core::midi::Message msg;
        while(midi_in.Next(msg))
            ui.MidiMessage(msg, now); // MIDI's list, and learn
        const int program = midi_in.TakeProgram();
        if(program >= 0)
            ui.Program(program, now);

        RunScope(ui); // whatever the callback has pushed, 512 samples at a time
        RunMatch(ui, now, m, ScopeAverageOut()); // the rolling targets, 4 times a second

        if(now - last_frame >= kFrameMs)
        {
            last_frame = now;
            meters.Read(m); // on a miss, last frame's figures
            ui.Knobs(m.knob, now); // the touch view, KNOB POP
            if(const char* step = overload.Update(now, m.hot_blocks, m.warm_blocks, store.Get(ParamId::kTruePeak)))
                ui.Notice(step, now);
            overload_level = overload.Get();
            ui.Track(m, now); // LIMIT's history and the clip lights, every tick
            if(m.clock.taps != taps_seen) // a tap on SYNC set the internal tempo: keep it in INT BPM
            {
                taps_seen = m.clock.taps;
                store.Edit(ParamId::kIntBpm, static_cast<int32_t>(std::lround(m.clock.int_bpm * 10.0f)));
            }
            if(m.clock.locks != locks_seen) // a new lock: beat 1 is its first pulse, DOWNBEAT back to 0
            {
                locks_seen = m.clock.locks;
                store.Edit(ParamId::kClockDownbeat, 0);
            }
            if(now - last_draw >= ui.FrameMs(now) - 1) // paced: fewer I2C frames near the audio (F3)
            {
                last_draw         = now;
                const uint32_t c0 = kali::Cycles::Now();
                ui.Draw(canvas, m, now);
                ShowFrame(canvas);
                const uint32_t us = (kali::Cycles::Now() - c0) / (System::GetSysClkFreq() / 1000000u);
                ui.SetDebug(us, overload_level);
            }
            const int32_t b = ui.Brightness(); // a third while the saver runs
            if(b != brightness)
            {
                brightness = b;
                SetBrightness(b);
            }
        }

        if(autosave.Tick(now, store.Edits()))
        {
            store.Snapshot(save_set);
            const core::Target& t = CurrentTarget();
            if(!storage.SaveSettings(save_set, t.valid ? &t : nullptr, &midi_in.map))
                ui.Notice("SAVE FAILED", now);
            autosave.Saved(); // a failure is retried at the next edit
        }
    }
}

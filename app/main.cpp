// Pollen firmware: power-up, then the main loop.
//
// Power-up (UX.md, The saved state, and power-up; ARCHITECTURE.md, Storage):
//   1. Bring up the board, and see whether the left encoder is held (safe boot).
//   2. core::PowerUp: the saved state, SYSTEM -> BOOT, safe boot (core/boot.h).
//   3. The store gets that state before the first block; the audio then fades in.
//   4. The boot screen for about 1 s (until the left encoder is let go, after a safe boot),
//      then the page that was saved.
//
// The main loop: encoder turns and presses -> ui::InputModel -> ui::Ui; a frame at most
// every 33 ms; brightness; autosave 3 s after the last edit.
#include "app/app.h"
#include "core/boot.h"
#include "core/settings.h"
#include "ui/input.h"
#include "ui/ui.h"

namespace pollen::app
{
kali::Kali                  hw;
core::ParamStore            store;
core::CommandQueue<4>       commands;
core::Seqlock<core::Meters> meters;

namespace
{
    using core::ParamId;
    using daisy::System;

    constexpr uint32_t kBootScreenMs = 1000;
    constexpr uint32_t kFrameMs      = 33;

    QspiFlash                 flash;
    core::Storage<QspiFlash>  storage(flash);
    core::Autosave            autosave;
    ui::InputModel            input;
    ui::Canvas                canvas;
    core::ParamSet            boot_set, save_set; // big: kept off the stack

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
        }
        void EnterBootloader() override { hw.EnterBootloader(); }
    };
    Host   host;
    ui::Ui ui_main(store, host);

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
#ifdef POLLEN_DIAG
    // Bring-up: each power-up stage shows a letter for 1.5 s. A is sent a byte at a time
    // (kali-blank's way), B as whole pages (Pollen's burst transport), the rest a byte at a
    // time so they show whatever B does. The last letter seen is where power-up stopped.
    void Stage(const char* label, bool burst = false)
    {
        canvas.Clear();
        canvas.Text(2, 2, label, ui::kFont11x18);
        canvas.Text(2, 24, "POLLEN DIAG", ui::kFont4x6);
        if(burst)
            ShowFrame(canvas);
        else
            ShowFrameBytewise(canvas);
        System::Delay(1500);
    }
#else
    void Stage(const char*, bool = false) {}
#endif
} // namespace
} // namespace pollen::app

int main()
{
    using namespace pollen;
    using namespace pollen::app;
    using core::ParamId;
    using daisy::System;

    hw.Init(48);
    Stage("A BYTE");
    Stage("B BURST", true);
    const bool safe = LeftHeldAtPowerUp();
    Stage("C SAFE");

    const core::BootResult boot = core::PowerUp(storage, safe, boot_set);
    Stage("D FLASH");
    store.Defaults();
    store.Apply(boot_set);
    autosave.Reset(store.Edits()); // nothing to save until something is edited

    StartAudio(); // silent first, then a 100 ms fade-in
    Stage("E AUDIO");

    ui::Ui& ui         = ui_main;
    int32_t brightness = store.Get(ParamId::kBrightness);
    SetBrightness(brightness);
    ui.DrawBoot(canvas, core::BootText(boot.from));
    ShowFrame(canvas);
    const uint32_t boot_at = System::GetNow();
    while(System::GetNow() - boot_at < kBootScreenMs || (safe && hw.encoder[kali::ENC_LEFT].Pressed())) {}
    // Turns and presses during the boot screen are dropped.
    hw.TakeEncoderTurns(kali::ENC_LEFT);
    hw.TakeEncoderTurns(kali::ENC_RIGHT);
    if(boot.notice != nullptr)
        ui.Notice(boot.notice, System::GetNow());

    uint32_t     last_frame = System::GetNow() - kFrameMs;
    core::Meters m;
    for(;;)
    {
        const uint32_t now = System::GetNow();

        ui::RawInput in;
        in.left_down   = hw.encoder[kali::ENC_LEFT].Pressed();
        in.right_down  = hw.encoder[kali::ENC_RIGHT].Pressed();
        in.left_steps  = static_cast<int>(hw.TakeEncoderTurns(kali::ENC_LEFT));
        in.right_steps = static_cast<int>(hw.TakeEncoderTurns(kali::ENC_RIGHT));
        ui::Event events[ui::InputModel::kMaxEvents];
        const int n = input.Poll(now, in, events);
        for(int i = 0; i < n; ++i)
            ui.Input(events[i], now);

        if(now - last_frame >= kFrameMs)
        {
            last_frame = now;
            meters.Read(m); // on a miss, last frame's figures
            ui.Draw(canvas, m, now);
            ShowFrame(canvas);
            const int32_t b = store.Get(ParamId::kBrightness);
            if(b != brightness)
            {
                brightness = b;
                SetBrightness(b);
            }
        }

        if(autosave.Tick(now, store.Edits()))
        {
            store.Snapshot(save_set);
            if(!storage.SaveSettings(save_set))
                ui.Notice("SAVE FAILED", now);
            autosave.Saved(); // a failure is retried at the next edit
        }
    }
}

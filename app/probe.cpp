// Pollen firmware: the hardware check (make -C app POLLEN_PROBE=1; docs/plans/M7.md, U4 and
// U5). A separate build that runs instead of Pollen, to answer on the module what the board's
// documents don't say. The left encoder turns the pages, the right one changes the setting:
//
//   MIDI   which pin the MIDI jack reaches. The edges seen on the candidate pins (A8, A9: the
//          only USART1 pins the Patch SM brings out; D8: the one pin Kali leaves unused), and
//          the bytes received, trying A9 and A8, each normal and inverted, 2 s each, until
//          three whole messages have come in on one.
//   CV     all six outs held at -5, 0 or +5 V, to measure at the jacks with a multimeter.
//   TONE   a 100 Hz sine at -6 dBFS on both outs (OFF at first), for the output level.
//
// Nothing is read from or written to the flash: Pollen's settings are as they were afterwards.
#include <cmath>
#include "app/app.h"

#ifdef POLLEN_PROBE
namespace pollen::app
{
namespace
{
    using daisy::System;

    POLLEN_D2_BSS kali::MidiUart uart;
    POLLEN_D2_BSS ui::Canvas     screen;
    core::midi::Parser           parser;

    volatile float cv_volts = 0.0f;
    volatile bool  tone_on  = false;

    void UartInterrupt() { uart.OnInterrupt(); }

    void Callback(daisy::AudioHandle::InputBuffer, daisy::AudioHandle::OutputBuffer out, size_t size)
    {
        static uint32_t n = 0;   // samples into the sine: 480 to the cycle at 48 kHz
        static float    g = 0.0f; // the tone fades in and out over 20 ms
        hw.ProcessAllControls();
        for(int o = 0; o < kali::CV_OUT_LAST; ++o)
            hw.SetCvOut(o, cv_volts);
        for(size_t i = 0; i < size; ++i)
        {
            const float want = tone_on ? 0.5f : 0.0f; // -6.02 dBFS
            const float step = 0.5f / 960.0f;
            g += want > g ? step : want < g ? -step : 0.0f;
            g           = g < step ? (tone_on ? g : 0.0f) : g > 0.5f ? 0.5f : g;
            const float s = g * sinf(6.2831853f * static_cast<float>(n) / 480.0f);
            n             = n + 1 == 480 ? 0 : n + 1;
            out[0][i]     = s;
            out[1][i]     = s;
        }
    }

    char* Put(char* p, const char* s)
    {
        while(*s)
            *p++ = *s++;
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

    struct Candidate
    {
        const char*   name;
        GPIO_TypeDef* port;
        uint32_t      pin;
        uint32_t      edges;
        bool          high;
    };
    Candidate pins[] = {{"A8", GPIOB, GPIO_PIN_14, 0, true},
                        {"A9", GPIOB, GPIO_PIN_15, 0, true},
                        {"D8", GPIOC, GPIO_PIN_2, 0, true}};

    // The pins as fast as this loop goes (a MIDI bit is 32 us), for ms milliseconds.
    void Watch(uint32_t ms)
    {
        const uint32_t start = System::GetNow();
        while(System::GetNow() - start < ms)
            for(auto& p : pins)
            {
                const bool h = (p.port->IDR & p.pin) != 0u;
                if(h != p.high)
                    ++p.edges;
                p.high = h;
            }
    }

    struct Midi
    {
        static constexpr int kTries = 4, kShown = 9;
        int      trial = 0, messages = 0; // whole channel messages or clocks on this try
        bool     found = false;
        uint32_t since = 0, bytes = 0;
        uint8_t  last[kShown] = {};
        core::midi::Message msg = {};

        static const char* Name(int t)
        {
            static const char* const k[kTries] = {"A9", "A9 INVERTED", "A8", "A8 INVERTED"};
            return k[t];
        }
        void Try(int t, uint32_t now)
        {
            trial    = (t % kTries + kTries) % kTries;
            messages = 0;
            bytes    = 0;
            found    = false;
            since    = now;
            parser   = core::midi::Parser();
            uart.Init(&UartInterrupt, trial >= 2, (trial & 1) != 0);
        }
        void Run(uint32_t now)
        {
            kali::MidiUart::Byte b;
            while(uart.Read(b))
            {
                ++bytes;
                for(int i = 0; i < kShown - 1; ++i)
                    last[i] = last[i + 1];
                last[kShown - 1] = b.value;
                core::midi::Message m;
                if(parser.Byte(b.value, m))
                {
                    msg = m;
                    ++messages;
                }
            }
            // Bytes with framing errors among them: not this one
            if(!found && messages >= 3 && uart.Errors() == 0)
                found = true;
            if(!found && now - since >= 2000)
                Try(trial + 1, now);
        }
    };
    Midi midi;

    void DrawMidi()
    {
        char  l[40], *p;
        p = Put(l, midi.found ? "MIDI ON " : "TRYING ");
        Put(p, Midi::Name(midi.trial));
        screen.Text(0, 0, l, ui::kFont6x8);
        p = l;
        for(auto& c : pins)
        {
            p = Put(p, c.name);
            p = Put(p, c.high ? " H" : " L");
            p = Dec(p, c.edges % 10000u);
            p = Put(p, "  ");
        }
        screen.Text(0, 10, l, ui::kFont4x6);
        p = Put(l, "BYTES ");
        p = Dec(p, midi.bytes);
        p = Put(p, "  BAD ");
        p = Dec(p, uart.Errors());
        p = Put(p, "  MSGS ");
        Dec(p, static_cast<uint32_t>(midi.messages));
        screen.Text(0, 18, l, ui::kFont4x6);
        p = l;
        const int n = midi.bytes < Midi::kShown ? static_cast<int>(midi.bytes) : Midi::kShown;
        for(int i = Midi::kShown - n; i < Midi::kShown; ++i)
        {
            *p++ = "0123456789ABCDEF"[midi.last[i] >> 4];
            *p++ = "0123456789ABCDEF"[midi.last[i] & 15];
            *p++ = ' ';
        }
        *p = 0;
        screen.Text(0, 26, n > 0 ? l : "SEND MIDI: NOTES, KNOBS OR CLOCK", ui::kFont4x6);
    }
} // namespace

[[noreturn]] void RunProbe()
{
    kali::Cycles::Init();
    // D8 as a digital input: libDaisy has it as an analog one, whose IDR reads 0
    __HAL_RCC_GPIOC_CLK_ENABLE();
    GPIO_InitTypeDef gi = {};
    gi.Pin              = GPIO_PIN_2;
    gi.Mode             = GPIO_MODE_INPUT;
    gi.Pull             = GPIO_PULLUP;
    HAL_GPIO_Init(GPIOC, &gi);

    HAL_NVIC_SetPriority(DMA1_Stream0_IRQn, 1, 0); // the audio under the MIDI bytes, as in Pollen
    HAL_NVIC_SetPriority(DMA1_Stream1_IRQn, 1, 0);
    hw.StartAudio(Callback);
    SetBrightness(12);
    midi.Try(0, System::GetNow());

    int page = 0, volts = 1;
    for(;;)
    {
        const int32_t left = hw.TakeEncoderTurns(kali::ENC_LEFT), right = hw.TakeEncoderTurns(kali::ENC_RIGHT);
        page  = ((page + static_cast<int>(left)) % 3 + 3) % 3;
        const uint32_t now = System::GetNow();
        if(right != 0)
        {
            if(page == 0)
                midi.Try(midi.trial + (right > 0 ? 1 : -1), now);
            else if(page == 1)
                volts = volts + right < 0 ? 0 : volts + right > 2 ? 2 : volts + static_cast<int>(right);
            else
                tone_on = right > 0;
        }
        static constexpr float kVolts[3] = {-5.0f, 0.0f, 5.0f};
        cv_volts                         = page == 1 ? kVolts[volts] : 0.0f;
        if(page != 2)
            tone_on = false; // never left sounding behind another page

        Watch(100);
        midi.Run(System::GetNow());

        screen.Clear();
        if(page == 0)
            DrawMidi();
        else if(page == 1)
        {
            static const char* const kText[3] = {"-5 V", "0 V", "+5 V"};
            screen.Text(0, 0, "ALL CV OUTS AT", ui::kFont6x8);
            screen.Text(0, 11, kText[volts], ui::kFont11x18);
            screen.Text(60, 24, "MEASURE 1-6", ui::kFont4x6);
        }
        else
        {
            screen.Text(0, 0, "100 HZ, -6 DBFS", ui::kFont6x8);
            screen.Text(0, 11, tone_on ? "ON" : "OFF", ui::kFont11x18);
            screen.Text(60, 24, "BOTH AUDIO OUTS", ui::kFont4x6);
        }
        ShowFrame(screen);
    }
}

} // namespace pollen::app
#endif

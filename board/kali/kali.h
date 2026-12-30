// Board support for the dsp.coffee Kali (Daisy Patch SM inside), on top of libDaisy.
//
// Copied from liamjames/kali-blank (include/kali/kali.h, 7f96bb2), with Pollen's changes:
//   - BurstI2CTransport: each 128-byte screen page goes as one I2C transaction instead of
//     libDaisy's one transaction per byte (ROADMAP M1; about 5 ms a frame at 1 MHz).
//   - The screen is driven directly (OledDriver, no OledDisplay): Pollen draws into its own
//     platform-free canvas (ui/canvas.h, the same SSD1306 page order) and Blit()s it.
//   - SetContrast() for SYSTEM -> BRIGHTNESS.
//   - Cycles: the DWT cycle counter, for the CPU meter.
//   - GateStamps: each gate jack's rising edges stamped with the cycle counter by an EXTI
//     interrupt (Pollen ROADMAP D1), for a sample-accurate clock.
//   - MidiUart: bytes from the MIDI in, each stamped with the cycle counter (Pollen ROADMAP M7).
// Copy changes back to kali-blank by hand.
//
// Every panel control, jack and the screen has one name here. See docs/HARDWARE.md for the full I/O spec
// (pins, ranges, what is confirmed on hardware and what is not).
//
// Threading: ProcessAllControls() runs in the audio callback (it is the only writer of the event counters).
// The main loop reads events with the Take*() functions, so encoder steps and button presses are never
// missed while the main loop is busy drawing the screen.
#pragma once
#include <cstdint>
#include <cstring>

#include "daisy_patch_sm.h"
#include "dev/oled_ssd130x.h"

namespace kali
{
using daisy::Pin;
using daisy::patch_sm::DaisyPatchSM;

// ------------------------------------------------------------------------------------------------ panel names

/** The 8 big knobs, left to right. Each is a passive attenuator on its CV jack; the jack is normalled to +5 V. */
enum Knob
{
    KNOB_1 = 0, // stock label META 1
    KNOB_2,     // META 2
    KNOB_3,     // LFO RATE
    KNOB_4,     // L TIME
    KNOB_5,     // R TIME
    KNOB_6,     // CUTOFF
    KNOB_7,     // FEEDBACK
    KNOB_8,     // MIX
    KNOB_LAST
};

/** The two small knobs (no CV). */
enum Mini
{
    MINI_LEFT = 0, // stock label LFO ADJ
    MINI_RIGHT,    // DELAY ADJ
    MINI_LAST
};

/** The two buttons. Each shares one input with the gate jack next to it: a gate does what the button does. */
enum Button
{
    BUTTON_SYNC = 0, // SYNC button + jack, GATE IN 1
    BUTTON_FREEZE,   // FREEZE button + jack, GATE IN 2
    BUTTON_LAST
};

/** The two push encoders. Clockwise counts up on both. */
enum Enc
{
    ENC_LEFT = 0,
    ENC_RIGHT,
    ENC_LAST
};

/** The six CV outs, in panel order (stock labels LFO 1-6). */
enum CvOut
{
    CV_OUT_1 = 0, // DAC7554 channel 0
    CV_OUT_2,     // DAC7554 channel 1
    CV_OUT_3,     // DAC7554 channel 2
    CV_OUT_4,     // DAC7554 channel 3
    CV_OUT_5,     // Patch SM CV_OUT_1 (C10)
    CV_OUT_6,     // Patch SM CV_OUT_2 (C1)
    CV_OUT_LAST
};

/** The two clock outs. Each jack's LED is wired to the jack's own signal. */
enum ClockOut
{
    CLOCK_L = 0, // GATE OUT 1 (B5)
    CLOCK_R,     // GATE OUT 2 (B6)
    CLOCK_LAST
};

/** CV out range at the jack, in volts (nominal, see docs/HARDWARE.md on calibration). */
constexpr float kCvOutMinVolts = -5.f;
constexpr float kCvOutMaxVolts = 5.f;

/**
 * Big knob ends, in volts at the CV input as libDaisy scales it. Measured on a Kali on rack power: fully
 * left reads -0.04 V (raw ~33000), fully right +4.93..+4.98 V (raw 110..485) across the 8 knobs. These
 * sit just inside both ends (about 2% of the travel at each) so every knob reaches exactly 0 and 1.
 * Knobs and CV ins only work on rack power: on USB power alone they all read about +5 V.
 */
constexpr float kKnobZeroVolts = 0.06f;
constexpr float kKnobFullVolts = 4.88f;

/** Screen size in pixels. */
constexpr int kScreenWidth  = 128;
constexpr int kScreenHeight = 32;

// ------------------------------------------------------------------------------------------------ pins

namespace pins
{
// Encoders (inputs with pull-ups)
constexpr Pin kEncLeftA      = DaisyPatchSM::D6; // PC12
constexpr Pin kEncLeftB      = DaisyPatchSM::D7; // PD2
constexpr Pin kEncLeftClick  = DaisyPatchSM::D5; // PC8
constexpr Pin kEncRightA     = DaisyPatchSM::D2; // PC11
constexpr Pin kEncRightB     = DaisyPatchSM::D3; // PC10
constexpr Pin kEncRightClick = DaisyPatchSM::D4; // PC9

// DAC7554 (CV outs 1-4) on SPI2, transmit only
constexpr Pin kDacSck  = DaisyPatchSM::D10; // PD3
constexpr Pin kDacMosi = DaisyPatchSM::D9;  // PC3 (libDaisy also sets this up as ADC_11; Kali::Init takes it back)
constexpr Pin kDacCs   = DaisyPatchSM::D1;  // PB4, hardware NSS

// Screen: SSD1306 128x32 on I2C1 at 0x3C
constexpr Pin     kOledScl     = DaisyPatchSM::B7; // PB8
constexpr Pin     kOledSda     = DaisyPatchSM::B8; // PB9
constexpr uint8_t kOledAddress = 0x3C;
} // namespace pins

// ------------------------------------------------------------------------------------------------ screen

/**
 * SSD1306 over I2C, sending a whole run of data bytes in one transaction (control byte
 * 0x40, then up to 128 bytes). Same Config as libDaisy's SSD130xI2CTransport.
 */
class BurstI2CTransport
{
  public:
    using Config = daisy::SSD130xI2CTransport::Config;

    void Init(const Config& config)
    {
        address_ = config.i2c_address;
        i2c_.Init(config.i2c_config);
    }
    void SendCommand(uint8_t cmd)
    {
        uint8_t buf[2] = {0x00, cmd};
        i2c_.TransmitBlocking(address_, buf, 2, 1000);
    }
    void SendData(uint8_t* data, size_t size)
    {
        while(size > 0)
        {
            const size_t n = size > kChunk ? kChunk : size;
            buf_[0]        = 0x40;
            std::memcpy(buf_ + 1, data, n);
            i2c_.TransmitBlocking(address_, buf_, static_cast<uint16_t>(n + 1), 1000);
            data += n;
            size -= n;
        }
    }

    /** libDaisy's way: one transaction per byte (diagnostics; kali-blank drives the screen like this). */
    void SendDataBytewise(const uint8_t* data, size_t size)
    {
        for(size_t i = 0; i < size; i++)
        {
            uint8_t buf[2] = {0x40, data[i]};
            i2c_.TransmitBlocking(address_, buf, 2, 1000);
        }
    }

  private:
    static constexpr size_t kChunk = 128;
    daisy::I2CHandle        i2c_;
    uint8_t                 address_ = 0x3C;
    uint8_t                 buf_[kChunk + 1];
};

/**
 * Kali's 128x32 SSD1306. libDaisy's 128x32 init matches the module, but its Update() starts each page at
 * column 32 (meant for 64x32 panels); Kali's panel starts at column 0. This driver also skips the I2C
 * transfer when nothing on screen changed, which keeps bus traffic (and any buzz it couples into the audio)
 * down.
 */
class OledDriver : public daisy::SSD130xDriver<kScreenWidth, kScreenHeight, BurstI2CTransport>
{
  public:
    static constexpr int kBytes = kScreenWidth * kScreenHeight / 8;

    /** Replace the framebuffer with `frame` (SSD1306 page order, kBytes bytes). */
    void Blit(const uint8_t* frame) { std::memcpy(buffer_, frame, kBytes); }

    /** SSD1306 contrast, 0..255. */
    void SetContrast(uint8_t c)
    {
        transport_.SendCommand(0x81);
        transport_.SendCommand(c);
    }

    void Update()
    {
        if(!dirty_ && std::memcmp(shadow_, buffer_, sizeof(buffer_)) == 0)
            return;
        std::memcpy(shadow_, buffer_, sizeof(buffer_));
        dirty_ = false;
        for(uint8_t page = 0; page < kScreenHeight / 8; page++)
        {
            transport_.SendCommand(0xB0 + page); // page address
            transport_.SendCommand(0x00);        // column, low nibble
            transport_.SendCommand(0x10);        // column, high nibble
            transport_.SendData(&buffer_[kScreenWidth * page], kScreenWidth);
        }
    }

    /** The whole frame, one I2C transaction per byte (diagnostics). */
    void UpdateBytewise()
    {
        std::memcpy(shadow_, buffer_, sizeof(buffer_));
        dirty_ = false;
        for(uint8_t page = 0; page < kScreenHeight / 8; page++)
        {
            transport_.SendCommand(0xB0 + page);
            transport_.SendCommand(0x00);
            transport_.SendCommand(0x10);
            transport_.SendDataBytewise(&buffer_[kScreenWidth * page], kScreenWidth);
        }
    }

  private:
    uint8_t shadow_[kScreenWidth * kScreenHeight / 8] = {};
    bool    dirty_                                     = true;
};

// ------------------------------------------------------------------------------------------------ DAC7554

/**
 * TI DAC7554: 4-channel 12-bit DAC behind CV outs 1-4. 16-bit command words, sent as two bytes, CPOL high,
 * data on the first edge. Command 0b10 = write the channel's register and update its output at once.
 */
class Dac7554
{
  public:
    void Init()
    {
        daisy::SpiHandle::Config c;
        c.periph          = daisy::SpiHandle::Config::Peripheral::SPI_2;
        c.mode            = daisy::SpiHandle::Config::Mode::MASTER;
        c.direction       = daisy::SpiHandle::Config::Direction::TWO_LINES_TX_ONLY;
        c.datasize        = 8;
        c.clock_polarity  = daisy::SpiHandle::Config::ClockPolarity::HIGH;
        c.clock_phase     = daisy::SpiHandle::Config::ClockPhase::ONE_EDGE;
        c.nss             = daisy::SpiHandle::Config::NSS::HARD_OUTPUT;
        c.baud_prescaler  = daisy::SpiHandle::Config::BaudPrescaler::PS_8;
        c.pin_config.sclk = pins::kDacSck;
        c.pin_config.mosi = pins::kDacMosi;
        c.pin_config.miso = Pin(); // not connected; D8 stays free
        c.pin_config.nss  = pins::kDacCs;
        spi_.Init(c);
    }

    /** Write a 12-bit code (0..4095) to channel 0..3 and update that output. Blocking, about 2 bytes of SPI. */
    void Write(int channel, uint16_t code)
    {
        if(code > 4095)
            code = 4095;
        const uint16_t cmd    = (uint16_t)((2u << 14) | ((unsigned)(channel & 3) << 12) | code);
        uint8_t        buf[2] = {(uint8_t)(cmd >> 8), (uint8_t)(cmd & 0xff)};
        spi_.BlockingTransmit(buf, 2, 5);
    }

  private:
    daisy::SpiHandle spi_;
};

// ------------------------------------------------------------------------------------------------ cycle counter

/** The Cortex-M7's DWT cycle counter: CPU clock cycles, for the CPU meter (wraps every ~9 s at 480 MHz). */
struct Cycles
{
    static void Init()
    {
        CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
        DWT->LAR = 0xC5ACCE55; // unlock (the M7 needs this before CYCCNT will count)
        DWT->CYCCNT = 0;
        DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;
    }
    static uint32_t Now() { return DWT->CYCCNT; }
};

// Gate edge timestamps. The gate jacks (SYNC on PG13, FREEZE on PG14) are read once a block
// by ProcessAllControls(), which places an edge only to within the block (1 ms). Here an
// EXTI interrupt stamps each rise with the DWT cycle counter as it happens. The Patch SM's
// input stage inverts, so a gate rising is the pin falling. The interrupt is given
// priority 0 and the SAI DMA streams (the audio callback) are lowered to 1, so a stamp is
// never held up by the callback; the other priority-0 interrupts (ADC, I2C, DAC DMA) can
// now pre-empt the callback too, for the few microseconds each takes.
//
// Call Init() once the audio has started (Cycles::Init() first). The interrupt handler
// (EXTI15_10_IRQHandler, which libDaisy leaves to the default) calls OnInterrupt().
struct GateStamps
{
    static constexpr int kRing = 4; // a few edges per gate between two reads: bounces

    void Init()
    {
        __HAL_RCC_SYSCFG_CLK_ENABLE();
        GPIO_InitTypeDef gi = {};
        gi.Pin              = GPIO_PIN_13 | GPIO_PIN_14;
        gi.Mode             = GPIO_MODE_IT_FALLING; // the gate rising
        gi.Pull             = GPIO_NOPULL;          // as libDaisy's GateIn has it
        gi.Speed            = GPIO_SPEED_FREQ_LOW;
        HAL_GPIO_Init(GPIOG, &gi);
        HAL_NVIC_SetPriority(DMA1_Stream0_IRQn, 1, 0); // SAI1 A and B: the audio callback
        HAL_NVIC_SetPriority(DMA1_Stream1_IRQn, 1, 0);
        HAL_NVIC_SetPriority(EXTI15_10_IRQn, 0, 0);
        HAL_NVIC_EnableIRQ(EXTI15_10_IRQn);
    }

    void OnInterrupt()
    {
        const uint32_t now = DWT->CYCCNT;
        for(int g = 0; g < 2; ++g)
        {
            const uint32_t line = g == 0 ? GPIO_PIN_13 : GPIO_PIN_14;
            if(__HAL_GPIO_EXTI_GET_IT(line) == 0u)
                continue;
            __HAL_GPIO_EXTI_CLEAR_IT(line);
            const uint32_t n = count_[g];
            stamp_[g][n % kRing] = now;
            count_[g]            = n + 1;
        }
    }

    // The first stamp of gate g (0 SYNC, 1 FREEZE) in the cycle window (after, upto]; false
    // if there is none (the edge came too close to the read, or the stamps were missed).
    bool First(int g, uint32_t after, uint32_t upto, uint32_t& out) const
    {
        const uint32_t n     = count_[g];
        const uint32_t span  = upto - after;
        bool           found = false;
        for(int i = 1; i <= kRing && static_cast<uint32_t>(i) <= n; ++i)
        {
            const uint32_t s = stamp_[g][(n - static_cast<uint32_t>(i)) % kRing];
            if(s - after - 1u < span) // after < s <= upto, across the counter's wrap
            {
                out   = s; // older ones overwrite: the first in the window wins
                found = true;
            }
        }
        return found;
    }

  private:
    volatile uint32_t stamp_[2][kRing] = {};
    volatile uint32_t count_[2]        = {};
};

/** MIDI in: USART1 at 31250 baud, 8N1, receive only. An interrupt per byte stamps it with DWT's
 *  cycle counter, into a ring that Read() empties (in the audio callback: one reader). A stamp is
 *  about kByteBits / 31250 s after the byte's start bit: the byte itself.
 *
 *  The pins are the Patch SM's A9 (PB15, RX) or, swapped, A8 (PB14): the only USART1 pins it
 *  brings out. UNCONFIRMED on the module (docs/HARDWARE.md); app/probe.cpp finds out.
 *
 *  libDaisy defines USART1_IRQHandler itself (its uart.o is linked), so Init() puts OnInterrupt's
 *  caller in the vector table, which is in RAM in a BOOT_SRAM build. */
class MidiUart
{
  public:
    static constexpr uint32_t kBaud     = 31250;
    static constexpr float    kByteBits = 9.5f; // the interrupt comes in the middle of the stop bit
    static constexpr uint32_t kRing     = 64;   // 20 ms of bytes

    struct Byte
    {
        uint32_t cycles;
        uint8_t  value;
    };

    MidiUart() {}

    /** handler: a plain function that calls OnInterrupt(). swap: receive on A8. invert: idle low. */
    void Init(void (*handler)(), bool swap = false, bool invert = false)
    {
        HAL_NVIC_DisableIRQ(USART1_IRQn);
        __HAL_RCC_GPIOB_CLK_ENABLE();
        __HAL_RCC_USART1_CLK_ENABLE();
        USART1->CR1 = 0; // off while it is set up

        GPIO_InitTypeDef gi = {};
        gi.Pull             = invert ? GPIO_PULLDOWN : GPIO_PULLUP; // nothing wired: the line idles
        gi.Speed            = GPIO_SPEED_FREQ_LOW;
        gi.Mode             = GPIO_MODE_INPUT; // the pin not used
        gi.Pin              = swap ? GPIO_PIN_15 : GPIO_PIN_14;
        HAL_GPIO_Init(GPIOB, &gi);
        gi.Mode      = GPIO_MODE_AF_PP;
        gi.Alternate = GPIO_AF4_USART1;
        gi.Pin       = swap ? GPIO_PIN_14 : GPIO_PIN_15;
        HAL_GPIO_Init(GPIOB, &gi);

        USART1->CR2 = (swap ? USART_CR2_SWAP : 0u) | (invert ? USART_CR2_RXINV : 0u);
        USART1->CR3 = 0;
        // libDaisy clocks USART1 and 6 from PCLK2 (the HAL can't name that clock: it answers 0)
        USART1->BRR = (HAL_RCC_GetPCLK2Freq() + kBaud / 2) / kBaud;
        USART1->ICR = USART_ICR_ORECF | USART_ICR_FECF | USART_ICR_NECF | USART_ICR_PECF;
        errors_     = 0;
        read_       = write_;

        NVIC_SetVector(USART1_IRQn, reinterpret_cast<uint32_t>(handler));
        SCB_CleanDCache();
        __DSB();
        __ISB();
        HAL_NVIC_SetPriority(USART1_IRQn, 0, 0); // over the audio (GateStamps lowers that to 1)
        USART1->CR1 = USART_CR1_UE | USART_CR1_RE | USART_CR1_RXNEIE_RXFNEIE;
        HAL_NVIC_EnableIRQ(USART1_IRQn);
    }

    void OnInterrupt()
    {
        const uint32_t now = DWT->CYCCNT;
        const uint32_t isr = USART1->ISR;
        USART1->ICR        = USART_ICR_ORECF | USART_ICR_FECF | USART_ICR_NECF | USART_ICR_PECF;
        if((isr & USART_ISR_RXNE_RXFNE) == 0u)
            return;
        const auto b = static_cast<uint8_t>(USART1->RDR);
        if((isr & USART_ISR_FE) != 0u)
        {
            errors_ = errors_ + 1; // not a byte: noise, or the wrong pin or polarity
            return;
        }
        const uint32_t w = write_;
        if(w - read_ >= kRing)
            return; // the reader has stopped
        ring_[w % kRing] = Byte{now, b};
        __DMB();
        write_ = w + 1;
    }

    bool Read(Byte& out)
    {
        const uint32_t r = read_;
        if(r == write_)
            return false;
        __DMB();
        out   = ring_[r % kRing];
        read_ = r + 1;
        return true;
    }

    uint32_t Errors() const { return errors_; } // framing errors since Init

  private:
    Byte              ring_[kRing] = {};
    volatile uint32_t write_ = 0, read_ = 0, errors_ = 0;
};

// ------------------------------------------------------------------------------------------------ the board

class Kali
{
  public:
    DaisyPatchSM   som;                // the Patch SM: audio, ADCs, gates, its own DAC, SDRAM, QSPI
    OledDriver     display;            // 128x32 OLED: Blit() a frame, then Update()
    daisy::Encoder encoder[ENC_LAST];  // debounced in ProcessAllControls()

    /** Bring up everything. Audio is not started: call StartAudio() when ready. */
    void Init(size_t block_size = 48,
              daisy::SaiHandle::Config::SampleRate sample_rate
              = daisy::SaiHandle::Config::SampleRate::SAI_48KHZ)
    {
        som.Init(); // also starts the control ADCs and the Patch SM DAC
        som.SetAudioBlockSize(block_size);
        som.SetAudioSampleRate(sample_rate);

        OledDriver::Config dc;
        dc.transport_config.i2c_address = pins::kOledAddress;
        display.Init(dc);

        const float rate = som.AudioCallbackRate();
        encoder[ENC_LEFT].Init(pins::kEncLeftA, pins::kEncLeftB, pins::kEncLeftClick, rate);
        encoder[ENC_RIGHT].Init(pins::kEncRightA, pins::kEncRightB, pins::kEncRightClick, rate);

        dac_.Init(); // must come after som.Init(), which set D9 up as an analog input (ADC_11)

        for(int o = 0; o < CV_OUT_LAST; o++)
        {
            cvCode_[o] = 0xffff; // force the first write
            SetCvOut(o, 0.f);
        }
        for(int c = 0; c < CLOCK_LAST; c++)
            SetClockOut(c, false);
    }

    void StartAudio(daisy::AudioHandle::AudioCallback cb) { som.StartAudio(cb); }
    float AudioSampleRate() { return som.AudioSampleRate(); }
    size_t AudioBlockSize() { return som.AudioBlockSize(); }
    float AudioCallbackRate() { return som.AudioCallbackRate(); }

    /** Read and filter every control and debounce the encoders. Call once at the top of the audio callback. */
    void ProcessAllControls()
    {
        som.ProcessAllControls();
        for(int e = 0; e < ENC_LAST; e++)
        {
            encoder[e].Debounce();
            turns_[e] = turns_[e] + encoder[e].Increment();
            if(encoder[e].RisingEdge())
                clicks_[e] = clicks_[e] + 1;
        }
        for(int b = 0; b < BUTTON_LAST; b++)
        {
            const bool s = GetButton(b);
            if(s && !buttonLast_[b])
                presses_[b] = presses_[b] + 1;
            buttonLast_[b] = s;
        }
    }

    // ---- inputs

    /**
     * Big knob k with nothing patched: 0..1, fully left to fully right. Each knob is a passive attenuator
     * on its CV jack, normalled to +5 V, so this is the 0..+5 V the CV input sees, rescaled so every knob
     * reaches exactly 0 and 1 (see kKnobZeroVolts / kKnobFullVolts). Clamped, so a patched negative CV
     * reads 0: use GetKnobCv() for patched jacks.
     */
    float GetKnob(int k)
    {
        const float v = (5.f * GetKnobCv(k) - kKnobZeroVolts) * (1.f / (kKnobFullVolts - kKnobZeroVolts));
        return v < 0.f ? 0.f : (v > 1.f ? 1.f : v);
    }

    /**
     * The CV input behind big knob k, as libDaisy scales it: -1..+1 for -5..+5 V, smoothed. Patched, this
     * is knob x CV / 5 V, so a bipolar CV reads negative (not rectified). Unpatched it is about 0..+1.
     */
    float GetKnobCv(int k) { return som.GetAdcValue(daisy::patch_sm::CV_1 + k); }

    /**
     * Raw 16-bit reading of Patch SM ADC channel ch (daisy::patch_sm::CV_1 .. ADC_12), before libDaisy's
     * scaling and smoothing. For the CV inputs 0 V reads about 32768; the input stage inverts, so +5 V reads
     * near 0 and -5 V near 65535.
     */
    uint16_t GetAdcRaw(int ch) { return som.adc.Get((uint8_t)ch); }

    /** Small knob m, 0..1. */
    float GetMini(int m) { return som.GetAdcValue(daisy::patch_sm::ADC_9 + m); }

    /** True while button b is held or its gate jack is high. */
    bool GetButton(int b) { return b == BUTTON_SYNC ? som.gate_in_1.State() : som.gate_in_2.State(); }

    // ---- events for the main loop (each call returns what happened since the last call)

    int32_t TakeEncoderTurns(int e) { return Take(turns_[e], turnsSeen_[e]); }
    int32_t TakeEncoderClicks(int e) { return Take(clicks_[e], clicksSeen_[e]); }
    int32_t TakeButtonPresses(int b) { return Take(presses_[b], pressesSeen_[b]); }

    // ---- outputs

    /**
     * Set CV out o to `volts` at the jack (-5..+5, clamped). Kali's output stages invert, so the code is
     * flipped here: higher volts really are higher. Outs 1-4 only go over SPI when the code changes.
     */
    void SetCvOut(int o, float volts)
    {
        if(volts < kCvOutMinVolts)
            volts = kCvOutMinVolts;
        else if(volts > kCvOutMaxVolts)
            volts = kCvOutMaxVolts;
        if(o < CV_OUT_5)
        {
            float f = 2048.f - volts * kDac7554CodesPerVolt + 0.5f;
            f       = f < 0.f ? 0.f : (f > 4095.f ? 4095.f : f);
            const uint16_t code = (uint16_t)f;
            if(code != cvCode_[o])
            {
                cvCode_[o] = code;
                dac_.Write(o, code);
            }
        }
        else
        {
            // Patch SM DAC takes 0..5 V; Kali's stage maps 0 V -> +5 V and 5 V -> -5 V
            som.WriteCvOut(o == CV_OUT_5 ? daisy::patch_sm::CV_OUT_1 : daisy::patch_sm::CV_OUT_2,
                           2.5f - 0.5f * volts);
        }
    }

    /** Clock out c high (about +5 V, LED on) or low. */
    void SetClockOut(int c, bool high) { (c == CLOCK_L ? som.gate_out_1 : som.gate_out_2).Write(high); }

    /**
     * Reboot into a bootloader for a firmware upload. Builds for the Daisy bootloader (APP_TYPE BOOT_SRAM or
     * BOOT_QSPI) wait in the Daisy bootloader; internal-flash builds (BOOT_NONE) go to the STM32 system DFU.
     */
    void EnterBootloader()
    {
#ifdef BOOT_APP
        daisy::System::ResetToBootloader(daisy::System::BootloaderMode::DAISY_INFINITE_TIMEOUT);
#else
        daisy::System::ResetToBootloader(daisy::System::BootloaderMode::STM);
#endif
    }

  private:
    // DAC7554 codes per volt at the jack, as used by the KALI SMASH firmware (about +-5 V full scale).
    static constexpr float kDac7554CodesPerVolt = 409.4f;

    static int32_t Take(volatile int32_t& count, int32_t& seen)
    {
        const int32_t now = count, d = now - seen;
        seen = now;
        return d;
    }

    Dac7554 dac_;
    uint16_t cvCode_[CV_OUT_LAST] = {};

    // written only by ProcessAllControls() (audio callback), read by the main loop
    volatile int32_t turns_[ENC_LAST]      = {};
    volatile int32_t clicks_[ENC_LAST]     = {};
    volatile int32_t presses_[BUTTON_LAST] = {};
    int32_t          turnsSeen_[ENC_LAST] = {}, clicksSeen_[ENC_LAST] = {}, pressesSeen_[BUTTON_LAST] = {};
    bool             buttonLast_[BUTTON_LAST] = {};
};

} // namespace kali

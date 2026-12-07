// Pollen firmware: the UI's canvas to the OLED. The canvas uses the SSD1306's own page
// order, so a frame is one copy; the driver skips pages that haven't changed since the
// last Update(), and sends each changed page as one I2C transaction (BurstI2CTransport).
#include "app/app.h"

namespace pollen::app
{
static_assert(kali::OledDriver::kBytes == sizeof(ui::Canvas), "canvas and OLED framebuffer differ");

void ShowFrame(const ui::Canvas& c)
{
    hw.display.Blit(c.Data());
    hw.display.Update();
}

void ShowFrameBytewise(const ui::Canvas& c)
{
    hw.display.Blit(c.Data());
    hw.display.UpdateBytewise();
}

void SetBrightness(int32_t level)
{
    // 1-16 -> SSD1306 contrast 15..255.
    const int32_t c = (level < 1 ? 1 : level > 16 ? 16 : level) * 16 - 1;
    hw.display.SetContrast(static_cast<uint8_t>(c));
}

} // namespace pollen::app

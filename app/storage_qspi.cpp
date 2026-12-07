// Pollen firmware: core::Storage's flash, 64 KB of the Patch SM's QSPI chip at 0x7E0000,
// clear of the chip's last bytes (see QspiFlash::kBase in app.h).
//
// The chip is memory-mapped at 0x90000000, so Read() is a pointer. Erase and Write take
// the chip out of memory-mapped mode while they run (libDaisy does this), which is safe
// because the firmware runs from SRAM (BOOT_SRAM) and the audio callback never reads
// QSPI. They block the main loop: about 30-50 ms for a sector erase. Afterwards the
// D-cache still holds the old bytes, so the sector is invalidated.
#include "app/app.h"

namespace pollen::app
{
namespace
{
    constexpr uint32_t kMapped = 0x90000000;

    uint32_t Offset(int sector) { return QspiFlash::kBase + static_cast<uint32_t>(sector) * QspiFlash::kSectorSize; }

    void Invalidate(int sector)
    {
        SCB_InvalidateDCache_by_Addr(reinterpret_cast<uint32_t*>(kMapped + Offset(sector)), QspiFlash::kSectorSize);
    }
} // namespace

const uint8_t* QspiFlash::Read(int sector) const
{
    return static_cast<const uint8_t*>(hw.som.qspi.GetData(Offset(sector)));
}

bool QspiFlash::Erase(int sector)
{
    if(sector < 0 || sector >= kSectors)
        return false;
    const uint32_t a  = Offset(sector);
    const bool     ok = hw.som.qspi.Erase(a, a + kSectorSize) == daisy::QSPIHandle::Result::OK;
    Invalidate(sector);
    return ok;
}

bool QspiFlash::Write(int sector, int offset, const uint8_t* data, int n)
{
    if(sector < 0 || sector >= kSectors || offset < 0 || n < 0 || offset + n > kSectorSize)
        return false;
    if(n == 0)
        return true;
    // libDaisy takes a non-const buffer but only reads it.
    const bool ok = hw.som.qspi.Write(Offset(sector) + static_cast<uint32_t>(offset), static_cast<uint32_t>(n),
                                      const_cast<uint8_t*>(data))
                    == daisy::QSPIHandle::Result::OK;
    Invalidate(sector);
    return ok;
}

} // namespace pollen::app

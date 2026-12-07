// Pollen host tests: a NOR flash in RAM that can lose power mid-operation.
//
// Erase sets a sector to 0xFF; Write can only clear bits (a write that would set one is
// counted as a NOR violation: the storage code must erase first). With a budget, every
// byte erased or written spends one unit; when it runs out the operation stops part-way,
// the byte it was on is left half-done (random bits), and every later call fails, as if
// the power had gone. A new Storage on the same memory is the next power-up.
#pragma once
#include <cstdint>
#include <cstring>

namespace test
{
struct FakeFlash
{
    static constexpr int kSectorSize = 4096;
    static constexpr int kSectors    = 16;

    uint8_t  mem[kSectors * kSectorSize];
    long     budget         = -1; // byte operations left before the cut; -1: no cut
    bool     dead           = false;
    int      nor_violations = 0;
    int      erases         = 0;
    uint32_t rng            = 12345;

    FakeFlash() { std::memset(mem, 0xFF, sizeof(mem)); }

    const uint8_t* Read(int sector) const { return mem + sector * kSectorSize; }

    bool Erase(int sector)
    {
        if(dead)
            return false;
        uint8_t* p = mem + sector * kSectorSize;
        int      n = Spend(kSectorSize);
        std::memset(p, 0xFF, static_cast<size_t>(n));
        ++erases;
        if(n < kSectorSize)
        {
            p[n] |= static_cast<uint8_t>(Rand()); // half-erased
            return false;
        }
        return true;
    }

    bool Write(int sector, int offset, const uint8_t* d, int len)
    {
        if(dead)
            return false;
        uint8_t* p = mem + sector * kSectorSize + offset;
        int      n = Spend(len);
        for(int i = 0; i < n; ++i)
        {
            if((p[i] & d[i]) != d[i])
                ++nor_violations;
            p[i] &= d[i];
        }
        if(n < len)
        {
            p[n] &= static_cast<uint8_t>(d[n] | Rand()); // half-written
            return false;
        }
        return true;
    }

    // Power comes back: no budget, working again.
    void PowerUp()
    {
        budget = -1;
        dead   = false;
    }

  private:
    int Spend(int want)
    {
        if(dead)
            return 0;
        if(budget < 0)
            return want;
        if(budget >= want)
        {
            budget -= want;
            return want;
        }
        const int n = static_cast<int>(budget);
        budget      = 0;
        dead        = true;
        return n;
    }
    uint32_t Rand()
    {
        rng = rng * 1664525u + 1013904223u;
        return rng >> 24;
    }
};
} // namespace test

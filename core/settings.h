// Pollen core: the saved state and the user presets in flash. Platform-free.
//
// Layout (ARCHITECTURE.md, Storage): 64 KB of QSPI as sixteen 4 KB sectors.
//   0-5    current-settings ring: each save goes to the next sector, sequence + 1;
//          at power-up the newest valid record wins
//   6-13   user presets U1-U16, two per sector (halves at 0 and 2048)
//   14     reference traces (M4)
//   15     spare: the journal that makes a preset write safe against a power cut
//
// Record: a 20-byte header, then (id, value) pairs, 8 bytes each. A preset or the settings
// may end with a target's pairs (core/target.h: ids from 0x7F00), which firmware from
// before M7 skips as unknown ids. The settings also end with the learnt MIDI CCs (kMidiId0 on,
// one pair each, only those in use), skipped by older firmware the same way.
//   magic 'POLN' | version u16 | kind u8 | slot u8 | sequence u32 | count u16 |
//   origin u8 | 0 | CRC-32 of the header (CRC field zero) and the pairs
// Unknown ids are skipped and missing ones keep their defaults, so adding a parameter
// never invalidates a save. A record only sets what its kind may hold: the settings
// record the SAVED parameters, a preset the PRESET ones.
//
// A preset write rewrites a whole sector, which also holds the neighbouring slot. So the
// new sector image goes to the spare sector first, with a footer (target, CRC) written
// last as the commit; then the target is erased and written; then the spare is erased.
// At power-up a committed spare that doesn't match its target is copied over it. A cut at
// any point leaves both slots of the pair valid, old or new.
//
// Flash is any type with:
//   static constexpr int kSectorSize (4096), kSectors (16)
//   const uint8_t* Read(int sector) const      the sector's bytes (memory-mapped QSPI)
//   bool Erase(int sector)                     all bytes to 0xFF
//   bool Write(int sector, int offset, const uint8_t* data, int n)   NOR: only clears bits
#pragma once
#include <cstdint>
#include <cstring>
#include "core/midi.h"
#include "core/params.h"
#include "core/target.h"

namespace pollen::core
{
constexpr uint32_t kRecordMagic   = 0x4E4C4F50u; // 'POLN' little-endian
constexpr uint16_t kFormatVersion = 1;
constexpr int      kHeaderBytes   = 20;
constexpr int      kPairBytes     = 8;
constexpr int      kRingSectors   = 6;
constexpr int      kPresetSector0 = 6;
constexpr int      kUserSlots     = 16;
constexpr int      kSpareSector   = 15;
constexpr int      kSector        = 4096;
constexpr int      kHalf          = kSector / 2;
constexpr int      kFooterAt      = kSector - 8; // journal commit: magic u16, target u16, CRC u32
constexpr uint16_t kJournalMagic  = 0x4A50u;      // 'PJ'
constexpr int      kAutosaveMs    = 3000;
constexpr int      kAutosaveMaxMs = 300000;
constexpr int      kRefSector     = 14;
constexpr int      kRefStride     = 1024; // R1-R4 at 0, 1024, 2048, 3072
constexpr int      kRefColumns    = 128;
constexpr int      kRefPairs      = 17;   // the payload in 8-byte units: level i16, 0 i16, 0 u32, 128 shape bytes

constexpr uint16_t kMidiId0       = 0x7E00; // the learnt CCs' pairs (core::MidiMap::Word)

static_assert(kHeaderBytes + (kNumParams + target::kPairs) * kPairBytes <= kHalf - 8,
              "a preset record and its target fit half a sector");
static_assert(kHeaderBytes + (kNumParams + target::kPairs + MidiMap::kSize) * kPairBytes <= kSector,
              "the settings, their target and a full MIDI map fit a sector");
static_assert(kMidiId0 + MidiMap::kSize <= target::kId0, "the MIDI map's ids and the target's are apart");

enum class RecordKind : uint8_t
{
    kSettings = 1,
    kPreset   = 2,
    kReference = 3, // a SCOPE reference trace (M4)
};

// CRC-32 (IEEE 802.3, reflected, as zlib), bitwise: records are small and rare.
inline uint32_t Crc32(const uint8_t* p, int n, uint32_t crc = 0)
{
    crc = ~crc;
    for(int i = 0; i < n; ++i)
    {
        crc ^= p[i];
        for(int k = 0; k < 8; ++k)
            crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1u)));
    }
    return ~crc;
}

namespace rec
{
    inline void Put16(uint8_t* p, uint16_t v) { std::memcpy(p, &v, 2); }
    inline void Put32(uint8_t* p, uint32_t v) { std::memcpy(p, &v, 4); }
    inline uint16_t Get16(const uint8_t* p)
    {
        uint16_t v;
        std::memcpy(&v, p, 2);
        return v;
    }
    inline uint32_t Get32(const uint8_t* p)
    {
        uint32_t v;
        std::memcpy(&v, p, 4);
        return v;
    }
    constexpr uint16_t MaskFor(RecordKind k) { return k == RecordKind::kSettings ? flag::kSaved : flag::kPreset; }
} // namespace rec

struct RecordInfo
{
    RecordKind kind     = RecordKind::kSettings;
    uint8_t    slot     = 0;
    uint8_t    origin   = 0; // presets: the factory preset it started from (1-8), 0 for INIT
    uint16_t   version  = 0;
    uint32_t   sequence = 0;
    int        bytes    = 0;
};

// Writes a record of every parameter the kind holds; returns its size in bytes.
// With a valid `target`, its pairs follow the parameters', then a `midi` map's.
inline int Encode(const ParamSet& p, RecordKind kind, uint8_t slot, uint32_t sequence, uint8_t origin, uint8_t* out,
                  int capacity, const Target* tgt = nullptr, const MidiMap* midi = nullptr)
{
    const uint16_t mask  = rec::MaskFor(kind);
    const bool     with  = tgt && tgt->valid;
    int            count = with ? target::kPairs : 0;
    for(int i = 0; i < kNumParams; ++i)
        count += (Def(i).flags & mask) ? 1 : 0;
    uint32_t  cc[MidiMap::kSize];
    int       ccs = 0;
    for(int i = 0; midi && i < MidiMap::kSize; ++i)
        if(const uint32_t w = midi->Word(i))
            cc[ccs++] = w;
    count += ccs;
    const int bytes = kHeaderBytes + count * kPairBytes;
    if(bytes > capacity)
        return 0;
    rec::Put32(out + 0, kRecordMagic);
    rec::Put16(out + 4, kFormatVersion);
    out[6] = static_cast<uint8_t>(kind);
    out[7] = slot;
    rec::Put32(out + 8, sequence);
    rec::Put16(out + 12, static_cast<uint16_t>(count));
    out[14] = origin;
    out[15] = 0;
    rec::Put32(out + 16, 0);
    uint8_t* q = out + kHeaderBytes;
    for(int i = 0; i < kNumParams; ++i)
        if(Def(i).flags & mask)
        {
            rec::Put16(q, static_cast<uint16_t>(i));
            rec::Put16(q + 2, 0);
            rec::Put32(q + 4, static_cast<uint32_t>(p.raw[i]));
            q += kPairBytes;
        }
    if(with)
    {
        uint8_t v[target::kPairs][4];
        target::Pack(*tgt, v);
        for(int k = 0; k < target::kPairs; ++k, q += kPairBytes)
        {
            rec::Put16(q, static_cast<uint16_t>(target::kId0 + k));
            rec::Put16(q + 2, 0);
            std::memcpy(q + 4, v[k], 4);
        }
    }
    for(int k = 0; k < ccs; ++k, q += kPairBytes)
    {
        rec::Put16(q, static_cast<uint16_t>(kMidiId0 + k));
        rec::Put16(q + 2, 0);
        rec::Put32(q + 4, cc[k]);
    }
    rec::Put32(out + 16, Crc32(out, bytes));
    return bytes;
}

// Checks a record; true and its header in `info` if it is whole.
inline bool Check(const uint8_t* in, int capacity, RecordInfo& info)
{
    if(capacity < kHeaderBytes || rec::Get32(in) != kRecordMagic)
        return false;
    const uint16_t version = rec::Get16(in + 4);
    const int      bytes   = kHeaderBytes + rec::Get16(in + 12) * kPairBytes;
    if(version == 0 || version > kFormatVersion || bytes > capacity)
        return false;
    uint8_t head[kHeaderBytes];
    std::memcpy(head, in, kHeaderBytes);
    rec::Put32(head + 16, 0);
    const uint32_t crc = Crc32(in + kHeaderBytes, bytes - kHeaderBytes, Crc32(head, kHeaderBytes));
    if(crc != rec::Get32(in + 16))
        return false;
    info.kind     = static_cast<RecordKind>(in[6]);
    info.slot     = in[7];
    info.sequence = rec::Get32(in + 8);
    info.origin   = in[14];
    info.version  = version;
    info.bytes    = bytes;
    return info.kind == RecordKind::kSettings || info.kind == RecordKind::kPreset || info.kind == RecordKind::kReference;
}

// Applies a checked record's values to `p` (clamped), only those its kind may hold. With
// `target`: the record's target, or an invalid one (NO TARGET) if it has none. With `midi`:
// the record's learnt CCs, and no others.
inline void Decode(const uint8_t* in, const RecordInfo& info, ParamSet& p, Target* tgt = nullptr,
                   MidiMap* midi = nullptr)
{
    if(midi)
        midi->Clear();
    const uint16_t mask  = rec::MaskFor(info.kind);
    const int      count = (info.bytes - kHeaderBytes) / kPairBytes;
    target::Reader tr;
    for(int k = 0; k < count; ++k)
    {
        const uint8_t* q  = in + kHeaderBytes + k * kPairBytes;
        const int      id = rec::Get16(q);
        if(id < kNumParams && (Def(id).flags & mask))
            p.Set(static_cast<ParamId>(id), static_cast<int32_t>(rec::Get32(q + 4)));
        else if(id >= kMidiId0 && id < kMidiId0 + MidiMap::kSize)
        {
            if(midi)
                midi->Load(id - kMidiId0, rec::Get32(q + 4));
        }
        else
            tr.Take(static_cast<uint16_t>(id), q + 4);
    }
    if(tgt)
    {
        *tgt = Target();
        tr.Done(*tgt);
    }
}

// Sets every parameter a preset holds to its default (a preset load starts from here, so
// a parameter missing from an older preset takes its default, not the last sound's).
inline void PresetDefaults(ParamSet& p)
{
    for(int i = 0; i < kNumParams; ++i)
        if(Def(i).flags & flag::kPreset)
            p.raw[i] = Def(i).def;
}

enum class BootState
{
    kRestored, // the newest valid record
    kBlank,    // nothing saved yet (new module): defaults, quietly
    kReset,    // records there but none valid: defaults, with the SETTINGS RESET notice
};

template <typename Flash>
class Storage
{
  public:
    static_assert(Flash::kSectorSize == kSector && Flash::kSectors == 16, "Pollen's 64 KB storage area");

    explicit Storage(Flash& flash) : flash_(flash) {}

    // At power-up: finish an interrupted preset write, then read the newest settings
    // record into `out` (from defaults), else defaults.
    BootState Boot(ParamSet& out, Target* tgt = nullptr, MidiMap* midi = nullptr)
    {
        if(midi)
            midi->Clear();
        if(tgt)
            *tgt = Target();
        RecoverJournal();
        out.Defaults();
        newest_ = -1;
        seq_    = 0;
        bool any_written = false;
        for(int s = 0; s < kRingSectors; ++s)
        {
            const uint8_t* d = flash_.Read(s);
            RecordInfo     info;
            if(Check(d, kSector, info) && info.kind == RecordKind::kSettings)
            {
                if(newest_ < 0 || info.sequence > seq_)
                {
                    newest_ = s;
                    seq_    = info.sequence;
                }
            }
            else if(!Blank(d, kSector))
                any_written = true;
        }
        if(newest_ < 0)
            return any_written ? BootState::kReset : BootState::kBlank;
        RecordInfo info;
        Check(flash_.Read(newest_), kSector, info);
        Decode(flash_.Read(newest_), info, out, tgt, midi);
        return BootState::kRestored;
    }

    // Writes the state to the next ring sector. False if the flash refused (the
    // previous record stays the newest).
    bool SaveSettings(const ParamSet& p, const Target* tgt = nullptr, const MidiMap* midi = nullptr)
    {
        const int len = Encode(p, RecordKind::kSettings, 0, seq_ + 1, 0, buf_, kSector, tgt, midi);
        const int s   = (newest_ + 1) % kRingSectors;
        if(len == 0 || !flash_.Erase(s) || !flash_.Write(s, 0, buf_, len))
            return false;
        newest_ = s;
        ++seq_;
        return true;
    }

    // User slots 0-15 (U1-U16). `origin`: the factory preset it started from, 0 for INIT.
    bool SavePreset(int slot, const ParamSet& p, uint8_t origin, const Target* tgt = nullptr)
    {
        if(slot < 0 || slot >= kUserSlots)
            return false;
        const int target = kPresetSector0 + slot / 2, half = (slot % 2) * kHalf;
        std::memcpy(buf_, flash_.Read(target), kSector);
        std::memset(buf_ + half, 0xFF, kHalf);
        std::memset(buf_ + kFooterAt, 0xFF, kSector - kFooterAt);
        if(Encode(p, RecordKind::kPreset, static_cast<uint8_t>(slot), 0, origin, buf_ + half, kHalf - 8, tgt) == 0)
            return false;
        return JournalWrite(target);
    }

    // SCOPE reference slots 0-3 (R1-R4), in sector 14 through the same journal as the
    // presets, so a power cut leaves every slot old or new. `shape`: 128 columns in 0.5 dB
    // steps about `level` (0.1 dB). clear: empty the slot.
    bool SaveReference(int slot, const int8_t* shape, int16_t level, bool clear = false)
    {
        if(slot < 0 || slot >= 4)
            return false;
        std::memcpy(buf_, flash_.Read(kRefSector), kSector);
        uint8_t* at = buf_ + slot * kRefStride;
        std::memset(at, 0xFF, kRefStride);
        std::memset(buf_ + kFooterAt, 0xFF, kSector - kFooterAt);
        if(!clear)
        {
            const int bytes = kHeaderBytes + kRefPairs * kPairBytes;
            std::memset(at, 0, bytes);
            rec::Put32(at + 0, kRecordMagic);
            rec::Put16(at + 4, kFormatVersion);
            at[6] = static_cast<uint8_t>(RecordKind::kReference);
            at[7] = static_cast<uint8_t>(slot);
            rec::Put16(at + 12, static_cast<uint16_t>(kRefPairs));
            rec::Put16(at + kHeaderBytes, static_cast<uint16_t>(level));
            std::memcpy(at + kHeaderBytes + 8, shape, kRefColumns);
            rec::Put32(at + 16, Crc32(at, bytes));
        }
        return JournalWrite(kRefSector);
    }

    bool LoadReference(int slot, int8_t* shape, int16_t& level) const
    {
        if(slot < 0 || slot >= 4)
            return false;
        const uint8_t* d = flash_.Read(kRefSector) + slot * kRefStride;
        RecordInfo     info;
        if(!Check(d, kRefStride - 8, info) || info.kind != RecordKind::kReference || info.slot != slot
           || info.bytes != kHeaderBytes + kRefPairs * kPairBytes)
            return false;
        level = static_cast<int16_t>(rec::Get16(d + kHeaderBytes));
        std::memcpy(shape, d + kHeaderBytes + 8, kRefColumns);
        return true;
    }

    // Is the user slot in use, and what did it start from?
    bool PresetInfo(int slot, RecordInfo& info) const
    {
        if(slot < 0 || slot >= kUserSlots)
            return false;
        const uint8_t* d = flash_.Read(kPresetSector0 + slot / 2) + (slot % 2) * kHalf;
        return Check(d, kHalf - 8, info) && info.kind == RecordKind::kPreset && info.slot == slot;
    }

    // Loads a user preset over `p`: the sound from the preset (missing values at their
    // defaults), everything else as it was. False (and `p` untouched) if the slot is empty.
    // With `target`: the preset's target (invalid: the preset has none).
    bool LoadPreset(int slot, ParamSet& p, Target* tgt = nullptr) const
    {
        RecordInfo info;
        if(!PresetInfo(slot, info))
            return false;
        PresetDefaults(p);
        Decode(flash_.Read(kPresetSector0 + slot / 2) + (slot % 2) * kHalf, info, p, tgt);
        return true;
    }

  private:
    // buf_ (a whole sector image) to `target`: the spare first, committed by its footer,
    // then the target, then the spare erased. RecoverJournal finishes a cut one.
    bool JournalWrite(int target)
    {
        uint8_t footer[8];
        rec::Put16(footer, kJournalMagic);
        rec::Put16(footer + 2, static_cast<uint16_t>(target));
        rec::Put32(footer + 4, Crc32(buf_, kFooterAt));
        return flash_.Erase(kSpareSector) && flash_.Write(kSpareSector, 0, buf_, kFooterAt)
               && flash_.Write(kSpareSector, kFooterAt, footer, 8) // the commit
               && flash_.Erase(target) && flash_.Write(target, 0, buf_, kFooterAt) && flash_.Erase(kSpareSector);
    }

    static bool Blank(const uint8_t* d, int n)
    {
        for(int i = 0; i < n; ++i)
            if(d[i] != 0xFF)
                return false;
        return true;
    }

    void RecoverJournal()
    {
        const uint8_t* j = flash_.Read(kSpareSector);
        if(Blank(j, kSector))
            return;
        const int target = rec::Get16(j + kFooterAt + 2);
        const bool committed = rec::Get16(j + kFooterAt) == kJournalMagic && target >= kPresetSector0
                               && (target < kPresetSector0 + kUserSlots / 2 || target == kRefSector)
                               && rec::Get32(j + kFooterAt + 4) == Crc32(j, kFooterAt);
        if(committed)
        {
            const uint8_t* t = flash_.Read(target);
            if(std::memcmp(t, j, kFooterAt) != 0 || !Blank(t + kFooterAt, kSector - kFooterAt))
            {
                std::memcpy(buf_, j, kFooterAt);
                if(!flash_.Erase(target) || !flash_.Write(target, 0, buf_, kFooterAt))
                    return; // try again at the next power-up; the journal stays
            }
        }
        flash_.Erase(kSpareSector);
    }

    Flash&   flash_;
    int      newest_ = -1;
    uint32_t seq_    = 0;
    uint8_t  buf_[kSector];
};

// Autosave: due once the edit count has stopped changing for 3 s; or, if it never does (a
// sequencer sending CCs without a pause), kAutosaveMaxMs after the first unsaved edit, so the
// other edits aren't lost. Seldom, for the flash: 5 minutes apart, 8 hours a day, the ring's
// six sectors take 100,000 erases each in about 17 years.
class Autosave
{
  public:
    Autosave() {}

    // Call from the main loop. True when a save is due; then call Saved().
    bool Tick(uint32_t now_ms, uint32_t edits)
    {
        if(edits != seen_)
        {
            if(seen_ == saved_)
                first_ = now_ms;
            seen_    = edits;
            changed_ = now_ms;
        }
        return seen_ != saved_
               && (now_ms - changed_ >= static_cast<uint32_t>(kAutosaveMs)
                   || now_ms - first_ >= static_cast<uint32_t>(kAutosaveMaxMs));
    }
    void Saved() { saved_ = seen_; }
    // At power-up: nothing to save until something is edited.
    void Reset(uint32_t edits)
    {
        seen_ = saved_ = edits;
    }

  private:
    uint32_t seen_ = 0, saved_ = 0, changed_ = 0, first_ = 0;
};

} // namespace pollen::core

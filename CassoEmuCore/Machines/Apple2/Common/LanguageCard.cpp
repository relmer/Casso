#include "Pch.h"

#include "Machines/Apple2/Common/LanguageCard.h"
#include "Core/DramPowerOnPattern.h"
#include "Devices/IMmu.h"
#include "Core/Prng.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Memory map constants
//
////////////////////////////////////////////////////////////////////////////////

static constexpr Word  kLc4KSize           = 0x1000;
static constexpr Word  kLcHighSize         = 0x2000;
static constexpr Word  kLcRomDataSize      = 0x3000;

//  Where bank 2 and $E000-$FFFF are in a RAM of LanguageCard::kAuxRamSize.
static constexpr Word  kAuxBank2Offset     = 0x1000;
static constexpr Word  kAuxHighOffset      = 0x2000;
static constexpr Word  kLcWindowStart      = 0xD000;
static constexpr Word  kLcBank2Last        = 0xDFFF;
static constexpr Word  kLcHighStart        = 0xE000;
static constexpr Word  kLcWindowLast       = 0xFFFF;

static constexpr Byte  kSwitchOddMask      = 0x01;
static constexpr Byte  kSwitchBankMask     = 0x08;
static constexpr Byte  kSwitchReadBitsMask = 0x03;
static constexpr Byte  kSwitchReadRamA     = 0x00;
static constexpr Byte  kSwitchReadRamB     = 0x03;
static constexpr int   kPreWriteArmTarget  = 2;





////////////////////////////////////////////////////////////////////////////////
//
//  LanguageCard
//
//  The six 4 KiB / 8 KiB buffers below hold all LC RAM. The four-bank
//  layout (main bank1 / main bank2 / main high; plus
//  aux variants for the //e). Buffers are heap-allocated so they survive
//  Reset() — destroying RAM on reset is audit C7 (CRITICAL) and is the bug
//  this rewrite fixes.
//
////////////////////////////////////////////////////////////////////////////////

LanguageCard::LanguageCard (MemoryBus & bus)
    : m_bus           (bus),
      m_ramBank1Main  (kLc4KSize,   0),
      m_ramBank2Main  (kLc4KSize,   0),
      m_ramMainHigh   (kLcHighSize, 0),
      m_ramBank1Aux   (kLc4KSize,   0),
      m_ramBank2Aux   (kLc4KSize,   0),
      m_ramAuxHigh    (kLcHighSize, 0)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  Read
//
//  Reads of $C080-$C08F apply the soft-switch decode AND advance the
//  pre-write arm counter on odd-addressed accesses. Returns 0 on the bus
//  (the //e LC ignores the data byte for these IO reads; floating-bus
//  fidelity isn't required since callers only care about the side
//  effects).
//
////////////////////////////////////////////////////////////////////////////////

Byte LanguageCard::Read (Word address)
{
    Byte  switchAddr = static_cast<Byte> (address & 0x0F);



    ApplySwitch (switchAddr, false);

    return 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Write
//
//  Writes apply the bank/read decode but NEVER advance the pre-write arm.
//  A write that targets an odd-addressed switch RESETS the arm counter
//  (audit M7 / Sather UTAIIe §5-23).
//
////////////////////////////////////////////////////////////////////////////////

void LanguageCard::Write (Word address, Byte value)
{
    Byte  switchAddr = 0;



    UNREFERENCED_PARAMETER (value);

    switchAddr = static_cast<Byte> (address & 0x0F);

    ApplySwitch (switchAddr, true);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ApplySwitch
//
//  Reference state machine (per audit §3 / Sather UTAIIe §5-23):
//
//    - Bank: bit 3 inverted -> bank2 when bit3==0, bank1 when bit3==1.
//    - Read source: low 2 bits decide; pattern (b1==b0) -> READRAM else
//      ROM (the ((x&2)>>1) == (x&1) trick yields x in {00,11}).
//    - Pre-write arm: any odd-addressed READ increments the arm counter
//      (cap at kPreWriteArmTarget). When the counter reaches the target
//      AND the current access is an odd-addressed read, WRITERAM latches.
//    - Any even-addressed access (read or write) latches WRITERAM off
//      and clears the arm counter.
//    - A write to an odd-addressed switch clears the arm counter (so
//      the pending odd-read sequence is canceled) but does NOT clear an
//      already-latched WRITERAM (audit M7 / Sather UTAIIe §5-23).
//
////////////////////////////////////////////////////////////////////////////////

void LanguageCard::ApplySwitch (Byte switchAddr, bool isWrite)
{
    Byte  readBits = static_cast<Byte> (switchAddr & kSwitchReadBitsMask);
    bool  isOdd    = (switchAddr & kSwitchOddMask) != 0;
    bool  bank2    = (switchAddr & kSwitchBankMask) == 0;
    bool  readRam  = (readBits == kSwitchReadRamA) || (readBits == kSwitchReadRamB);



    Word  readFlagsBefore = static_cast<Word> (m_flags & (kLcFlagBank2 | kLcFlagReadRam));

    m_flags &= static_cast<Word> (~(kLcFlagBank2 | kLcFlagReadRam));

    if (bank2)
    {
        m_flags |= kLcFlagBank2;
    }

    if (readRam)
    {
        m_flags |= kLcFlagReadRam;
    }

    // A change to the bank or read-source selection re-points the $D000-$FFFF
    // read pages. WRITERAM (decided below) only affects the device write path,
    // so it needs no re-point.
    if (static_cast<Word> (m_flags & (kLcFlagBank2 | kLcFlagReadRam)) != readFlagsBefore)
    {
        RebindWindow();
    }

    if (!isOdd)
    {
        // Any even-addressed access disarms and un-latches WRITERAM.
        m_preWriteCount = 0;
        m_flags &= static_cast<Word> (~kLcFlagWriteRam);
    }
    else if (isWrite)
    {
        // An odd-addressed WRITE cancels a pending arm sequence but leaves an
        // already-latched WRITERAM alone (audit M7 / Sather UTAIIe §5-23).
        m_preWriteCount = 0;
    }
    else
    {
        // An odd-addressed READ arms; the target-th consecutive one latches.
        if (m_preWriteCount < kPreWriteArmTarget)
        {
            m_preWriteCount++;
        }

        if (m_preWriteCount >= kPreWriteArmTarget)
        {
            m_flags |= kLcFlagWriteRam;
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SelectBank4K
//
//  Returns the active 4 KiB buffer covering $D000-$DFFF, factoring in
//  ALTZP (aux side) and BANK2.
//
////////////////////////////////////////////////////////////////////////////////

Byte * LanguageCard::SelectBank4K (Word address)
{
    bool  altZp = IsAuxSelected();
    bool  bank2 = (m_flags & kLcFlagBank2) != 0;



    UNREFERENCED_PARAMETER (address);

    if (altZp && m_auxRam != nullptr)
    {
        return m_auxRam + (bank2 ? kAuxBank2Offset : 0);
    }

    return altZp ? (bank2 ? m_ramBank2Aux.data()  : m_ramBank1Aux.data())
                 : (bank2 ? m_ramBank2Main.data() : m_ramBank1Main.data());
}





////////////////////////////////////////////////////////////////////////////////
//
//  SelectMainHigh
//
//  Returns the active 8 KiB buffer covering $E000-$FFFF (no banking;
//  main vs aux only).
//
////////////////////////////////////////////////////////////////////////////////

Byte * LanguageCard::SelectMainHigh (Word address)
{
    bool  altZp = IsAuxSelected();



    UNREFERENCED_PARAMETER (address);

    if (altZp && m_auxRam != nullptr)
    {
        return m_auxRam + kAuxHighOffset;
    }

    return altZp ? m_ramAuxHigh.data() : m_ramMainHigh.data();
}





////////////////////////////////////////////////////////////////////////////////
//
//  IsAuxSelected
//
//  Whether ALTZP routes the window to the auxiliary side.
//
////////////////////////////////////////////////////////////////////////////////

bool LanguageCard::IsAuxSelected() const
{
    return m_mmu != nullptr && m_mmu->GetAltZp();
}





////////////////////////////////////////////////////////////////////////////////
//
//  SelectAuxRam
//
////////////////////////////////////////////////////////////////////////////////

void LanguageCard::SelectAuxRam (Byte * ram, bool isWritable)
{
    m_auxRam        = ram;
    m_isAuxWritable = isWritable;

    RebindWindow();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadRam
//
////////////////////////////////////////////////////////////////////////////////

Byte LanguageCard::ReadRam (Word address)
{
    Byte *  bank  = nullptr;
    Byte    value = 0xFF;



    // $D000-$DFFF is the banked 4K window, $E000-$FFFF the unbanked high 8K.
    // Anything outside the card's window reads as floating-bus 0xFF.
    if (address >= kLcWindowStart && address <= kLcBank2Last)
    {
        bank  = SelectBank4K (address);
        value = bank[address - kLcWindowStart];
    }
    else if (address >= kLcHighStart && address <= kLcWindowLast)
    {
        bank  = SelectMainHigh (address);
        value = bank[address - kLcHighStart];
    }

    return value;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WriteRam
//
////////////////////////////////////////////////////////////////////////////////

void LanguageCard::WriteRam (Word address, Byte value)
{
    bool    canWrite = (m_flags & kLcFlagWriteRam) != 0 && (m_isAuxWritable || !IsAuxSelected());
    Byte *  bank     = nullptr;



    // Mirrors ReadRam's window split. WRITERAM un-latched means the card is
    // write-protected and the store is simply dropped, as is one to an
    // auxiliary bank that the board doesn't have.
    if (canWrite && address >= kLcWindowStart && address <= kLcBank2Last)
    {
        bank = SelectBank4K (address);
        bank[address - kLcWindowStart] = value;
    }
    else if (canWrite && address >= kLcHighStart && address <= kLcWindowLast)
    {
        bank = SelectMainHigh (address);
        bank[address - kLcHighStart] = value;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Reset / SoftReset
//
//  Reset() forwards to SoftReset() to preserve LC RAM contents (audit C7).
//  Power-cycle RAM seeding lands in Phase 4 (T047+).
//
////////////////////////////////////////////////////////////////////////////////

void LanguageCard::Reset()
{
    SoftReset();
}



void LanguageCard::SoftReset()
{
    m_flags         = kLcFlagsPowerOn;
    m_preWriteCount = 0;

    RebindWindow();
}





////////////////////////////////////////////////////////////////////////////////
//
//  PowerCycle
//
//  Refill all six LC RAM banks (main bank1/bank2/high + aux bank1/bank2/
//  high) with the DRAM power-on pattern. SoftReset semantics are applied
//  to the flag state.
//
////////////////////////////////////////////////////////////////////////////////

void LanguageCard::PowerCycle (Prng & prng)
{
    SoftReset();

    DramPowerOnPattern::Fill (m_ramBank1Main.data(), m_ramBank1Main.size(), prng);
    DramPowerOnPattern::Fill (m_ramBank2Main.data(), m_ramBank2Main.size(), prng);
    DramPowerOnPattern::Fill (m_ramMainHigh.data(),  m_ramMainHigh.size(),  prng);
    DramPowerOnPattern::Fill (m_ramBank1Aux.data(),  m_ramBank1Aux.size(),  prng);
    DramPowerOnPattern::Fill (m_ramBank2Aux.data(),  m_ramBank2Aux.size(),  prng);
    DramPowerOnPattern::Fill (m_ramAuxHigh.data(),   m_ramAuxHigh.size(),   prng);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadRom
//
////////////////////////////////////////////////////////////////////////////////

Byte LanguageCard::ReadRom (Word address) const
{
    bool    inWindow = !m_romData.empty() && address >= kLcWindowStart;
    size_t  offset   = inWindow ? static_cast<size_t> (address - kLcWindowStart) : 0;
    Byte    value    = 0xFF;



    // No ROM image, below the window, or past the end of a short image: all
    // read as floating-bus 0xFF. The range test guards the subtraction.
    if (inWindow && offset < m_romData.size())
    {
        value = m_romData[offset];
    }

    return value;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RebindWindow
//
//  Maps the bus read-page table for $D000-$FFFF to the current byte source.
//  See the header for the re-call contract. Only read pages are mapped; the
//  LanguageCardBank device still owns writes (WRITERAM gating / write-protect).
//  A null pointer (ROM not yet loaded during early construction) leaves the
//  page device-routed, which is corrected by the explicit rebind at wire-up.
//
////////////////////////////////////////////////////////////////////////////////

void LanguageCard::RebindWindow()
{
    static constexpr int  kPageSize = 0x100;



    bool    readRam = IsReadRam();
    Byte *  romBase = m_romData.empty() ? nullptr : m_romData.data();
    Byte *  bank4k  = SelectBank4K   (kLcWindowStart);   // $D000-$DFFF RAM (4 KiB)
    Byte *  high8k  = SelectMainHigh (kLcHighStart);     // $E000-$FFFF RAM (8 KiB)

    for (int page = 0xD0; page <= 0xFF; page++)
    {
        Byte *  readPtr = nullptr;

        if (readRam)
        {
            readPtr = (page <= 0xDF)
                    ? bank4k + ((page - 0xD0) * kPageSize)
                    : high8k + ((page - 0xE0) * kPageSize);
        }
        else if (romBase != nullptr)
        {
            readPtr = romBase + ((page - 0xD0) * kPageSize);
        }

        m_bus.SetReadPage (page, readPtr);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Create
//
////////////////////////////////////////////////////////////////////////////////

unique_ptr<MemoryDevice> LanguageCard::Create (const DeviceConfig & config, MemoryBus & bus)
{
    UNREFERENCED_PARAMETER (config);

    return make_unique<LanguageCard> (bus);
}





////////////////////////////////////////////////////////////////////////////////
//
//  LanguageCardBank
//
////////////////////////////////////////////////////////////////////////////////

LanguageCardBank::LanguageCardBank (LanguageCard & lc)
    : m_lc (lc)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  LanguageCardBank::Read
//
////////////////////////////////////////////////////////////////////////////////

Byte LanguageCardBank::Read (Word address)
{
    // READRAM decides which byte source backs $D000-$FFFF this instant.
    return m_lc.IsReadRam() ? m_lc.ReadRam (address) : m_lc.ReadRom (address);
}





////////////////////////////////////////////////////////////////////////////////
//
//  LanguageCardBank::Write
//
////////////////////////////////////////////////////////////////////////////////

void LanguageCardBank::Write (Word address, Byte value)
{
    m_lc.WriteRam (address, value);
}





////////////////////////////////////////////////////////////////////////////////
//
//  LanguageCardBank::Reset
//
////////////////////////////////////////////////////////////////////////////////

void LanguageCardBank::Reset()
{
}

#pragma once

#include "Pch.h"
#include "Debugger/IDiagnosticsProvider.h"
#include "Core/IMachineState.h"
#include "Core/MemoryDevice.h"
#include "Core/MemoryBus.h"
#include "Core/RamPages.h"

class IMmu;
struct DeviceConfig;
struct MachineConfig;





////////////////////////////////////////////////////////////////////////////////
//
//  LanguageCard
//
//  Bank-switching state machine for $D000-$FFFF via soft switches $C080-$C08F.
//
//  Per audit §3 / Sather UTAIIe §5-23:
//    - Pre-write arms on ANY odd-address read in $C080-$C08F (not same
//      address twice). A second odd-address read while armed enables
//      WRITERAM. A write to any LC region or any even $C08x clears the
//      arm.
//    - Power-on default is BANK2 | WRITERAM (per Sather; SHIM-WRITE is
//      pre-armed).
//    - On //e soft reset, flag state resets to power-on default; all four
//      RAM banks (main bank1, main bank2, main high, plus aux variants
//      when ALTZP is set) are PRESERVED.
//
//  Aux-LC integration: when the //e MMU's ALTZP flag is set, the
//  $D000-$FFFF window backs to a separate 12 KiB-of-aux storage. The LC
//  owns both main and aux RAM banks; the MMU pointer is queried per
//  access to pick the side. ][/][+ machines pass m_mmu == nullptr and
//  use only the main banks (zero behavioral drift).
//
////////////////////////////////////////////////////////////////////////////////

enum LcFlag : Word
{
    kLcFlagBank2    = 0x01,
    kLcFlagReadRam  = 0x02,
    kLcFlagWriteRam = 0x04,
};

constexpr Word kLcFlagsPowerOn = static_cast<Word> (kLcFlagBank2 | kLcFlagWriteRam);



class LanguageCard : public MemoryDevice, public IDiagnosticsProvider, public IMachineState
{
public:
    LanguageCard (MemoryBus & bus);

    Byte Read     (Word address) override;

    // A switch read returns 0, as Read does; the peek throws no switch.
    bool  TryPeekIo (Word address, Byte & value) override { (void) address; value = 0; return true; }
    void  Write     (Word address, Byte value) override;
    Word  GetStart  () const override { return 0xC080; }
    Word  GetEnd    () const override { return 0xC08F; }
    void  Reset     () override;

    Byte ReadRam  (Word address);
    void WriteRam (Word address, Byte value);

    bool  IsReadRam        () const { return (m_flags & kLcFlagReadRam)  != 0; }
    bool  IsWriteRam       () const { return (m_flags & kLcFlagWriteRam) != 0; }
    bool  IsBank2          () const { return (m_flags & kLcFlagBank2)    != 0; }
    int   GetPreWriteCount () const { return m_preWriteCount; }

    void SetMmu       (IMmu * mmu) { m_mmu = mmu; }

    // The RAM banks, main or aux, for the debugger to tell them apart: bank 1
    // and bank 2 of $D000-$DFFF, and the high RAM of $E000-$FFFF. The aux ones
    // are SetAuxHome's, if it was called.
    const Byte * GetBank1   (bool isAux) const { return isAux ? GetAuxBank (0,               m_ramBank1Aux) : m_ramBank1Main.data(); }
    const Byte * GetBank2   (bool isAux) const { return isAux ? GetAuxBank (kAuxBank2Offset, m_ramBank2Aux) : m_ramBank2Main.data(); }
    const Byte * GetHighRam (bool isAux) const { return isAux ? GetAuxBank (kAuxHighOffset,  m_ramAuxHigh)  : m_ramMainHigh.data();  }
    Byte       * GetBank1   (bool isAux)       { return isAux ? GetAuxBank (0,               m_ramBank1Aux) : m_ramBank1Main.data(); }
    Byte       * GetBank2   (bool isAux)       { return isAux ? GetAuxBank (kAuxBank2Offset, m_ramBank2Aux) : m_ramBank2Main.data(); }
    Byte       * GetHighRam (bool isAux)       { return isAux ? GetAuxBank (kAuxHighOffset,  m_ramAuxHigh)  : m_ramMainHigh.data();  }

    // The RAM byte a write to address in the window lands on now; null when
    // the card is write-protected or the address is outside the window.
    const Byte * GetWriteTarget (Word address) const;

    void SetRomData (const vector<Byte> & rom) { m_romData = rom; }
    Byte ReadRom    (Word address) const;

    // The debugger's ROM patch: one byte of the $D000-$FFFF ROM image, which
    // the read pages point into, so the CPU reads the new value at once.
    bool TryPatchRom (Word address, Byte value);

    // Point the bus read-page table for $D000-$FFFF at the live byte source
    // (LC RAM per bank/aux when READRAM, else ROM) so instruction fetches from
    // the language-card window hit the inline fast path instead of the virtual
    // LanguageCardBank::Read. Re-called whenever the read source can change:
    // a $C08x bank/read switch (ApplySwitch), a reset, and -- for the aux
    // side -- an ALTZP flip (the //e MMU calls this from SetAltZp). Writes stay
    // on the LanguageCardBank device path, so only read pages are mapped.
    void RebindWindow ();

    // Replaces the auxiliary side's RAM with a bank of an auxiliary memory
    // board: kAuxRamSize bytes, with $D000 bank 1 first, then bank 2, then
    // $E000-$FFFF. Null is the card's built-in RAM. Writes to a bank that
    // isn't writable are dropped.
    static constexpr size_t  kAuxRamSize     = 0x4000;
    static constexpr Word    kAuxBank2Offset = 0x1000;
    static constexpr Word    kAuxHighOffset  = 0x2000;

    void SelectAuxRam (Byte * ram, bool isWritable);

    // Where the auxiliary side's RAM is on a machine where it isn't in this
    // card, in SelectAuxRam's layout. What the 6502 accesses can be other
    // memory at times.
    void SetAuxHome   (Byte * ram) { m_auxHome = ram; }

    void SoftReset    ();
    void PowerCycle   (Prng & prng) override;

    // IMachineState: the bank flags, the pre-write count and all six RAM
    // banks. The ROM image belongs to the machine's ROM set (and on the //c to
    // Apple2cRomBank), so it is not saved.
    HRESULT SaveState (StateWriter & writer) const override;
    HRESULT LoadState (StateReader & reader) override;

    static constexpr uint32_t  kStateTag     = IMachineState::MakeTag ('L', 'C', ' ', ' ');
    static constexpr uint16_t  kStateVersion = 1;

    static unique_ptr<MemoryDevice> Create (const DeviceConfig & config, MemoryBus & bus);

    //  IDiagnosticsProvider: the $D000 bank, and whether reads and writes go to RAM.
    std::string  GetDiagnosticsId    () const override { return "language-card"; }
    std::string  GetDiagnosticsTitle () const override { return "Language Card"; }
    void         GetDiagnostics      (DiagnosticsSnapshot & snapshot) const override;

private:
    void    ApplySwitch    (Byte switchAddr, bool isWrite);
    Byte  * SelectBank4K   (Word address);
    Byte  * SelectMainHigh (Word address);
    void    MarkAllWritten ();
    bool    IsAuxSelected  () const;

    const Byte  * GetAuxBank (size_t offset, const vector<Byte> & builtIn) const { return (m_auxHome != nullptr) ? m_auxHome + offset : builtIn.data(); }
    Byte        * GetAuxBank (size_t offset, vector<Byte> & builtIn)             { return (m_auxHome != nullptr) ? m_auxHome + offset : builtIn.data(); }

    MemoryBus &    m_bus;

    vector<Byte>   m_ramBank1Main;
    vector<Byte>   m_ramBank2Main;
    vector<Byte>   m_ramMainHigh;

    vector<Byte>   m_ramBank1Aux;
    vector<Byte>   m_ramBank2Aux;
    vector<Byte>   m_ramAuxHigh;

    vector<Byte>   m_romData;

    // One per RAM bank above, in the same order; see RamPages.
    RamPages       m_bank1MainPages;
    RamPages       m_bank2MainPages;
    RamPages       m_mainHighPages;
    RamPages       m_bank1AuxPages;
    RamPages       m_bank2AuxPages;
    RamPages       m_auxHighPages;
    Byte *         m_auxRam         = nullptr;
    Byte *         m_auxHome        = nullptr;
    bool           m_isAuxWritable  = true;

    IMmu *         m_mmu            = nullptr;
    Word           m_flags          = kLcFlagsPowerOn;
    int            m_preWriteCount  = 0;
};





////////////////////////////////////////////////////////////////////////////////
//
//  LanguageCardBank
//
//  Memory intercept device at $D000-$FFFF that routes reads/writes through
//  the LanguageCard. When IsReadRam() is true, reads come from LC RAM
//  (main or aux per ALTZP). When false, reads fall through to ROM.
//
////////////////////////////////////////////////////////////////////////////////

class LanguageCardBank : public MemoryDevice
{
public:
    explicit LanguageCardBank (LanguageCard & lc);

    Byte Read     (Word address) override;
    void Write    (Word address, Byte value) override;
    Word GetStart () const override { return 0xD000; }
    Word GetEnd   () const override { return 0xFFFF; }
    void Reset    () override;

private:
    LanguageCard & m_lc;
};

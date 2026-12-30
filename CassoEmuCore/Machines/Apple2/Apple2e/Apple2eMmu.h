#pragma once

#include "Pch.h"
#include "Core/MemoryDevice.h"
#include "Core/MachineConfig.h"
#include "Core/MemoryBus.h"
#include "Devices/IMmu.h"
#include "Machines/Apple2/Common/CxxxRomRouter.h"

class NoSlotClock;





////////////////////////////////////////////////////////////////////////////////
//
//  Apple2eMmu
//
//  Apple //e Memory Management Unit. Owns RAMRD/RAMWRT/ALTZP/80STORE/
//  INTCXROM/SLOTC3ROM/INTC8ROM flag state and the 64 KiB auxiliary RAM
//  buffer. Single source of truth — replaces (and deletes) the legacy
//  AuxRamCard. On every banking-changed event, rebinds the MemoryBus
//  page table so $0000-$BFFF reads/writes go to main vs. aux RAM at
//  zero per-access cost.
//
//  Per audit §1.1, $C002-$C00B is the correct write-switch surface
//  (the old AuxRamCard wired the wrong addresses).
//
////////////////////////////////////////////////////////////////////////////////

// `final`: no subclass exists, and it lets the compiler devirtualize the
// virtual IMmu getters (GetIntCxRom / GetSlotC3Rom / ...) when they are called
// through a concrete `Apple2eMmu &` -- e.g. CxxxRomRouter pulls them on every
// $Cxxx access, where the indirect call was showing up in profiles.
class Apple2eMmu final : public IMmu
{
public:
    Apple2eMmu ();
    ~Apple2eMmu () override;

    HRESULT  Initialize (
        MemoryBus            *   bus,
        RamDevice            *   mainRam,
        RamDevice            *   auxRam,
        RomDevice            *   internalRom,
        LanguageCard         *   lc,
        AppleSoftSwitchBank  *   ssBank) override;

    void  SetRamRd       (bool v) override;
    void  SetRamWrt      (bool v) override;
    void  SetAltZp       (bool v) override;
    void  Set80Store     (bool v) override;
    void  SetIntCxRom    (bool v) override;
    void  SetSlotC3Rom   (bool v) override;
    void  ResetIntC8Rom  () override;

    bool  GetRamRd       () const override { return m_ramRd; }
    bool  GetRamWrt      () const override { return m_ramWrt; }
    bool  GetAltZp       () const override { return m_altZp; }
    bool  Get80Store     () const override { return m_store80; }
    bool  GetIntCxRom    () const override { return m_intCxRom; }
    bool  GetSlotC3Rom   () const override { return m_slotC3Rom; }
    bool  GetIntC8Rom    () const          { return m_intC8Rom; }

    void  OnSoftSwitchChanged () override;
    void  OnSoftReset         () override;
    void  OnPowerCycle        (Prng & prng) override;

    void  SetIntC8Rom    (bool v) { m_intC8Rom = v; }

    Byte        * GetAuxBuffer ()       { return m_auxRam.data (); }
    const Byte  * GetAuxBuffer () const { return m_auxRam.data (); }

    // The banks of an auxiliary memory board. Bank 0 is the machine's 64 KB,
    // which GetAuxBuffer returns and the video always comes from. `banks` lists
    // the board's numbers. With any other number selected, reads return $FF and
    // writes are dropped. A power cycle selects bank 0, and a reset doesn't
    // change the bank.
    void  SetAuxBanks    (std::span<const Byte> banks);
    void  SelectAuxBank  (Byte bank);

    // A card in the auxiliary slot with a processor that uses the auxiliary
    // memory. The language card's auxiliary RAM is then at $C000 of
    // GetAuxBuffer, so that the buffer is the processor's 64 KB. `underText` is
    // the card's, 1 KB for the processor's $0400-$07FF, where the buffer has
    // the display's text page.
    void  ConnectAuxProcessor  (Byte * underText);

    // What the 6502 accesses at an auxiliary address outside the text page:
    // with `isInverted`, the byte $8000 away, and with `isRunning`, `value` on
    // every read and nothing on a write.
    void  SetAuxProcessorState (bool isInverted, bool isRunning, Byte value);

    // Cxxx-ROM routing (audit C8 carryover). Internal $C100-$CFFF ROM
    // bytes and slot ROM bytes are attached after Initialize; the MMU
    // owns the CxxxRomRouter device that is registered on the bus.
    void               AttachInternalCxxxRom (vector<Byte> data);
    void               AttachSlotRom         (int slot, vector<Byte> data);
    void               PatchSlotRom          (int slot, const vector<Byte> & data) { m_cxxxRouter.PatchSlotRom (slot, data); }
    CxxxRomRouter *    GetCxxxRouter         () { return &m_cxxxRouter; }

    //  Points the read-page table at the router's internal ROM pages again,
    //  after the router's fast pages change.
    void               RebindCxxxInternalRom ();

    // The no-slot clock under the internal ROM. Reset and power cycle go to it.
    void               EnableNoSlotClock     ();
    NoSlotClock *      GetNoSlotClock        () { return m_clock.get(); }

    // The language card owns $D000-$FFFF and page-maps it for fast reads. ALTZP
    // flips the aux/main LC RAM side, so SetAltZp re-points its window through
    // this handle. Null on machines without an LC (no-op).
    void               SetLanguageCard       (LanguageCard * lc) { m_lc = lc; }

private:
    void    RebindPageTable     ();
    void    ResolveZeroPage     ();
    void    ResolveMain02_BF    ();
    void    ResolveText04_07    ();
    void    ResolveHires20_3F   ();
    Byte  * SelectMainRead      (int page);
    Byte  * SelectMainWrite     (int page);
    Byte  * GetAuxReadPage      (int page);
    Byte  * GetAuxWritePage     (int page);
    Byte  * GetProcessorPage    (int page);
    void    BindProcessorMemory ();

    MemoryBus            *   m_bus         = nullptr;
    Byte                 *   m_mainRamPtr  = nullptr;
    AppleSoftSwitchBank  *   m_ssBank      = nullptr;
    LanguageCard         *   m_lc          = nullptr;
    vector<Byte>             m_auxRam;

    // The selected bank, or null for a bank that isn't there, whose pages are
    // m_noRam for reads and m_droppedPage for writes. m_noRam is large enough
    // for the language card's window too.
    std::map<Byte, vector<Byte>>  m_auxBanks;

    Byte                 *   m_auxBase     = nullptr;
    vector<Byte>             m_noRam;
    vector<Byte>             m_droppedPage;

    // For a card with a processor in the auxiliary slot; m_underText is null
    // with any other card. The 6502 reads m_processorValue while the processor
    // runs. Every byte in it has the same value, and its size is the language
    // card's window.
    Byte                 *   m_underText          = nullptr;
    vector<Byte>             m_processorValue;
    bool                     m_isAuxInverted      = false;
    bool                     m_isProcessorRunning = false;

    CxxxRomRouter            m_cxxxRouter;

    std::unique_ptr<NoSlotClock>  m_clock;

    bool                     m_ramRd       = false;
    bool                     m_ramWrt      = false;
    bool                     m_altZp       = false;
    bool                     m_store80     = false;
    bool                     m_intCxRom    = false;
    bool                     m_slotC3Rom   = false;
    bool                     m_intC8Rom    = false;
};

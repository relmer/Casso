#pragma once

#include "Pch.h"
#include "Core/IMachineState.h"
#include "Core/MemoryDevice.h"
#include "Core/MachineConfig.h"
#include "Core/MemoryBus.h"
#include "Core/RamPages.h"
#include "Debugger/IDiagnosticsProvider.h"
#include "Devices/IMmu.h"
#include "Machines/Apple2/Common/CxxxRomRouter.h"
#include "Debugger/DiagnosticsSnapshot.h"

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
class Apple2eMmu final : public IMmu, public IDiagnosticsProvider, public IMachineState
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
    // the board's other numbers. With any other number selected, reads return
    // $FF and writes are dropped. A power cycle selects bank 0, and a reset
    // doesn't change the bank.
    void  SetAuxBanks    (std::span<const Byte> banks);
    void  SelectAuxBank  (Byte bank);
    Byte  GetAuxBank     () const          { return m_auxBank; }
    bool  HasAuxBank     (Byte bank) const { return std::ranges::contains (m_bankNumbers, bank); }

    // The bank-select register at $C073, which is on only after
    // EnableAuxBankRegister. The soft switch bank decodes it.
    void  EnableAuxBankRegister ()          { m_hasBankRegister = true; }
    void  WriteAuxBankRegister  (Byte bank) { if (m_hasBankRegister) { SelectAuxBank (bank); } }

    // The board's banks and the selected one, in the board's section of a saved
    // state. The banks must be the ones the state was saved with.
    void     SaveAuxBanks (StateWriter & writer) const;
    HRESULT  LoadAuxBanks (StateReader & reader);

    // For the debugger: whether the board has the selected bank, and the
    // memory of it, null for a bank the board doesn't have. The language card's
    // window of bank 0 is in the language card, and of any other bank is its
    // last LanguageCard::kAuxRamSize bytes.
    bool          IsAuxBankInstalled () const { return m_auxBank == 0 || m_auxRead == m_auxWrite; }
    Byte        * GetSelectedAuxRam  ()       { return IsAuxBankInstalled() ? m_auxRead : nullptr; }
    const Byte  * GetSelectedAuxRam  () const { return IsAuxBankInstalled() ? m_auxRead : nullptr; }

    // Every bank other than 0, one after the other.
    std::span<const Byte>  GetAuxBankRam () const { return m_bankRam; }

    // Whether a byte is in one of the auxiliary banks or the text page of a
    // card's processor, and whether it is where the accesses go to a bank the
    // board doesn't have or to memory that a card's processor is using.
    bool  IsAuxCell (const Byte * cell) const { return IsInside (m_auxRam, cell) || IsInside (m_bankRam, cell) || IsUnderText (cell); }
    bool  IsNoCell  (const Byte * cell) const { return IsInside (m_noRam, cell) || IsInside (m_droppedRam, cell) || IsInside (m_processorValue, cell); }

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

    // For a write the processor makes to GetAuxBuffer without the bus.
    void  MarkAuxWritten       (Word address) { m_auxPages.MarkWritten (address); }

    // Cxxx-ROM routing (audit C8 carryover). Internal $C100-$CFFF ROM
    // bytes and slot ROM bytes are attached after Initialize; the MMU
    // owns the CxxxRomRouter device that is registered on the bus.
    void                    AttachInternalCxxxRom (vector<Byte> data);
    void                    AttachSlotRom         (int slot, vector<Byte> data);
    void                    PatchSlotRom          (int slot, const vector<Byte> & data) { m_cxxxRouter.PatchSlotRom (slot, data); }
    CxxxRomRouter         * GetCxxxRouter         () { return &m_cxxxRouter; }
    const CxxxRomRouter   * GetCxxxRouter         () const { return &m_cxxxRouter; }

    //  Points the read-page table at the router's internal ROM pages again,
    //  after the router's fast pages change.
    void                    RebindCxxxInternalRom ();

    // The no-slot clock under the internal ROM. Reset and power cycle go to it.
    void               EnableNoSlotClock     ();
    NoSlotClock *      GetNoSlotClock        () { return m_clock.get(); }

    // The language card owns $D000-$FFFF and page-maps it for fast reads. ALTZP
    // flips the aux/main LC RAM side, so SetAltZp re-points its window through
    // this handle. Null on machines without an LC (no-op).
    void                    SetLanguageCard       (LanguageCard * lc) { m_lc = lc; }

    // The MMU panel: every switch, and the bank each page reads and writes.
    std::string  GetDiagnosticsId    () const override { return "mmu"; }
    std::string  GetDiagnosticsTitle () const override { return "MMU"; }
    void         GetDiagnostics      (DiagnosticsSnapshot & snapshot) const override;

    DiagnosticsMemoryMap  GetMemoryMap () const;

    // IMachineState: the seven switches, the 64 KiB of aux RAM, and the no-slot
    // clock's section when there is a clock. The CxxxRomRouter it owns holds
    // only ROM images and wiring, so it has no section of its own; its
    // routing follows the switches saved here. A load
    // re-derives the $0000-$BFFF page table and the language card's window.
    HRESULT  SaveState (StateWriter & writer) const override;
    HRESULT  LoadState (StateReader & reader) override;

    //  Points every page of $0000-$BFFF at main or aux RAM by the switches'
    //  settings, replacing whatever mapping the page table had.
    void     RebindPageTable ();

    static constexpr uint32_t  kStateTag          = IMachineState::MakeTag ('M', 'M', 'U', ' ');
    static constexpr uint16_t  kStateVersion      = 2;
    static constexpr uint16_t  kClockStateVersion = 2;   // the first version with the no-slot clock

private:
    void            ResolveZeroPage       ();
    void            ResolveMain02_BF      (Byte * readBank, Byte * writeBank);
    void            ResolveText04_07      ();
    void            ResolveHires20_3F     ();
    void            MapPages              (int firstPage, int lastPage, Byte * readBank, Byte * writeBank);
    Byte          * SelectMainRead        ();
    Byte          * SelectMainWrite       ();
    MemorySource    GetRamSource          (const Byte * page) const;
    MemorySource    GetCxxxSource         (int page) const;
    int             GetExpansionSlot      () const;
    void            AddMapDiagnostics     (DiagnosticsSnapshot & snapshot) const;
    HRESULT         LoadClockState        (StateReader & reader);
    Byte          * FindAuxBank           (Byte bank);
    bool            IsUnderText           (const Byte * cell) const;
    static bool     IsInside              (const vector<Byte> & ram, const Byte * cell);
    void            MapProcessorPages     (int firstPage, int lastPage, Byte * readBank, Byte * writeBank);
    Byte          * GetProcessorReadPage  (int page);
    Byte          * GetProcessorWritePage (int page);
    Byte          * GetProcessorPage      (int page);
    void            BindProcessorMemory   ();

    // The pages of the board's memory in one chunk of a keyframe's save.
    static constexpr size_t  kBankChunkPages = 64;

    MemoryBus            *   m_bus         = nullptr;
    Byte                 *   m_mainRamPtr  = nullptr;
    AppleSoftSwitchBank  *   m_ssBank      = nullptr;
    LanguageCard         *   m_lc          = nullptr;
    vector<Byte>             m_auxRam;
    RamPages                 m_auxPages;           // marks aux RAM's written pages; see RamPages

    // The board's other banks, in m_bankNumbers' order. The selected bank is
    // where auxiliary reads and writes go: for a bank that isn't there, m_noRam
    // for reads and m_droppedRam for writes. All are empty with no board.
    vector<Byte>             m_bankNumbers;
    vector<Byte>             m_bankRam;
    RamPages                 m_bankPages;
    vector<Byte>             m_noRam;
    vector<Byte>             m_droppedRam;
    Byte                 *   m_auxRead         = nullptr;
    Byte                 *   m_auxWrite        = nullptr;
    Byte                     m_auxBank         = 0;
    bool                     m_hasBankRegister = false;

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

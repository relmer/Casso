#include "Pch.h"

#include "Machines/Apple2/Common/CxxxRomRouter.h"
#include "Machines/Apple2/Apple2cPlus/MigChip.h"
#include "Machines/Apple2/Apple2e/Apple2eMmu.h"
#include "Devices/RomGeneration.h"
#include "Machines/Apple2/Common/ExpansionRomBus.h"
#include "Machines/Apple2/Common/NoSlotClock.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Memory map constants
//
////////////////////////////////////////////////////////////////////////////////

static constexpr Word  kCxxxRouterStart    = 0xC100;
static constexpr Word  kCxxxRouterEnd      = 0xCFFF;
static constexpr Word  kSlot3PageStart     = 0xC300;
static constexpr Word  kSlot3PageEnd       = 0xC3FF;
static constexpr Word  kExpansionRomStart  = 0xC800;
static constexpr Word  kExpansionRomLast   = 0xCFFF;
static constexpr Word  kIntC8RomClearAddr  = 0xCFFF;
static constexpr Word  kSlotRomPageSize    = 0x0100;
static constexpr Word  kInternalRomSize    = 0x0F00;
static constexpr int   kMinSlot            = 1;
static constexpr int   kMaxSlot            = 7;
static constexpr int   kSlot3              = 3;
static constexpr Byte  kFloatingBusByte    = 0xFF;
static constexpr int   kAddressPageShift   = 8;
static constexpr int   kSlotNibbleMask     = 0x0F;
static constexpr Word  kPageOffsetMask     = 0x00FF;





////////////////////////////////////////////////////////////////////////////////
//
//  CxxxRomRouter
//
////////////////////////////////////////////////////////////////////////////////

CxxxRomRouter::CxxxRomRouter (Apple2eMmu & mmu)
    : m_mmu (mmu)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetInternalRom
//
//  Internal //e $C100-$CFFF ROM image (3840 bytes). Smaller arrays are
//  zero-padded out to size for safety.
//
////////////////////////////////////////////////////////////////////////////////

void CxxxRomRouter::SetInternalRom (vector<Byte> data)
{
    m_internal = move (data);
    RomGeneration::Bump();

    if (m_internal.size() < kInternalRomSize)
    {
        m_internal.resize (kInternalRomSize, kFloatingBusByte);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetSlotRom
//
//  Installs a slot's 256-byte $Cn00 ROM page. A slot index outside 1..7 is
//  a caller bug and asserts.
//
////////////////////////////////////////////////////////////////////////////////

void CxxxRomRouter::SetSlotRom (int slot, vector<Byte> data)
{
    HRESULT  hr = S_OK;



    CBRAEx (slot >= kMinSlot && slot <= kMaxSlot, E_INVALIDARG);

    m_slotRom[slot] = move (data);
    RomGeneration::Bump();

    if (m_slotRom[slot].size() < kSlotRomPageSize)
    {
        m_slotRom[slot].resize (kSlotRomPageSize, kFloatingBusByte);
    }

Error:
    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PatchSlotRom
//
//  The bytes are copied rather than the page replaced, so a read on the CPU
//  thread during the copy sees one ROM or the other.
//
////////////////////////////////////////////////////////////////////////////////

void CxxxRomRouter::PatchSlotRom (int slot, const vector<Byte> & data)
{
    HRESULT  hr = S_OK;



    CBRAEx (slot >= kMinSlot && slot <= kMaxSlot, E_INVALIDARG);

    if (data.size() == m_slotRom[slot].size())
    {
        std::copy (data.begin(), data.end(), m_slotRom[slot].begin());
        RomGeneration::Bump();
    }

Error:
    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  HasSlotRom
//
//  True if slot `slot` has a ROM page installed. A slot index outside 1..7
//  is a caller bug and asserts.
//
////////////////////////////////////////////////////////////////////////////////

bool CxxxRomRouter::HasSlotRom (int slot) const
{
    HRESULT  hr     = S_OK;
    bool     result = false;



    CBRAEx (slot >= kMinSlot && slot <= kMaxSlot, E_INVALIDARG);

    result = !m_slotRom[slot].empty();

Error:
    return result;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetFastMapReadPtr
//
//  See the header. Passive internal-ROM pages on the //c return a pointer into
//  m_internal; reactive pages ($C3, $CF), slot pages with a registered I/O
//  device, and all //e pages return null so the Read handler runs.
//
////////////////////////////////////////////////////////////////////////////////

Byte * CxxxRomRouter::GetFastMapReadPtr (int page)
{
    static constexpr int    kPageSize = 0x100;
    size_t                  offset    = 0;
    Byte                  * ptr       = nullptr;
    int                     slot      = page & kSlotNibbleMask;



    // Four reasons to decline the fast path, all meaning "run the Read
    // handler instead":
    //   - slots exist (//e), or no internal image is loaded;
    //   - $C3xx latches INTC8ROM and $CFxx clears it, so those pages keep
    //     their side effects (inert on the //c, but modeled faithfully);
    //   - a slot I/O device owns the page, and the Read handler delegates to
    //     it just as Write does;
    //   - a no-slot clock sees accesses to the page;
    //   - the page falls past the end of a short internal image.
    bool     deviceOwned = slot >= kMinSlot && slot <= kMaxSlot && m_slotIoDevice[slot] != nullptr;
    bool     windowOwned = m_windowHandler != nullptr && m_windowHandler->HandlesPage (page);
    bool     clockOwned  = m_clockHandler != nullptr && m_clockHandler->HandlesPage (page);
    bool     passive     = m_noExternalSlots
                           && !m_internal.empty()
                           && page != 0xC3
                           && page != 0xCF
                           && !deviceOwned
                           && !windowOwned
                           && !clockOwned;

    offset = static_cast<size_t> ((page - 0xC1) * kPageSize);

    if (passive && offset + kPageSize <= m_internal.size())
    {
        ptr = m_internal.data() + offset;
    }

    return ptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetSlotIoDevice
//
//  Registers (or clears, when `device` is nullptr) the active I/O device
//  owning a slot's $Cn00 page. A slot index outside 1..7 is a caller bug
//  and asserts.
//
//  The page table reads GetFastMapReadPtr only when the internal ROM is
//  attached, so register a device before that attach, or the //c fast map
//  keeps serving ROM over the device's page until the next bank flip.
//
////////////////////////////////////////////////////////////////////////////////

void CxxxRomRouter::SetSlotIoDevice (int slot, MemoryDevice * device)
{
    HRESULT  hr = S_OK;



    CBRAEx (slot >= kMinSlot && slot <= kMaxSlot, E_INVALIDARG);

    m_slotIoDevice[slot] = device;

    m_hasSlotIoDevice = false;
    for (MemoryDevice * io : m_slotIoDevice)
    {
        if (io != nullptr)
        {
            m_hasSlotIoDevice = true;
            break;
        }
    }

Error:
    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetSlotIoDevice
//
//  Returns the active I/O device owning `address`'s slot page, or nullptr
//  if the address should resolve to ROM. Slot cards are only visible when
//  INTCXROM=0; slot 3 additionally yields to the internal 80-column
//  firmware unless SLOTC3ROM=1, and the $C800+ expansion window is never a
//  slot I/O page.
//
////////////////////////////////////////////////////////////////////////////////

MemoryDevice * CxxxRomRouter::GetSlotIoDevice (Word address) const
{
    HRESULT         hr     = S_OK;
    MemoryDevice *  result = nullptr;
    int             slot   = static_cast<int> ((address >> kAddressPageShift) & kSlotNibbleMask);



    BAIL_OUT_IF (m_mmu.GetIntCxRom(), S_OK);
    BAIL_OUT_IF (address >= kExpansionRomStart || slot < kMinSlot || slot > kMaxSlot, S_OK);
    BAIL_OUT_IF (slot == kSlot3 && !m_mmu.GetSlotC3Rom(), S_OK);

    result = m_slotIoDevice[slot];

Error:
    return result;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ResolveByte
//
//  Maps an address to the active byte source per audit §8. Out-of-range
//  addresses and unmapped slots read as the floating bus.
//
//  FORCED INLINE, AND DEFINED AHEAD OF READ. Read is the //e's hottest device
//  read: every fetch from the internal ROM at $C100-$CFFF comes through it, and
//  the idle Applesoft prompt's keyboard loop runs there. With TryPeek as a
//  second caller the compiler stopped inlining this into Read, which cost about
//  5% of emulation speed (Release x64, 50M //e cycles pinned to one core:
//  287.7 ms called, 273.9 ms inlined, 273.1 ms before TryPeek existed). The
//  internal-ROM test is written out for the same reason rather than calling
//  IsInternalRomSelected.
//
////////////////////////////////////////////////////////////////////////////////

__forceinline Byte CxxxRomRouter::ResolveByte (Word address) const
{
    HRESULT  hr         = S_OK;
    Byte     result     = kFloatingBusByte;
    bool     inSlot3    = false;
    bool     inExp      = false;
    bool     isInternal = false;
    Word     romOffset  = 0;
    int      slot       = 0;
    Word     pageOff    = 0;



    BAIL_OUT_IF (address < kCxxxRouterStart || address > kCxxxRouterEnd, S_OK);

    //  IsInternalRomSelected's test, written out (see above).
    inSlot3    = (address >= kSlot3PageStart    && address <= kSlot3PageEnd);
    inExp      = (address >= kExpansionRomStart && address <= kExpansionRomLast);
    isInternal = m_noExternalSlots || m_mmu.GetIntCxRom() || (inSlot3 && !m_mmu.GetSlotC3Rom()) || (inExp && m_mmu.GetIntC8Rom());
    romOffset  = static_cast<Word> (address - kCxxxRouterStart);
    slot       = static_cast<int>  ((address >> kAddressPageShift) & kSlotNibbleMask);
    pageOff    = static_cast<Word> (address & kPageOffsetMask);

    if (isInternal)
    {
        result = (romOffset < m_internal.size()) ? m_internal[romOffset] : kFloatingBusByte;
    }
    else if (inExp)
    {
        result = kFloatingBusByte;
    }
    else if (slot >= kMinSlot && slot <= kMaxSlot && !m_slotRom[slot].empty())
    {
        result = (pageOff < m_slotRom[slot].size()) ? m_slotRom[slot][pageOff] : kFloatingBusByte;
    }

Error:
    return result;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Read
//
//  The window handler is called from a separate function: a local passed by
//  address puts a stack check in every read, and few machines have a handler.
//
////////////////////////////////////////////////////////////////////////////////

Byte CxxxRomRouter::Read (Word address)
{
    return m_windowHandler != nullptr ? ReadWithWindow (address) : ReadRom (address);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadWithWindow
//
//  The window handler's byte, or the ROM's for an address outside its window.
//
////////////////////////////////////////////////////////////////////////////////

__declspec (noinline) Byte CxxxRomRouter::ReadWithWindow (Word address)
{
    Byte  window = 0;



    if (!m_windowHandler->OnRomWindowAccess (address, false, 0, window))
    {
        return ReadRom (address);
    }

    ApplyAccessSideEffects (address);

    return window;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadRom
//
//  Resolves the byte, passes a clock page's internal ROM access to the
//  no-slot clock, then applies the $C3xx and $CFFF INTC8ROM side effects.
//
////////////////////////////////////////////////////////////////////////////////

__forceinline Byte CxxxRomRouter::ReadRom (Word address)
{
    Byte  value = 0;



    if (m_noExternalSlots && !m_hasSlotIoDevice)
    {
        // Apple //c fast path: with no external slots the whole $C100-$CFFF
        // window is internal firmware regardless of INTCXROM/SLOTC3ROM/INTC8ROM
        // (see SetNoExternalSlots), and there is no slot device to delegate to.
        // Resolve the internal byte directly -- this is the //c hot path, e.g.
        // the mouse firmware executing from $C700 -- skipping GetSlotIoDevice
        // and ResolveByte's four MMU state pulls. The $C3xx/$CFFF side effects
        // below still run for fidelity.
        Word  off = static_cast<Word> (address - kCxxxRouterStart);
        value = (off < m_internal.size()) ? m_internal[off] : kFloatingBusByte;
    }
    else
    {
        MemoryDevice *  io = GetSlotIoDevice (address);

        //  The expansion space is the cards' while I/O STROBE' is asserted;
        //  ResolveByte leaves it the floating bus, since reading the bus
        //  deselects cards and ResolveByte also serves TryPeek.
        if (io != nullptr)
        {
            value = io->Read (address);
        }
        else if (IsIoStrobeAsserted (address))
        {
            value = m_expansionRomBus->Read (address);
        }
        else
        {
            value = ResolveByte (address);
        }
    }

    if (IsClockAccess (address))
    {
        value = m_clockHandler->OnInternalRomAccess (address, value);
    }

    ApplyAccessSideEffects (address);

    return value;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Write
//
//  Writes are ignored (ROM), apart from an access to a clock page that
//  resolves to internal ROM, which the no-slot clock takes; a slot I/O page is
//  delegated to its device, and
//  the expansion space to the expansion bus while I/O STROBE' is asserted,
//  since a write to $CFxx deselects the cards there just as a read does.
//  The INTC8ROM side effects are an address decode, so a write applies
//  them just as a read does. No address both delegates and switches
//  INTC8ROM: slot 3 delegates only with SLOTC3ROM set, and $CFFF is never a
//  slot I/O page.
//
////////////////////////////////////////////////////////////////////////////////

void CxxxRomRouter::Write (Word address, Byte value)
{
    MemoryDevice *  io        = GetSlotIoDevice (address);
    bool            strobe    = IsIoStrobeAsserted (address);
    Byte            window    = 0;
    bool            taken     = m_windowHandler != nullptr && m_windowHandler->OnRomWindowAccess (address, true, value, window);
    bool            clockTook = !taken && IsClockAccess (address);



    if (m_writeWatcher != nullptr && address >= m_writeWatcher->GetStart() && address <= m_writeWatcher->GetEnd())
    {
        m_writeWatcher->Write (address, value);
    }

    if (taken)
    {
        ApplyAccessSideEffects (address);
        return;
    }

    if (clockTook)
    {
        m_clockHandler->OnInternalRomAccess (address, kFloatingBusByte);
    }
    else if (io != nullptr)
    {
        io->Write (address, value);
    }
    else if (strobe)
    {
        m_expansionRomBus->Write (address, value);
    }

    ApplyAccessSideEffects (address);
}





////////////////////////////////////////////////////////////////////////////////
//
//  IsIoStrobeAsserted
//
//  The motherboard asserts I/O STROBE' for $C800-$CFFF only while INTCXROM
//  and INTC8ROM are both reset (Sather, Understanding the Apple IIe, ch. 5).
//  Evaluated before the access's own INTC8ROM side effects, so a $CFFF
//  access while INTC8ROM is set clears INTC8ROM without the cards seeing it.
//
////////////////////////////////////////////////////////////////////////////////

bool CxxxRomRouter::IsIoStrobeAsserted (Word address) const
{
    bool  inExp = (address >= kExpansionRomStart && address <= kExpansionRomLast);



    return inExp && m_expansionRomBus != nullptr && !m_noExternalSlots &&
           !m_mmu.GetIntCxRom() && !m_mmu.GetIntC8Rom();
}





////////////////////////////////////////////////////////////////////////////////
//
//  IsClockAccess
//
//  True if a no-slot clock is attached, `address` is in a page it takes, and
//  the access resolves to internal ROM: always on the //c, and on the //e by
//  INTCXROM, SLOTC3ROM and INTC8ROM as ResolveByte decides. Evaluated before
//  INTC8ROM side effects of the access.
//
////////////////////////////////////////////////////////////////////////////////

bool CxxxRomRouter::IsClockAccess (Word address) const
{
    bool  inSlot3  = (address >= kSlot3PageStart    && address <= kSlot3PageEnd);
    bool  inExp    = (address >= kExpansionRomStart && address <= kExpansionRomLast);
    bool  taken    = m_clockHandler != nullptr && m_clockHandler->HandlesPage (static_cast<int> (address >> kAddressPageShift));
    bool  internal = m_noExternalSlots
                     || m_mmu.GetIntCxRom()
                     || (inSlot3 && !m_mmu.GetSlotC3Rom())
                     || (inExp && m_mmu.GetIntC8Rom());



    return taken && internal && GetSlotIoDevice (address) == nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ApplyAccessSideEffects
//
//  INTC8ROM is set by any access to $C3xx while SLOTC3ROM is reset, and
//  reset by any access to $CFFF (Sather, Understanding the Apple IIe,
//  p. 5-28). Both are address decodes: neither the read/write line nor
//  INTCXROM takes part.
//
////////////////////////////////////////////////////////////////////////////////

void CxxxRomRouter::ApplyAccessSideEffects (Word address)
{
    if (address >= kSlot3PageStart && address <= kSlot3PageEnd && !m_mmu.GetSlotC3Rom())
    {
        m_mmu.SetIntC8Rom (true);
    }

    if (address == kIntC8RomClearAddr)
    {
        m_mmu.ResetIntC8Rom();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Reset
//
////////////////////////////////////////////////////////////////////////////////

void CxxxRomRouter::Reset()
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  IsInternalRomSelected
//
//  Apple //c (m_noExternalSlots): with no external card slots the whole
//  $C100-$CFFF window (incl. the $C800 expansion space) is always internal
//  firmware regardless of INTCXROM/SLOTC3ROM/INTC8ROM -- the //c ROM enters
//  $C800 with them clear. On the //e this stays false and normal arbitration
//  applies.
//
////////////////////////////////////////////////////////////////////////////////

bool CxxxRomRouter::IsInternalRomSelected (Word address) const
{
    bool  inSlot3 = (address >= kSlot3PageStart    && address <= kSlot3PageEnd);
    bool  inExp   = (address >= kExpansionRomStart && address <= kExpansionRomLast);



    return m_noExternalSlots          ||
           m_mmu.GetIntCxRom()        ||
           (inSlot3 && !m_mmu.GetSlotC3Rom()) ||
           (inExp   &&  m_mmu.GetIntC8Rom());
}





////////////////////////////////////////////////////////////////////////////////
//
//  TryPeek
//
//  ResolveByte without Read's INTC8ROM side effects. A slot page delegated to
//  an I/O device is that device's TryPeekIo, which works out the byte without
//  the read's effects.
//
////////////////////////////////////////////////////////////////////////////////

bool CxxxRomRouter::TryPeek (Word address, Byte & value) const
{
    MemoryDevice  * io = GetSlotIoDevice (address);



    value = kFloatingBusByte;

    if (io != nullptr)
    {
        return io->TryPeekIo (address, value);
    }

    if (IsIoStrobeAsserted (address))
    {
        return m_expansionRomBus->TryPeekIo (address, value);
    }

    value = ResolveByte (address);
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TryPeekIo
//
//  The $C3xx and $CFFF INTC8ROM side effects are not applied.
//
////////////////////////////////////////////////////////////////////////////////

bool CxxxRomRouter::TryPeekIo (Word address, Byte & value)
{
    MemoryDevice *  io = (m_noExternalSlots && !m_hasSlotIoDevice) ? nullptr : GetSlotIoDevice (address);



    if (io != nullptr)
    {
        return io->TryPeekIo (address, value);
    }

    if (IsIoStrobeAsserted (address))
    {
        return m_expansionRomBus->TryPeekIo (address, value);
    }

    value = ResolveByte (address);

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TryPatch
//
//  The same choice of image ResolveByte makes, spelled with
//  IsInternalRomSelected: this is not on the read path, so it need not be
//  written out for speed.
//
////////////////////////////////////////////////////////////////////////////////

bool CxxxRomRouter::TryPatch (Word address, Byte value)
{
    HRESULT         hr        = S_OK;
    bool            patched   = false;
    size_t          romOffset = static_cast<size_t> (address - kCxxxRouterStart);
    int             slot      = static_cast<int>    ((address >> kAddressPageShift) & kSlotNibbleMask);
    size_t          pageOff   = static_cast<size_t> (address & kPageOffsetMask);
    vector<Byte>  * image     = nullptr;
    size_t          offset    = 0;



    BAIL_OUT_IF (address < kCxxxRouterStart || address > kCxxxRouterEnd, S_OK);
    BAIL_OUT_IF (GetSlotIoDevice (address) != nullptr, S_OK);

    if (IsInternalRomSelected (address))
    {
        image  = &m_internal;
        offset = romOffset;
    }
    else if (address < kExpansionRomStart && slot >= kMinSlot && slot <= kMaxSlot)
    {
        image  = &m_slotRom[slot];
        offset = pageOff;
    }

    BAIL_OUT_IF (image == nullptr || offset >= image->size(), S_OK);

    (*image)[offset] = value;
    patched          = true;

    RomGeneration::Bump();

Error:
    return patched;
}

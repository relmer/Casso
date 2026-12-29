#include "Pch.h"

#include "MemoryBus.h"
#include "Prng.h"
#include "RamPages.h"
#include "StateReader.h"
#include "StateWriter.h"
#include "Core/MemoryDevice.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Constants
//
////////////////////////////////////////////////////////////////////////////////

// Apple II display pages are addressed in 128-byte blocks whose last 8 bytes
// ($78-$7F within the block) are "screen holes" -- undisplayed scratch RAM the
// slot firmware and DOS hammer in poll loops. The pattern is identical across
// text, lo-res, and hi-res pages (same low-7-bit video addressing), so a write
// is displayed iff its block offset is below $78. Screen-hole writes must not
// dirty the frame or an idle DOS prompt re-rasterizes needlessly.
static constexpr Word  s_kScreenBlockMask     = 0x7F;
static constexpr Word  s_kFirstScreenHoleByte = 0x78;

// The soft switch page.
static constexpr Word  s_kIoPage              = 0xC0;

// The soft switches and the slots' space, where a write is I/O.
static constexpr Word  s_kIoStart             = 0xC000;
static constexpr Word  s_kIoEnd               = 0xD000;





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryBus
//
////////////////////////////////////////////////////////////////////////////////

MemoryBus::MemoryBus()
{
    // No devices yet: an all-null map correctly resolves every I/O address to
    // "unmapped" until AddDevice rebuilds it.
    m_ioDeviceMap.assign (kIoMapSize, nullptr);

    ResolvePageMarks();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ~MemoryBus
//
//  Tells the owners of RAM still registered that the bus is gone, so they do
//  not unregister from it later.
//
////////////////////////////////////////////////////////////////////////////////

MemoryBus::~MemoryBus()
{
    for (const RamRegion & region : m_ramRegions)
    {
        if (region.owner != nullptr)
        {
            region.owner->OnBusDestroyed();
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadByte
//
//  The hottest read in the emulator: a page-table lookup, with device dispatch
//  as the fallback.
//
//  The page table maps each of the 256 pages to a raw pointer, or null. RAM
//  ($0000-$BFFF) and -- once the language card wires them -- ROM and card RAM
//  ($D000-$FFFF) get a mapped page, so a normal read is one branch and one
//  indexed load. I/O ($C000-$CFFF) is deliberately left NULL so it falls
//  through to device dispatch and its read side effects actually run; a soft
//  switch that is merely read from a table does nothing.
//
//  That is also why the page table is the right shape for MMU banking. Aux
//  memory, language-card banks, and 80STORE all re-point PAGES rather than
//  re-registering devices, so the fast path never has to know they exist.
//
//  Unmapped I/O returns the FLOATING BUS. On an Apple II that is the byte the
//  video scanner fetched from RAM on the same cycle, which a machine supplies
//  through SetFloatingBusSource; software genuinely depends on it (vapor lock,
//  the classic video-sync detection, polls an undriven $C0xx for a byte it
//  placed in screen memory). With no source the lines hold the last value
//  any device drove. Outside that window an unmapped address reads as zero
//  instead, since there is no bus to float.
//
////////////////////////////////////////////////////////////////////////////////

Byte MemoryBus::ReadByte (Word address)
{
    // Fast path: page-table lookup. RAM ($0000-$BFFF) and, once the language
    // card wires them, ROM/LC RAM ($D000-$FFFF) have a mapped page; I/O
    // ($C000-$C0FF) and the //e's slot ROM space ($C100-$CFFF) stay null and
    // fall through to device dispatch so their read side effects run. On the
    // //c, the internal ROM pages $C1-$CF are mapped for reads, except $C3
    // and $CF, which keep their INTC8ROM side effects, and any slot page a
    // registered I/O device owns. This is the hottest read in the emulator,
    // so the mapped case stays one branch deep.
    //
    // The rest is in one of two functions, by one test: whether the page is
    // watched or an I/O listener takes some reads of it. Both are tail calls,
    // so the mapped case has no stack frame.
    Byte * page = m_readPage[address >> 8];



    if (page != nullptr)
    {
        return page[address & 0xFF];
    }

    return m_areReadsReported[address >> 8] ? ReadReported (address) : ReadUnreported (address);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadUnreported
//
//  A read of an address with no mapped page that goes to no watch and no I/O
//  listener. The I/O observer is called from a separate function:
//  a local passed by address puts a stack check in every read.
//
////////////////////////////////////////////////////////////////////////////////

__declspec (noinline) Byte MemoryBus::ReadUnreported (Word address)
{
    bool  isIo = (address >> 8) == s_kIoPage;



    m_ioAccesses += isIo ? 1 : 0;

    return IsObservedPage (address) ? ReadObserved (address) : ReadUnobserved (address);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadObserved
//
//  The I/O observer's byte, or the device's when the observer returns false.
//
////////////////////////////////////////////////////////////////////////////////

__declspec (noinline) Byte MemoryBus::ReadObserved (Word address)
{
    Byte  value = 0;



    if (!m_ioObserver->OnIoAccess (address, false, 0, value))
    {
        return ReadUnobserved (address);
    }

    m_floatingBusValue = value;

    return value;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadUnobserved
//
////////////////////////////////////////////////////////////////////////////////

__forceinline Byte MemoryBus::ReadUnobserved (Word address)
{
    MemoryDevice *  device = FindDevice (address);
    Byte            value  = 0;



    if (device != nullptr)
    {
        value              = device->Read (address);
        m_floatingBusValue = value;
    }
    else if (address >= kIoFirst && address <= kIoLast)
    {
        value = ReadFloatingBus();
    }

    return value;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadDevice
//
////////////////////////////////////////////////////////////////////////////////

Byte MemoryBus::ReadDevice (Word address)
{
    return ReadUnobserved (address);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadFromDevice
//
//  A read of an address with no mapped page, with the report to the I/O
//  listeners. Not inlined, so ReadReported has no stack frame.
//
////////////////////////////////////////////////////////////////////////////////

__declspec (noinline) Byte MemoryBus::ReadFromDevice (Word address)
{
    MemoryDevice *  device = nullptr;
    Byte            value  = 0;



    m_ioAccesses += (address >> 8) == s_kIoPage ? 1 : 0;

    if (IsObservedPage (address) && m_ioObserver->OnIoAccess (address, false, 0, value))
    {
        m_floatingBusValue = value;
        return value;
    }

    device = FindDevice (address);

    if (device != nullptr)
    {
        value              = device->Read (address);
        m_floatingBusValue = value;

        if (IsIoReported (address, false))
        {
            ReportIoAccess (address, value, false);
        }
    }
    else if (address >= 0xC000 && address <= 0xCFFF)
    {
        // Unmapped I/O reads the floating bus. Outside that window an
        // unmapped address reads as 0 instead -- there is no bus to float.
        value = ReadFloatingBus();
    }

    return value;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadReported
//
//  A read of an address in a page that is watched, or that an I/O listener
//  takes some reads of. Every way out is a tail call, so a read no listener
//  takes, such as a keyboard poll, has no stack frame here.
//
////////////////////////////////////////////////////////////////////////////////

__declspec (noinline) Byte MemoryBus::ReadReported (Word address)
{
    if (m_pathWatched[address >> 8])
    {
        return ReadWatchedPage (address);
    }

    return IsIoReported (address, false) ? ReadFromDevice (address) : ReadUnreported (address);
}





////////////////////////////////////////////////////////////////////////////////
//
//  TryPeekIo
//
//  The device at a $C000-$CFFF address works out the byte without operating
//  anything; an address no device decodes reads the floating bus, as
//  ReadFromDevice has it.
//
////////////////////////////////////////////////////////////////////////////////

bool MemoryBus::TryPeekIo (Word address, Byte & value)
{
    MemoryDevice *  device = nullptr;



    value = 0;

    if (address < kIoFirst || address > kIoLast)
    {
        return false;
    }

    device = FindDevice (address);

    if (device == nullptr)
    {
        value = ReadFloatingBus();
        return true;
    }

    return device->TryPeekIo (address, value);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadWatchedPage
//
//  A read of a watched page: served from the shadow page when the MMU mapped
//  one, otherwise from the device exactly as an unwatched read would be, and
//  then reported to the watch sink.
//
////////////////////////////////////////////////////////////////////////////////

Byte MemoryBus::ReadWatchedPage (Word address)
{
    Byte *  page  = m_shadowReadPage[address >> 8];
    Byte    value = 0;



    value = (page != nullptr) ? page[address & 0xFF] : ReadFromDevice (address);

    ReportAccess (address, value, BusAccess::Read, std::nullopt);

    return value;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadDevice
//
////////////////////////////////////////////////////////////////////////////////

Byte MemoryBus::ReadDevice (Word address)
{
    MemoryDevice *  device = FindDevice (address);
    Byte            value  = 0;



    if (device != nullptr)
    {
        value              = device->Read (address);
        m_floatingBusValue = value;
    }
    else if (address >= 0xC000 && address <= 0xCFFF)
    {
        // Unmapped I/O: the video scanner's byte, or the last byte a device
        // drove without a source. Outside that window an unmapped address
        // reads as 0 instead -- there is no bus to float.
        value = ReadFloatingBus();
    }

    return value;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WriteByte
//
//  The write counterpart: page-table fast path below $C000, device dispatch
//  above it or wherever no page is mapped.
//
//  The write table is separate from the read table because the two genuinely
//  differ -- language-card RAM can be read-only while its underlying RAM is
//  still writable, and ROM maps for reads with no write page at all.
//
//  Riding along on the fast path is the video-dirty flag that drives the
//  render-skip gate, and its three conditions are ordered cheapest-first and
//  each drops a distinct class of write:
//
//    watched page  short-circuits the overwhelmingly common non-video write
//    screen hole   drops writes to the undisplayed bytes inside the text and
//                  hi-res pages, which firmware freely uses as scratch
//    value compare drops a re-store of the same byte
//
//  Together they mean an idle screen whose firmware is polling through the
//  screen holes stops re-rendering entirely -- which is where the render-skip
//  gate's savings actually come from.
//
//  The floating-bus value is updated on every write, including ones that
//  reached no device, because the value was driven onto the bus regardless of
//  whether anything latched it.
//
////////////////////////////////////////////////////////////////////////////////

void MemoryBus::WriteByte (Word address, Byte value)
{
    // Fast path: page table lookup for $0000-$BFFF
    if (address < 0xC000)
    {
        Byte * page = m_writePage[address >> 8];

        if (page != nullptr)
        {
            StoreInline (page, address, value);
            return;
        }

        // No page mapping -- fall through to device-based write (e.g., for ROM areas)
    }

    m_ioAccesses += (address >= s_kIoStart && address < s_kIoEnd) ? 1 : 0;

    if (m_areWritesReported[address >> 8])
    {
        WriteReported (address, value);
    }
    else
    {
        WriteUnreported (address, value);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  WritePushed
//
//  A CPU's push: into a page whose stores alone are watched, it is stored
//  with no report; anywhere else it is a write like any other.
//
////////////////////////////////////////////////////////////////////////////////

void MemoryBus::WritePushed (Word address, Byte value)
{
    Byte  * page = m_shadowWritePage[address >> 8];



    if (page == nullptr || m_pathWatched[address >> 8])
    {
        WriteByte (address, value);
        return;
    }

    StoreInline (page, address, value);
}





////////////////////////////////////////////////////////////////////////////////
//
//  StoreInline
//
//  A store into a mapped page. Forced inline rather than calling StoreToPage:
//  this is the hottest write, and the call is measurable, as it is in
//  ReadByte.
//
////////////////////////////////////////////////////////////////////////////////

__forceinline void MemoryBus::StoreInline (Byte * page, Word address, Byte value)
{
    Byte             * cell  = &page[address & 0xFF];
    const PageMarks  & marks = m_marks->write[address >> 8];



    if (m_videoWatched[address >> 8]                           &&
        (address & s_kScreenBlockMask) < s_kFirstScreenHoleByte &&
        *cell != value)
    {
        m_videoDirty = true;
        m_videoWrites++;
    }

    *cell          = value;
    *marks.written = 1;

    // Most stores are nowhere near code: no fetched byte is close enough
    // before this one for its instruction to cover it.
    marks.fetched[address & 0xFF] = 0;

    if ((address & 0xFE) == 0 || (marks.fetched[(address & 0xFF) - 1] | marks.fetched[(address & 0xFF) - 2]) != 0)
    {
        ClearFetchOnWrite (address);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  WriteUnreported
//
//  A write to an address with no mapped page that goes to no watch and no I/O
//  listener.
//
////////////////////////////////////////////////////////////////////////////////

__declspec (noinline) void MemoryBus::WriteUnreported (Word address, Byte value)
{
    MemoryDevice * device = nullptr;



    if (!IsIoObserved (address, value))
    {
        device = FindDevice (address);

        if (device != nullptr)
        {
            device->Write (address, value);
        }
    }

    m_floatingBusValue = value;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WriteToDevice
//
//  A write to an address with no mapped page, with the report to the I/O
//  listeners. Not inlined, so WriteReported has no stack frame.
//
////////////////////////////////////////////////////////////////////////////////

__declspec (noinline) void MemoryBus::WriteToDevice (Word address, Byte value)
{
    MemoryDevice * device = nullptr;



    if (!IsIoObserved (address, value))
    {
        device = FindDevice (address);

        if (device != nullptr)
        {
            device->Write (address, value);

            if (IsIoReported (address, true))
            {
                ReportIoAccess (address, value, true);
            }
        }
    }

    m_floatingBusValue = value;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WriteReported
//
//  A write to an address in a page that is watched, or that an I/O listener
//  takes some writes of.
//
////////////////////////////////////////////////////////////////////////////////

__declspec (noinline) void MemoryBus::WriteReported (Word address, Byte value)
{
    if (m_writesWatched[address >> 8])
    {
        WriteWatchedPage (address, value);
    }
    else if (IsIoReported (address, true))
    {
        WriteToDevice (address, value);
    }
    else
    {
        WriteUnreported (address, value);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryBus::SetIoObserver
//
////////////////////////////////////////////////////////////////////////////////

void MemoryBus::SetIoObserver (IIoAccessObserver * observer)
{
    constexpr Word  kLastSoftSwitch = 0xC0FF;



    m_ioObserver   = observer;
    m_lastObserved = (observer != nullptr && observer->IsSlotRomObserved()) ? kIoLast : kLastSoftSwitch;
}





////////////////////////////////////////////////////////////////////////////////
//
//  IsIoObserved
//
//  Whether the I/O observer took a write, so that no device sees it.
//
////////////////////////////////////////////////////////////////////////////////

bool MemoryBus::IsIoObserved (Word address, Byte value)
{
    Byte  ignored = 0;



    return IsObservedPage (address) && m_ioObserver->OnIoAccess (address, true, value, ignored);
}





////////////////////////////////////////////////////////////////////////////////
//
//  StoreToPage
//
//  A write landing in a mapped page.
//
//  Video-dirty raise: only a write that actually CHANGES a *displayed* byte in
//  a watched page marks the frame for re-render. The watched check
//  short-circuits the common non-video write; the screen-hole check drops
//  undisplayed scratch writes; and the value compare drops same-value
//  re-stores -- so an idle screen whose firmware polls through the screen
//  holes stops re-rendering.
//
////////////////////////////////////////////////////////////////////////////////

void MemoryBus::StoreToPage (Byte * page, Word address, Byte value)
{
    Byte * cell = &page[address & 0xFF];



    if (m_videoWatched[address >> 8]                           &&
        (address & s_kScreenBlockMask) < s_kFirstScreenHoleByte &&
        *cell != value)
    {
        m_videoDirty = true;
        m_videoWrites++;
    }

    *cell = value;
    *m_marks->write[address >> 8].written = 1;

    ClearFetchInPage (m_marks->write[address >> 8].fetched, page, address & 0xFF);

    if ((address & 0xFE) == 0)
    {
        ClearFetchBeforePage (address);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  WriteWatchedPage
//
//  A write to a watched page: stored through the shadow page when the MMU
//  mapped one, with the same video-dirty rule as the fast path, otherwise
//  dispatched to the device once; then reported to the watch sink. The byte a
//  memory write replaces is read before the store and reported with it; a
//  device write reports none, since reading a device back has side effects.
//
////////////////////////////////////////////////////////////////////////////////

void MemoryBus::WriteWatchedPage (Word address, Byte value)
{
    Byte *               page     = m_shadowWritePage[address >> 8];
    std::optional<Byte>  previous;



    if (page != nullptr)
    {
        previous = page[address & 0xFF];
        StoreToPage (page, address, value);
    }
    else
    {
        WriteToDevice (address, value);
    }

    ReportAccess (address, value, BusAccess::Write, previous);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReportAccess
//
//  An access on the watched path goes to the trace sink, and to the watch
//  sink when a watchpoint's page holds it; while the trace publishes every
//  page, the rest are the trace's alone.
//
////////////////////////////////////////////////////////////////////////////////

void MemoryBus::ReportAccess (Word address, Byte value, BusAccess access, std::optional<Byte> previous)
{
    if (m_traceSink != nullptr)
    {
        m_traceSink->OnWatchedAccess (address, value, access, previous);
    }

    if (m_watchSink != nullptr && (m_debugWatched[address >> 8] || (access == BusAccess::Write && m_storeWatched[address >> 8])))
    {
        m_watchSink->OnWatchedAccess (address, value, access, previous);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReportIoAccess
//
//  An access the union of the filters includes goes to each listener whose
//  own filter includes it.
//
////////////////////////////////////////////////////////////////////////////////

void MemoryBus::ReportIoAccess (Word address, Byte value, bool isWrite)
{
    size_t           index = (size_t) address - IoAccessFilter::kFirst;
    IIoAccessSink  * sink  = nullptr;
    size_t           slot  = 0;



    for (slot = 0; slot < m_ioFilters.size(); slot++)
    {
        sink = m_ioSinks.Get ((ObserverSlot) slot);

        if (sink != nullptr && (isWrite ? m_ioFilters[slot].writes : m_ioFilters[slot].reads).test (index))
        {
            sink->OnIoAccess (address, value, isWrite);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetIoAccessSink
//
//  The slot's listener and filter, and the union the access paths test. A
//  slot with no listener takes nothing.
//
////////////////////////////////////////////////////////////////////////////////

void MemoryBus::SetIoAccessSink (ObserverSlot slot, IIoAccessSink * sink, const IoAccessFilter & filter)
{
    m_ioSinks.Set (slot, sink);

    m_ioFilters[(size_t) slot] = (sink != nullptr) ? filter : IoAccessFilter();
    m_ioWanted                 = IoAccessFilter();

    for (const IoAccessFilter & each : m_ioFilters)
    {
        m_ioWanted.reads  |= each.reads;
        m_ioWanted.writes |= each.writes;
    }

    for (int pageIndex = kIoFirst >> 8; pageIndex <= kIoLast >> 8; pageIndex++)
    {
        UpdateReporting (pageIndex);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetReadPage / SetWritePage
//
//  The shadow table always takes the pointer; the published table takes it
//  unless the page is watched. A pointer the page already has changes
//  nothing: a soft switch re-points every page it could affect, and most of
//  them are where they were.
//
////////////////////////////////////////////////////////////////////////////////

void MemoryBus::SetReadPage (int pageIndex, Byte * page)
{
    if (pageIndex >= 0 && pageIndex < 0x100 && m_shadowReadPage[pageIndex] != page)
    {
        m_shadowReadPage[pageIndex] = page;
        m_readPage[pageIndex]       = m_pathWatched[pageIndex] ? nullptr : page;
        m_marks->read[pageIndex]    = FindMarks (pageIndex, page).fetched;
    }
}

void MemoryBus::SetWritePage (int pageIndex, Byte * page)
{
    if (pageIndex >= 0 && pageIndex < 0x100 && m_shadowWritePage[pageIndex] != page)
    {
        m_shadowWritePage[pageIndex] = page;
        m_writePage[pageIndex]       = m_writesWatched[pageIndex] ? nullptr : page;
        m_marks->write[pageIndex]    = FindMarks (pageIndex, page);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetReadPages
//
//  The marks of a run inside one registered buffer are consecutive, so the
//  buffer is looked up once. Any other run is mapped a page at a time, and a
//  page the memo has is mapped without a call: the language card's ROM comes
//  back each time software is done with its RAM.
//
////////////////////////////////////////////////////////////////////////////////

void MemoryBus::SetReadPages (int firstPage, int count, Byte * base)
{
    RamRegion  * region  = FindRunRegion (firstPage, count, base);
    Byte       * page    = base;
    Byte       * fetched = nullptr;
    int          index   = 0;



    if (region == nullptr)
    {
        SetLooseReadPages (firstPage, count, base);
        return;
    }

    fetched = region->fetched.data() + (base - region->base);

    for (index = firstPage; index < firstPage + count; index++)
    {
        if (m_shadowReadPage[index] != page)
        {
            m_shadowReadPage[index] = page;
            m_readPage[index]       = m_pathWatched[index] ? nullptr : page;
            m_marks->read[index]    = fetched;
        }

        page    += kPageBytes;
        fetched += kPageBytes;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetWritePages
//
////////////////////////////////////////////////////////////////////////////////

void MemoryBus::SetWritePages (int firstPage, int count, Byte * base)
{
    RamRegion  * region = FindRunRegion (firstPage, count, base);
    Byte       * page   = base;
    PageMarks    marks;
    int          index  = 0;



    if (region == nullptr)
    {
        for (index = 0; index < count; index++)
        {
            SetWritePage (firstPage + index, base != nullptr ? base + (size_t) index * kPageBytes : nullptr);
        }

        return;
    }

    marks.written = region->flags + (size_t) (base - region->base) / kPageBytes;
    marks.fetched = region->fetched.data() + (base - region->base);

    for (index = firstPage; index < firstPage + count; index++)
    {
        if (m_shadowWritePage[index] != page)
        {
            m_shadowWritePage[index] = page;
            m_writePage[index]       = m_writesWatched[index] ? nullptr : page;
            m_marks->write[index]    = marks;
        }

        page          += kPageBytes;
        marks.fetched += kPageBytes;
        marks.written++;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetLooseReadPages
//
//  SetReadPages for a run in no registered buffer.
//
////////////////////////////////////////////////////////////////////////////////

void MemoryBus::SetLooseReadPages (int firstPage, int count, Byte * base)
{
    Byte  * page = base;
    int     last = firstPage + count;



    for (int index = firstPage; index < last; index++)
    {
        if (base != nullptr && index >= 0 && index < 0x100 && m_marks->loose[(size_t) index][0].page == page)
        {
            m_shadowReadPage[index] = page;
            m_readPage[index]       = m_pathWatched[index] ? nullptr : page;
            m_marks->read[index]    = m_marks->loose[(size_t) index][0].fetched;
        }
        else
        {
            SetReadPage (index, page);
        }

        page = (base != nullptr) ? page + kPageBytes : nullptr;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  FindRegion
//
//  The registered buffer that contains a cell, or null. The search starts at
//  the one that contained the last cell, since a run of stores or of mapped
//  pages is mostly in one buffer.
//
////////////////////////////////////////////////////////////////////////////////

MemoryBus::RamRegion * MemoryBus::FindRegion (const Byte * cell)
{
    size_t  count = m_ramRegions.size();
    size_t  index = 0;



    if (m_lastRegion < count && m_ramRegions[m_lastRegion].Contains (cell))
    {
        return &m_ramRegions[m_lastRegion];
    }

    for (index = 0; index < count; index++)
    {
        if (m_ramRegions[index].Contains (cell))
        {
            m_lastRegion = index;
            return &m_ramRegions[index];
        }
    }

    return nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FindRunRegion
//
//  The registered buffer that contains all of a run of pages, or null.
//
////////////////////////////////////////////////////////////////////////////////

MemoryBus::RamRegion * MemoryBus::FindRunRegion (int firstPage, int count, const Byte * base)
{
    RamRegion * region = nullptr;



    if (base == nullptr || firstPage < 0 || count < 0 || firstPage + count > 0x100)
    {
        return nullptr;
    }

    region = FindRegion (base);

    if (region != nullptr && (size_t) count * kPageBytes > region->size - (size_t) (base - region->base))
    {
        region = nullptr;
    }

    return region;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FindMarks
//
//  Where the page a host pointer starts is marked. A page in no registered
//  buffer has the flag sink, so the write paths store a flag without testing
//  for one, and fetch bits made on first use.
//
////////////////////////////////////////////////////////////////////////////////

MemoryBus::PageMarks MemoryBus::FindMarks (int pageIndex, const Byte * page)
{
    std::array<LoosePage, 2>  & recent = m_marks->loose[(size_t) pageIndex];
    RamRegion                 * region = nullptr;
    size_t                      offset = 0;



    if (page == nullptr)
    {
        return { m_flagSink.get(), nullptr };
    }

    for (const LoosePage & loose : recent)
    {
        if (loose.page == page)
        {
            return { m_flagSink.get(), loose.fetched };
        }
    }

    region = FindRegion (page);

    if (region != nullptr)
    {
        offset = (size_t) (page - region->base);
        return { region->flags + offset / kPageBytes, region->fetched.data() + offset };
    }

    recent[1] = recent[0];
    recent[0] = { page, m_loosePages[page].data() };

    return { m_flagSink.get(), recent[0].fetched };
}





////////////////////////////////////////////////////////////////////////////////
//
//  NoteFetch
//
////////////////////////////////////////////////////////////////////////////////

void MemoryBus::NoteFetch (Word address)
{
    Byte * fetched = m_marks->read[address >> 8];



    if (fetched != nullptr)
    {
        fetched[address & 0xFF] = 1;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  IsFetched
//
////////////////////////////////////////////////////////////////////////////////

bool MemoryBus::IsFetched (Word address) const
{
    const Byte * fetched = m_marks->read[address >> 8];



    return fetched != nullptr && fetched[address & 0xFF] != 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ClearFetchInPage
//
//  The written byte's bit, then each of the two bytes before it in the page
//  whose instruction, by its opcode's length, covers the written byte.
//
////////////////////////////////////////////////////////////////////////////////

void MemoryBus::ClearFetchInPage (Byte * fetched, const Byte * page, int offset)
{
    fetched[offset] = 0;

    for (int back = 1; back <= 2 && offset - back >= 0; back++)
    {
        if (fetched[offset - back] != 0 && m_opcodeLengths[page[offset - back]] > back)
        {
            fetched[offset - back] = 0;
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ClearFetchBeforePage
//
//  A write to one of a page's first two bytes: each of the last two bytes of
//  the page before, through the write table, whose instruction runs on over
//  the written byte.
//
////////////////////////////////////////////////////////////////////////////////

void MemoryBus::ClearFetchBeforePage (Word address)
{
    static constexpr int  kPageBytes = 0x100;
    int                   offset     = address & 0xFF;
    int                   before     = (address >> 8) - 1;
    Byte                * fetched    = (before >= 0) ? m_marks->write[(size_t) before].fetched : nullptr;
    const Byte          * page       = (before >= 0) ? m_shadowWritePage[before] : nullptr;



    for (int back = offset + 1; back <= 2 && fetched != nullptr && page != nullptr; back++)
    {
        int  at = kPageBytes - (back - offset);

        if (fetched[at] != 0 && m_opcodeLengths[page[at]] > back)
        {
            fetched[at] = 0;
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ClearFetchOnWrite
//
//  The fetch bits a write to an address clears, through the page the write
//  table maps: for a store near fetched code, and for a write made around
//  the bus, as a debugger edit is.
//
////////////////////////////////////////////////////////////////////////////////

__declspec (noinline) void MemoryBus::ClearFetchOnWrite (Word address)
{
    Byte * page = m_shadowWritePage[address >> 8];



    if (page != nullptr)
    {
        ClearFetchInPage (m_marks->write[address >> 8].fetched, page, address & 0xFF);
    }

    if ((address & 0xFE) == 0)
    {
        ClearFetchBeforePage (address);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  MarkPointerWritten
//
//  A store straight into a registered buffer, as the language card's banks
//  take: its page's written flag, and its fetch bits.
//
////////////////////////////////////////////////////////////////////////////////

void MemoryBus::MarkPointerWritten (const Byte * cell)
{
    RamRegion  * region = FindRegion (cell);
    size_t       offset = 0;
    size_t       page   = 0;



    if (region != nullptr)
    {
        offset = (size_t) (cell - region->base);
        page   = offset / kPageBytes * kPageBytes;

        region->flags[offset / kPageBytes] = 1;
        ClearFetchInPage (region->fetched.data() + page, region->base + page, (int) (offset - page));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ClearRamFetchBits
//
//  A power cycle and a state load clear the bits of the RAM buffers.
//
////////////////////////////////////////////////////////////////////////////////

void MemoryBus::ClearRamFetchBits()
{
    for (RamRegion & region : m_ramRegions)
    {
        std::ranges::fill (region.fetched, (Byte) 0);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ClearAllFetchBits
//
//  A machine switch clears every bit.
//
////////////////////////////////////////////////////////////////////////////////

void MemoryBus::ClearAllFetchBits()
{
    ClearRamFetchBits();

    for (auto & [page, fetched] : m_loosePages)
    {
        fetched.fill (0);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  RegisterRamPages
//
//  A RAM buffer the page table may map, with one written flag per 256-byte
//  page of it. Every store the bus makes into a page of the buffer sets that
//  page's flag. Pages mapped before the buffer registered are resolved again
//  now. The owner unregisters it before the buffer goes; a bus that goes
//  first tells every owner still registered, so neither outliving the other
//  leaves a dangling pointer.
//
//  A page of the buffer mapped before now has loose fetch bits, which move
//  into the buffer's.
//
////////////////////////////////////////////////////////////////////////////////

void MemoryBus::RegisterRamPages (
    RamPages    * owner,
    const Byte  * base,
    size_t        size,
    Byte        * pageFlags)
{
    RamRegion  region { owner, base, size, pageFlags, std::vector<Byte> (size + kPageBytes, (Byte) 0) };



    UnregisterRamPages (base);

    std::erase_if (m_loosePages, [&region] (const auto & entry)
    {
        const auto  & [page, fetched] = entry;
        bool          isInside        = region.Contains (page);



        if (isInside)
        {
            std::ranges::copy (fetched, region.fetched.begin() + (page - region.base));
        }

        return isInside;
    });

    m_ramRegions.push_back (std::move (region));

    ResolvePageMarks();
}





////////////////////////////////////////////////////////////////////////////////
//
//  UnregisterRamPages
//
//  The pages mapped into the buffer mark nothing from here on.
//
////////////////////////////////////////////////////////////////////////////////

void MemoryBus::UnregisterRamPages (const Byte * base)
{
    std::erase_if (m_ramRegions, [base] (const RamRegion & region) { return region.base == base; });

    ResolvePageMarks();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ResolvePageMarks
//
//  Every mapped page is looked up again, after the registered buffers change.
//
////////////////////////////////////////////////////////////////////////////////

void MemoryBus::ResolvePageMarks()
{
    m_marks->loose.fill ({});

    for (int pageIndex = 0; pageIndex < 0x100; pageIndex++)
    {
        m_marks->read [(size_t) pageIndex] = FindMarks (pageIndex, m_shadowReadPage [pageIndex]).fetched;
        m_marks->write[(size_t) pageIndex] = FindMarks (pageIndex, m_shadowWritePage[pageIndex]);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetWatchedPage
//
//  Watching a page unpublishes it; unwatching republishes whatever the MMU set
//  in the meantime.
//
////////////////////////////////////////////////////////////////////////////////

void MemoryBus::SetWatchedPage (int pageIndex, bool watched)
{
    if (pageIndex >= 0 && pageIndex < 0x100)
    {
        m_debugWatched[pageIndex] = watched;
        PublishPage (pageIndex);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetStoreWatchedPage
//
////////////////////////////////////////////////////////////////////////////////

void MemoryBus::SetStoreWatchedPage (int pageIndex, bool watched)
{
    if (pageIndex >= 0 && pageIndex < 0x100)
    {
        m_storeWatched[pageIndex] = watched;
        PublishPage (pageIndex);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetTraceAllPages
//
//  On, every page takes the watched path, so the trace sink sees every
//  access; off, each page goes back to what the watch mask says.
//
////////////////////////////////////////////////////////////////////////////////

void MemoryBus::SetTraceAllPages (bool on)
{
    m_traceAllPages = on;

    for (int pageIndex = 0; pageIndex < 0x100; pageIndex++)
    {
        PublishPage (pageIndex);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetAllPagesWatched
//
//  For the heat map, which the CPU reports its accesses to: on, every page
//  takes the watched path, so no read or write is served from a page table
//  the CPU reads inline; off, each page goes back to what the watch mask and
//  the trace say.
//
////////////////////////////////////////////////////////////////////////////////

void MemoryBus::SetAllPagesWatched (bool on)
{
    m_allPagesWatched = on;

    for (int pageIndex = 0; pageIndex < 0x100; pageIndex++)
    {
        PublishPage (pageIndex);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PublishPage
//
//  A page on the watched path is published as null in both tables; any other
//  gets what the MMU set in the meantime.
//
////////////////////////////////////////////////////////////////////////////////

void MemoryBus::PublishPage (int pageIndex)
{
    bool  watched = m_debugWatched[pageIndex] || m_traceAllPages || m_allPagesWatched;



    m_watchedPageCount      += (watched ? 1 : 0) - (m_pathWatched[pageIndex] ? 1 : 0);
    m_pathWatched[pageIndex]   = watched;
    m_writesWatched[pageIndex] = watched || m_storeWatched[pageIndex];
    m_readPage[pageIndex]      = watched ? nullptr : m_shadowReadPage[pageIndex];
    m_writePage[pageIndex]     = m_writesWatched[pageIndex] ? nullptr : m_shadowWritePage[pageIndex];

    UpdateReporting (pageIndex);
}





////////////////////////////////////////////////////////////////////////////////
//
//  UpdateReporting
//
//  Called for each page whose watch or I/O listeners change.
//
////////////////////////////////////////////////////////////////////////////////

void MemoryBus::UpdateReporting (int pageIndex)
{
    m_areReadsReported [pageIndex] = m_pathWatched  [pageIndex] || IoAccessFilter::HasAnyInPage (m_ioWanted.reads,  pageIndex);
    m_areWritesReported[pageIndex] = m_writesWatched[pageIndex] || IoAccessFilter::HasAnyInPage (m_ioWanted.writes, pageIndex);
}





////////////////////////////////////////////////////////////////////////////////
//
//  AddDevice
//
//  Registers a device's address range, keeping the entry list sorted by start
//  address.
//
//  The bus does NOT own the device -- it stores a bare pointer, and the caller
//  (MachineManager's owned-device list) holds the lifetime. This is a routing
//  table, not a container.
//
//  Overlapping ranges are ALLOWED and are not diagnosed here. Dispatch is
//  documented as first-match-wins, several unit tests register overlaps
//  deliberately to verify exactly that, and a warning would be pure noise
//  during those runs. A real misregistration in the product surfaces as a
//  wrong-dispatch test failure, which names the actual problem.
//
//  Sorted insertion keeps the linear fallback scan in FindDevice ordered, so
//  first-match-wins means lowest-start-wins rather than
//  whoever-registered-first.
//
////////////////////////////////////////////////////////////////////////////////

void MemoryBus::AddDevice (MemoryDevice * device)
{
    BusEntry entry;
    Word     newStart = device->GetStart();
    Word     newEnd   = device->GetEnd();



    entry.start  = newStart;
    entry.end    = newEnd;
    entry.device = device;

    // Check for overlaps with existing devices. Overlap is documented as
    // a "first match wins" contract in MemoryBus dispatch, and several
    // unit tests register overlapping ranges intentionally to verify
    // that contract. Logging the overlap here would just produce noise
    // during those tests; real-product misregistrations surface via
    // wrong-dispatch test failures, not via this warning.

    // Insert sorted by start address
    auto it = lower_bound (m_entries.begin(),
                           m_entries.end(),
                           entry,
                           [] (const BusEntry & a, const BusEntry & b)
                           {
                               return a.start < b.start;
                           });

    m_entries.insert (it, entry);

    BuildIoDeviceMap();
}





////////////////////////////////////////////////////////////////////////////////
//
//  RemoveDevice
//
////////////////////////////////////////////////////////////////////////////////

void MemoryBus::RemoveDevice (MemoryDevice * device)
{
    auto it = remove_if (
        m_entries.begin(),
        m_entries.end(),
        [device] (const BusEntry & entry)
        {
            return entry.device == device;
        });



    m_entries.erase (it, m_entries.end());

    BuildIoDeviceMap();
}





////////////////////////////////////////////////////////////////////////////////
//
//  Validate
//
////////////////////////////////////////////////////////////////////////////////

HRESULT MemoryBus::Validate() const
{
    // Overlap is allowed by contract -- "first match wins" -- so this
    // method intentionally does not flag overlaps. Kept as a hook for
    // future invariants that don't conflict with the dispatch contract.
    return S_OK;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Reset
//
////////////////////////////////////////////////////////////////////////////////

void MemoryBus::Reset()
{
    for (auto & entry : m_entries)
    {
        entry.device->Reset();
    }

    m_floatingBusValue = 0xFF;
    m_videoDirty       = true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SoftResetAll
//
//  Phase 4 split-reset (FR-034). Fans out SoftReset to every attached
//  device. RAM-owning devices are no-ops here so user RAM survives soft
//  reset on the //e (audit §10 [CRITICAL]).
//
////////////////////////////////////////////////////////////////////////////////

void MemoryBus::SoftResetAll()
{
    for (auto & entry : m_entries)
    {
        entry.device->SoftReset();
    }

    m_floatingBusValue = 0xFF;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PowerCycleAll
//
//  Phase 4 split-reset (FR-035). Fans out PowerCycle so every DRAM-owning
//  device re-seeds from the shared Prng. Real //e DRAM is undefined at
//  power-on; the deterministic Prng stand-in is common emulator practice
//  for repeatable test runs (audit §10).
//
////////////////////////////////////////////////////////////////////////////////

void MemoryBus::PowerCycleAll (Prng & prng)
{
    for (auto & entry : m_entries)
    {
        entry.device->PowerCycle (prng);
    }

    m_floatingBusValue = 0xFF;
    ClearRamFetchBits();
}





////////////////////////////////////////////////////////////////////////////////
//
//  FindDevice
//
//  Resolves an address to its device, by two different mechanisms.
//
//  At or above $C000 -- the I/O and ROM window, where every fast-path miss
//  lands -- lookup is a DIRECT INDEX into a precomputed map. That range is
//  where soft switches live and is read constantly, so it cannot afford a
//  scan; BuildIoDeviceMap paints each device's footprint into that map
//  whenever the device set changes.
//
//  Below $C000 the linear scan is genuinely cold. Production maps all of
//  $0000-$BFFF through the page table, so this path is only reached on the
//  partial buses that unit tests construct, where a scan over a handful of
//  entries is entirely adequate.
//
//  The scan keeps the FIRST match rather than the last, honoring the
//  first-match-wins contract that AddDevice's sorted insertion establishes.
//
////////////////////////////////////////////////////////////////////////////////

MemoryDevice * MemoryBus::FindDevice (Word address) const
{
    MemoryDevice *  device = nullptr;



    if (address >= kIoMapBase)
    {
        // I/O is a direct-indexed map; the scan below is never reached for it.
        device = m_ioDeviceMap[address - kIoMapBase];
    }
    else
    {
        // Rare: a read/write to an unmapped low page. Production maps all of
        // $0000-$BFFF through the page table, so this only happens on partial
        // test buses; a linear scan of the handful of entries is fine here.
        for (const auto & entry : m_entries)
        {
            if (device == nullptr && address >= entry.start && address <= entry.end)
            {
                device = entry.device;
            }
        }
    }

    return device;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BuildIoDeviceMap
//
////////////////////////////////////////////////////////////////////////////////

void MemoryBus::BuildIoDeviceMap()
{
    fill (m_ioDeviceMap.begin(), m_ioDeviceMap.end(), nullptr);

    // Paint each device's footprint in $C000-$FFFF into the map. Walking the
    // entries from highest start address down to lowest lets a lower-start
    // device overwrite any overlap, so a lookup returns exactly what the
    // linear "first match wins" scan would (m_entries is sorted ascending by
    // start). Ranges below $C000 (main RAM) contribute nothing to the I/O map.
    for (auto it = m_entries.rbegin(); it != m_entries.rend(); ++it)
    {
        int lo = max<int> (it->start, kIoMapBase);
        int hi = it->end;

        for (int address = lo; address <= hi; address++)
        {
            m_ioDeviceMap[address - kIoMapBase] = it->device;
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SaveState
//
////////////////////////////////////////////////////////////////////////////////

HRESULT MemoryBus::SaveState (StateWriter & writer) const
{
    writer.BeginSection (kStateTag, kStateVersion);

    writer.WriteByte (m_floatingBusValue);

    return writer.EndSection();
}





////////////////////////////////////////////////////////////////////////////////
//
//  LoadState
//
////////////////////////////////////////////////////////////////////////////////

HRESULT MemoryBus::LoadState (StateReader & reader)
{
    HRESULT   hr      = S_OK;
    uint16_t  version = 0;



    hr = reader.BeginSection (kStateTag, kStateVersion, version);
    CHR (hr);

    reader.ReadByte (m_floatingBusValue);

    hr = reader.EndSection();
    CHR (hr);

    //  The bits aren't saved: a seek loads a keyframe here, and its replay to
    //  the target sets the bits of the code it runs again.
    m_videoDirty = true;
    ClearRamFetchBits();

Error:
    return hr;
}
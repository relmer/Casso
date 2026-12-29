#pragma once

#include "Pch.h"
#include "MemoryDevice.h"

class Prng;





////////////////////////////////////////////////////////////////////////////////
//
//  IIoAccessObserver
//
//  Something that watches the $C000-$C0FF soft switches ahead of the devices
//  that answer them, as the //c Plus accelerator watches the speaker, the
//  slots and the accelerator's registers. Returns true to take the access:
//  a read returns `outValue` and a write doesn't go to a device.
//
////////////////////////////////////////////////////////////////////////////////

class IIoAccessObserver
{
public:
    virtual ~IIoAccessObserver() = default;

    virtual bool  OnIoAccess (Word address, bool isWrite, Byte value, Byte & outValue) = 0;
};





////////////////////////////////////////////////////////////////////////////////
//
//  BusEntry
//
////////////////////////////////////////////////////////////////////////////////

struct BusEntry
{
    Word            start;
    Word            end;
    MemoryDevice *  device;
};





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryBus
//
//  The machine's address space: a page table for the fast paths, a device list
//  for everything else.
//
//  A ROUTING TABLE, not a container -- devices are held as bare pointers and
//  owned elsewhere. That is what lets the MMU re-point pages and the shell
//  tear the whole device set down on a machine switch.
//
//  The page table exists so a RAM access is one indexed load rather than a
//  range search. Only RAM pages participate; the I/O range always dispatches
//  through the device list, because those reads have side effects that a table
//  lookup would skip. Banking changes update entries IN PLACE, which is why a
//  CPU may cache the table pointer and serve reads inline.
//
//  Reset is split three ways because the distinctions are real. SoftReset is
//  Ctrl-Reset; PowerCycle additionally re-seeds indeterminate DRAM, threading
//  one shared Prng so every DRAM-owning device sees the same deterministic
//  pattern and a fault can be reproduced from a logged seed (FR-034/FR-035).
//
//  Video-dirty tracking lives here rather than in the renderer because this is
//  the only place that sees every write. Watched pages are marked by INDEX, so
//  main and aux are covered together -- the MMU re-points the same indices --
//  and the flag starts dirty so the very first frame paints.
//
////////////////////////////////////////////////////////////////////////////////

class MemoryBus
{
public:
    MemoryBus ();

    Byte ReadByte     (Word address);
    void WriteByte    (Word address, Byte value);

    void AddDevice    (MemoryDevice * device);
    void RemoveDevice (MemoryDevice * device);

    HRESULT Validate () const;

    void Reset ();

    // Phase 4 split-reset fan-out. SoftResetAll calls SoftReset on every
    // attached device; PowerCycleAll calls PowerCycle, threading the
    // shared Prng so every DRAM-owning device sees the same deterministic
    // pattern (FR-034, FR-035, audit §10).
    void SoftResetAll  ();
    void PowerCycleAll (Prng & prng);

    const vector<BusEntry> & GetEntries () const { return m_entries; }

    // The last byte on the bus: what an address nothing drives reads as when
    // no floating-bus source is set.
    Byte GetFloatingBusValue () const { return m_floatingBusValue; }

    // What an I/O address that nothing drives reads as.
    Byte ReadFloatingBus () const { return m_floatingBusSource ? m_floatingBusSource() : m_floatingBusValue; }

    // What an I/O address nothing drives reads as on an Apple II: the byte the
    // video scanner fetched in that cycle. The machine sets it; without one,
    // such a read returns the last byte on the bus.
    using FloatingBusFn = function<Byte ()>;
    void SetFloatingBusSource (FloatingBusFn fn) { m_floatingBusSource = move (fn); }

    // What a read of an I/O address returns with no observer, for an observer
    // that changes some of the bits.
    Byte ReadDevice (Word address);

    //  The observer of the $C000-$C0FF soft switches; caller-owned, null for
    //  none.
    void SetIoObserver (IIoAccessObserver * observer) { m_ioObserver = observer; }

    // Page table for fast $0000-$BFFF access. Each page (256 bytes) maps to
    // a host buffer; null = read-only / writes ignored. Only used for RAM
    // pages -- the I/O range ($C000+) always goes through the device list.
    Byte * GetReadPage  (Word address)        { return m_readPage[address >> 8]; }
    Byte * GetWritePage (Word address)        { return m_writePage[address >> 8]; }

    // Set up page mapping (called by EmulatorShell after RAM is created)
    void SetReadPage  (int pageIndex, Byte * page);
    void SetWritePage (int pageIndex, Byte * page);

    // The 256-entry read-page table itself, for a CPU that wants to serve
    // RAM/ROM reads inline (bypassing the virtual read dispatch). Entries are
    // updated in place on banking changes, so the returned pointer stays valid.
    Byte * const * GetReadPageTable () const { return m_readPage; }

    // Video-dirty tracking. Pages the renderer reads (text/hi-res, main +
    // aux, since aux is re-pointed at the same page index) are marked
    // "watched"; a write into any of them, or any banking change, raises
    // m_videoDirty. The render loop consults IsVideoDirty() to skip
    // re-rasterizing an unchanged screen, then ClearVideoDirty() after a
    // render. Starts dirty so the very first frame paints.
    void SetVideoWatchPage (int pageIndex, bool watched)
    {
        if (pageIndex >= 0 && pageIndex < 0x100)
        {
            m_videoWatched[pageIndex] = watched;
        }
    }

    bool IsVideoDirty    () const { return m_videoDirty; }
    void MarkVideoDirty  ()       { m_videoDirty = true; }
    void ClearVideoDirty ()       { m_videoDirty = false; }

    // Counts for the boot check: reads and writes of the soft switches, writes
    // to the slots' space, and writes that change a displayed byte.
    uint64_t GetIoAccessCount   () const { return m_ioAccesses; }
    uint64_t GetVideoWriteCount () const { return m_videoWrites; }

    // Banking-change callback (invoked by soft switches when banking state changes)
    using BankingChangedFn = function<void()>;
    void SetBankingChangedCallback (BankingChangedFn fn) { m_bankingChanged = move (fn); }
    void NotifyBankingChanged ()
    {
        // The switches that call this -- PAGE2, HIRES and DHIRES -- can
        // change what the screen shows without any write landing, so force
        // a repaint alongside the callback.
        m_videoDirty = true;

        if (m_bankingChanged)
        {
            m_bankingChanged ();
        }
    }

private:
    IIoAccessObserver *     m_ioObserver = nullptr;
    MemoryDevice * FindDevice   (Word address) const;
    Byte           DispatchRead (Word address);

    // Rebuild the I/O dispatch map from the current device list. Called from
    // the constructor and after any AddDevice / RemoveDevice -- the only events
    // that can change which device an address resolves to.
    void BuildIoDeviceMap ();

    vector<BusEntry>        m_entries;
    Byte                    m_floatingBusValue = 0xFF;
    FloatingBusFn           m_floatingBusSource;

    // I/O dispatch map. FindDevice used to linear-scan the device list on every
    // $C000+ read and write -- I/O plus ROM/language-card fetches, since only
    // $0000-$BFFF is served inline by the CPU's page table, and the ROM/LC bank
    // sits at the tail of the list so every fetched byte walked the whole scan.
    //
    // The address space is only 64 KiB, so we precompute the answer instead: a
    // direct byte->device map over $C000-$FFFF, indexed by (address - $C000).
    // A page-granular (address >> 8) map will not do -- page $C0 holds several
    // overlapping sub-page devices (keyboard $C000-$C063, speaker $C030-$C03F,
    // soft switches $C050-$C07F, ...), so byte granularity is required there.
    // BuildIoDeviceMap paints ranges lowest-start-wins, reproducing the scan's
    // "first match wins" overlap contract exactly; nullptr means unmapped
    // (floating bus). RAM ($0000-$BFFF) is never in the map -- the page table
    // serves it, and the rare null-low-page case keeps a linear-scan fallback.
    static constexpr int    kIoMapBase = 0xC000;
    static constexpr int    kIoMapSize = 0x10000 - kIoMapBase;  // $4000 = 16 KiB entries
    vector<MemoryDevice *>  m_ioDeviceMap;

    // Per-page redirection for $0000-$BFFF. Index is high byte of address.
    // Only entries 0x00-0xBF are meaningful; $C0+ stays device-routed.
    Byte *                  m_readPage [0x100] = {};
    Byte *                  m_writePage[0x100] = {};

    // Video-dirty tracking (see SetVideoWatchPage). m_videoWatched flags the
    // display pages; m_videoDirty is raised on a write to one of them or a
    // banking change, and starts true so the first frame renders.
    bool                    m_videoWatched[0x100] = {};
    bool                    m_videoDirty          = true;
    uint64_t                m_videoWrites         = 0;
    uint64_t                m_ioAccesses          = 0;

    BankingChangedFn        m_bankingChanged;
};

#pragma once

#include "Pch.h"
#include "IFloatingBusSource.h"
#include "IMachineState.h"
#include "IIoAccessSink.h"
#include "IWatchSink.h"
#include "ObserverSlots.h"

class Prng;
class RamPages;
class MemoryDevice;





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

    virtual bool  OnIoAccess        (Word address, bool isWrite, Byte value, Byte & outValue) = 0;

    //  Whether OnIoAccess is called for the slots' ROM space, $C100-$CFFF, too.
    virtual bool  IsSlotRomObserved () const { return false; }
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

class MemoryBus : public IMachineState
{
public:
    MemoryBus ();
    ~MemoryBus ();

    //  A machine switch moves a new bus in. The marks and the flag sink are
    //  on the heap, so the pointers to them stay good.
    MemoryBus (MemoryBus &&)              = default;
    MemoryBus & operator= (MemoryBus &&)  = default;

    // IMachineState: the floating-bus latch only. The page tables are derived
    // from the banking flags the MMU and language card restore, the watch and
    // trace masks are debugger configuration, and the attached devices save
    // themselves. A load marks the video dirty so the next frame repaints.
    HRESULT SaveState (StateWriter & writer) const override;
    HRESULT LoadState (StateReader & reader) override;

    // What unmapped I/O reads: the source's byte -- on an Apple II, the byte
    // the video scanner fetched on that cycle -- or, with no source, the last
    // value any device drove. Devices whose reads drive no data return
    // ReadFloatingBus for the same reason.
    void SetFloatingBusSource (IFloatingBusSource * source) { m_floatingBusSource = source; }

    //  The observer of the $C000-$C0FF soft switches, and of $C100-$CFFF when
    //  its IsSlotRomObserved is true; caller-owned, null for none.
    void  SetIoObserver        (IIoAccessObserver * observer);
    bool  HasFloatingBusSource () const                      { return m_floatingBusSource != nullptr; }
    Byte  ReadFloatingBus      ()                            { return (m_floatingBusSource != nullptr) ? m_floatingBusSource->GetFloatingBusByte() : m_floatingBusValue; }

    static constexpr uint32_t  kStateTag     = IMachineState::MakeTag ('B', 'U', 'S', ' ');
    static constexpr uint16_t  kStateVersion = 1;

    Byte ReadByte     (Word address);
    void WriteByte    (Word address, Byte value);

    // A side-effect-free read of $C000-$CFFF for the debugger: the byte the
    // device there works out (MemoryDevice::TryPeekIo), or the floating bus
    // where no device decodes the address.
    bool TryPeekIo    (Word address, Byte & value);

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

    // The last byte on the bus: what an address nothing drives reads as.
    Byte GetFloatingBusValue () const { return m_floatingBusValue; }

    // What a read of an I/O address returns with no observer, for an observer
    // that changes some of the bits.
    Byte ReadDevice (Word address);

    // Page table for fast $0000-$BFFF access. Each page (256 bytes) maps to
    // a host buffer; null = read-only / writes ignored. Only used for RAM
    // pages -- the I/O range ($C000+) always goes through the device list.
    Byte * GetReadPage  (Word address)        { return m_readPage[address >> 8]; }
    Byte * GetWritePage (Word address)        { return m_writePage[address >> 8]; }

    // Set up page mapping (called by EmulatorShell after RAM is created)
    void SetReadPage  (int pageIndex, Byte * page);
    void SetWritePage (int pageIndex, Byte * page);

    // The same for a run of pages mapped to consecutive pages of one buffer,
    // which looks the buffer up once. A null base unmaps the run.
    void SetReadPages  (int firstPage, int count, Byte * base);
    void SetWritePages (int firstPage, int count, Byte * base);

    // The 256-entry read-page table itself, for a CPU that wants to serve
    // RAM/ROM reads inline (bypassing the virtual read dispatch). Entries are
    // updated in place on banking changes, so the returned pointer stays valid.
    Byte * const * GetReadPageTable () const { return m_readPage; }

    // Debugger watch mask. A watched page is published as null in the tables
    // above, so every access to it takes the slow path and reaches the watch
    // sink; the page the MMU last set is kept in the shadow tables and served
    // from there. The shadow tables are also what a side-effect-free debugger
    // peek reads.
    void          SetWatchedPage     (int pageIndex, bool watched);

    // A page whose stores alone go to the watch sink. Its reads are served
    // as an unwatched page's are, and WritePushed stores into it unreported.
    void          SetStoreWatchedPage (int pageIndex, bool watched);
    void          WritePushed         (Word address, Byte value);

    void          SetWatchSink       (IWatchSink * sink)       { m_watchSink = sink; }
    IWatchSink  * GetWatchSink       () const                  { return m_watchSink; }
    bool          IsPageWatched      (int pageIndex) const     { return pageIndex >= 0 && pageIndex < 0x100 && m_debugWatched[pageIndex]; }
    Byte        * GetShadowReadPage  (Word address) const      { return m_shadowReadPage[address >> 8]; }
    Byte        * GetShadowWritePage (Word address) const      { return m_shadowWritePage[address >> 8]; }

    Byte * const * GetShadowReadPageTable () const      { return m_shadowReadPage; }

    // Written-page marking, for reverse execution's keyframes: a RAM buffer
    // registers one flag per 256-byte page of it, and every store the bus
    // makes into a mapped page sets that page's flag. A write made around the
    // bus, such as a debugger edit through the shadow table, calls
    // MarkWritten. The flags are the owner's to clear.
    void   RegisterRamPages   (RamPages * owner, const Byte * base, size_t size, Byte * pageFlags);
    void   UnregisterRamPages (const Byte * base);
    void   MarkWritten        (Word address)            { *m_marks->write[address >> 8].written = 1; ClearFetchOnWrite (address); }
    void   MarkPointerWritten (const Byte * cell);

    //  Fetch bits, one for each byte of each buffer a page maps: RAM, aux
    //  RAM, the language card's banks and ROM. An opcode fetch sets the bit
    //  of the byte the read page table reads from; a write clears the bit
    //  of the byte written and of each of the two bytes before it whose
    //  instruction covers it. A bank switch changes which bits an address
    //  reads, not the bits. The CPU sets the bits through the fetch table.
    //  Each bit is stored as a byte, so that a fetch is one store with no
    //  load before it.
    void              NoteFetch          (Word address);
    bool              IsFetched          (Word address) const;
    Byte * const *    GetFetchTable      () const      { return m_marks->read.data(); }
    void              SetOpcodeLengths   (std::array<uint8_t, 256> lengths) { m_opcodeLengths = lengths; }
    void              ClearRamFetchBits  ();
    void              ClearAllFetchBits  ();

    // The instruction trace: while on, every page takes the watched path, so
    // every access reaches the trace sink as well as the watch sink's pages;
    // off, the watch mask alone is published again. The watched page count
    // is the pages that take the watched path now.
    void          SetTraceAllPages  (bool on);
    void          SetTraceSink      (IWatchSink * sink)       { m_traceSink = sink; }
    IWatchSink  * GetTraceSink      () const                  { return m_traceSink; }
    bool          IsTracingAllPages () const                  { return m_traceAllPages; }

    // A listener on the I/O space for each observer slot: each access a
    // device at $C000-$CFFF decodes at an address its filter includes,
    // after the device acts on it.
    void  SetIoAccessSink     (ObserverSlot slot, IIoAccessSink * sink, const IoAccessFilter & filter);
    int   GetWatchedPageCount () const { return m_watchedPageCount; }

    // The access heat map: while on, every page takes the watched path, so the
    // CPU reaches the bus, and can report, for every read; off publishes the
    // pages as the watch mask and the trace have them.
    void   SetAllPagesWatched (bool on);
    bool   AreAllPagesWatched () const                  { return m_allPagesWatched; }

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
    MemoryDevice * FindDevice (Word address) const;

    Byte ReadUnreported   (Word address);
    Byte ReadObserved     (Word address);
    Byte ReadUnobserved   (Word address);
    Byte ReadReported     (Word address);
    Byte ReadFromDevice   (Word address);
    Byte ReadWatchedPage  (Word address);
    void WriteUnreported  (Word address, Byte value);
    void WriteReported    (Word address, Byte value);
    void WriteToDevice    (Word address, Byte value);
    void WriteWatchedPage (Word address, Byte value);
    void StoreToPage      (Byte * page, Word address, Byte value);
    void StoreInline      (Byte * page, Word address, Byte value);
    bool IsIoObserved     (Word address, Byte value);
    bool IsObservedPage   (Word address) const { return m_ioObserver != nullptr && address >= kIoFirst && address <= m_lastObserved; }
    void PublishPage      (int pageIndex);
    void UpdateReporting  (int pageIndex);
    void ReportAccess     (Word address, Byte value, BusAccess access, std::optional<Byte> previous);
    void ReportIoAccess   (Word address, Byte value, bool isWrite);

    // Whether an access at an address a device decoded goes to an I/O
    // listener: one load when there is none.
    bool IsIoReported (Word address, bool isWrite) const
    {
        size_t  index = (size_t) address - IoAccessFilter::kFirst;



        return m_ioSinks.IsAny() && index < IoAccessFilter::kSize && (isWrite ? m_ioWanted.writes : m_ioWanted.reads).test (index);
    }

    // Rebuild the I/O dispatch map from the current device list. Called from
    // the constructor and after any AddDevice / RemoveDevice -- the only events
    // that can change which device an address resolves to.
    void BuildIoDeviceMap ();

    vector<BusEntry>      m_entries;
    Byte                  m_floatingBusValue  = 0xFF;
    IFloatingBusSource  * m_floatingBusSource = nullptr;
    IIoAccessObserver   * m_ioObserver        = nullptr;
    Word                  m_lastObserved      = 0;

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
    static constexpr Word   kIoFirst   = 0xC000;
    static constexpr Word   kIoLast    = 0xCFFF;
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

    // Debugger watch mask (see SetWatchedPage). The shadow tables hold what
    // SetReadPage / SetWritePage were given; m_readPage / m_writePage hold the
    // same pointers except on pages that take the watched path, where they
    // hold null. m_debugWatched is the watchpoints' mask; m_pathWatched is
    // that mask, or every page while the trace is on, and is what the access
    // paths test. m_storeWatched is the pages SetStoreWatchedPage marked, and
    // m_writesWatched those and m_pathWatched's, which is what a write tests.
    Byte *                  m_shadowReadPage [0x100] = {};
    Byte *                  m_shadowWritePage[0x100] = {};
    bool                    m_debugWatched   [0x100] = {};
    bool                    m_pathWatched    [0x100] = {};
    bool                    m_storeWatched   [0x100] = {};
    bool                    m_writesWatched  [0x100] = {};
    IWatchSink *            m_watchSink              = nullptr;
    IWatchSink *            m_traceSink              = nullptr;
    bool                    m_allPagesWatched        = false;
    bool                    m_traceAllPages          = false;
    int                     m_watchedPageCount       = 0;     // the true entries of m_pathWatched

    // Whether a page is watched or an I/O listener takes reads, or writes, of
    // an address in it: the one test an access with no published page makes
    // for both. The other pages cost what they do with nothing watched.
    bool                    m_areReadsReported [0x100] = {};
    bool                    m_areWritesReported[0x100] = {};

    // The I/O listeners, their filters by slot, and the filters' union, which
    // the access paths test. The filters by slot are on the heap: a kilobyte
    // each, and a bus is often on a test's stack.
    ObserverSlots<IIoAccessSink>                    m_ioSinks;
    std::vector<IoAccessFilter>                     m_ioFilters = std::vector<IoAccessFilter> (kObserverSlotCount);
    IoAccessFilter                                  m_ioWanted;

    BankingChangedFn        m_bankingChanged;

    // A RAM buffer an owner registered (see RegisterRamPages): its written
    // flags, one per page, and its fetch bits, one per byte with a page to
    // spare.
    struct RamRegion
    {
        RamPages           * owner   = nullptr;
        const Byte         * base    = nullptr;
        size_t               size    = 0;
        Byte               * flags   = nullptr;
        std::vector<Byte>    fetched;

        bool  Contains (const Byte * cell) const { return cell >= base && cell < base + size; }
    };

    static constexpr size_t  kPageBytes = 0x100;

    using FetchPage = std::array<Byte, kPageBytes>;

    //  Where the stores into a mapped page and the fetches from it are
    //  marked: the page's written flag, or the sink, and its fetch bits,
    //  null for no page.
    struct PageMarks
    {
        Byte  * written = nullptr;
        Byte  * fetched = nullptr;
    };

    //  A page in no registered buffer, such as ROM, and its fetch bits.
    struct LoosePage
    {
        const Byte  * page    = nullptr;
        Byte        * fetched = nullptr;
    };

    //  The marks of the pages the shadow tables map now, and the last two
    //  loose pages mapped at each index, since software switches the language
    //  card between its ROM and its RAM often. On the heap: the bus is often
    //  a test's local.
    struct MarkTables
    {
        std::array<Byte *, 0x100>                    read  = {};
        std::array<PageMarks, 0x100>                 write = {};
        std::array<std::array<LoosePage, 2>, 0x100>  loose = {};
    };

    RamRegion * FindRegion        (const Byte * cell);
    RamRegion * FindRunRegion     (int firstPage, int count, const Byte * base);
    PageMarks   FindMarks         (int pageIndex, const Byte * page);
    void        ResolvePageMarks  ();
    void        SetLooseReadPages (int firstPage, int count, Byte * base);

    std::vector<RamRegion>       m_ramRegions;
    size_t                       m_lastRegion = 0;     // where FindRegion last found a cell
    std::unique_ptr<MarkTables>  m_marks      = std::make_unique<MarkTables>();

    //  The fetch bits of each loose page mapped so far, by the page's host
    //  pointer.
    std::unordered_map<const Byte *, FetchPage>  m_loosePages;

    void   ClearFetchOnWrite    (Word address);
    void   ClearFetchInPage     (Byte * fetched, const Byte * page, int offset);
    void   ClearFetchBeforePage (Word address);

    std::array<uint8_t, 256>  m_opcodeLengths = MakeDefaultLengths();

    static std::array<uint8_t, 256>  MakeDefaultLengths () { std::array<uint8_t, 256> lengths; lengths.fill (3); return lengths; }

    //  The written flag of a page in no registered buffer. On the heap, so
    //  a bus moved into a machine's has marks that point at its sink rather
    //  than at the moved-from bus.
    std::unique_ptr<Byte>  m_flagSink = std::make_unique<Byte> ((Byte) 0);
};

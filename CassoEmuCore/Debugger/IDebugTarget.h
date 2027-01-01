#pragma once

#include "Core/IWatchSink.h"
#include "Debugger/DebugAddress.h"
#include "Debugger/DebugMemoryImage.h"
#include "Debugger/DebugProcessor.h"
#include "Debugger/DiagnosticsSnapshot.h"
#include "Debugger/HeatTypes.h"
#include "Debugger/ITraceHistory.h"
#include "Debugger/Reply.h"
#include "Z80/Z80Registers.h"

class AccessHeatMap;
class Disk2NibbleRecord;
class IDisk2EventSink;
class DebugHook;
class IDiagnosticsProvider;
class IDisassemblyMachine;
class IHeatAccessFinder;
class IHeatRebuilder;
class IHistoryObserver;
class IOpcodeWatcher;
class IRegisterChangeSink;
class IRunObserver;
class IZ80InstructionWatcher;
class KeyframeStore;
class Microcode;
class TapeDeck;





////////////////////////////////////////////////////////////////////////////////
//
//  Target types
//
////////////////////////////////////////////////////////////////////////////////

enum class DebugCpuKind
{
    M6502,
    M65C02,
    Z80,
};

//  One range a bank prefix's word selects. A machine lists a row for each
//  range, so a space that appears at two places, as the Apple ///'s system
//  bank does, has two rows with the same word.
struct DebugMemorySpace
{
    //  The words for each processor's addresses, on a machine with a Z80.
    static constexpr const char  * kpszZ80   = "Z80";
    static constexpr const char  * kpszM6502 = "M6502";

    //  The 6502's addresses as the soft switches map them.
    static constexpr const char  * kpszMain  = "MAIN";

    std::string  word;
    Word         first = 0;
    Word         last  = 0;
};

//  A copy of one of those ranges: its bytes, and the region they are in.
struct DebugSpaceImage
{
    DebugMemorySpace   space;
    MemoryRegion       region = MemoryRegion::MainRam;
    std::vector<Byte>  bytes;
};

struct VideoPosition
{
    uint32_t  scanline    = 0;
    uint32_t  cycleInLine = 0;
};

//  A drive of a second Disk II card, with an empty path for an empty drive.
struct DebugSecondCardDisk
{
    int          slot  = 0;
    int          drive = 0;     // from 0
    std::string  path;
};

struct DebugMachineInfo
{
    static constexpr int  kMainDiskSlot = 6;

    std::string               name;
    std::string               title;
    std::vector<std::string>  disks;        // the main Disk II card's drives

    std::vector<DebugSecondCardDisk>  secondCardDisks;

    //  The cards' and ports' bus registers, for the operand tips.
    std::vector<DiagnosticsIoRegister>  ioRegisters;

    //  The card in each slot by its display name, empty for an empty slot,
    //  which labels the slot's ranges in the memory panes.
    std::array<std::string, 8>          slotCards;

    //  The model's directory name, by which the memory panes label the parts
    //  of its system ROM.
    std::string                         machineId;

    //  Whether the machine has aux RAM or a language card.
    bool                                hasBankedMemory = false;
};

//  The Disk II controller's state, read from its getters, never through the
//  bus: the selected drive, each drive's head, the motor, write mode, the
//  magnets on, and each drive's disk. An Apple II has drives 0 and 1, and
//  the Apple /// up to four.
struct DebugDiskState
{
    static constexpr int  kDriveCount = 4;

    int                                     slot          = 0;
    int                                     driveCount    = 2;
    int                                     selectedDrive = 0;
    std::array<int, kDriveCount>            quarterTrack  = {};
    bool                                    isMotorOn     = false;
    bool                                    isWriteMode   = false;
    Byte                                    phases        = 0;
    std::array<bool, kDriveCount>           isProtected   = {};
    std::array<bool, kDriveCount>           hasDisk       = {};
    std::array<std::string, kDriveCount>    imageName;
};

//  A disk in a drive, as the sectors a volume reader takes.
struct DebugMountedDisk
{
    std::string        path;
    std::vector<Byte>  sectors;
};

static constexpr size_t  s_kDebugPageCount = 256;

using WatchedPages = std::array<bool, s_kDebugPageCount>;





////////////////////////////////////////////////////////////////////////////////
//
//  IDebugTarget
//
//  The machine as the debugger sees it. Peek and Poke never disturb the
//  machine; ReadIo and WriteIo are real bus access and exist only for IN and
//  OUT. A run's stop is delivered to the observer set with SetRunObserver.
//
////////////////////////////////////////////////////////////////////////////////

class IDebugTarget
{
public:
    virtual ~IDebugTarget() = default;

    virtual Cpu6502Registers    GetRegisters      () const = 0;
    virtual void                SetRegisters      (const Cpu6502Registers & registers) = 0;

    //  The machine's registers outside the CPU, as the Apple ///'s E, B and
    //  Z, and a write to one by its name. The default list is empty.
    virtual void                GetMachineRegisters   (std::vector<DebugMachineRegister> & registers) const { registers.clear(); }
    virtual bool                TrySetMachineRegister (const std::string & name, Byte value)                { (void) name; (void) value; return false; }

    //  The Z80 of a SoftCard or an Applied Engineering board. Nothing else
    //  here applies on a machine without one. It is exclusive when it runs
    //  only while the 6502 is stopped. The next processor is the one whose
    //  instruction the machine's next step runs. The active one runs the
    //  program: the Z80 while it has control, or on a Premium SoftCard IIe
    //  while it isn't stopped or waiting for the 6502.
    virtual bool                HasZ80            () const { return false; }
    virtual bool                IsZ80Exclusive    () const { return false; }
    bool                        HasPremiumZ80     () const { return HasZ80() && !IsZ80Exclusive(); }
    virtual DebugProcessor      GetNextProcessor  () const { return DebugProcessor::M6502; }
    virtual DebugProcessor      GetActiveProcessor() const { return GetNextProcessor(); }
    virtual Z80Registers        GetZ80Registers   () const { return {}; }
    virtual void                SetZ80Registers   (const Z80Registers & registers) { (void) registers; }

    //  The byte the Z80 reads at one of its addresses, whatever space is
    //  selected; false where that is I/O or nothing.
    virtual bool                TryPeekZ80        (Word address, Byte & value) const { (void) address; value = 0; return false; }

    //  The Z80's address of the memory that the 6502 accesses at an address, and
    //  the 6502's of the memory at a Z80 address. False without such an address.
    virtual bool                TryGetZ80Address  (Word address, BusAccess access, Word & z80Address) const { (void) address; (void) access; z80Address = 0; return false; }
    virtual bool                TryGet6502Address (Word z80Address, Word & address) const { (void) z80Address; address = 0; return false; }

    //  The pages of Z80 addresses whose accesses the watch sink receives, and the
    //  pages the 6502 can access that memory at, marked in pages.
    virtual void                SetWatchedZ80Pages (const WatchedPages & z80Pages, WatchedPages & pages) { (void) z80Pages; (void) pages; }

    virtual bool                TryPeek           (Word address, Byte & value) const = 0;

    //  A $C000-$C0FF switch's byte from its device's side-effect-free peek
    //  (MemoryBus::TryPeekIo). TryPeek, and so every memory pane, never
    //  reads I/O; only the trial run of the PC's instruction calls this.
    virtual bool                TryPeekIo         (Word address, Byte & value) const { (void) address; value = 0; return false; }

    //  A byte of the ROM image at the address, whatever the bank switches
    //  map there now; false where no ROM covers it.
    virtual bool                TryPeekRom        (Word address, Byte & value) const { (void) address; value = 0; return false; }
    virtual bool                TryPoke           (Word address, Byte value) = 0;

    //  The spaces a bank prefix can select on this machine, and the
    //  selection: TryPeek, TryPoke, TryPatch and GetRegion then use the
    //  space's memory inside its ranges. An empty word returns them to the
    //  current view.
    virtual void                GetMemorySpaces      (std::vector<DebugMemorySpace> & spaces) const { spaces.clear(); }
    virtual bool                TrySelectMemorySpace (const std::string & word) { return word.empty(); }

    //  Everything TryPeek, TryPeekIo for I/O, and GetRegion would answer, all
    //  at once. A target that can copy whole pages overrides this; the
    //  default peeks each byte.
    virtual void                TakeMemoryImage   (DebugMemoryImage & image) const
    {
        for (size_t page = 0; page < DebugMemoryImage::kPages; page++)
        {
            image.regions[page] = GetRegion ((Word) (page * DebugMemoryImage::kPageBytes));
        }

        for (size_t address = 0; address < DebugMemoryImage::kBytes; address++)
        {
            image.readable[address] = (image.regions[address / DebugMemoryImage::kPageBytes] == MemoryRegion::Io)
                                    ? TryPeekIo ((Word) address, image.bytes[address])
                                    : TryPeek   ((Word) address, image.bytes[address]);
        }
    }

    //  Every range GetMemorySpaces lists, copied. The default list is empty.
    virtual void                TakeSpaceImages   (std::vector<DebugSpaceImage> & images) const { images.clear(); }

    //  A memory window's edit: RAM as a write, ROM into the image the CPU
    //  reads from, I/O refused.
    virtual bool                TryPatch          (Word address, Byte value) = 0;

    //  A program was loaded into memory from a host file, which starts its
    //  level of the debug project.
    virtual void                NoteHostFile      (const std::wstring & path) { (void) path; }

    virtual MemoryRegion        GetRegion         (Word address) const = 0;

    //  The same for an address in a given space. A target without banks
    //  accepts the current view only, and fails for any other space.
    virtual bool                TryPeek           (const DebugAddress & address, Byte & value) const          { value = 0; return address.IsCurrentView() && TryPeek (address.GetAddress(), value); }
    virtual bool                TryPoke           (const DebugAddress & address, Byte value)                  { return address.IsCurrentView() && TryPoke (address.GetAddress(), value); }
    virtual bool                TryPatch          (const DebugAddress & address, Byte value)                  { return address.IsCurrentView() && TryPatch (address.GetAddress(), value); }
    virtual bool                TryGetRegion      (const DebugAddress & address, MemoryRegion & region) const
    {
        region = address.IsCurrentView() ? GetRegion (address.GetAddress()) : MemoryRegion::MainRam;
        return address.IsCurrentView();
    }

    //  The memory the current view shows at an address, as an address in a
    //  fixed space; the address itself on a target without banks.
    virtual DebugAddress        ResolveCurrentView (Word address) const { return DebugAddress (address); }

    //  The memory TryPeek reads at an address: in the space selected with
    //  TrySelectMemorySpace where it covers the address, and otherwise in
    //  the current view.
    virtual DebugAddress        ResolveSelectedView (Word address) const { return ResolveCurrentView (address); }

    virtual Byte                ReadIo            (Word address) = 0;
    virtual void                WriteIo           (Word address, Byte value) = 0;
    virtual void                GetSoftSwitches   (std::vector<SoftSwitch> & switches) const = 0;

    //  Whether an Apple /// is in its Apple II emulation mode. The machine's
    //  info, switches and registers are then an Apple II's.
    virtual bool                IsApple2Emulation () const { return false; }

    //  What each page reads and writes, on a machine whose map isn't an
    //  Apple II's; false on every other.
    virtual bool                TryGetPageMap     (DiagnosticsMemoryMap & map) const { (void) map; return false; }

    // The slot of the card whose $C800 expansion ROM is selected, 0 for
    // none; false where that is not known.
    virtual bool                TryGetExpansionRomSlot (int & slot) const { slot = 0; return false; }

    virtual void                SetRunObserver    (IRunObserver * observer) = 0;
    virtual HRESULT             StartRun          (const RunRequest & request) = 0;
    virtual void                RequestPause      () = 0;
    virtual bool                IsPausePending    () const { return false; }  // a pause still on its way to the stop
    virtual void                SetHookInstalled  (bool installed) = 0;
    virtual void                SetStopConditions (DebugHook * conditions) = 0;
    virtual void                SetWatchedPages   (const WatchedPages & pages) = 0;

    // The opcodes, a 256-entry table read in place, whose fetches the CPU
    // tells the watcher of (see IOpcodeWatcher); null for none. A target with
    // no CPU of its own tells nobody.
    virtual void                SetOpcodeWatch    (const bool *, IOpcodeWatcher *) {}

    // Gets each instruction the Z80 is about to run; null for none.
    virtual void                SetZ80Watcher     (IZ80InstructionWatcher *) {}

    // Where an access to a watched page is reported.
    virtual void                SetWatchSink      (IWatchSink * sink) = 0;

    virtual VideoPosition       GetVideoPosition  () const = 0;
    virtual uint64_t            GetCycleCount     () const = 0;

    // The cycle count on history's clock, which a power cycle does not set
    // back; the CPU's count for a target with no history.
    virtual uint64_t            GetHistoryCycleCount () const { return GetCycleCount(); }

    // The Cpu::kPenalty bits the last instruction paid.
    virtual Byte                GetLastPenalties  () const = 0;

    // The address of the last instruction that transferred control; false
    // if none has since the CPU was reset.
    virtual bool                TryGetLastBranch  (Word & from) const = 0;

    // Where that instruction sent PC; false when it is not known.
    virtual bool                TryGetLastBranchTarget (Word & to) const   { (void) to; return false; }

    virtual DebugCpuKind        GetCpuKind        () const = 0;
    virtual const Microcode   * GetInstructionSet () const = 0;
    virtual DebugMachineInfo    GetMachineInfo    () const = 0;

    // What owns the instruction set, when the target has a copy of its own
    // rather than the live CPU's; null for the live CPU's.
    virtual std::shared_ptr<const std::vector<Microcode>>  GetInstructionTable () const { return nullptr; }

    // The bays of the Disk II cards' drives, the main card's first. The main
    // card's bay is kMainDiskBay whichever slot it is in, and a second card's
    // is its slot.
    static constexpr int                kMainDiskBay = 6;
    virtual std::vector<int>            GetDiskBays             () const { return { kMainDiskBay }; }

    // The Disk II card in a bay for disk breakpoints: its Breakpoints
    // listener slot, its state, its recent nibbles, a look-ahead of a drive's
    // next nibbles that moves nothing, and the address of the instruction
    // running. They fail for a bay without a card.
    virtual void                        SetDiskEventSink        (int, IDisk2EventSink *) {}
    virtual bool                        TryGetDiskState         (int, DebugDiskState &) const { return false; }
    virtual const Disk2NibbleRecord   * GetDiskRecord           (int) const { return nullptr; }
    virtual bool                        PeekDiskNibbles         (int, int, int, std::vector<Byte> &, bool &) const { return false; }
    virtual Word                        GetInstructionAddress   () const { return 0; }

    // The contents of the disks in the drives. The stamp differs after a disk
    // is inserted, ejected, or written, so a reader can use what it read.
    virtual uint64_t                    GetMountedDisksStamp    () const { return 0; }
    virtual void                        ReadMountedDisks        (std::vector<DebugMountedDisk> & outDisks) const { outDisks.clear(); }

    // The Apple ///'s memory map's listener for a change of its environment,
    // bank or zero page register. A target without them has none.
    virtual void                        SetRegisterChangeSink   (IRegisterChangeSink *) {}

    // The cassette deck and the bus cycle its transport runs by; null on a
    // target with no deck.
    virtual TapeDeck          * GetTapeDeck       ()           { return nullptr; }
    virtual uint64_t            GetBusCycle       () const     { return GetCycleCount(); }

    // The keyboard: a key is pending until the guest clears the strobe.
    virtual void                InjectKey         (Byte key) = 0;
    virtual bool                IsKeyPending      () const = 0;

    // The instruction trace. Turning it on starts a new one; off keeps what
    // it holds until it is turned on again or cleared. The window is up to
    // count entries from first, oldest first, raw fields only.
    virtual void                SetTraceOn        (bool on) = 0;
    virtual void                RestartTrace      () {}
    virtual bool                HasTraceHistory   () const { return false; }
    virtual bool                IsTraceOn         () const = 0;
    virtual void                ClearTrace        () = 0;
    virtual size_t              GetTraceSize      () const = 0;
    virtual void                GetTraceWindow    (size_t first, size_t count, std::vector<TraceRecord> & entries) const = 0;

    //  As GetTraceWindow, with every entry rebuilt from history before it
    //  returns, so none is a placeholder for one being rebuilt.
    virtual void                GetTraceWindowNow (size_t first, size_t count, std::vector<TraceRecord> & entries) const { GetTraceWindow (first, count, entries); }

    //  The entries that were ahead of the trace's first one and are gone from
    //  it, so this plus an entry's index is the same number for as long as the
    //  entry is in the trace.
    virtual uint64_t            GetTraceOrigin    () const { return 0; }

    //  The most entries in memory for the trace, live and rebuilt; HISTORY SAVE
    //  with no span writes the newest this many.
    virtual size_t              GetTraceWindowLength () const { return GetTraceSize(); }

    //  The index of the trace's first entry at or after cycle, when the
    //  target can find it faster than a search through its entries; false
    //  otherwise.
    virtual bool                TryFindTraceCycle (uint64_t cycle, size_t & outIndex) const { (void) cycle; (void) outIndex; return false; }

    //  A search in the background of the trace's entries from first on, or
    //  with isForward false of those before it, nearest first; matches gets
    //  each entry's raw fields, on other threads, a copy on each. Poll
    //  returns where it is and the match's place once found. A target with
    //  no trace to search fails it.
    using TraceMatchFn = std::function<bool (const TraceRecord &)>;

    virtual void                StartTraceSearch  (size_t first, bool isForward, const TraceMatchFn & matches) { (void) first; (void) isForward; (void) matches; }
    virtual void                PollTraceSearch   (TraceSearchStatus & outStatus, size_t & outIndex) { outStatus = { TraceSearchOutcome::Failed }; outIndex = 0; }
    virtual void                CancelTraceSearch () {}

    // The access heat map. On, every bus access and opcode fetch is counted;
    // off frees it, and the machine does no work for it. Fold brings the heat
    // up to the current cycle and gives the map, or null while it is off.
    // Clear forgets it without touching the machine, for a machine switch;
    // Reset zeroes what it has counted and keeps it on. The fade time is how
    // long a single access stays on it. A target with no machine has none.
    virtual void                    SetHeatMapOn   (bool on)        { (void) on; }
    virtual void                    ClearHeatMap   ()               {}
    virtual void                    ResetHeatMap   ()               {}
    virtual void                    SetHeatMapFade (double seconds) { (void) seconds; }
    virtual const AccessHeatMap   * FoldHeatMap    ()               { return nullptr; }

    // The heat map follows the machine through reverse execution's history:
    // the history it keeps its counts in and the rebuilder of its heat, or
    // none; the observer the history is to tell of what it does; a move
    // through history, isInterim while a drag of the timeline goes on;
    // whether it accumulates rather than fades; and whether its heat is
    // still being rebuilt.
    virtual void                    AttachHistory         (KeyframeStore * keyframes, IHeatRebuilder * rebuilder) { (void) keyframes; (void) rebuilder; }
    virtual IHistoryObserver      * GetHistoryObserver    ()                    { return nullptr; }
    virtual void                    NoteHistoryMoved      (bool isInterim)      { (void) isInterim; }
    virtual void                    SetHeatMapCumulative  (bool isCumulative)   { (void) isCumulative; }
    virtual bool                    IsHeatMapRebuilding   () const              { return false; }

    // The instruction that last wrote or read an address in one of the heat
    // map's spaces, as of where the machine stands, looked up in history
    // where the map does not hold it; and what looks it up there. A target
    // with no machine has none.
    virtual HeatAccessState  LookUpHeatMapAccess (HeatSpace space, bool isWrite, Word address, HeatLastAccess & outAccess)
    {
        (void) space;
        (void) isWrite;
        (void) address;

        outAccess = HeatLastAccess();
        return HeatAccessState::None;
    }

    virtual void             SetHeatAccessFinder (IHeatAccessFinder * finder) { (void) finder; }

    // The break on a read of RAM nothing has written since power-on, which
    // only the heat map sees, so arming it turns the map on; the read it is
    // holding for a stop, until cleared; the CPU addresses it leaves out,
    // as first and last of each span; and what the map can say about such
    // reads. A target with no machine has none.
    virtual void                 SetUnwrittenBreak   (bool isArmed)                                    { (void) isArmed; }
    virtual bool                 TryGetUnwrittenStop (HeatUnwrittenRead & outRead) const               { (void) outRead; return false; }
    virtual void                 ClearUnwrittenStop  ()                                                {}
    virtual void                 SetUnwrittenIgnore  (const std::vector<std::pair<Word, Word>> & spans) { (void) spans; }
    virtual HeatUnwrittenStatus  GetUnwrittenStatus  () const                                          { return {}; }

    // The devices that publish debugger panels. A target with no devices has
    // none, which is the default.
    virtual std::vector<const IDiagnosticsProvider *>  GetDiagnosticsProviders () const { return {}; }

    // The address the Mockingboard's page starts at; false where the machine
    // has none, which is the default.
    virtual std::vector<Word>  GetMockingboardBases () const { return {}; }

    // The machine's part of a disassembly of live memory: inline calls, and at a
    // stop, the resolved extended access of the instruction at the PC. Null on
    // a machine with neither, which is the default. The resolved address is
    // written with separator, ':' or '/'.
    virtual const IDisassemblyMachine  * GetDisassemblyMachine (bool isAtStop, char separator) const { (void) isAtStop; (void) separator; return nullptr; }

    // The address in its bank that the indirect instruction at the PC reads or
    // writes; false when its access is in the current view, which is the
    // default.
    virtual bool  TryGetStopAccess (DebugAddress & outAccess) const { (void) outAccess; return false; }
};

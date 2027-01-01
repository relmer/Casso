#pragma once

#include "Debugger/CFrameUnwinder.h"
#include "Debugger/CSoftStackRows.h"
#include "Debugger/DataBlockTable.h"
#include "Debugger/DebugAddress.h"
#include "Debugger/DebugFile.h"
#include "Debugger/DebugMemoryImage.h"
#include "Debugger/DisassemblyLineList.h"
#include "Debugger/DiagnosticsSnapshot.h"
#include "Debugger/HeatMapOptions.h"
#include "Debugger/IDebugTarget.h"
#include "Debugger/Reply.h"
#include "Debugger/Reverse/HistoryStatus.h"
#include "Debugger/StepUnit.h"
#include "Debugger/TraceFinder.h"
#include "Ui/Debugger/MemoryRegionKeys.h"

class CDebugInfo;
class HeatMapSymbols;
class Microcode;
class TraceFindProgress;
class TraceSaveProgress;
struct HeatAccessHover;
struct PascalSource;
struct PascalView;
class  PascalTips;

class DebugSession;





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerViewSnapshot
//
//  Everything the debugger window shows, as plain data.
//
//  A COPY, NOT A VIEW OF THE SESSION. The session belongs to the CPU thread and
//  the window to the UI thread, so the window never reads the session: the CPU
//  thread builds one of these and hands it across, and the window paints
//  whatever it last received.
//
////////////////////////////////////////////////////////////////////////////////

struct DebuggerViewSnapshot
{
    //  A code line's annotation in its parts; a view composes the parts its
    //  disassembly options turn on: the registers the instruction reads, the
    //  address it accesses and the byte there, the pointer an indirect mode
    //  reads, the flags, and the description of a location with a symbol.
    struct AnnotationParts
    {
        std::string  registers;
        std::string  operandValue;
        std::string  pointer;
        std::string  flags;
        std::string  about;
    };

    struct CodeLine
    {
        Word         address        = 0;
        std::string  bytes;
        std::string  instruction;
        std::string  label;
        bool         isCurrent      = false;
        bool         isBranchedFrom = false;
        bool         hasBreakpoint  = false;
        bool         isEnabled      = true;

        //  Where a branch or jump goes, and what the instruction acts on as
        //  the registers stand: its effective address and the byte there, or
        //  the flag a branch tests (FR-078).
        std::optional<Word>  target;
        std::string          annotation;
        AnnotationParts      annotationParts;

        //  False for a branch on the PC's line that the flags as they stand
        //  will not take; true wherever that is not known.
        bool                 isTargetTaken = true;

        //  What executing this instruction would leave behind, on the PC's
        //  line alone: no other line's register values are known (FR-107).
        std::string          effect;

        //  The operand as written in hex, which Go to resolves, and as shown,
        //  with a symbol for its address; empty for an operand that names no
        //  memory (immediate, implied, the accumulator).
        std::string          memoryOperand;
        std::string          shownOperand;

        //  Whether the instruction is the Z80's.
        bool                 isZ80         = false;

        //  A Z80 line's address in its operand and the symbol there, and the
        //  6502 addresses of the line and of the operand's address, where the
        //  6502 has one.
        std::optional<Word>  z80Operand;
        std::string          z80OperandSymbol;
        std::optional<Word>  memory;
        std::optional<Word>  operandMemory;

        //  The outermost source line that produced this address, where a
        //  debug file is loaded and one did.
        int          sourceFileId  = -1;
        int          sourceLine    = 0;

        //  Whether the line is in ROM, which an edit of the instruction does
        //  not change.
        bool         isRom         = false;

        //  Why the line is data rather than an instruction, where it is.
        DataOrigin   dataOrigin    = DataOrigin::None;

        //  The memory the line's bytes are in, and whether the CPU accesses
        //  that memory at the line's address now. A line that isn't mapped
        //  is in a view of another bank.
        DebugAddress  space;
        bool          isMapped      = true;

        //  The space word a command on the line is given, in a view of a
        //  memory space; empty in the current view.
        std::string   commandSpace;
    };

    //  A Z80 register pair, IX, IY, SP, and either processor's PC is a word.
    struct RegisterRow
    {
        std::string  name;
        std::string  value;
        bool         isWord = false;

        //  A machine register's bits, one line each, for its tip; empty for
        //  the CPU's registers.
        std::string  bits;
    };

    //  Where the video beam is: the scanline, and the cycle within it.
    struct BeamState
    {
        uint32_t  scanline = 0;
        uint32_t  cycle    = 0;
    };

    struct MemoryLine
    {
        Word         address = 0;
        std::string  bytes;
        std::string  characters;
        std::string  region;
    };

    //  One memory window's bytes from `first`, a region for each; an I/O byte
    //  is empty, since reading one would change the machine. The space is
    //  the window's memory space word, empty for the CPU's current view.
    struct MemoryWindow
    {
        int                               id    = 0;
        Word                              first = 0;
        std::vector<std::optional<Byte>>  bytes;
        std::vector<MemoryRegion>         regions;
        std::string                       space;

        //  What the window's find searches in a memory space; null in the
        //  current view.
        std::shared_ptr<const DebugMemoryImage>  image;
    };

    //  A byte of the 6502's stack, or a word of the Z80's. `memory` is its
    //  address in a memory pane, none for a Premium SoftCard IIe's memory.
    struct StackLine
    {
        Word                 address = 0;
        Word                 value   = 0;
        bool                 isWord  = false;
        std::optional<Word>  memory;
    };

    struct BreakpointLine
    {
        int             id      = 0;
        Word            address = 0;
        std::string     text;
        bool            enabled = true;
        BreakpointInfo  info;

        //  The symbol at the breakpoint's address, or empty.
        std::string     label;

        //  A BASIC line breakpoint on a line the program in memory doesn't
        //  have, so it cannot stop.
        bool            isAbsent = false;
    };

    //  basicName is a BASIC watch's variable, empty for an address;
    //  expression is a typed watch's text. A register's or an expression's
    //  value is not edited in the watch pane.
    struct WatchLine
    {
        int          id              = 0;
        Word         address         = 0;
        std::string  value;
        bool         enabled         = true;
        std::string  basicName;
        std::string  expression;
        bool         isValueEditable = true;
        std::string  error;
        bool         isRegister      = false;
        ProjectLevel level           = ProjectLevel::Machine;

        //  A C watch's value, then its members, elements, or target.
        std::vector<CWatchRow>  cRows;

        //  The Apple /// space the address is in.
        DebugAddress            space;

        //  The processor the address and the expression are for, and the
        //  address in a memory pane, none for a Premium SoftCard IIe's memory.
        DebugProcessor       processor = DebugProcessor::M6502;
        std::optional<Word>  memory;
    };

    //  One thing the instruction at the PC, or the one just executed, reads or
    //  writes (FR-095): what it is, and what it holds now. `key` is stable
    //  across stops, for the changed highlight.
    struct AutoWatchLine
    {
        std::string  key;
        std::string  label;
        std::string  value;
        bool         isRead  = false;
        bool         isWrite = false;

        //  Only the instruction that ran before this stop touched it.
        bool         isPrevious = false;

        //  The processor whose instruction it is, whose prefix is in the key, and
        //  the 6502's address of a byte at a Z80 address, where it has one.
        DebugProcessor       processor = DebugProcessor::M6502;
        std::optional<Word>  memory;
    };

    //  An Auto row of a stop in C or Pascal: an expression the source line reads or writes, or
    //  the previous statement wrote, with the rows under it for a struct,
    //  array or pointer. `key` is the expression. `assignedPaths` has the path
    //  of each row from the variable down to what the previous statement
    //  assigned in it, as `gGrid`, `gGrid[0]` and `gGrid[0][1]`.
    struct CAutoWatch
    {
        std::string             key;
        std::vector<CWatchRow>  rows;
        bool                    isPrevious = false;
        std::set<std::string>   assignedPaths;
    };

    //  Each source line's operand, then its result: file and line to both.
    using LineOperands = std::map<std::pair<int, int>, std::pair<std::string, std::string>>;

    //  The loaded debug file, as the source pane needs it.
    struct SourceState
    {
        std::wstring                  debugFilePath;
        std::string                   programKey;      // the debug file's path, which its source folders are found by
        std::string                   contentKey;      // the SHA-1 of its text, which changes when it is rebuilt
        std::vector<DebugSourceFile>  files;

        //  The text of each file by its id, for a walkthrough's sample, which
        //  has no file on disk; null for a debug file.
        std::shared_ptr<const std::map<int, std::string>>  sampleText;

        //  The Pascal listings, whose files are after the debug file's: the
        //  text of each by its id, and the lines a breakpoint can go on. Null
        //  with no listing.
        static constexpr int  kFirstPascalFileId = 1 << 19;     // the source panes' loose files are from 1 << 20

        std::shared_ptr<const std::map<int, std::string>>                        pascalText;
        std::shared_ptr<const std::set<std::pair<int, int>>>                     pascalLines;
        std::shared_ptr<const std::vector<std::shared_ptr<const PascalSource>>>  pascalSources;

        //  The text of a file that isn't read from the disk, or null.
        const std::string *  FindText (int id) const
        {
            for (const auto & texts : { sampleText, pascalText })
            {
                auto  found = (texts != nullptr) ? texts->find (id) : std::map<int, std::string>::const_iterator();



                if (texts != nullptr && found != texts->end())
                {
                    return &found->second;
                }
            }

            return nullptr;
        }

        //  A document whose listing another one took the place of.
        bool  IsGone       (int id) const { return id >= kFirstPascalFileId && !IsPascalFile (id); }
        bool  IsPascalFile (int id) const { return pascalText != nullptr && pascalText->contains (id); }

        //  A cc65 debug file with C symbols, which the notice infobar is for.
        bool                          hasCSymbols  = false;

        //  The line at PC: the outermost, which the pane shows, and the
        //  innermost, which is the macro body line when depth is above 0.
        int                           fileId       = -1;
        int                           line         = 0;
        int                           bodyFileId   = -1;
        int                           bodyLine     = 0;
        int                           depth        = 0;
        bool                          stepBySource = false;

        //  The program in memory isn't the debug file's, so no line maps to
        //  an address: there is no line at PC, no breakpoint on a line, and
        //  the line maps are empty.
        bool                          isStale      = false;

        //  Every line at PC, outermost first: the invocation, each macro it
        //  expands, and the body line last. A level counts from the front.
        std::vector<std::pair<int, int>>  places;

        //  Each breakpoint on a line in any file: file, line, breakpoint id.
        std::vector<std::tuple<int, int, int>>  breakpointLines;

        //  Every line that produced code, to the first address it produced.
        //  The same map is shared until another debug file is loaded.
        std::shared_ptr<const std::map<std::pair<int, int>, Word>>  lineAddresses;

        //  Every line that produced code, to the first range of addresses it
        //  produced, first and last; the same map is shared as the first
        //  addresses' map is.
        std::shared_ptr<const std::map<std::pair<int, int>, std::pair<Word, Word>>>  lineRanges;

        //  The other ranges of a line that produced code in more than one
        //  place, as a C line often does: every range after the first, in
        //  address order. A line with one range has no entry.
        std::shared_ptr<const std::map<std::pair<int, int>, std::vector<std::pair<Word, Word>>>>  lineMoreRanges;

        //  While heat is shown: the lines whose bytes in memory are not the
        //  line's now, as other code at the same addresses, which take no heat.
        std::shared_ptr<const std::set<std::pair<int, int>>>                          unmatchedLines;

        //  What each line in the PC's files reads, as the disassembly pane's
        //  operand column has it, and for the line at PC what it leaves too:
        //  the operand first, the result second. Built while the machine is
        //  stopped; the same map is shared while they do not change.
        std::shared_ptr<const LineOperands>                                lineOperands;

        //  Where the instruction at PC branches, jumps or calls to, and
        //  whether the flags as they stand take it.
        std::optional<Word>           pcTarget;
        bool                          isPcTargetTaken = true;

        //  The address of the branch, jump or call the last step took to the PC.
        std::optional<Word>           branchedFrom;
    };

    //  A window of the instruction trace: the entries from first, of the
    //  total it retains. While the machine is stopped, `next` holds the
    //  instructions it will run from the PC, with only their address, bytes,
    //  symbol and instruction filled.
    struct TraceState
    {
        bool                      isOn              = false;
        uint64_t                  total             = 0;    // the pane's rows: every entry, or those outside the skipped routines
        uint64_t                  first             = 0;    // the row of entries' first
        uint64_t                  entryCount        = 0;    // the trace's entries, skipped ones included
        TraceSkip                 skip;
        std::vector<TraceRecord>  entries;
        std::vector<TraceRecord>  next;
        std::optional<uint64_t>   markStart;   // the HISTORY MARK cycles
        std::optional<uint64_t>   markEnd;
        uint64_t                  markStartWallTime = 0;   // their host times, UTC FILETIME; 0 when unknown
        uint64_t                  markEndWallTime   = 0;
        uint64_t                  runStart          = 0;   // the cycle the last run began at
        SYSTEMTIME                runStartTime      = {};   // the local time it began at
    };

    Word                         pc     = 0;
    uint64_t                     cycles = 0;     // the CPU's cycles since power-on
    //  Where the branch, jump or call that brought the machine to the PC is,
    //  by a step or a run that stopped there; none where the machine came to
    //  the PC otherwise, or while running.
    std::optional<Word>          branchedFrom;
    //  Where the instruction at the PC branches, jumps or calls to, and
    //  whether the current flags take it, at a stop; none while
    //  running. A view draws the PC's arrow from these whether or not the
    //  PC's line is among its lines.
    std::optional<Word>          pcTarget;
    bool                         isPcTargetTaken = true;
    //  The last instruction that sent PC elsewhere, at any stop, and where it
    //  sent it, when that is known.
    std::optional<Word>          lastBranchFrom;
    std::optional<Word>          lastBranchTo;
    //  Whether the machine was stopped when this was built. The command bar
    //  gates on it: stepping a running machine is not a command it can take.
    bool                         isPaused      = false;
    //  The session's current processor, whose addresses a definition with no
    //  prefix has.
    DebugProcessor               processor     = DebugProcessor::M6502;
    bool                         hasZ80        = false;
    std::string                  name6502      = "6502";    // or "65C02"
    //  The processor whose instruction is next.
    DebugProcessor               nextProcessor = DebugProcessor::M6502;
    //  Each processor's PC, in DebugProcessor's order; the Z80's is 0 without one.
    std::array<Word, 2>          processorPcs  = {};

    std::string  GetProcessorName (DebugProcessor each) const { return (each == DebugProcessor::Z80) ? std::string ("Z80") : name6502; }

    //  Whether the line assembler takes the command box's lines, which read no
    //  command, so that Return on an empty box ends it rather than acting as a key.
    bool                         isAssembling  = false;
    CommandMode                  mode          = CommandMode::AppleWin;

    //  Why the machine last stopped, and at which breakpoint, if one.
    StopReason                   stopReason    = StopReason::Pause;
    std::optional<int>           stopBreakpoint;
    std::wstring                 stopText;     // the reason, for the status bar; empty after a step

    //  DebugSession::GetRunNotice at the stop, for the status bar.
    std::string                  runNotice;
    std::string                  machine;

    //  Whether the machine has aux RAM or a language card.
    bool                         hasBankedMemory = false;

    //  The error or result of the last action run from the window, not the
    //  console, and where the window displays it: over a pane, or in a
    //  message box. The console has no line of it. The serial changes with
    //  each action, so an action with no reply clears an older one, and a
    //  second action's same text is displayed again.
    std::vector<std::string>     actionReply;
    uint32_t                     actionReplySerial  = 0;
    std::wstring                 actionReplyPane;
    bool                         isActionReplyBoxed = false;
    std::wstring                 savedFile;               // the file an action saved, which the window offers to open
    uint32_t                     savedFileSerial    = 0;
    bool                         isActionReplyError = false;

    //  The cards' and ports' bus registers, for the operand tips.
    std::vector<DiagnosticsIoRegister>  ioRegisters;

    //  The card in each slot, which labels the slot's ranges, and the
    //  model's directory name, which labels the parts of its system ROM.
    std::array<std::string, 8>          slotCards;
    std::string                         machineId;

    //  Whether the machine has banks, which shows the Bank columns.
    bool                                hasBanks = false;

    //  The machine's memory spaces, for the bank lists; empty on a machine
    //  without banks.
    std::vector<DebugMemorySpace>       spaces;

    //  The bank each $1000 addresses are mapped to now, and whether an address
    //  in a bank is mapped.
    static constexpr int                         kMapBlockShift = 12;
    std::array<DebugAddress, (0x10000 >> kMapBlockShift)>  mappedSpaces;

    bool  IsMapped (const DebugAddress & at) const { return at.IsCurrentView() || mappedSpaces[(size_t) at.GetAddress() >> kMapBlockShift].IsSameSpace (at); }

    //  The CPU's instruction set, which the code pane assembles an edited
    //  instruction with, and the copy that owns it when the snapshot was
    //  built from a capture.
    const Microcode                                * instructionSet   = nullptr;
    std::shared_ptr<const std::vector<Microcode>>    instructionTable;

    //  The 64K the CPU saw when the snapshot was built from a capture, for a
    //  dialog that reads memory at an address typed into it; empty otherwise.
    std::shared_ptr<const DebugMemoryImage>          memoryImage;

    //  While paused, every line of the line list, with the address, bytes,
    //  label and instruction a code view's find searches; empty while the
    //  machine runs.
    std::shared_ptr<const std::vector<CodeLine>>     codeFind;

    //  Where the machine stands in its recorded history; the host fills it in.
    HistoryStatus                history;

    //  Where the symbols came from, one line a source: each built-in table
    //  and each file loaded; see DebuggerViewState::DescribeSymbolSources.
    std::vector<std::string>     symbolSources;
    std::vector<CodeLine>        code;

    //  Every disassembly view's lines, the first repeated in `code`; which
    //  are open, and which follows the PC.
    std::array<std::vector<CodeLine>, 4>  codeViews;
    std::array<bool, 4>                   codeOpen      = {};
    int                                   followView    = 0;

    //  The memory space word of each view, empty for the current view, and
    //  the lines a find searches in a view of a fixed space.
    std::array<std::string, 4>                                       codeSpace;
    std::array<std::shared_ptr<const std::vector<CodeLine>>, 4>      codeSpaceFind;

    //  The instruction to select in each view, set by the heat map's
    //  last-writer and last-reader menu rows, and a count that rises with
    //  each request, so a view selects each one once, in the first snapshot
    //  that contains it.
    std::array<std::optional<Word>, 4>    codeSelect       = {};
    std::array<uint32_t, 4>               codeSelectSerial = {};
    std::vector<RegisterRow>              registers;

    //  RC0-RC31 and then RS0-RS15 while llvm-mos debug info is loaded and the
    //  zero page can be read; empty otherwise.
    std::vector<RegisterRow>              softRegisters;

    std::string                           flags;
    std::optional<BeamState>              beam;
    std::vector<MemoryLine>               memory;
    std::vector<MemoryWindow>             memoryWindows;
    std::vector<StackLine>                stack;
    CallStackData                         callStack;
    std::vector<BreakpointLine>           breakpoints;
    int                                   nextBreakpointId = 0;   // the id the next breakpoint set takes

    //  The Disk II cards' slots, the main card's first, for a disk
    //  breakpoint's Data column and dialog; empty on a machine with none.
    std::vector<int>                      diskSlots;

    //  Whether the machine's CPU has unstable opcodes for a breakpoint to
    //  stop on: an NMOS 6502 does and a 65C02 doesn't.
    bool                                  hasUnstableOpcodes = false;

    //  The drives the main card's controller has: two, or four on the Apple ///.
    int                                   diskDriveCount = 2;

    //  Whether the breakpoints pane has a step to undo or redo (FR-120).
    bool                                  canUndoBreakpoints = false;
    std::wstring                          undoBreakpointsText;        // the step Undo would act on, as "delete breakpoint #3"
    std::wstring                          redoBreakpointsText;
    bool                                  canRedoBreakpoints = false;
    std::vector<WatchLine>                watches;

    //  The zero-page pointers, each the address its two bytes form and the
    //  first bytes there, as "$0300: A9 41 8D 00"; "--" for one disabled.
    std::vector<WatchLine>                zeroPagePointers;

    //  The bookmarks, each its id and address.
    std::vector<WatchLine>                bookmarks;

    //  The symbol tables, each its name, count and whether it is on, and
    //  every symbol in them; one object until the symbols change, so a pane
    //  rebuilds its rows only then.
    struct SymbolTableRow
    {
        std::string               name;
        size_t                    count     = 0;
        bool                      enabled   = true;
        SymbolTableId             id        = SymbolTableId::Main;
        std::vector<std::string>  origins;   // the files the table was loaded from, by file name
        DebugProcessor            processor = DebugProcessor::M6502;
    };

    struct SymbolFileRow
    {
        SymbolTableId   table     = SymbolTableId::Main;
        std::wstring    path;
        ProjectLevel    level     = ProjectLevel::Machine;
        DebugProcessor  processor = DebugProcessor::M6502;

        bool operator== (const SymbolFileRow &) const = default;
    };

    struct SymbolsState
    {
        std::vector<SymbolTableRow>  tables;
        std::vector<SymbolInfo>      symbols;

        //  The tables those rows are from, to look an address up in.
        std::shared_ptr<const SymbolTable>  lookup;
    };

    std::shared_ptr<const SymbolsState>   symbols;

    //  The Z80's, for its addresses. Null on a machine without one.
    std::shared_ptr<const SymbolsState>   symbolsZ80;

    const std::shared_ptr<const SymbolsState>  & GetSymbols (DebugProcessor each) const { return (each == DebugProcessor::Z80) ? symbolsZ80 : symbols; }

    //  The file each symbol table was loaded from, and its debug project level.
    std::vector<SymbolFileRow>            symbolFiles;

    //  The debug project's levels in effect; null with no debug projects.
    std::shared_ptr<const ProjectData>    projects;

    //  The bytes at each symbol's address, for a symbol that is not a
    //  constant or an I/O switch: as many as its size, from one to
    //  kMaxSymbolBytes. Read for every snapshot, since they change as the
    //  machine runs, and sorted by address.
    static constexpr size_t  kMaxSymbolBytes = 8;

    struct SymbolBytes
    {
        Word                               address = 0;
        size_t                             count   = 0;
        std::array<Byte, kMaxSymbolBytes>  bytes   = {};
    };

    std::vector<SymbolBytes>              symbolBytes;

    //  The profile, read while the machine is paused; none while it runs.
    //  Whether profiling is on, read either way. The data blocks and the
    //  step filter's entries.
    std::optional<ProfileData>            profile;
    std::optional<ProfileData>            profileByAddress;

    //  While the machine runs, the last profile built from history since it
    //  was paused; null for none. Every running snapshot has the same one.
    std::shared_ptr<const BuiltProfile>   builtProfile;

    //  Whether the profile is a walkthrough's sample, not the machine's.
    bool                                  isSampleProfile = false;

    //  Whether the routines of a Pascal program's profile are its procedures.
    bool                                  isProfileByProcedure = true;

    //  How much of a profile built from history is done, 0 to 1, while one
    //  builds.
    std::optional<double>                 profileProgress;
    bool                                  isProfiling = false;
    std::vector<DataBlockEntry>           dataBlocks;
    std::vector<StepFilterEntry>          stepFilters;

    //  What the instruction at the PC touches, and the one before it.
    std::vector<AutoWatchLine>            autoWatches;

    //  With the selected frame at a line of C or Pascal, the line's variables and
    //  what the line before it assigned.
    bool                                  isAtSourceLine = false;
    std::vector<CAutoWatch>               cAutoWatches;

    //  With the selected frame in p-code, what its instruction touches, and what
    //  the one before it wrote and pushed.
    bool                                  isAtPCode = false;
    std::vector<CAutoWatch>               pcodeAutoWatches;

    //  The values that the running procedure's instruction takes, and its
    //  result. Null between two instructions' parts.
    struct PCodeValues
    {
        std::string         inputs;
        std::string         result;

        //  The offset a jump would go to, whether it is taken, and the offset of
        //  the jump that the last step took to this instruction.
        std::optional<int>  target;
        bool                isTaken = false;
        std::optional<int>  jumpedFrom;
    };

    std::shared_ptr<const PCodeValues>    pcodeValues;

    //  While the PC is in C code with llvm-mos debug info: the frame's
    //  parameters and locals with their members, elements, and targets, and
    //  the source view's tip for each variable name in scope.
    //  The C frames of the call stack, innermost first, and the one whose
    //  locals cLocals has.
    std::vector<CWatchRow>                cLocals;
    std::vector<CFrame>                   cFrames;
    size_t                                cFrame = 0;
    std::map<std::string, std::string>    cTips;

    //  The same tips for the locals of each frame of cFrames, by the name the
    //  source has.
    std::vector<std::map<std::string, std::string>>  cFrameTips;

    //  The Stack pane's Soft stack section, in the same cases: a heading for
    //  each C frame and the bytes of its soft stack frame.
    std::vector<CSoftStackLine>           softStack;

    //  The loaded llvm-mos debug info, which the breakpoint dialog checks a
    //  C condition against; null without it.
    std::shared_ptr<const CDebugInfo>     cInfo;
    std::optional<SourceState>            source;

    //  While an Apple Pascal interpreter is in memory; at a stop, everything
    //  its panes list, and the frame the Call stack pane selected.
    bool                                  hasPascal   = false;
    std::shared_ptr<const PascalView>     pascalView;
    size_t                                pascalFrame = 0;

    //  Whether a listing has the selected frame's variables, which are then
    //  in cLocals, and the source view's tips.
    bool                                  isPascalDeclared = false;
    std::shared_ptr<const PascalTips>     pascalTips;

    //  What a step goes by. A walkthrough's sample program has source lines
    //  whatever the session has.
    StepUnit                              stepUnit    = StepUnit::Instruction;

    StepUnit  GetStepUnit () const { return (source.has_value() && source->stepBySource) ? StepUnit::SourceLine : stepUnit; }

    TraceState                            trace;
    TraceFindState                        traceFind;      // the trace pane's find over history

    //  The file names of the loaded debug and symbol files whose program
    //  isn't in memory; their source lines and labels are hidden.
    std::vector<std::string>              staleFileNames;

    //  The text of the infobar for a Pascal listing, empty for none.
    std::string                           pascalNotice;

    //  The heat map pane's levels, one per address and kind, 0 for cold;
    //  empty while the pane is hidden and nothing is recorded. Level 255
    //  stands for top: accesses a second while fading, the busiest
    //  address's count while cumulative. While fading, after a move through
    //  history, isRebuilding until the heat at the landing is rebuilt. The
    //  levels are of one bank, of those the machine has; with the mouse over
    //  a cell, its last writer and reader in that bank. Beside the levels:
    //  which addresses were fetched as opcodes, those among them fetched from
    //  the memory `values` is read from, the bank's bytes as they
    //  stand (-1 where one cannot be read without changing the machine), each
    //  address's MemoryRegionKeys key in the CPU's bank (empty in any other),
    //  each opcode's mnemonic with its operand's form ("LDA (..),Y"), and
    //  where in the bank the PC and the stack pointer are, when they are in it.
    using OpcodeForms = std::vector<std::string>;

    struct HeatMapState
    {
        std::vector<Byte>                       execute;
        std::vector<Byte>                       read;
        std::vector<Byte>                       write;
        std::vector<Byte>                       opcodes;
        std::vector<Byte>                       instructions;
        std::vector<int16_t>                    values;
        std::vector<uint16_t>                   regions;
        std::shared_ptr<const OpcodeForms>      opcodeForms;
        std::optional<Word>                     pc;
        std::optional<Word>                     stack;
        double                                  top          = 0.0;
        bool                                    isRebuilding = false;
        HeatMapOptions::Bank                    bank         = HeatMapOptions::Bank::Cpu;
        std::vector<HeatMapOptions::Bank>       banks;
        bool                                    hasAux       = false;
        bool                                    isPremiumZ80 = false;
        std::shared_ptr<const HeatAccessHover>  hover;

        //  A new number each time the map is read, so the window knows a
        //  snapshot holding the last reading again has nothing new in it.
        uint64_t                                serial       = 0;

        //  The reads of RAM nothing had written, but those in the ranges
        //  left out, and the writes that changed their byte, the same way;
        //  and the bytes the debugger edited, a mark each.
        std::vector<Byte>                       unwritten;
        std::vector<Byte>                       changed;
        std::vector<Byte>                       edited;

        //  Whether the map was read for it, which it isn't while the map is
        //  not on screen.
        bool  IsRead() const
        {
            return serial != 0 || !execute.empty() || !read.empty() || !write.empty() || !opcodes.empty() || !instructions.empty() ||
                   !values.empty() || !regions.empty() || !unwritten.empty() || !changed.empty() || !edited.empty();
        }
    };

    HeatMapState                          heatMap;

    //  The CPU's address space's levels for the heat columns, read while any
    //  is shown as the heat map's are; none while none is.
    struct HeatColumnLevels
    {
        std::vector<Byte>  execute;
        std::vector<Byte>  read;
        std::vector<Byte>  write;

        //  Applesoft statements begun at each address, for the BASIC program
        //  pane's lines.
        std::vector<Byte>  statement;

        //  Each address's count of runs, reads, writes and statements since
        //  counting began, for a heat cell's tip; a count past the largest
        //  32-bit value reads as that value.
        std::vector<uint32_t>  executeCount;
        std::vector<uint32_t>  readCount;
        std::vector<uint32_t>  writeCount;
        std::vector<uint32_t>  statementCount;
    };

    std::shared_ptr<const HeatColumnLevels>  heatColumns;

    //  The same at the Z80's addresses, while the Z80 is the current processor;
    //  and the levels for the disassembly's lines.
    std::shared_ptr<const HeatColumnLevels>  heatColumnsZ80;

    //  The levels of each bank with a loaded Pascal segment, for the P-code pane's
    //  lines. The code of a 128K system is in auxiliary memory, and on the
    //  Apple /// it is in the numbered banks.
    std::map<HeatMapOptions::Bank, std::shared_ptr<const HeatColumnLevels>>  heatColumnsPascal;

    const HeatColumnLevels  * GetCodeHeat () const { return (processor == DebugProcessor::Z80 ? heatColumnsZ80 : heatColumns).get(); }

    //  The symbols the heat map's ranges are read against. The same copy is
    //  shared from snapshot to snapshot until the symbols change.
    std::shared_ptr<const HeatMapSymbols> heatMapSymbols;
    std::shared_ptr<const HeatMapSymbols> heatMapSymbolsZ80;

    //  The pane CODE, DATA or CONSOLE last asked to bring forward. The
    //  window acts on it once, when the serial changes.
    std::wstring                          showPane;
    uint32_t                              showPaneSerial = 0;

    //  The line the last console line's reply offers instead of it (FR-127),
    //  empty for none. The window offers it once, when the serial changes.
    std::string                           suggestion;
    uint32_t                              suggestionSerial = 0;

    //  The progress of a HISTORY FIND run from the console, which the window
    //  reads while the search runs and cancels on Escape. The same object in
    //  every snapshot.
    std::shared_ptr<TraceFindProgress>    findProgress;
    std::shared_ptr<TraceSaveProgress>    saveProgress;

    //  Every device of the machine that publishes a panel, whether its panel
    //  is open, and the rows of each open one.
    struct PanelInfo
    {
        std::string  id;
        std::string  title;
        bool         open = false;
    };

    std::vector<PanelInfo>            panels;
    std::vector<DiagnosticsSnapshot>  diagnostics;

    //  The last Go to resolved on the CPU thread: which memory window, where
    //  (nothing when the text did not resolve), what was typed, and a serial
    //  that tells a new one from one already acted on.
    struct GoTo
    {
        int                  window = 0;
        std::optional<Word>  address;
        std::string          text;
        std::string          error;
        uint32_t             serial = 0;
    };

    std::optional<GoTo>  goTo;

    //  The last S or SH's hits and the last MC's differences, each with a
    //  serial that moves when a new one replaces it.
    std::vector<Word>               searchHits;
    uint64_t                        searchSerial  = 0;
    std::vector<CompareDifference>  comparison;
    uint64_t                        compareSerial = 0;

    //  The Applesoft program while a BASIC pane is open: whether Applesoft
    //  is in the $D000 bank, its lines when the chain from TXTTAB ends as it
    //  should, the line being run (none in direct mode or at the ] prompt)
    //  and the byte after TXTPTR, which is the start of a statement about to
    //  run or a byte of the one running. The variables and frames are read
    //  only while the machine is paused, and hasValues is true then.
    struct BasicState
    {
        bool                         isApplesoft  = false;    // a BASIC interpreter the debugger reads is in memory
        std::string                  dialect;                 // its name: Applesoft or Business BASIC
        bool                         hasLongNames = false;    // a variable's name is its whole name, not two characters
        std::string                  reason;                  // why none is, when the machine has one the debugger does not read
        int                          numberColumn = 0;        // LIST's column for a line's first statement; 0 for one space after the number
        bool                         hasProgram   = false;
        std::vector<BasicLine>       lines;
        std::optional<Word>          line;
        Word                         textPointer  = 0;
        bool                         hasValues    = false;
        std::vector<BasicVariable>   variables;
        std::vector<BasicArray>      arrays;
        std::vector<BasicFrame>      frames;
    };

    std::optional<BasicState>  basic;
};

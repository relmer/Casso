#pragma once

#include "I6502DebugInfo.h"
#include "Debugger/Basic/ApplesoftProgram.h"
#include "Debugger/CallRegisters.h"
#include "Debugger/CSoftRegisters.h"
#include "Debugger/CWatchRow.h"
#include "Debugger/DebugAddress.h"
#include "Debugger/DebugCommand.h"
#include "Debugger/DebugProcessor.h"
#include "Debugger/Pascal/PascalView.h"
#include "Debugger/RegisterChangeSpec.h"
#include "Debugger/Reverse/ReverseOutcome.h"
#include "Debugger/RoutineProfile.h"
#include "Disassembler.h"
#include "Z80/Z80Registers.h"
#include "Z80/Z80TraceRegisters.h"

class LineTable;
class StepFilter;





////////////////////////////////////////////////////////////////////////////////
//
//  Reply data kinds
//
//  One struct per data kind in the debug channel protocol. Text and JSON are
//  both rendered from these, never from each other.
//
////////////////////////////////////////////////////////////////////////////////

enum class CommandStatus
{
    Ok,
    Error,
    NotAvailable,
    Unknown,
};

enum class MemoryRegion
{
    MainRam,
    AuxRam,
    LcBank1,
    LcBank2,
    Rom,
    SlotRom,
    Io,
    SystemBank,
    Bank0,
    BankLast = Bank0 + 0x0E,    // the Apple ///'s banks 0 to E, in order from Bank0
};

enum class BreakpointKind
{
    Address,
    Opcode,
    Register,
    Memory,
    Brk,
    Interrupt,
    MemoryValue,
    Disk,
    BasicLine,
    BasicVariable,
    BasicError,
    PascalCode,
    PascalLine,
    PascalChange,
    PascalError,
    RegisterChange,
    UnwrittenRead,      // the session's own stops, listed in the Breakpoints
    VideoLine,          // pane but no entries of the breakpoint table
    Beam,
    UnstableOpcode,
};

enum class WatchAccess
{
    Read,
    Write,
    ReadWrite,
};

enum class WatchListKind
{
    Watch,
    ZeroPage,
    Bookmark,
};

// When a watchpoint stops: after the access has happened, reported by the
// bus, or before the instruction whose operand would make it.
enum class WatchMode
{
    After,
    Before,
};

enum class SymbolTableId
{
    Main,
    Basic,
    Asm,
    User,
    User2,
    Src,
    Src2,
    Dos33,
    ProDos,
};

// Lines with no other structure: ECHO, PRINT, a script's collected output.
// isHistoryDiscarded is for a command that ended the history after a point in
// the past, and one of the lines is about it too.
struct MessageData
{
    std::vector<std::string>  lines;
    bool                      isHistoryDiscarded = false;
};

// BPLOGS: the messages logging breakpoints wrote, oldest first; none is an
// empty list.
struct BreakpointMessagesData
{
    std::vector<std::string>  messages;
};

//  A register of the machine outside the CPU, as the Apple ///'s environment
//  register E, and a description of its bits, one line each.
struct DebugMachineRegister
{
    std::string  name;
    Byte         value = 0;
    std::string  bits;
};

struct RegistersData
{
    Cpu6502Registers  registers = {};

    //  One register to show, as WinDbg's `r a` asks for: A, X, Y, S, PC or P.
    //  Empty for all of them.
    std::string       only;

    //  The machine's registers outside the CPU, after the 6502's; none on an
    //  Apple II.
    std::vector<DebugMachineRegister>  machine;

    //  RC0-RC31 as the zero page has them, while llvm-mos debug info is
    //  loaded.
    std::optional<CSoftRegisters::Bytes>  softRegisters;

    //  The Z80's. With a value here, the reply is for the Z80.
    std::optional<Z80Registers>           z80;
};

struct MemoryRow
{
    Word                              address = 0;
    std::vector<std::optional<Byte>>  bytes;
    MemoryRegion                      region  = MemoryRegion::MainRam;
};

struct MemoryData
{
    std::vector<MemoryRow>  rows;
    DebugProcessor          processor = DebugProcessor::M6502;    // whose addresses the rows have
    std::string             space;                                // the bank dumped, such as BANK2; empty for the current view

    //  What a row has before its address: the bank and the mode's separator.
    std::string  GetAddressPrefix (char separator) const { return space.empty() ? std::string() : space + separator; }
};

//  `label` is the name at the line's own address (or the name of the data
//  block it starts); `operandSymbol` is the name of the address its operand
//  names. They are kept apart because a listing shows them in different
//  places: the label in its own column, the operand symbol in the operand.
//  Why a disassembly line is data: a data directive marked its bytes, or
//  the loaded debug file maps them to a data directive in the source.
enum class DataOrigin
{
    None,
    Marked,
    DebugFile,
};

struct DisassemblyLine
{
    DisassembledInstruction  instruction;
    std::string              label;
    std::string              operandSymbol;
    DataOrigin               dataOrigin = DataOrigin::None;

    //  The operand as a listing shows it, with the symbol in place of the
    //  address it names when one is loaded.
    std::string  GetShownOperand() const
    {
        return instruction.hasOperandAddress
            ? Disassembler::SubstituteSymbol (instruction.operand, instruction.operandAddress, operandSymbol)
            : instruction.operand;
    }

    //  The instruction's comment as a listing ends its line with it: the
    //  bank and address an Apple /// extension byte sends the access to.
    std::string  GetShownComment() const
    {
        return instruction.comment.empty() ? std::string() : "  ; " + instruction.comment;
    }
};

struct DisassemblyData
{
    std::vector<DisassemblyLine>  lines;
    DebugProcessor                processor = DebugProcessor::M6502;
    std::string                   space;       // the bank listed, such as BANK2; empty for the current view

    //  What a line has before its address: the bank and the mode's separator.
    std::string  GetAddressPrefix (char separator) const { return space.empty() ? std::string() : space + separator; }
};

struct BreakpointInfo
{
    int                  id           = 0;
    BreakpointKind       kind         = BreakpointKind::Address;
    DebugProcessor       processor    = DebugProcessor::M6502;   // whose addresses and registers it uses
    Word                 address      = 0;
    Word                 last         = 0;
    Byte                 opcode       = 0;
    Word                 opcodePrefix = 0;                       // a Z80Opcode's
    std::optional<Byte>  value;                                  // kind MemoryValue
    std::string          condition;                              // a register predicate, or an IF expression
    WatchAccess          access       = WatchAccess::ReadWrite;
    WatchMode            mode         = WatchMode::After;
    bool                 enabled      = true;
    bool                 temporary    = false;                   // cleared when it fires
    bool                 stops        = true;                    // false: counts hits only
    uint32_t             hits         = 0;
    std::string          symbol;                                 // the symbol an address breakpoint was set by
    std::string          name;                                   // BPNAME's; empty for the default
    std::string          log;                                    // BPLOG's message; empty for none
    std::string          group;                                  // BPGROUP's group; empty for none
    ProjectLevel         level        = ProjectLevel::Machine;

    // A source line breakpoint's addresses after address, ascending.
    std::vector<Word>    moreAddresses;

    // Kind Disk: what BPDISK was given, and the routine an RWTS or driver
    // breakpoint stops at now, absent while its vector has no target.
    std::optional<DiskBreakSpec>  disk;
    std::optional<Word>           resolved;

    // Kind BasicVariable: the variable or array element, as BPBASICVAR was
    // given it. Kind BasicLine has its line number in address.
    std::string                   basicName;

    // The Pascal kinds: what BP PASCAL was given.
    std::optional<PascalBreakSpec>  pascalSpec;

    // Kind RegisterChange: the register and what about its change stops.
    std::optional<RegisterChangeSpec>  registerChange;

    // Kind UnwrittenRead: true once the heat map tracks which RAM has been
    // written, which starts at a power cycle.
    bool                          isTracking = false;

    // The space address and last are in; the current view for every bank.
    DebugAddress                  space;
};

struct BreakpointSetData
{
    BreakpointInfo  breakpoint;
};

struct BreakpointListData
{
    std::vector<BreakpointInfo>                    breakpoints;

    //  A BPV scanline break, first and last line. The session has it, not a
    //  table, so it has no id.
    std::optional<std::pair<uint32_t, uint32_t>>  videoBreak;

    //  A BPBEAM break, its scanline and cycle in the line, with no id either.
    std::optional<std::pair<uint32_t, uint32_t>>  beamBreak;
};

//  A BASIC watch has its variable's name, and its value as PRINT writes it,
//  a string in quotes, while the machine is stopped in a running program.
struct WatchEntry
{
    int                         id      = 0;
    Word                        address = 0;
    bool                        enabled = true;
    std::optional<Word>         value;
    std::string                 basicName;
    std::optional<std::string>  basicValue;

    //  A typed watch's text, and its value as text for a register or an
    //  expression; a symbol's value is `value`, read at its address.
    std::string                 expression;
    std::optional<std::string>  valueText;
    bool                        isValueEditable = true;
    ProjectLevel                level           = ProjectLevel::Machine;
    bool                        isRegister      = false;   // a register watch, whose value is the register's
    std::string                 error;      // why a typed watch has no value
    DebugAddress                space;      // the space address is in; the current view for most
    std::vector<CWatchRow>      cRows;      // a C watch's value, then its members, elements, or target
    DebugProcessor              processor       = DebugProcessor::M6502;
};

struct WatchListData
{
    WatchListKind            kind = WatchListKind::Watch;
    std::vector<WatchEntry>  entries;
};

// regions[i] is the memory addresses[i] was read from.
struct SearchHitsData
{
    std::vector<Word>          addresses;
    std::vector<MemoryRegion>  regions;
    DebugProcessor             processor = DebugProcessor::M6502;
};

struct StackEntry
{
    Word  address = 0;
    Word  value   = 0;
};

//  The 6502's bytes, from $01FF down, or the Z80's words, from SP up.
struct StackData
{
    Word                     sp        = 0;
    std::vector<StackEntry>  entries;
    DebugProcessor           processor = DebugProcessor::M6502;
};

struct SoftSwitch
{
    std::string  name;
    bool         value = false;
};

struct SoftSwitchData
{
    std::vector<SoftSwitch>  switches;
};

struct SymbolInfo
{
    std::string    name;
    Word           address    = 0;
    SymbolTableId  table      = SymbolTableId::Main;
    bool           isConstant = false;   // an equate: a value, not an address
    Word           size       = 0;       // the bytes it spans, where its file said
    DebugAddress   space;                // the space address is in; the current view for most
};

struct SymbolData
{
    std::vector<SymbolInfo>  symbols;
};

struct CyclesData
{
    uint64_t  count = 0;
};

struct ModeData
{
    CommandMode  mode = CommandMode::AppleWin;
};

//  CPU: the current processor, as "6502", "65C02" or "Z80".
struct ProcessorData
{
    std::string  name;
};

// The span of addresses a save read from one memory region.
struct RegionSpan
{
    Word          first  = 0;
    Word          last   = 0;
    MemoryRegion  region = MemoryRegion::MainRam;
};

// BLOAD, BSAVE, R and W. `echo` is DebugSession::GetPathEcho's text: the
// absolute path a relative one resolved to, or empty. `companion` is the
// line from the debug or symbol file BLOAD found beside the binary.
struct FileIoData
{
    std::string              path;
    std::string              echo;
    std::string              companion;
    std::optional<Word>      entry;                  // where a program's load set the PC
    uint32_t                 requested   = 0;
    uint32_t                 transferred = 0;
    Word                     address     = 0;
    bool                     isLoad      = false;
    bool                     mismatch    = false;
    std::vector<RegionSpan>  regions;    // BSAVE: the memory each part of the range was read from
    DebugProcessor           processor   = DebugProcessor::M6502;
};

// MC: each byte that differs between the source range and the destination.
struct CompareDifference
{
    Word  address    = 0;
    Byte  value      = 0;
    Word  other      = 0;
    Byte  otherValue = 0;
};

struct CompareData
{
    uint32_t                        compared    = 0;
    std::vector<CompareDifference>  differences;
    DebugProcessor                  processor   = DebugProcessor::M6502;
};

enum class DataBlockKind
{
    Bytes,
    Words,
    Address,
    Text,
    Float,
};

// A range the disassembler shows as data rather than code.
struct DataBlock
{
    std::string    name;
    Word           first = 0;
    Word           last  = 0;
    DataBlockKind  kind  = DataBlockKind::Bytes;
    DebugAddress   space;                // the space first and last are in
};

struct DataBlockListData
{
    std::vector<DataBlock>  blocks;
};

struct VideoInfoData
{
    uint32_t  scanline    = 0;
    uint32_t  cycleInLine = 0;
};

// LBR: the last instruction that transferred control, if one has.
struct BranchRecordData
{
    std::optional<Word>  address;
};

// One mnemonic in one addressing mode. The cycles are the base cycles only;
// the avoidable penalties are ProfileData's own rows.
struct ProfileEntry
{
    std::string  mnemonic;
    std::string  mode;
    uint64_t     count  = 0;
    uint64_t     cycles = 0;
};

struct ProfileAddressEntry
{
    Word          address = 0;
    std::string   symbol;
    uint64_t      cycles  = 0;
    DebugAddress  at;                 // the address in its bank; the current view on a machine without banks
};

// One routine: where it starts and how it was entered, the cycles of its own
// instructions, the cycles of it and every routine it called, counted once
// per call chain, and how many times it was called.
struct ProfileRoutineEntry
{
    Word          address = 0;
    RoutineKind   kind    = RoutineKind::Top;
    std::string   symbol;
    uint64_t      self    = 0;
    uint64_t      total   = 0;
    uint64_t      calls   = 0;
    DebugAddress  space;                      // the bank address is in; the current view on a machine without banks

    DebugAddress  GetAt () const { return DebugAddress::MakeInSpace (space, address); }

    //  The symbol's line from SymbolDescriptions, empty for none.
    std::string  description;

    //  The routine's color, from ProfileColors, and whether the timeline draws
    //  its cycles apart from the other routines'. With no color, the routine's
    //  place in the profile sets both.
    std::optional<size_t>  colorIndex;
    bool                   isColored = false;

    //  A Pascal procedure, which has no address.
    std::shared_ptr<const PascalPosition>  procedure;

    //  What identifies the routine in another profile.
    uint64_t  GetKey () const;

    //  Top level, the symbol or the address, with BRK or Interrupt ahead of
    //  a routine entered that way.
    std::string  GetName () const;

    //  The first lines of a tip on the routine: its name and, for a routine
    //  with a symbol, its address, then its description when it has one.
    std::string  GetTipHead () const;
};

// One node of the call tree: its routine, an index in ProfileData::routines,
// and its depth under Top level. The nodes are in depth-first order, each
// node's callees after it by their totals.
struct ProfileTreeEntry
{
    size_t       routine = 0;
    int          depth   = 0;
    uint64_t     self    = 0;
    uint64_t     total   = 0;
    uint64_t     calls   = 0;
};

// One video frame's cycles by routine, an index in ProfileData::routines, and
// the cycles of the routines it had no room for.
struct ProfileFrameEntry
{
    uint64_t                                  index = 0;
    std::vector<std::pair<size_t, uint64_t>>  shares;
    uint64_t                                  other = 0;
    uint64_t                                  count = 1;     // the frames the bar covers
};

// The parts of a profile that are by routine.
struct ProfileRoutineLists
{
    std::vector<ProfileRoutineEntry>  routines;
    std::vector<ProfileTreeEntry>     tree;
    std::vector<ProfileFrameEntry>    frames;
    std::vector<ProfileAddressEntry>  topAddresses;
};

// The table PROFILE LIST prints: by opcode, by address (ADDR), by routine
// (ROUTINES) or as the call tree (TREE).
enum class ProfileList
{
    Opcodes,
    Addresses,
    Routines,
    Tree,
};

// PROFILE LIST and its tables. The cycles total includes the penalties. The
// routines, the call tree and the frames are there whatever the list.
// A first and a last cycle.
using CycleRange = std::pair<uint64_t, uint64_t>;

struct ProfileData
{
    bool                              isOn         = false;
    ProfileList                       list         = ProfileList::Opcodes;
    uint64_t                          instructions = 0;
    uint64_t                          cycles       = 0;
    uint64_t                          pageCross    = 0;
    uint64_t                          branchTaken  = 0;
    uint64_t                          branchCross  = 0;
    std::vector<ProfileEntry>         opcodes;
    std::vector<ProfileAddressEntry>  addresses;
    std::vector<ProfileRoutineEntry>  routines;
    std::vector<ProfileTreeEntry>     tree;
    std::vector<ProfileFrameEntry>    frames;
    uint64_t                          frameCycles  = 17030;   // the cycles to a frame

    //  Top level's hottest addresses, most first, each with the nearest
    //  symbol at or before it.
    std::vector<ProfileAddressEntry>  topAddresses;

    //  A profile from history whose period begins where history does, so the
    //  calls open before then are unknown and their cycles are Top level's.
    bool                              isFromHistoryStart = false;

    //  With a Pascal program, whether the routines are its procedures or the
    //  6502's, and the lists of the other.
    bool                                isByProcedure = false;
    std::optional<ProfileRoutineLists>  others;
    void                                SetByProcedure (bool isWanted);

    //  Top level's definition and its hottest addresses, for its tip.
    std::string                       GetTopLevelTip () const;

    //  The first and last cycles requested of the build from history that
    //  made the profile; none for a profile counted as the machine ran.
    std::optional<CycleRange>         historyRange;

    //  The count of builds from history installed in the session so far,
    //  this profile's among them, so a later build of the same cycles is
    //  distinct from an earlier one.
    uint64_t                          historyBuild = 0;
};

//  A profile's two lists, as the Profiler reads them.
struct BuiltProfile
{
    std::optional<ProfileData>  byOpcode;
    std::optional<ProfileData>  byAddress;
};

struct CalcData
{
    Word  value = 0;
};

// SKIP: a routine a step into runs as a step over. name is the symbol it was
// given by, empty when it was given as an address or a range.
struct StepFilterEntry
{
    std::string   name;
    Word          first = 0;
    Word          last  = 0;
    ProjectLevel  level = ProjectLevel::Machine;
};

struct StepFilterData
{
    std::vector<StepFilterEntry>  entries;
};

// CALLS: the chain of calls to PC (FR-067 to FR-069).
enum class CallStackMechanism
{
    Recorded,
    Walk,
    Hybrid,
};

enum class CallFrameKind
{
    Call,
    Brk,
    Irq,
    Nmi,
    Rst,        // the Z80's RST
    Switch,     // one processor passed control to the other
};

enum class CallProvenance
{
    Recorded,
    Guessed,
};

enum class CallBreakKind
{
    Txs,
    PulledReturn,
    EndedByJump,
    ReturnMismatch,
    StackWrap,
    Reset,
    TrackingBegan,
    PowerOn,
    HistoryBegan,
    TrackingRestarted,
    DiskBoot,

    Last = DiskBoot,
};

// Whether a frame's call is in memory now: the memory mapped at its call
// site is what was mapped when the call was made, with its JSR there; the
// memory was switched out, as $C800 firmware is when another card's ROM or
// none is selected; or the bytes were written over.
enum class CallSiteState
{
    Present,
    SwitchedOut,
    Overwritten,
};

// callSite is the JSR or BRK, or the interrupted instruction; target is the
// routine entered or the handler the vector took. stackLevel is SP before
// the push, which is what ends the frame (R-033). A frame below a break is
// unverified. isRewritten is set once a store changes a byte of its return
// address, so where it returns to is the program's choice, not a mismatch.
// hasRisen is set once the stack pointer goes above where the call left it,
// as pulling the return address does; step back out passes over such a
// frame. note is empty unless something about the frame is worth saying.
// source is a key for the memory mapped at the call site when the call was
// made (CallRecordKeeper::GetSourceKey), 0 where not known; site is whether
// the call is in memory now, and siteSymbol the call site as the nearest
// symbol and an offset, as main_loop+6. stack is the memory mapped at the
// stack page when the call was made; the Apple /// can move the stack.
// targetSpace and siteSpace are the banks the target and the call site were
// in when the call was made, the current view on a machine without banks.
// softStackPointer is llvm-mos's RS0 as the call was made, and registers the
// registers then, on a recorded frame while llvm-mos debug info is loaded.
// processor is the one whose instruction is at callSite; a Switch frame's
// target is in the other's code. returnMemory is the 6502's address of the
// return address on the stack.
struct CallStackFrame
{
    static constexpr Word  kStackPage = 0x0100;

    DebugProcessor                processor   = DebugProcessor::M6502;
    Word                          callSite    = 0;
    Word                          target      = 0;
    CallFrameKind                 kind        = CallFrameKind::Call;
    CallProvenance                provenance  = CallProvenance::Recorded;
    Word                          stackLevel  = 0;
    DebugAddress                  stack       = DebugAddress (kStackPage);
    uint64_t                      cycle       = 0;        // the cycle count the call began at; recorded frames only
    bool                          isVerified  = true;
    bool                          isRewritten = false;
    bool                          hasRisen    = false;    // the stack pointer has since been above where the call left it; recorded frames only
    uint16_t                      source      = 0;
    CallSiteState                 site        = CallSiteState::Present;
    DebugAddress                  targetSpace;
    DebugAddress                  siteSpace;
    std::string                   symbol;
    std::string                   siteSymbol;
    std::string                   note;
    std::optional<Word>           softStackPointer;
    std::optional<CallRegisters>  registers;
    std::optional<Word>           returnMemory;
};

// The instruction that broke the chain, and its opcode.
struct CallStackBreak
{
    CallBreakKind   kind      = CallBreakKind::Txs;
    Word            pc        = 0;
    Byte            opcode    = 0;
    DebugProcessor  processor = DebugProcessor::M6502;
};

// One row of the chain: a frame, or a break between frames.
struct CallStackRow
{
    std::optional<CallStackFrame>  frame;
    std::optional<CallStackBreak>  chainBreak;
};

// Innermost first. lastReturn is the most recent frame the recorder saw
// return with a note, such as one that returned past inline parameters.
// rebuildProgress is set while the record is being rebuilt from history,
// with how much of it has been replayed, 0 to 1. pascalView has an Apple Pascal
// program's active procedures, and is null with no such program.
struct CallStackData
{
    DebugProcessor                     processor       = DebugProcessor::M6502;
    CallStackMechanism                 mechanism       = CallStackMechanism::Hybrid;
    std::vector<CallStackRow>          rows;
    std::optional<CallStackFrame>      lastReturn;
    std::optional<float>               rebuildProgress;
    std::shared_ptr<const PascalView>  pascalView;
};

// CALLS MODE, with or without a mechanism: the one now in use.
struct CallStackModeData
{
    CallStackMechanism  mechanism = CallStackMechanism::Hybrid;
};

// A hardware interrupt, on its entry in the trace or on the first instruction
// of its handler.
enum class TraceInterrupt
{
    None,
    Irq,
    Nmi,
};

// One executed instruction in the trace: the cycle count and registers
// before it, and the last memory access it made when it made one. index is
// its place among the retained entries, oldest first. The instruction text
// and the symbols are filled by the command that reports it. An interrupt has
// an entry too, with dispatch set and no opcode: pc is the instruction it came
// ahead of.
struct TraceRecord
{
    uint64_t           cycles        = 0;
    Word               pc            = 0;
    Byte               opcode        = 0;
    Byte               op1           = 0;
    Byte               op2           = 0;
    Byte               op3           = 0;   // a Z80 instruction's fourth byte
    Byte               length        = 0;   // the instruction's bytes; 0 before it is disassembled, and the lines then have every byte in the trace
    Byte               a             = 0;
    Byte               x             = 0;
    Byte               y             = 0;
    Byte               sp            = 0;
    Byte               p             = 0;
    TraceInterrupt     interrupt     = TraceInterrupt::None;   // the interrupt whose handler begins here
    TraceInterrupt     dispatch      = TraceInterrupt::None;   // the interrupt taken here in place of an instruction
    bool               isAvailable   = true;   // false when history could not be replayed there, or not yet
    bool               isRebuilding  = false;   // history's rebuild of it is running
    bool               hasAccess     = false;
    bool               accessIsWrite = false;
    Byte               accessData    = 0;
    Word               accessAddress = 0;
    DebugAddress       pcSpace;                // the space and bank of the PC and of the access,
    DebugAddress       accessSpace;            // the current view on a machine without banks
    DebugProcessor     processor     = DebugProcessor::M6502;
    Z80TraceRegisters  z80           = {};   // a Z80 instruction's registers, in place of a to p
    std::string_view   processorName;        // "6502", "65C02", or "Z80", once it is disassembled
    std::string     instruction;
    std::string     plainInstruction;        // the operand's address in hex, not a symbol
    std::string     symbol;
    std::string     accessSymbol;
    std::string     operandSymbol;           // the name of the operand's address, such as a branch's target
};

// HISTORY: whether the trace is on, how many entries it retains, and the
// window of them the command asked for. historyStart is the first entry's
// cycle when the window starts at a cycle before it.
struct TraceData
{
    bool                      isOn          = false;
    bool                      isFromHistory = false;  // from the Wayback Machine, with the trace on or off
    uint64_t                  total         = 0;
    uint64_t                  first         = 0;      // the index of entries' first, 0 for the oldest in the trace
    std::vector<TraceRecord>  entries;
    std::optional<uint64_t>   historyStart;
    bool                      hasZ80        = false;  // the machine has a Z80, so the rows have a processor column
};

// PROJECT: the debug project's levels in effect, the machine's first: what
// each is for, its file, whether that is its automatic file, and the count of
// its items; and the level new items are kept for.
struct ProjectData
{
    struct Entry
    {
        ProjectLevel  level       = ProjectLevel::Machine;
        std::string   scope;
        std::string   key;
        std::string   label;
        std::string   file;
        bool          isAutomatic = true;
        size_t        items       = 0;

        bool operator== (const Entry &) const = default;
    };

    std::vector<Entry>  levels;
    ProjectLevel        newItems = ProjectLevel::Machine;

    bool operator== (const ProjectData &) const = default;
};

// SCREEN: the text screen as displayed, 40 or 80 columns, a string a row.
struct TextScreenData
{
    int                       columns = 40;
    std::vector<std::string>  rows;
};

// PANEL SHOW: a device panel's rows, by group. A row's value ends with its
// set bits, in parentheses.
struct PanelRow
{
    std::string  label;
    std::string  value;
    std::string  tip;
};

struct PanelGroup
{
    std::string            title;
    std::vector<PanelRow>  rows;
};

struct PanelData
{
    std::string              id;
    std::string              title;
    std::vector<PanelGroup>  groups;
};

// SCREENSHOT: the PNG file the machine's picture was saved to, and its size.
struct ScreenshotData
{
    std::string  path;
    int          width  = 0;
    int          height = 0;
};

// BASICVARS: the Applesoft program's simple variables and arrays.
struct BasicVariablesData
{
    std::vector<BasicVariable>  variables;
    std::vector<BasicArray>     arrays;
};

// BASICSTACK: its GOSUB and FOR frames, newest first.
struct BasicStackData
{
    std::vector<BasicFrame>  frames;
};

//  PASCAL: the view of the stop, and which part of it the command lists. For
//  PCode, the procedure listed and its instructions, their offsets from its
//  first. For Variables, their rows, or none for a procedure that no listing
//  has, whose words are in the view.
struct PascalData
{
    enum class Part
    {
        Summary,
        Segments,
        Registers,
        Stack,
        PCode,
        Variables,
        Decompiled,
    };

    Part                               part        = Part::Summary;
    std::shared_ptr<const PascalView>  view;
    StepUnit                           stepUnit    = StepUnit::Instruction;
    PascalPosition                     position;
    std::string                        segmentName;
    std::vector<PCodeLine>             code;
    size_t                             frame       = 0;   // whose variables `variables` are
    std::vector<CWatchRow>             variables;
    std::string                        file;   // of `lines`, VOLUME:FILE
    int                                firstLine   = 0;   // the number of the first of them
    std::vector<std::string>           lines;   // decompiled Pascal
    int                                nextLine    = 0;   // the one the program is at, 0 for none

    //  Whether the part works without a program in memory.
    bool  IsOfCodeFile () const { return part == Part::PCode || part == Part::Decompiled; }
};

using ReplyData = std::variant<MessageData,
                               RegistersData,
                               MemoryData,
                               DisassemblyData,
                               BreakpointSetData,
                               BreakpointListData,
                               WatchListData,
                               SearchHitsData,
                               StackData,
                               SoftSwitchData,
                               SymbolData,
                               CyclesData,
                               ModeData,
                               ProcessorData,
                               FileIoData,
                               CompareData,
                               DataBlockListData,
                               VideoInfoData,
                               BranchRecordData,
                               ProfileData,
                               CalcData,
                               StepFilterData,
                               CallStackData,
                               CallStackModeData,
                               TraceData,
                               BasicVariablesData,
                               BasicStackData,
                               PascalData,
                               ProjectData,
                               TextScreenData,
                               PanelData,
                               ScreenshotData,
                               BreakpointMessagesData>;





////////////////////////////////////////////////////////////////////////////////
//
//  Reply
//
//  error holds the two-line error shape for Error and NotAvailable.
//
////////////////////////////////////////////////////////////////////////////////

struct ReplyError
{
    std::string  label;
    std::string  detail;
    std::string  usage;     // the command's syntax line, for wrong arguments
};

//  verb is the operation the reply answers, for a format that writes two
//  operations with the same data differently: GSSquared prints nothing for a
//  deposit and a dump for an examine, and both reply with memory rows.
struct Reply
{
    CommandStatus             status = CommandStatus::Ok;
    DebugVerb                 verb   = DebugVerb::None;
    std::string               command;
    CommandMode               mode   = CommandMode::AppleWin;   // the dialect command is written in
    ReplyData                 data;
    std::vector<std::string>  text;
    ReplyError                error;

    //  A line to offer in the command box for a word the mode does not have:
    //  this mode's equivalent or the closest command, with the arguments
    //  typed. Empty for none.
    std::string               suggestion;

    //  The text is final, as a line of several commands has it: each was
    //  formatted as it ran, errors included, so none is formatted again.
    bool                      isFormatted = false;

    //  The text has a line about how the command ran that is listed in the
    //  console even for an action that isn't echoed.
    bool                      hasNotice   = false;

    //  The full paths in the text, each a file the command read or wrote. The
    //  console draws each as its file's name, linked to the file; the text
    //  itself, as the debug channel and a batch run write it, has the path.
    std::vector<std::string>  files;

    void SetError (CommandStatus errorStatus, const std::string & label, const std::string & detail)
    {
        status       = errorStatus;
        error.label  = label;
        error.detail = detail;
    }
};





////////////////////////////////////////////////////////////////////////////////
//
//  StopEvent
//
////////////////////////////////////////////////////////////////////////////////

enum class StopReason
{
    Breakpoint,
    Watchpoint,
    Step,
    RunTo,
    Budget,
    Pause,
    Brk,
    InvalidOpcode,
    Reset,
    Disk,
    BasicStep,
    BasicError,
    UnstableOpcode,
    PascalStep,
    PascalError,
};





////////////////////////////////////////////////////////////////////////////////
//
//  DiskFieldEvent
//
//  A field the disk breakpoints' tracker followed to its last nibble: an
//  address field to its checksum, a data field to its checksum nibble, or a
//  data prologue written after an address field was read. The instructions
//  are those that read the address prologue's first nibble, the data
//  prologue's first nibble and the event's last nibble; isPassed is the read
//  test's answer, the first and the last being one instruction.
//
////////////////////////////////////////////////////////////////////////////////

enum class DiskFieldEventKind
{
    AddressField,
    DataChecksum,
    WritePrologue,
};

struct DiskFieldEvent
{
    DiskFieldEventKind  kind                 = DiskFieldEventKind::AddressField;
    DiskFieldKind       format               = DiskFieldKind::Sixteen;
    Byte                track                = 0;
    Byte                sector               = 0;
    Byte                volume               = 0;
    Byte                storedChecksum       = 0;
    Byte                expectedChecksum     = 0;
    bool                isChecksumRead       = true;      // both of the address checksum's nibbles were read
    Byte                storedDataChecksum   = 0;
    Byte                expectedDataChecksum = 0;
    bool                isDataChecksumGood   = false;
    bool                isWrongTrack         = false;
    Word                addressInstruction   = 0;
    Word                dataInstruction      = 0;
    Word                lastInstruction      = 0;
    bool                isPassed             = false;
    int                 drive                = 0;
};





////////////////////////////////////////////////////////////////////////////////
//
//  DiskCallRequest
//
//  The request of an RWTS or driver call, read at the routine's entry: the
//  IOB for RWTS, $42-$47 for ProDOS's driver.
//
////////////////////////////////////////////////////////////////////////////////

struct DiskCallRequest
{
    bool  isDriver = false;
    int   slot     = 0;
    int   drive    = 0;
    Byte  volume   = 0;
    Byte  track    = 0;
    Byte  sector   = 0;
    Byte  command  = 0;
    Byte  unit     = 0;
    Word  buffer   = 0;
    Word  block    = 0;
};





////////////////////////////////////////////////////////////////////////////////
//
//  DiskReport
//
//  The stop of a disk breakpoint: the lowest disk id that matched, the
//  event, the controller's state at it, the instruction responsible and what
//  the event has of its own.
//
////////////////////////////////////////////////////////////////////////////////

enum class DiskSectorOrder
{
    Dos33,
    ProDos,
};

struct DiskReport
{
    int                             breakpointId         = 0;
    DiskEvent                       event                = DiskEvent::SectorRead;
    int                             slot                 = 0;
    bool                            isSecondCard         = false;   // a Disk II card other than the main one
    int                             drive                = 0;
    int                             quarterTrack         = 0;
    int                             previousQuarterTrack = 0;
    bool                            isMotorOn            = false;
    bool                            isProtected          = false;
    bool                            isBump               = false;
    std::optional<DiskMotorEvent>   motorEvent;
    Byte                            phases               = 0;
    Word                            instruction          = 0;
    std::optional<DiskFieldEvent>   field;
    std::array<Byte, 3>             epilogue             = {};
    bool                            isEpilogueRandom     = false;
    std::optional<Byte>             logicalSector;
    std::optional<Word>             block;
    std::vector<Byte>               physicalSectors;
    DiskSectorOrder                 order                = DiskSectorOrder::Dos33;
    std::optional<DiskCallRequest>  request;
    Word                            vector               = 0;
    int                             previousDrive        = 0;
    std::string                     imageName;
};

struct WatchHit
{
    int                     id          = 0;
    Word                    address     = 0;
    Byte                    value       = 0;
    std::optional<Byte>     previous;             // a memory write's replaced byte
    WatchAccess             access      = WatchAccess::Read;
    Word                    accessPc    = 0;
    WatchMode               mode        = WatchMode::After;
    std::optional<int32_t>  conditionValue;       // the IF expression's value, when there is one
    bool                    isUnwritten = false;  // a read of RAM nothing had written, BRKUNINIT's stop
    DebugProcessor          processor   = DebugProcessor::M6502;  // the one that made the access, whose address accessPc is
    DebugProcessor          space       = DebugProcessor::M6502;  // the one whose address `address` is
};

//  An Applesoft stop's report: the line being run, none in direct
//  mode; for a variable breakpoint the variable, the line of the statement
//  that changed it and its value before and after; for an error stop the
//  error's code and message, and whether ONERR was on to handle it.
struct BasicStopReport
{
    std::optional<Word>  line;
    std::string          variable;
    std::optional<Word>  changeLine;
    std::string          previous;
    std::string          value;
    std::optional<Byte>  errorCode;
    std::string          error;
    bool                 isHandled   = false;
    bool                 isBasicStop = false;     // the Applesoft entry or step made the stop, not another beside it
};

//  Where the p-machine is at a stop while Apple Pascal runs. isPascalStop is
//  true when a Pascal breakpoint, step or error made the stop.
struct PascalStopReport
{
    PascalPosition      position;
    std::string         segmentName;
    std::string         procedureName;
    std::string         file;   // of the line, or empty
    int                 line          = 0;
    std::string         variable;   // a change breakpoint's expression, and its values
    std::string         previous;
    std::string         value;
    std::optional<int>  errorNumber;
    std::string         error;
    std::string         assembly;   // the 6502 procedure the machine is at the start of, called at the position
    bool                isPascalStop  = false;
};

struct StopFrame
{
    std::string  function;
    std::string  file;
    uint32_t     line      = 0;
    bool         isInlined = false;
};

//  A stop at a place in the video frame: BPV's scanlines, BPBEAM's scanline
//  and cycle, or the end of FRAME's run.
enum class BeamStopKind
{
    Scanline,
    Position,
    Frame,
};

struct BeamStop
{
    BeamStopKind  kind      = BeamStopKind::Position;
    uint32_t      scanline  = 0;
    uint32_t      last      = 0;     // kind Scanline: the range's last line
    uint32_t      cycle     = 0;     // kind Position: the cycle in the line
};

struct StopEvent
{
    StopReason               reason    = StopReason::Pause;
    Word                     pc        = 0;
    std::optional<int>       breakpointId;
    std::optional<WatchHit>  watch;
    uint64_t                 cycles    = 0;
    Cpu6502Registers         registers = {};

    //  The processor whose address pc is, and with the Z80, its registers.
    //  registers is the 6502's either way.
    DebugProcessor               processor = DebugProcessor::M6502;
    std::optional<Z80Registers>  z80;

    //  The breakpoint or watchpoint that stopped the machine, as it was at the
    //  stop, since a temporary one is then removed. Its symbol is the one at
    //  its address, if any.
    std::optional<BreakpointInfo>  breakpoint;
    std::optional<BeamStop>        beam;

    //  The instruction at pc, with the reason UnstableOpcode; empty otherwise.
    std::string              mnemonic;

    //  The source line at pc when a debug file is loaded and a line produced
    //  it: the innermost, when macros nest. An empty file means none.
    std::string              sourceFile;
    int                      sourceLine = 0;

    //  The C frames at pc, innermost first, while llvm-mos debug info is
    //  loaded and pc is in C code.
    std::vector<StopFrame>   frames;

    //  The IF expression of the breakpoint or watchpoint that stopped the
    //  machine, and its value at the hit. An empty condition means none. A
    //  C condition that couldn't be evaluated stops the machine, with the
    //  reason in conditionError and no value.
    std::string              condition;
    std::optional<int32_t>   conditionValue;
    std::string              conditionError;

    //  Present when a reverse execution command moved the machine through its
    //  history: how the command ended. The reason is Step.
    std::optional<ReverseOutcome>  history;
    //  A disk breakpoint's report: present with the reason Disk, and with
    //  Breakpoint or Watchpoint when an entry of another kind matched at the
    //  same stop.
    std::optional<DiskReport>      disk;

    //  Present for an Applesoft breakpoint, step or error stop.
    std::optional<BasicStopReport> basic;

    //  Present while Apple Pascal runs, whatever made the stop.
    std::optional<PascalStopReport>  pascalReport;

    //  Console lines from the checks made at the stop, such as a debug file
    //  that doesn't match the program in memory.
    std::vector<std::string>       notes;
};





////////////////////////////////////////////////////////////////////////////////
//
//  RunRequest
//
//  A run with no budget is unbounded. StepOver completes when PC reaches the
//  instruction after the JSR with the stack pointer back where it was, so a
//  recursive subroutine is stepped over as one call. A Go or RunTo with a
//  skip range also ends when PC is outside that range. The PC and the stack
//  pointer are those of the request's processor.
//
////////////////////////////////////////////////////////////////////////////////

enum class RunKind
{
    Go,
    StepInto,
    StepOver,
    StepOut,
    RunTo,
    Trace,
};

struct RunRequest
{
    RunKind                  kind       = RunKind::Go;
    DebugProcessor           processor  = DebugProcessor::M6502;
    bool                     fullSpeed  = false;
    bool                     hasUntilPc = false;
    Word                     untilPc    = 0;
    bool                     hasSkip    = false;
    Word                     skipFirst  = 0;
    Word                     skipLast   = 0;
    uint32_t                 count      = 1;
    std::optional<uint64_t>  budget;

    //  Present when a step goes by source line rather than by instruction.
    const LineTable        * lineTable  = nullptr;

    //  Present when the line table's file is bound to a bank: whether an
    //  address is in that bank now. An address that isn't has no line.
    std::function<bool (Word pc)>  isInLineBank;

    //  The routines a step into runs as a step over, when there are any.
    const StepFilter       * stepFilter = nullptr;

    //  Present for a step out that began inside a recorded call or interrupt:
    //  asked before each instruction, with the PC and stack pointer it will
    //  run with, whether that frame has ended. Absent, a step out ends on the
    //  stack pointer alone.
    std::function<bool (Word pc, Byte sp)>  hasLeftFrame;
};

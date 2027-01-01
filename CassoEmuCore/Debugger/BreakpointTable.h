#pragma once

#include "Debugger/DebugAddress.h"
#include "Debugger/DebugExpressionEvaluator.h"
#include "Debugger/Pascal/PascalBreakSpec.h"
#include "Debugger/ProcessorAddress.h"
#include "Debugger/RegisterChangeSpec.h"
#include "Debugger/Reply.h"
#include "Z80/Z80Opcode.h"

class IDebugExpressionContext;
class IDebugTarget;





////////////////////////////////////////////////////////////////////////////////
//
//  Breakpoint
//
//  One entry in the breakpoint table. first/last is the address range for
//  Address and Io kinds, and the address for MemoryValue; opcode is used by
//  Opcode; value by MemoryValue. condition is the whole predicate for
//  Register, and an optional IF expression for Address and MemoryValue,
//  evaluated only when the address or the write hits. processor is the one
//  whose addresses, registers, and opcodes those are; only an address, a
//  register, an opcode, and a MemoryValue breakpoint can be the Z80's.
//
////////////////////////////////////////////////////////////////////////////////

struct Breakpoint
{
    int                          id           = 0;
    BreakpointKind               kind         = BreakpointKind::Address;
    DebugProcessor               processor    = DebugProcessor::M6502;
    Word                         first        = 0;
    Word                         last         = 0;
    Byte                         opcode       = 0;
    Word                         opcodePrefix = 0;   // a Z80Opcode's
    std::optional<Byte>          value;
    Expression                   condition;
    bool                         enabled      = true;
    bool                         temporary    = false;   // cleared once it fires
    bool                         stops        = true;   // false: counts hits only
    uint32_t                     hits         = 0;
    std::string                  symbol;   // the symbol an address breakpoint was set by
    std::string                  name;   // BPNAME's; empty for the default
    std::string                  log;   // BPLOG's message; empty for none
    std::string                  group;   // BPGROUP's group; empty for none
    std::optional<ProjectLevel>  level;   // the debug project level it is saved in; ProjectItemLevels::Assign sets it

    // A source line breakpoint's addresses after first, ascending. Each is a
    // single address that stops as first does.
    std::vector<Word>    moreAddresses;

    // Kind Disk: what BPDISK was given, and the routine an RWTS or driver
    // breakpoint stops at now, absent while its vector has no target.
    std::optional<DiskBreakSpec>  disk;
    std::optional<Word>           resolved;

    // Kind BasicVariable: the variable or array element. Kind BasicLine has
    // its line number in first.
    std::string                   basicName;

    // The Pascal kinds: what the breakpoint stops at.
    std::optional<PascalBreakSpec>  pascalSpec;

    // Kind RegisterChange: the register and what about its change stops.
    std::optional<RegisterChangeSpec>  registerChange;

    // The space first and last are in; the current view matches every bank.
    DebugAddress                  space;

    // Whether the message that the condition can't be evaluated was written.
    bool                          isFailureLogged = false;

    // True when an execution breakpoint stops before its processor's instruction
    // at pc.
    bool  IsExecutionAt (Word pc) const { return (pc >= first && pc <= last) || std::ranges::contains (moreAddresses, pc); }

    bool  IsBasic  () const { return kind == BreakpointKind::BasicLine || kind == BreakpointKind::BasicVariable || kind == BreakpointKind::BasicError; }
    bool  IsPascal () const { return pascalSpec.has_value(); }

    // An RWTS or driver breakpoint, which stops before its routine rather
    // than after the instruction that made a disk event.
    bool  IsDiskCall() const { return disk.has_value() && (disk->event == DiskEvent::RwtsCall || disk->event == DiskEvent::DriverCall); }
};





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointTable
//
//  Ids come from a counter the session shares with the watchpoint table, so
//  every breakpoint and watchpoint has a distinct id, and an id is never
//  reused after a clear.
//
//  Enabled address breakpoints are kept in a 64 KB bitmap, rebuilt on every
//  change, so the common check before each instruction is one indexed load.
//  The Z80's have a bitmap apart from the 6502's.
//
////////////////////////////////////////////////////////////////////////////////

class BreakpointTable
{
public:
    explicit BreakpointTable (int & nextId);

    //  The target that resolves an access to the space it lands in, for an
    //  entry in one bank or space.
    void  SetTarget        (const IDebugTarget * target) { m_target = target; }

    //  first's space applies to the whole range.
    int   AddAddress       (const DebugAddress & first, Word last, const Expression & condition = {}, DebugProcessor processor = DebugProcessor::M6502);

    //  One breakpoint at each of several addresses, a source line's, which
    //  stops at any of them. The addresses are sorted and each is kept once.
    int   AddAddresses     (std::vector<Word> addresses, const Expression & condition = {}, DebugProcessor processor = DebugProcessor::M6502);
    int   AddMemoryValue   (const DebugAddress & first, Word last, Byte value, const Expression & condition = {}, DebugProcessor processor = DebugProcessor::M6502);
    int   AddOpcode        (Byte opcode);
    int   AddZ80Opcode     (const Z80Opcode & opcode);
    int   AddCondition     (const Expression & condition, DebugProcessor processor = DebugProcessor::M6502);
    int   AddBrk           ();
    int   AddInterrupt     ();
    int   AddDisk          (const DiskBreakSpec & spec, const Expression & condition = {});
    int   AddBasicLine     (Word line);
    int   AddBasicVariable (const std::string & name);
    int   AddBasicError    ();
    int   AddPascal        (const PascalBreakSpec & spec);
    void  SetPascalSpec    (int id, const PascalBreakSpec & spec);

    int   AddRegisterChange (const RegisterChangeSpec & spec, const Expression & condition = {});

    //  Adds a copy of an entry under a new id, its hit count started afresh,
    //  for an undo that brings back a deleted breakpoint as it was.
    int   AddCopy          (const Breakpoint & entry);

    bool  TryClear         (int id);
    void  ClearAll         ();
    void  ClearKind        (BreakpointKind kind);
    bool  TrySetEnabled    (int id, bool enabled);
    bool  TrySetFlags      (int id, bool temporary, bool stops);
    bool  TrySetSymbol     (int id, const std::string & symbol);
    bool  TrySetName       (int id, const std::string & name);
    bool  TrySetLog        (int id, const std::string & log);
    bool  TrySetLevel      (int id, ProjectLevel level);

    bool  TrySetCondition  (int id, const Expression & condition);
    bool  TryMove          (int id, const DebugAddress & firstAt);
    bool  TrySetResolved   (int id, std::optional<Word> routine);

    //  The registers and memory that a Z80 entry's expressions read. The
    //  context argument of the functions below is the 6502's.
    void  SetZ80Context    (const IDebugExpressionContext * context) { m_z80Context = context; }

    //  The slot of the main Disk II card, whose drives the drive filter of an
    //  RWTS or driver entry is for.
    void  SetMainDiskSlot  (int slot) { m_mainDiskSlot = slot; }
    int   GetMainDiskSlot  () const   { return m_mainDiskSlot; }
    bool  HasBrk           () const;
    bool  HasOpcode        (Byte opcode) const;    // the 6502's

    //  Puts a breakpoint in a group, or with an empty name in none, the name
    //  written as given; BreakpointGroupHandlers::SetGroup matches it to a group
    //  first. A group's name matches without regard to case.
    bool         TrySetGroup (int id, const std::string & group);
    static bool  IsSameGroup (const std::string & left, const std::string & right);

    //  Inserts an entry under the id it carries, for BPEDIT, which keeps a
    //  breakpoint's id across its new definition. Fails if the id is taken.
    bool  TryAdopt         (const Breakpoint & entry);

    //  Changes an entry's id, as a debug project restores each breakpoint's
    //  saved id. Fails if the id is taken.
    bool  TryChangeId      (int from, int to);
    bool  TryFind          (int id, Breakpoint & entry) const;

    const std::vector<Breakpoint> &  GetAll () const { return m_entries; }

    //  The messages logging breakpoints wrote at their hits since the last
    //  call, oldest first.
    std::vector<std::string>          TakeLogs () { return std::exchange (m_logs, {}); }
    const std::vector<std::string> &  GetLogs  () const { return m_logs; }

    //  A logging breakpoint's message at a hit: each {expression} evaluated
    //  and written in hex, or as {?expression} when it can't be.
    static std::string  FormatLog (int id, const std::string & log, const IDebugExpressionContext & context);

    //  The message for a breakpoint that didn't stop because its condition
    //  couldn't be evaluated.
    static std::string  FormatFailure (int id, const std::string & condition, const std::string & error);

    bool  HasEnabledStopCondition () const;
    bool  IsAddressHit            (Word pc) const { return m_addressBits[pc]; }

    //  True when an enabled entry stops before the instruction at pc, whose
    //  opcode is given, or absent when it cannot be read (no opcode or BRK
    //  entry then matches). hitId receives the id of the first entry that
    //  stops. Address entries are checked first, then opcode and BRK
    //  entries, then register conditions. Every matching entry counts the
    //  hit, whether or not it stops and whether or not an earlier one did.
    bool  TryMatchBeforeInstruction (Word                            pc,
                                     std::optional<Byte>             opcode,
                                     const IDebugExpressionContext & context,
                                     int                           & hitId);

    //  The same for the Z80's entries and its instruction at pc, which a halted
    //  Z80 doesn't run.
    bool  IsZ80AddressHit              (Word pc) const { return m_z80AddressBits[pc]; }
    bool  TryMatchBeforeZ80Instruction (Word pc, bool isHalted, int & hitId);

    //  True when an enabled MemoryValue entry at address stops on a write
    //  of value, its IF expression, if any, being true. Counts hits as
    //  TryMatchBeforeInstruction does; conditionValue receives the first
    //  stopping entry's expression value.
    bool  TryMatchWrite    (const ProcessorAddress        & address,
                            Byte                            value,
                            const IDebugExpressionContext & context,
                            int                           & hitId,
                            std::optional<int32_t>        & conditionValue);

    //  True when an enabled Interrupt entry whose IF expression is true
    //  stops, the CPU having just taken an interrupt. Counts hits as
    //  TryMatchBeforeInstruction does.
    bool  TryMatchInterrupt (const IDebugExpressionContext & context, int & hitId);

    //  True when an enabled RegisterChange entry for reg that matches the change
    //  from previous to value, its IF expression true, stops. Counts hits as
    //  TryMatchBeforeInstruction does.
    bool  TryMatchRegisterChange (ChangedRegister reg, Byte previous, Byte value, const IDebugExpressionContext & context, int & hitId);
    bool  HasRegisterChange      () const;

    //  True when an enabled Disk entry that isMatch accepts, its IF
    //  expression, if any, being true, stops. Every such entry counts the
    //  hit; hitId receives the lowest id of the ones that stop, and
    //  conditionValue its expression's value.
    bool  TryMatchDisk     (const std::function<bool (const Breakpoint &)> & isMatch,
                            const IDebugExpressionContext                   & context,
                            int                                             & hitId,
                            std::optional<int32_t>                          & conditionValue);

    //  The same tests as TryMatchBeforeInstruction and TryMatchWrite, for a
    //  replay of history: true when an enabled entry that stops matches, with
    //  its id and its condition's value. No hit is counted and no state
    //  changes. With routines, an RWTS or
    //  driver entry stops at the routine the map has for its id, which a
    //  replay takes from the vector as it was then, and at none when the map
    //  has none.
    bool  TryFindStopBefore    (Word                               pc,
                                std::optional<Byte>                opcode,
                                const IDebugExpressionContext    & context,
                                const std::map<int, Word>        * routines,
                                int                              & outId,
                                std::optional<int32_t>           & outConditionValue) const;
    bool  TryFindStopBeforeZ80 (Word                               pc,
                                bool                               isHalted,
                                int                              & outId,
                                std::optional<int32_t>           & outConditionValue) const;
    bool  TryFindStopOnWrite   (const ProcessorAddress           & address,
                                Byte                               value,
                                const IDebugExpressionContext    & context,
                                int                              & outId,
                                std::optional<int32_t>           & outConditionValue) const;
    bool  IsDiskStop       (const std::function<bool (const Breakpoint &)> & isMatch, const IDebugExpressionContext & context) const;

    //  True when an enabled Applesoft or Pascal entry that isMatch accepts, its IF
    //  expression true, stops. Every such entry counts the hit; hitId
    //  receives the lowest id of the ones that stop. IsInterpreterStop is the same
    //  for a replay, counting nothing.
    bool  TryMatchInterpreter (const std::function<bool (const Breakpoint &)> & isMatch, const IDebugExpressionContext & context, int & hitId);
    bool  IsInterpreterStop   (const std::function<bool (const Breakpoint &)> & isMatch, const IDebugExpressionContext & context) const;

    //  The IF expression's value from the last stop TryMatchBeforeInstruction
    //  reported, when the entry had one.
    const std::optional<int32_t> &  GetLastConditionValue () const { return m_lastConditionValue; }

    //  Why the IF expression of the last stop couldn't be evaluated; empty
    //  when it was.
    const std::string &             GetLastConditionError () const { return m_lastConditionError; }

private:
    static constexpr size_t  kAddressCount = 0x10000;
    static constexpr Byte    kBrkOpcode    = 0x00;

    int   Add                (Breakpoint entry);
    bool  IsInSpace          (const Breakpoint & entry, const ProcessorAddress & address) const;
    void  RebuildAddressBits ();
    bool  TryMatchProcessor  (DebugProcessor processor, Word pc, std::optional<Z80Opcode> opcode, const IDebugExpressionContext & context, int & hitId);

    const IDebugExpressionContext &  GetContext (const Breakpoint & entry, const IDebugExpressionContext & context) const { return (entry.processor == DebugProcessor::Z80 && m_z80Context != nullptr) ? *m_z80Context : context; }
    bool  TryMatchEntry    (const Breakpoint & entry, std::optional<Word> routine, Word pc, std::optional<Z80Opcode> opcode,
                            const IDebugExpressionContext & context, std::optional<int32_t> & conditionValue, std::string & conditionError) const;

    int                     & m_nextId;
    const IDebugTarget      * m_target = nullptr;
    std::vector<Breakpoint>   m_entries;
    std::vector<std::string>  m_logs;

    std::optional<Z80Opcode>  ReadZ80Opcode (Word pc, bool isHalted) const;

    void  NoteLog     (const Breakpoint & entry, const IDebugExpressionContext & context);
    void  NoteFailure (Breakpoint & entry, const std::string & error);

    //  True after the first stop for a Pascal condition that can't be
    //  evaluated, until the condition is changed.
    static bool  IsFailureSeen (Breakpoint & entry, const IDebugExpressionContext & context, const std::string & error);

    std::vector<bool>       m_addressBits        = std::vector<bool> (kAddressCount, false);
    std::vector<bool>       m_z80AddressBits     = std::vector<bool> (kAddressCount, false);
    bool                    m_hasZ80Opcode       = false;
    bool                    m_has6502Other       = false;   // an enabled entry of the 6502's that isn't at an address
    std::optional<int32_t>  m_lastConditionValue;
    std::string             m_lastConditionError;
    int                     m_mainDiskSlot       = 6;

    const IDebugExpressionContext  * m_z80Context = nullptr;
};

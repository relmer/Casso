#pragma once

#include "Pch.h"
#include "Debugger/CommandModeHelp.h"
#include "Ui/Debugger/DebuggerViewState.h"





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointDefinitionCheck
//
//  Why a definition the breakpoint dialog made cannot be set, found from a
//  snapshot before the dialog closes: a field that can't be read, a number
//  out of its range, a condition with an unknown name or an I/O read, a disk
//  breakpoint on a machine with no Disk II, or an execution breakpoint that
//  is already set. A condition that is a C expression is checked by the C
//  parser while the snapshot has the program's debug info. The registers and
//  memory read as zero.
//
////////////////////////////////////////////////////////////////////////////////

class BreakpointDefinitionCheck
{
public:
    //  Nothing when the definition can be set; editedId is the breakpoint
    //  being edited, which is no duplicate of itself. With no processor given,
    //  the breakpoint is for the one the edited breakpoint is for, or for the
    //  current one.
    static std::string  GetError (const BreakpointDefinition & definition, const DebuggerViewSnapshot & snapshot, std::optional<int> editedId,
                                  std::optional<DebugProcessor> processor = std::nullopt);

    //  Why a condition typed alone, such as a trace filter, can't be used:
    //  it can't be read, or it has a name that is no register, number or
    //  symbol. Nothing for one that can, and for blank text. On a machine with
    //  a Z80, a name can be a register of either processor.
    static std::string  GetConditionError (const std::string & text, const DebuggerViewSnapshot & snapshot);

private:
    //  The snapshot as an expression context: the registers and memory as
    //  zero, the flags and the disk values as zero, and the snapshot's
    //  symbols, compared without case.
    class SnapshotContext : public IDebugExpressionContext
    {
    public:
        SnapshotContext (const DebuggerViewSnapshot & snapshot, DebugProcessor processor) : m_snapshot (snapshot), m_processor (processor) {}

        bool          TryGetRegister     (const std::string & name, Word & value) const override;
        bool          TryPeek            (Word address, Byte & value) const override;
        bool          TryResolveSymbol   (const std::string & name, Word & address) const override;
        bool          IsCExpression      (const std::string & text) const override;
        bool          IsPascalExpression (const std::string & text) const override;
        bool          IsZ80              () const override { return m_processor == DebugProcessor::Z80; }
        NumberSyntax  GetNumberSyntax    () const override { return CommandModeHelp::GetNumberSyntax (m_snapshot.mode); }

    private:
        const DebuggerViewSnapshot  & m_snapshot;
        DebugProcessor                m_processor;
    };

    static DebugProcessor  GetProcessor       (const DebuggerViewSnapshot & snapshot, std::optional<int> editedId);
    static std::string     ToUpper            (const std::string & text);
    static std::string     GetCError          (const Expression & condition, const IDebugExpressionContext & context, const DebuggerViewSnapshot & snapshot);
    static std::string     GetRangeError      (const DebugCommand & command, const DebuggerViewSnapshot & snapshot);
    static std::string     GetSourceFileError (const DebugCommand & command, const DebuggerViewSnapshot & snapshot);
    static std::string     GetDuplicateError  (const DebugCommand & command, const DebuggerViewSnapshot & snapshot, std::optional<int> editedId, DebugProcessor processor);
};

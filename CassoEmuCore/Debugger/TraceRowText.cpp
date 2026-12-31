#include "Pch.h"

#include "Debugger/TraceRowText.h"

#include "Core/TextEncoding.h"
#include "Debugger/AppleWinFormatter.h"
#include "Debugger/DebugAddress.h"
#include "Debugger/Handlers/DataDirectiveHandlers.h"
#include "Debugger/SymbolTable.h"
#include "Debugger/TraceDisassemblyMachine.h"
#include "Debugger/TraceInterruptMarks.h"
#include "Debugger/TraceWrites.h"
#include "Disassembler.h"
#include "Ui/Debugger/BankColumnText.h"
#include "Ui/Debugger/DebuggerStatusText.h"
#include "Z80/Z80Disassembler.h"





////////////////////////////////////////////////////////////////////////////////
//
//  TraceRowText::TraceRowText
//
////////////////////////////////////////////////////////////////////////////////

TraceRowText::TraceRowText (const Microcode * instructionSet, std::shared_ptr<const SymbolTable> symbols, std::shared_ptr<const SymbolTable> symbolsZ80) :
    m_instructionSet (instructionSet),
    m_symbols        (std::move (symbols)),
    m_symbolsZ80     (std::move (symbolsZ80))
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceRowText::Describe
//
//  The operand has the symbol for the address it accesses, as the
//  disassembly's does. Without an instruction set the instruction is left
//  as it is. An interrupt's entry has the kind in place of an instruction. An
//  indirect access to another Apple /// space is listed with that space,
//  which differs from one run of the instruction to the next, so that
//  instruction is disassembled each time and not cached. The symbols are
//  those of the banks the instruction ran in and accessed. A Z80 instruction
//  has the Z80's symbols.
//
////////////////////////////////////////////////////////////////////////////////

void TraceRowText::Describe (TraceRecord & record)
{
    bool      isBanked = m_machine != nullptr && record.hasAccess && !record.accessSpace.IsCurrentView();
    uint64_t  banks    = (GetSpaceBits (record.pcSpace) << 8) | (record.hasAccess ? GetSpaceBits (record.accessSpace) : 0);
    uint64_t  key      = (banks << 40) | ((uint64_t) record.pc << 24) | ((uint64_t) record.opcode << 16) | ((uint64_t) record.op1 << 8) | record.op2;
    auto      at       = m_described.find (key);



    if (!record.isAvailable)
    {
        return;
    }

    if (record.processor == DebugProcessor::Z80)
    {
        DescribeZ80 (record);
        return;
    }

    record.processorName = Disassembler::IsCmos (m_instructionSet) ? "65C02" : "6502";

    if (record.dispatch != TraceInterrupt::None)
    {
        record.instruction      = (record.dispatch == TraceInterrupt::Irq) ? "IRQ" : "NMI";
        record.plainInstruction = record.instruction;
        record.symbol           = GetName (record.pc, record.pcSpace);
        return;
    }

    if (at == m_described.end())
    {
        Described  described;



        //  The cached text is the instruction without a resolved access.
        Disassemble (record, false, described);

        described.symbol = GetName (record.pc, record.pcSpace);

        at = m_described.emplace (key, std::move (described)).first;
    }

    if (m_instructionSet != nullptr)
    {
        record.instruction      = at->second.instruction;
        record.plainInstruction = at->second.plainInstruction;
        record.operandSymbol    = at->second.operandSymbol;
        record.length           = at->second.length;
    }

    if (isBanked)
    {
        Described  banked;



        Disassemble (record, true, banked);
        record.instruction      = banked.instruction;
        record.plainInstruction = banked.plainInstruction;
    }

    record.symbol = at->second.symbol;
    record.accessSymbol.clear();

    if (record.hasAccess)
    {
        record.accessSymbol = GetName (record.accessAddress, record.accessSpace);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceRowText::Disassemble
//
////////////////////////////////////////////////////////////////////////////////

void TraceRowText::Disassemble (const TraceRecord & record, bool isAccessListed, Described & outDescribed) const
{
    HRESULT  hr                                        = S_OK;
    Byte     bytes[Disassembler::kMaxInstructionBytes] = { record.opcode, record.op1, record.op2 };
    Disassembler             disassembler (m_instructionSet);
    TraceDisassemblyMachine  machine      (m_machine);
    DisassemblyLine          line;



    if (m_instructionSet == nullptr)
    {
        return;
    }

    if (m_machine != nullptr)
    {
        if (isAccessListed)
        {
            machine.SetRecord (record);
        }

        disassembler.SetMachine (&machine);
    }

    hr = disassembler.DisassembleOne (record.pc, bytes, line.instruction);
    IGNORE_RETURN_VALUE (hr, S_OK);

    if (line.instruction.hasOperandAddress)
    {
        DataDirectiveHandlers::ChooseOperandSymbol (*m_symbols, m_instructionSet, line, ResolveOperand (record, line.instruction.operandAddress));
    }

    outDescribed.instruction      = line.instruction.operand.empty() ? line.instruction.mnemonic
                                                                     : line.instruction.mnemonic + " " + line.GetShownOperand();
    outDescribed.plainInstruction = line.instruction.operand.empty() ? line.instruction.mnemonic
                                                                     : line.instruction.mnemonic + " " + line.instruction.operand;
    outDescribed.operandSymbol    = line.operandSymbol;
    outDescribed.length           = (Byte) line.instruction.bytes.size();

    if (!line.instruction.comment.empty())
    {
        outDescribed.instruction += "  ; " + line.instruction.comment;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceRowText::ResolveOperand
//
//  The memory an instruction's operand address was mapped to as it ran: the
//  access's bank, or the bank the instruction ran in for one with no access
//  there, such as a jump. In the current view when neither is a bank, or for
//  an address outside the switched region.
//
////////////////////////////////////////////////////////////////////////////////

DebugAddress TraceRowText::ResolveOperand (const TraceRecord & record, Word operand)
{
    bool  isSwitched = DebugAddress (operand).IsInBankedRegion();
    bool  isAccessed = record.hasAccess && DebugAddress (record.accessAddress).IsInBankedRegion();



    if (isSwitched && isAccessed && record.accessSpace.GetSpace() == DebugAddressSpace::Bank)
    {
        return DebugAddress::MakeInSpace (record.accessSpace, operand);
    }

    if (isSwitched && record.pcSpace.GetSpace() == DebugAddressSpace::Bank)
    {
        return DebugAddress::MakeInSpace (record.pcSpace, operand);
    }

    return DebugAddress (operand);
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceRowText::DescribeZ80
//
////////////////////////////////////////////////////////////////////////////////

void TraceRowText::DescribeZ80 (TraceRecord & record)
{
    const std::array<Byte, Z80Disassembler::kMaxInstructionBytes>    bytes = { record.opcode, record.op1, record.op2, record.op3 };
    uint64_t                                                         key   = ((uint64_t) record.pc << 32) | ((uint64_t) record.opcode << 24) |
                                                                             ((uint64_t) record.op1 << 16) | ((uint64_t) record.op2 << 8) | record.op3;
    auto                                                             at    = m_describedZ80.find (key);



    if (at == m_describedZ80.end())
    {
        Z80Instruction   instruction;
        DisassemblyLine  line;
        Described        described;



        (void) Z80Disassembler::TryDecode (record.pc, bytes, instruction);

        line.instruction = instruction.line;

        if (line.instruction.hasOperandAddress)
        {
            line.operandSymbol = GetZ80Name (line.instruction.operandAddress);
        }

        described.instruction      = line.instruction.operand.empty() ? line.instruction.mnemonic
                                                                      : line.instruction.mnemonic + " " + line.GetShownOperand();
        described.plainInstruction = line.instruction.operand.empty() ? line.instruction.mnemonic
                                                                      : line.instruction.mnemonic + " " + line.instruction.operand;
        described.symbol           = GetZ80Name (record.pc);
        described.operandSymbol    = line.operandSymbol;
        described.length           = (Byte) line.instruction.bytes.size();

        at = m_describedZ80.emplace (key, std::move (described)).first;
    }

    record.processorName    = "Z80";
    record.instruction      = at->second.instruction;
    record.plainInstruction = at->second.plainInstruction;
    record.symbol           = at->second.symbol;
    record.operandSymbol    = at->second.operandSymbol;
    record.length           = at->second.length;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceRowText::GetName
//
////////////////////////////////////////////////////////////////////////////////

const std::string & TraceRowText::GetName (Word address, const DebugAddress & resolved)
{
    uint64_t  key = (GetSpaceBits (resolved) << 32) | ((uint64_t) resolved.GetAddress() << 16) | address;
    auto      at  = m_names.find (key);



    if (at == m_names.end())
    {
        std::string    name;
        SymbolTableId  table = SymbolTableId::Main;



        m_symbols->TryFindAccessName (address, resolved, name, table);
        at = m_names.emplace (key, std::move (name)).first;
    }

    return at->second;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceRowText::GetZ80Name
//
////////////////////////////////////////////////////////////////////////////////

std::string TraceRowText::GetZ80Name (Word address) const
{
    std::string    name;
    SymbolTableId  table = SymbolTableId::Main;



    if (m_symbolsZ80 != nullptr)
    {
        m_symbolsZ80->TryFindName (address, name, table);
    }

    return name;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceRowText::GetColumnCount
//
////////////////////////////////////////////////////////////////////////////////

size_t TraceRowText::GetColumnCount (TraceLayout layout)
{
    return layout == TraceLayout::GSSquared ? kGsCpuColumn + 1 : kCassoBankColumn + 1;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceRowText::GetPcColumn
//
////////////////////////////////////////////////////////////////////////////////

size_t TraceRowText::GetPcColumn (TraceLayout layout)
{
    return layout == TraceLayout::GSSquared ? kGsPcColumn : kCassoPcColumn;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceRowText::GetBytesColumn
//
////////////////////////////////////////////////////////////////////////////////

size_t TraceRowText::GetBytesColumn (TraceLayout layout)
{
    return layout == TraceLayout::GSSquared ? kGsBytesColumn : kCassoBytesColumn;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceRowText::GetInstructionColumn
//
////////////////////////////////////////////////////////////////////////////////

size_t TraceRowText::GetInstructionColumn (TraceLayout layout)
{
    return layout == TraceLayout::GSSquared ? kGsInstructionColumn : kCassoInstructionColumn;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceRowText::GetMarkColumn
//
//  The access column, or the last visible one when it is hidden. The bank
//  column is never it.
//
////////////////////////////////////////////////////////////////////////////////

size_t TraceRowText::GetMarkColumn (TraceLayout layout, const std::vector<bool> & visible)
{
    size_t  column = layout == TraceLayout::GSSquared ? kGsAccessColumn : kCassoAccessColumn;
    size_t  count  = std::min (visible.size(), TraceColumns::kCount);



    if (column < count && !visible[column] && std::ranges::contains (visible.begin(), visible.begin() + (ptrdiff_t) count, true))
    {
        column = count - 1;

        //  Only the 6502 has interrupts, so the mark goes in a column that isn't
        //  just for a machine with a Z80, if one is visible.
        if (layout == TraceLayout::Casso && std::ranges::contains (visible.begin(), visible.begin() + kFirstZ80Column, true))
        {
            column = kFirstZ80Column - 1;
        }

        while (!visible[column])
        {
            column--;
        }
    }

    return column;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceRowText::GetCells
//
////////////////////////////////////////////////////////////////////////////////

void TraceRowText::GetCells (const TraceRecord & record, TraceLayout layout, Cells & outCells, size_t markColumn)
{
    for (std::wstring & cell : outCells)
    {
        cell.clear();
    }

    if (layout == TraceLayout::GSSquared)
    {
        GetGSSquaredCells (record, outCells);
    }
    else
    {
        GetCassoCells (record, outCells);
    }

    TraceInterruptMarks::Append (outCells[markColumn], record);
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceRowText::GetCassoCells
//
////////////////////////////////////////////////////////////////////////////////

void TraceRowText::GetCassoCells (const TraceRecord & record, Cells & outCells)
{
    std::string  text;



    for (TraceColumn column : { TraceColumn::Cpu,       TraceColumn::Pc,     TraceColumn::Bytes, TraceColumn::Label, TraceColumn::Instruction,
                                TraceColumn::Registers, TraceColumn::Access, TraceColumn::Flags })
    {
        text.clear();
        AppleWinFormatter::AppendTraceCell (text, record, column, 0);
        outCells[(size_t) column] = TextEncoding::NarrowToWide (text);
    }

    outCells[(size_t) TraceColumn::Cycles] = DebuggerStatusText::FormatCount (record.cycles);

    if (record.processor == DebugProcessor::Z80)
    {
        outCells[(size_t) TraceColumn::A]  = std::format (L"{:02X}", record.z80.af >> 8);
        outCells[(size_t) TraceColumn::Sp] = std::format (L"{:04X}", record.z80.sp);
        outCells[(size_t) TraceColumn::Af] = std::format (L"{:04X}", record.z80.af);
        outCells[(size_t) TraceColumn::Bc] = std::format (L"{:04X}", record.z80.bc);
        outCells[(size_t) TraceColumn::De] = std::format (L"{:04X}", record.z80.de);
        outCells[(size_t) TraceColumn::Hl] = std::format (L"{:04X}", record.z80.hl);
        outCells[(size_t) TraceColumn::Ix] = std::format (L"{:04X}", record.z80.ix);
        outCells[(size_t) TraceColumn::Iy] = std::format (L"{:04X}", record.z80.iy);
        return;
    }

    outCells[(size_t) TraceColumn::A]      = std::format (L"{:02X}", record.a);
    outCells[(size_t) TraceColumn::X]      = std::format (L"{:02X}", record.x);
    outCells[(size_t) TraceColumn::Y]      = std::format (L"{:02X}", record.y);
    outCells[(size_t) TraceColumn::Sp]     = std::format (L"{:02X}", record.sp);
    outCells[kCassoBankColumn]             = TextEncoding::NarrowToWide (BankColumnText::Format (record.pcSpace, record.pc, record.pc));
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceRowText::GetGSSquaredCells
//
//  GSSquared's trace window's columns, with its number forms: the cycle count
//  in decimal, P as a byte, and the access as the address, > for a read or <
//  for a write, and the value. The access cell is empty for an instruction
//  that made no access; GSSquared prints a stale address and value there.
//  The operand is in hex, as in GSSquared, and the label is the access's
//  name, else the PC's, else the name of the operand's address, the order
//  GSSquared looks them up in. Casso's symbols fill it with no label file
//  loaded. A Z80 row has A, SP, and F, since there are no columns for the
//  other registers.
//
////////////////////////////////////////////////////////////////////////////////

void TraceRowText::GetGSSquaredCells (const TraceRecord & record, Cells & outCells)
{
    const std::string  * label = &record.accessSymbol;



    if (label->empty())
    {
        label = &record.symbol;
    }

    if (label->empty())
    {
        label = &record.operandSymbol;
    }

    outCells[0]                    = std::to_wstring (record.cycles);

    if (record.processor == DebugProcessor::Z80)
    {
        outCells[1] = std::format (L"{:02X}", record.z80.af >> 8);
        outCells[4] = std::format (L"{:04X}", record.z80.sp);
        outCells[5] = std::format (L"{:02X}", record.z80.af & 0xFF);
    }
    else
    {
        outCells[1] = std::format (L"{:02X}", record.a);
        outCells[2] = std::format (L"{:02X}", record.x);
        outCells[3] = std::format (L"{:02X}", record.y);
        outCells[4] = std::format (L"{:02X}", record.sp);
        outCells[5] = std::format (L"{:02X}", record.p);
    }

    outCells[kGsPcColumn]          = std::format (L"{:04X}", record.pc);
    outCells[kGsBytesColumn]       = TextEncoding::NarrowToWide (AppleWinFormatter::FormatTraceBytes (record));
    outCells[kGsInstructionColumn] = TextEncoding::NarrowToWide (record.plainInstruction.empty() ? record.instruction : record.plainInstruction);
    outCells[kGsLabelColumn]       = TextEncoding::NarrowToWide (*label);
    outCells[kGsCpuColumn]         = TextEncoding::NarrowToWide (std::string (record.processorName));

    if (record.hasAccess)
    {
        outCells[kGsAccessColumn] = std::format (L"{:04X}{} {:02X}", record.accessAddress, record.accessIsWrite ? L'<' : L'>', record.accessData);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceRowText::SetQuery
//
//  A regular expression is compiled once here, not for every row.
//
////////////////////////////////////////////////////////////////////////////////

void TraceRowText::SetQuery (const TraceFindQuery & query)
{
    m_query        = query;
    m_markColumn   = GetMarkColumn (query.layout, query.columns);
    m_isBadPattern = false;
    m_pattern.reset();

    if (!query.isRegex || query.needle.empty())
    {
        return;
    }

    try
    {
        m_pattern.emplace (query.needle, query.matchCase ? std::regex::ECMAScript : (std::regex::ECMAScript | std::regex::icase));
    }
    catch (const std::regex_error &)
    {
        m_isBadPattern = true;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceRowText::Matches
//
//  The same test the list's find makes of each searched cell.
//
////////////////////////////////////////////////////////////////////////////////

bool TraceRowText::Matches (const TraceRecord & raw)
{
    TraceRecord  record = raw;
    Cells        cells;
    size_t       c      = 0;
    bool         isHit  = false;



    if (m_query.writeAddress.has_value())
    {
        return TraceWrites::IsWriteTo (raw, *m_query.writeAddress);
    }

    if (m_query.needle.empty() || m_isBadPattern || !record.isAvailable)
    {
        return false;
    }

    Describe (record);
    GetCells (record, m_query.layout, cells, m_markColumn);

    for (c = 0; c < GetColumnCount (m_query.layout) && !isHit; c++)
    {
        if (!m_query.columns.empty() && (c >= m_query.columns.size() || !m_query.columns[c]))
        {
            continue;
        }

        isHit = m_pattern.has_value() ? !DxuiTextFind::FindAll (cells[c], *m_pattern, m_query.wholeWord).empty()
                                      : !DxuiTextFind::FindAll (cells[c], m_query.needle, m_query.matchCase, m_query.wholeWord, false).empty();
    }

    return isHit;
}





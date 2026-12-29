#include "Pch.h"

#include "Ui/Debugger/Panes/LogInstructionText.h"
#include "Core/Cpu65C02Table.h"
#include "Core/TextEncoding.h"
#include "Disassembler.h"





////////////////////////////////////////////////////////////////////////////////
//
//  LogInstructionText::FormatAddress
//
////////////////////////////////////////////////////////////////////////////////

std::wstring LogInstructionText::FormatAddress (Word address, const SymbolFn & symbol)
{
    std::wstring  name = symbol ? symbol (address) : std::wstring();



    return std::format (L"${:04X}{}{}", address, name.empty() ? L"" : L" ", name);
}





////////////////////////////////////////////////////////////////////////////////
//
//  LogInstructionText::SetCells
//
////////////////////////////////////////////////////////////////////////////////

void LogInstructionText::SetCells (
    Word                  address,
    const Code          & code,
    const SymbolFn      & symbol,
    DxuiListView::Cell  & outPc,
    DxuiListView::Cell  & outInstruction)
{
    outPc.text          = FormatAddress (address, symbol);
    outInstruction.text = (code == Code()) ? std::wstring() : FormatCode (address, code);
}





////////////////////////////////////////////////////////////////////////////////
//
//  LogInstructionText::ColorCells
//
////////////////////////////////////////////////////////////////////////////////

void LogInstructionText::ColorCells (
    DxuiListView::Cell             & pc,
    DxuiListView::Cell             & instruction,
    const DebuggerTextColors::Set  & colors)
{
    size_t  space = pc.text.find (L' ');



    pc.argb          = colors.syntax.address;
    instruction.argb = colors.syntax.address;

    if (space != std::wstring::npos)
    {
        pc.colorRanges.push_back ({ (int) space, (int) pc.text.size(), colors.syntax.symbol });
    }

    instruction.colorRanges = DebuggerTextColors::GetInstructionRanges (instruction.text, colors);
}





////////////////////////////////////////////////////////////////////////////////
//
//  LogInstructionText::FormatCode
//
//  The 65C02's instructions include every documented one of the 6502's.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring LogInstructionText::FormatCode (Word address, const Code & code)
{
    static const Disassembler  s_disassembler (GetCpu65C02InstructionSet());
    DisassembledInstruction    instruction;
    std::string                text;
    HRESULT                    hr             = S_OK;



    hr = s_disassembler.DisassembleOne (address, code, instruction);
    IGNORE_RETURN_VALUE (hr, S_OK);

    text = instruction.mnemonic + (instruction.operand.empty() ? "" : " ") + instruction.operand;

    return TextEncoding::NarrowToWide (text);
}

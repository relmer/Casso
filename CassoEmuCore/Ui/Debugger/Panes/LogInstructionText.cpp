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
//  LogInstructionText::Format
//
////////////////////////////////////////////////////////////////////////////////

std::wstring LogInstructionText::Format (
    Word               address,
    const Code       & code,
    const SymbolFn   & symbol)
{
    std::wstring  text = FormatAddress (address, symbol);



    return (code == Code()) ? text : text + L": " + FormatCode (address, code);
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

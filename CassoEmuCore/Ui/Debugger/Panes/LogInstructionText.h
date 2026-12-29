#pragma once

#include "Pch.h"

#include "Ui/Debugger/DebuggerTextColors.h"





////////////////////////////////////////////////////////////////////////////////
//
//  LogInstructionText
//
//  A log's PC column, "$0803 DRAW+3", and its Instruction column, "STA $C057".
//  The instruction is from its bytes in the entry, since the program can have
//  changed that memory since then.
//
////////////////////////////////////////////////////////////////////////////////

class LogInstructionText
{
public:
    using Code     = std::array<Byte, 3>;
    using SymbolFn = std::function<std::wstring (Word address)>;

    //  "$0803 DRAW+3", with no symbol function as the address.
    static std::wstring  FormatAddress (Word address, const SymbolFn & symbol);

    static std::wstring  FormatCode    (Word address, const Code & code);

    //  Both columns' text. An entry with no bytes, which are all 0, has no
    //  instruction.
    static void          SetCells      (Word address, const Code & code, const SymbolFn & symbol, DxuiListView::Cell & outPc, DxuiListView::Cell & outInstruction);

    //  The disassembly's colors for them.
    static void          ColorCells    (DxuiListView::Cell & pc, DxuiListView::Cell & instruction, const DebuggerTextColors::Set & colors);
};

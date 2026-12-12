#pragma once

#include "Debugger/CSoftRegisters.h"
#include "Ui/Debugger/DebuggerViewSnapshot.h"





////////////////////////////////////////////////////////////////////////////////
//
//  SoftRegisterRows
//
//  The Registers pane's rows for llvm-mos's registers: RC0-RC31 as bytes,
//  then RS0-RS15 as words, RS0 labeled as the soft stack pointer. The rows
//  exist only while llvm-mos debug info is loaded.
//
////////////////////////////////////////////////////////////////////////////////

class SoftRegisterRows
{
public:
    static constexpr const char  * kpszSoftStackPointerLabel = "RS0 (soft stack pointer)";

    static void  AddRows (const CSoftRegisters::Bytes & bytes, std::vector<DebuggerViewSnapshot::RegisterRow> & rows);
};

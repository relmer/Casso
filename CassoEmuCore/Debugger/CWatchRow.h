#pragma once

#include "Debugger/CDebug/CRegisterMap.h"

class CDebugInfo;





////////////////////////////////////////////////////////////////////////////////
//
//  CByteTarget
//
//  Where one byte of a C value is written: a memory address, or a hardware
//  register (A, X, Y, or P).
//
////////////////////////////////////////////////////////////////////////////////

struct CByteTarget
{
    bool           isRegister = false;
    Word           address    = 0;
    CRegisterKind  reg        = CRegisterKind::Unmapped;
};





////////////////////////////////////////////////////////////////////////////////
//
//  CWatchFrame
//
//  The frame a C value is read in: its PC and its soft stack pointer (RS0),
//  0 before `main`'s prologue sets it up.
//
////////////////////////////////////////////////////////////////////////////////

struct CWatchFrame
{
    uint32_t  pc               = 0;
    Word      softStackPointer = 0;
};





////////////////////////////////////////////////////////////////////////////////
//
//  CWatchRow
//
//  One row of a C watch: the variable, or a member, element, or pointer
//  target under it at `depth` 1 and down. `path` is the text that evaluates
//  to the row (`b->x`, `digits[2]`). `value` is the formatted value, or, when
//  `isError`, the reason the value is missing. A row with a target for each byte
//  of its value can be edited; `type`, the bit field, and `storage` (the
//  bit field's bytes as read) are what an edit needs to make its bytes.
//
////////////////////////////////////////////////////////////////////////////////

struct CWatchRow
{
    std::string                         path;
    std::string                         name;
    std::string                         typeName;
    std::string                         value;
    bool                                isError      = false;
    bool                                isExpandable = false;
    int                                 depth        = 0;
    std::vector<CByteTarget>            targets;
    std::shared_ptr<const CDebugInfo>   info;
    int                                 type         = -1;
    uint32_t                            bitOffset    = 0;
    uint32_t                            bitSize      = 0;
    std::vector<Byte>                   storage;
};

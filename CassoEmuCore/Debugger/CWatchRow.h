#pragma once

#include "Debugger/CDebug/CRegisterMap.h"
#include "Debugger/CDebug/CValue.h"
#include "Debugger/CallRegisters.h"

class CDebugInfo;
class PascalDeclarations;





////////////////////////////////////////////////////////////////////////////////
//
//  CWatchFrame
//
//  The frame a C value is read in: its PC and its soft stack pointer (RS0),
//  0 before `main`'s prologue sets it up or where it is not known.
//  `inlineDepth` is how many of the inlined calls containing the PC the
//  frame is inside, -1 for all of them. A caller's frame reads A, X, Y, P,
//  and the RC registers from `registers`, the ones its call stored, and
//  without them they are not available.
//
////////////////////////////////////////////////////////////////////////////////

struct CWatchFrame
{
    uint32_t                      pc               = 0;
    Word                          softStackPointer = 0;
    int                           inlineDepth      = -1;
    bool                          isOuter          = false;
    std::optional<CallRegisters>  registers;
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
//  A row of a Pascal variable has the program's `declarations`, with
//  its type in them, and `storage` is every byte of its words. `space` is the
//  memory an edit is written to, empty for the one the CPU has mapped.
//
////////////////////////////////////////////////////////////////////////////////

struct CWatchRow
{
    std::string                                path;
    std::string                                name;
    std::string                                typeName;
    std::string                                value;
    bool                                       isError      = false;
    bool                                       isExpandable = false;
    int                                        depth        = 0;
    std::vector<CByteTarget>                   targets;
    std::shared_ptr<const CDebugInfo>          info;
    int                                        type         = -1;
    uint32_t                                   bitOffset    = 0;
    uint32_t                                   bitSize      = 0;
    std::vector<Byte>                          storage;
    std::string                                space;
    std::shared_ptr<const PascalDeclarations>  declarations;
    bool                                       isMissing    = false;   // the value is optimized out, not live here or not available
    std::string                                detail;   // where a value not live here is live, for the row's tip
};

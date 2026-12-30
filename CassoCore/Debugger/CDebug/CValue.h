#pragma once

#include "Debugger/CDebug/CLocation.h"
#include "Debugger/CDebug/CRegisterMap.h"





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
    std::string    space;                                 // the memory the address is in, empty for the one the CPU has mapped
};





////////////////////////////////////////////////////////////////////////////////
//
//  CValue
//
//  The result of a C expression. A Typed value has a program type and its
//  bytes, with a target for each byte that has a location; an array
//  indexed in some of its dimensions has the count of them in
//  `skippedDimensions`, and a bit field has its bits within the bytes. An
//  Integer is a computed number of `size` bytes, such as a sum, a
//  comparison, or a register. A Pointer is a computed address, with the
//  program type it points to in `type` (-1 for void).
//
////////////////////////////////////////////////////////////////////////////////

struct CValue
{
    enum class Kind
    {
        Typed,
        Integer,
        Pointer,
    };

    Kind                                      kind              = Kind::Typed;
    int                                       type              = -1;
    uint32_t                                  skippedDimensions = 0;
    CValueBytes                               bytes;
    std::vector<std::optional<CByteTarget>>   targets;
    uint32_t                                  bitOffset         = 0;
    uint32_t                                  bitSize           = 0;
    int64_t                                   number            = 0;
    uint32_t                                  size              = sizeof (Word);
    bool                                      isSigned          = true;
};

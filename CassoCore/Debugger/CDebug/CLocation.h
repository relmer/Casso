#pragma once

#include "Debugger/CDebug/CRegisterMap.h"





////////////////////////////////////////////////////////////////////////////////
//
//  CExpressionOp
//
//  One decoded DWARF operation of a computed location: string and address
//  indexes resolved, registers mapped, and DW_OP_convert's base type reduced
//  to its size and signedness.
//
////////////////////////////////////////////////////////////////////////////////

struct CExpressionOp
{
    uint8_t    opcode        = 0;
    uint64_t   operand       = 0;
    int64_t    offset        = 0;
    CRegister  reg;
    uint32_t   convertSize   = 0;
    bool       convertSigned = false;
};





////////////////////////////////////////////////////////////////////////////////
//
//  CLocationPiece, CLocationExpression
//
//  A location reduced to pieces, each `size` bytes of the value (0 for a
//  location of one piece, which covers the whole value). Register and the
//  memory kinds (Address, RegisterOffset, FrameOffset, ComputedAddress) can
//  be written; the rest are values.
//
////////////////////////////////////////////////////////////////////////////////

enum class CPieceKind
{
    Register,
    Address,
    RegisterOffset,
    FrameOffset,
    ComputedAddress,
    Constant,
    Computed,
    Empty,
    NotAvailable,
};



struct CLocationPiece
{
    CPieceKind                  kind     = CPieceKind::Empty;
    uint32_t                    size     = 0;
    CRegister                   reg;
    uint32_t                    address  = 0;
    int64_t                     offset   = 0;
    uint64_t                    constant = 0;
    std::vector<CExpressionOp>  ops;
    std::string                 reason;
};



struct CLocationExpression
{
    std::vector<CLocationPiece>  pieces;
};





////////////////////////////////////////////////////////////////////////////////
//
//  CLocationList, CVariableLocation
//
//  A location list's entries cover [begin, end). A default entry covers every
//  address outside every other entry.
//
////////////////////////////////////////////////////////////////////////////////

struct CLocationListEntry
{
    uint32_t             begin     = 0;
    uint32_t             end       = 0;
    bool                 isDefault = false;
    CLocationExpression  expression;
};



struct CLocationList
{
    std::vector<CLocationListEntry>  entries;
};



enum class CLocationKind
{
    None,
    Expression,
    List,
};



struct CVariableLocation
{
    CLocationKind        kind = CLocationKind::None;
    CLocationExpression  expression;
    CLocationList        list;
};





////////////////////////////////////////////////////////////////////////////////
//
//  CValueBytes
//
//  A value read from its location, byte by byte, with the state of each
//  byte: a byte from an empty piece is optimized out, and a byte from an
//  unreadable register or memory is not available. `missingText` is where
//  the value is live at other addresses, when its optimized-out bytes are
//  only not live here.
//
////////////////////////////////////////////////////////////////////////////////

enum class CByteState
{
    Available,
    OptimizedOut,
    NotAvailable,
};



struct CValueBytes
{
    //  The 6502's whole address space, which no value can be larger than.
    static constexpr uint32_t  kMaxSize = 0x10000;

    std::vector<Byte>        bytes;
    std::vector<CByteState>  states;
    std::string              missingText;
};

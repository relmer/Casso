#pragma once

#include "Debugger/CDebug/CLocation.h"

class DwarfSections;
class ICLocationContext;





////////////////////////////////////////////////////////////////////////////////
//
//  DwarfExpressionEnvironment
//
//  What decoding an expression needs from its unit: the address table base
//  for DW_OP_addrx, the address size, and the base type at a unit offset for
//  DW_OP_convert (offset 0 is the generic type).
//
////////////////////////////////////////////////////////////////////////////////

struct DwarfExpressionEnvironment
{
    const DwarfSections  * sections    = nullptr;
    uint64_t               addrBase    = 0;
    Byte                   addressSize = sizeof (uint32_t);
    std::function<bool (uint64_t unitOffset, uint32_t & byteSize, bool & isSigned)>  getBaseType;
};





////////////////////////////////////////////////////////////////////////////////
//
//  DwarfLocation
//
//  DWARF location expressions and location lists: decoding them into the
//  pieces of a CLocationExpression, finding the entry for a PC, and reading a
//  value from its pieces at a stop.
//
////////////////////////////////////////////////////////////////////////////////

class DwarfLocation
{
public:
    static HRESULT  Reduce           (std::span<const Byte> bytes, const DwarfExpressionEnvironment & env, CLocationExpression & out, std::string & error);
    static HRESULT  ReadLocationList (uint64_t offset, uint32_t baseAddress, const DwarfExpressionEnvironment & env, CLocationList & out, std::string & error);

    //  The expression for a PC, or nullptr where the variable has no location
    //  (optimized out).
    static const CLocationExpression  * FindExpression (const CVariableLocation & location, uint32_t pc);

    //  A value of `size` bytes from its pieces.
    static HRESULT  Read             (const CLocationExpression & expression, uint32_t size, const ICLocationContext & context, CValueBytes & out);

    //  The stack value of computed operations.
    static HRESULT  Evaluate         (const std::vector<CExpressionOp> & ops, const ICLocationContext & context, uint64_t & value, bool & isAvailable);

    //  A frame base expression's value: a register's contents or a computed
    //  address.
    static HRESULT  EvaluateFrameBase (const CLocationExpression & expression, const ICLocationContext & context, uint32_t & value, bool & isAvailable);

private:
    static constexpr int       kBitsPerByte  = 8;
    static constexpr uint32_t  kPointerSize  = sizeof (Word);
    static constexpr size_t    kMaxStack     = 64;

    static HRESULT  Decode        (std::span<const Byte> bytes, const DwarfExpressionEnvironment & env, std::vector<CExpressionOp> & out, std::string & unsupported, std::string & error);
    static void     ReducePiece   (const std::vector<CExpressionOp> & ops, uint32_t size, CLocationPiece & out);
    static HRESULT  ReadPiece     (const CLocationPiece & piece, uint32_t size, const ICLocationContext & context, CValueBytes & out);
    static bool     TryApply      (const CExpressionOp & op, const ICLocationContext & context, std::vector<uint64_t> & stack, bool & isAvailable);
    static void     AppendValue   (uint64_t value, uint32_t size, CValueBytes & out);
    static void     AppendState   (CByteState state, uint32_t size, CValueBytes & out);
    static bool     TryReadMemory (const ICLocationContext & context, uint32_t address, uint32_t size, CValueBytes & out);
};

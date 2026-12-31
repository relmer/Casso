#include "Pch.h"

#include "Debugger/CDebug/ByteCursor.h"
#include "Debugger/CDebug/DwarfConstants.h"
#include "Debugger/CDebug/DwarfLocation.h"
#include "Debugger/CDebug/DwarfSections.h"
#include "Debugger/CDebug/ICLocationContext.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Reduce
//
//  An expression's bytes to pieces. An operation outside the decoder's set
//  makes the whole location one NotAvailable piece with the reason, rather
//  than failing the load. Bytes that end inside an operation fail.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DwarfLocation::Reduce (
    std::span<const Byte>                bytes,
    const DwarfExpressionEnvironment   & env,
    CLocationExpression                & out,
    std::string                        & error)
{
    HRESULT                     hr          = S_OK;
    std::vector<CExpressionOp>  ops;
    std::vector<CExpressionOp>  segment;
    std::string                 unsupported;
    CLocationPiece              piece;
    bool                        hasPieces   = false;
    bool                        isUnknown   = false;



    out = CLocationExpression();

    hr = Decode (bytes, env, ops, unsupported, error);
    CHR (hr);

    isUnknown = !unsupported.empty();

    if (isUnknown)
    {
        piece        = CLocationPiece();
        piece.kind   = CPieceKind::NotAvailable;
        piece.reason = unsupported;
        out.pieces.push_back (piece);
    }

    BAIL_OUT_IF (isUnknown, S_OK);

    hasPieces = std::any_of (ops.begin(), ops.end(), [] (const CExpressionOp & op) { return op.opcode == DW_OP_piece; });

    if (!hasPieces)
    {
        ReducePiece (ops, 0, piece);
        out.pieces.push_back (piece);
    }

    BAIL_OUT_IF (!hasPieces, S_OK);

    for (const CExpressionOp & op : ops)
    {
        if (op.opcode != DW_OP_piece)
        {
            segment.push_back (op);
            continue;
        }

        ReducePiece (segment, (uint32_t) std::min (op.operand, (uint64_t) CValueBytes::kMaxSize), piece);
        out.pieces.push_back (piece);
        segment.clear();
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Decode
//
//  Operations to CExpressionOp, with each operation family normalized to one
//  opcode: the literals and constants to DW_OP_constu, DW_OP_addrx to
//  DW_OP_addr, DW_OP_regN to DW_OP_regx, and DW_OP_bregN to DW_OP_bregx.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DwarfLocation::Decode (
    std::span<const Byte>                bytes,
    const DwarfExpressionEnvironment   & env,
    std::vector<CExpressionOp>         & out,
    std::string                        & unsupported,
    std::string                        & error)
{
    HRESULT        hr      = S_OK;
    ByteCursor     cursor (bytes);
    CExpressionOp  op;
    uint32_t       address = 0;
    bool           isCut   = false;
    bool           isKnown = true;



    while (!cursor.IsAtEnd() && isKnown)
    {
        op        = CExpressionOp();
        op.opcode = cursor.ReadU8();

        if (op.opcode >= DW_OP_lit0 && op.opcode <= DW_OP_lit31)
        {
            op.operand = (uint64_t) (op.opcode - DW_OP_lit0);
            op.opcode  = DW_OP_constu;
        }
        else if (op.opcode >= DW_OP_reg0 && op.opcode <= DW_OP_reg31)
        {
            op.reg     = CRegisterMap::GetRegister ((uint32_t) (op.opcode - DW_OP_reg0));
            op.operand = (uint64_t) (op.opcode - DW_OP_reg0);
            op.opcode  = DW_OP_regx;
        }
        else if (op.opcode >= DW_OP_breg0 && op.opcode <= DW_OP_breg31)
        {
            op.reg     = CRegisterMap::GetRegister ((uint32_t) (op.opcode - DW_OP_breg0));
            op.operand = (uint64_t) (op.opcode - DW_OP_breg0);
            op.offset  = cursor.ReadSleb128();
            op.opcode  = DW_OP_bregx;
        }
        else
        {
            switch (op.opcode)
            {
                case DW_OP_addr:        op.operand = cursor.ReadUnsigned (env.addressSize); break;
                case DW_OP_const1u:     op.operand = cursor.ReadU8();                     op.opcode = DW_OP_constu; break;
                case DW_OP_const1s:     op.operand = (uint64_t) (int64_t) (int8_t)  cursor.ReadU8();  op.opcode = DW_OP_constu; break;
                case DW_OP_const2u:     op.operand = cursor.ReadU16();                    op.opcode = DW_OP_constu; break;
                case DW_OP_const2s:     op.operand = (uint64_t) (int64_t) (int16_t) cursor.ReadU16(); op.opcode = DW_OP_constu; break;
                case DW_OP_const4u:     op.operand = cursor.ReadU32();                    op.opcode = DW_OP_constu; break;
                case DW_OP_const4s:     op.operand = (uint64_t) (int64_t) (int32_t) cursor.ReadU32(); op.opcode = DW_OP_constu; break;
                case DW_OP_const8u:     op.operand = cursor.ReadU64();                    op.opcode = DW_OP_constu; break;
                case DW_OP_const8s:     op.operand = cursor.ReadU64();                    op.opcode = DW_OP_constu; break;
                case DW_OP_constu:      op.operand = cursor.ReadUleb128(); break;
                case DW_OP_consts:      op.operand = (uint64_t) cursor.ReadSleb128();     op.opcode = DW_OP_constu; break;
                case DW_OP_plus_uconst: op.operand = cursor.ReadUleb128(); break;
                case DW_OP_piece:       op.operand = cursor.ReadUleb128(); break;
                case DW_OP_deref_size:  op.operand = cursor.ReadU8();      break;
                case DW_OP_fbreg:       op.offset  = cursor.ReadSleb128(); break;

                case DW_OP_regx:
                    op.operand = cursor.ReadUleb128();
                    op.reg     = CRegisterMap::GetRegister ((uint32_t) op.operand);
                    break;

                case DW_OP_bregx:
                    op.operand = cursor.ReadUleb128();
                    op.offset  = cursor.ReadSleb128();
                    op.reg     = CRegisterMap::GetRegister ((uint32_t) op.operand);
                    break;

                case DW_OP_addrx:
                case DW_OP_constx:
                    hr = env.sections->GetAddressByIndex (cursor.ReadUleb128(), env.addrBase, env.addressSize, address);
                    CHRF (hr, error = "A location refers to an address index that is not in .debug_addr.");
                    op.operand = address;
                    op.opcode  = op.opcode == DW_OP_addrx ? (uint8_t) DW_OP_addr : (uint8_t) DW_OP_constu;
                    break;

                case DW_OP_convert:
                    op.operand = cursor.ReadUleb128();

                    if (op.operand == 0)
                    {
                        op.convertSize = env.addressSize;
                    }
                    else if (!env.getBaseType || !env.getBaseType (op.operand, op.convertSize, op.convertSigned))
                    {
                        unsupported = std::format ("DW_OP_convert refers to a type at {:#x} that is not a base type.", op.operand);
                        isKnown     = false;
                    }

                    break;

                case DW_OP_deref:
                case DW_OP_dup:
                case DW_OP_drop:
                case DW_OP_and:
                case DW_OP_minus:
                case DW_OP_neg:
                case DW_OP_not:
                case DW_OP_or:
                case DW_OP_plus:
                case DW_OP_shl:
                case DW_OP_shr:
                case DW_OP_xor:
                case DW_OP_nop:
                case DW_OP_stack_value:
                    break;

                default:
                    unsupported = std::format ("DWARF operation {:#x} is not supported.", op.opcode);
                    isKnown     = false;
                    break;
            }
        }

        isCut = cursor.HasFailed();
        CBRF (!isCut, error = "A location expression ends inside an operation.");

        if (isKnown)
        {
            out.push_back (op);
        }
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReducePiece
//
//  One piece's operations to a piece kind. The simple forms llvm-mos writes
//  get a kind each, so a debugger can display and write them; anything else
//  is stored as operations for Evaluate.
//
////////////////////////////////////////////////////////////////////////////////

void DwarfLocation::ReducePiece (
    const std::vector<CExpressionOp>  & ops,
    uint32_t                            size,
    CLocationPiece                    & out)
{
    std::vector<CExpressionOp>  body           = ops;
    bool                        isStackValue   = !ops.empty() && ops.back().opcode == DW_OP_stack_value;
    bool                        hasUnmapped    = false;
    uint8_t                     first          = 0;



    out      = CLocationPiece();
    out.size = size;

    if (ops.empty())
    {
        out.kind = CPieceKind::Empty;
        return;
    }

    if (isStackValue)
    {
        body.pop_back();
    }

    hasUnmapped = std::any_of (body.begin(), body.end(), [] (const CExpressionOp & op)
    {
        return (op.opcode == DW_OP_regx || op.opcode == DW_OP_bregx) && !op.reg.IsMapped();
    });

    if (hasUnmapped || body.empty())
    {
        out.kind   = CPieceKind::NotAvailable;
        out.reason = hasUnmapped ? "The location uses a register that is not available." : "The location has no value.";
        return;
    }

    first = body[0].opcode;

    if (!isStackValue && body.size() == 1 && first == DW_OP_regx)
    {
        out.kind = CPieceKind::Register;
        out.reg  = body[0].reg;
    }
    else if (!isStackValue && first == DW_OP_addr && (body.size() == 1 || (body.size() == 2 && body[1].opcode == DW_OP_plus_uconst)))
    {
        out.kind    = CPieceKind::Address;
        out.address = (uint32_t) (body[0].operand + (body.size() == 2 ? body[1].operand : 0));
    }
    else if (!isStackValue && body.size() == 1 && first == DW_OP_fbreg)
    {
        out.kind   = CPieceKind::FrameOffset;
        out.offset = body[0].offset;
    }
    else if (!isStackValue && body.size() == 1 && first == DW_OP_bregx)
    {
        out.kind   = CPieceKind::RegisterOffset;
        out.reg    = body[0].reg;
        out.offset = body[0].offset;
    }
    else if (isStackValue && body.size() == 1 && (first == DW_OP_constu || first == DW_OP_addr))
    {
        out.kind     = CPieceKind::Constant;
        out.constant = body[0].operand;
    }
    else
    {
        out.kind = isStackValue ? CPieceKind::Computed : CPieceKind::ComputedAddress;
        out.ops  = std::move (body);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadLocationList
//
//  The DWARF 5 location list at `offset` in .debug_loclists. baseAddress is
//  the unit's low_pc, the base for offset pairs until a base address entry.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DwarfLocation::ReadLocationList (
    uint64_t                             offset,
    uint32_t                             baseAddress,
    const DwarfExpressionEnvironment   & env,
    CLocationList                      & out,
    std::string                        & error)
{
    HRESULT             hr      = S_OK;
    ByteCursor          cursor (env.sections->loclists, (size_t) offset);
    CLocationListEntry     entry;
    uint32_t               base          = baseAddress;
    uint32_t               address       = 0;
    uint8_t                kind          = 0;
    bool                   isEnd         = false;
    bool                   isCut         = cursor.HasFailed();
    bool                   hasExpression = false;
    std::span<const Byte>  bytes;



    CBRF (!isCut, error = std::format ("Location list offset {:#x} is past the end of .debug_loclists.", offset));

    out = CLocationList();

    while (!isEnd)
    {
        entry         = CLocationListEntry();
        hasExpression = true;
        kind          = cursor.ReadU8();

        switch (kind)
        {
            case DW_LLE_end_of_list:
                isEnd         = true;
                hasExpression = false;
                break;

            case DW_LLE_base_addressx:
                hr = env.sections->GetAddressByIndex (cursor.ReadUleb128(), env.addrBase, env.addressSize, base);
                CHRF (hr, error = "A location list refers to an address index that is not in .debug_addr.");
                hasExpression = false;
                break;

            case DW_LLE_startx_endx:
                hr = env.sections->GetAddressByIndex (cursor.ReadUleb128(), env.addrBase, env.addressSize, entry.begin);
                CHRF (hr, error = "A location list refers to an address index that is not in .debug_addr.");
                hr = env.sections->GetAddressByIndex (cursor.ReadUleb128(), env.addrBase, env.addressSize, entry.end);
                CHRF (hr, error = "A location list refers to an address index that is not in .debug_addr.");
                break;

            case DW_LLE_startx_length:
                hr = env.sections->GetAddressByIndex (cursor.ReadUleb128(), env.addrBase, env.addressSize, address);
                CHRF (hr, error = "A location list refers to an address index that is not in .debug_addr.");
                entry.begin = address;
                entry.end   = address + (uint32_t) cursor.ReadUleb128();
                break;

            case DW_LLE_offset_pair:
                entry.begin = base + (uint32_t) cursor.ReadUleb128();
                entry.end   = base + (uint32_t) cursor.ReadUleb128();
                break;

            case DW_LLE_default_location:
                entry.isDefault = true;
                break;

            case DW_LLE_base_address:
                base          = (uint32_t) cursor.ReadUnsigned (env.addressSize);
                hasExpression = false;
                break;

            case DW_LLE_start_end:
                entry.begin = (uint32_t) cursor.ReadUnsigned (env.addressSize);
                entry.end   = (uint32_t) cursor.ReadUnsigned (env.addressSize);
                break;

            case DW_LLE_start_length:
                entry.begin = (uint32_t) cursor.ReadUnsigned (env.addressSize);
                entry.end   = entry.begin + (uint32_t) cursor.ReadUleb128();
                break;

            default:
                CBRF (false, error = std::format ("Location list entry kind {:#x} is not supported.", kind));
                break;
        }

        if (hasExpression)
        {
            bytes = cursor.ReadBytes ((size_t) cursor.ReadUleb128());

            hr = Reduce (bytes, env, entry.expression, error);
            CHR (hr);

            out.entries.push_back (std::move (entry));
        }

        isCut = cursor.HasFailed();
        CBRF (!isCut, error = "A location list runs past the end of .debug_loclists.");
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FindExpression
//
////////////////////////////////////////////////////////////////////////////////

const CLocationExpression * DwarfLocation::FindExpression (const CVariableLocation & location, uint32_t pc)
{
    const CLocationExpression  * fallback = nullptr;



    if (location.kind == CLocationKind::Expression)
    {
        return &location.expression;
    }

    for (const CLocationListEntry & entry : location.list.entries)
    {
        if (entry.isDefault)
        {
            fallback = &entry.expression;
        }
        else if (pc >= entry.begin && pc < entry.end)
        {
            return &entry.expression;
        }
    }

    return fallback;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Read
//
//  The value's bytes from each piece in turn. A location of one piece covers
//  the whole value. Bytes past the last piece are optimized out, and the
//  bytes of a piece past the end of the value are not read.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DwarfLocation::Read (
    const CLocationExpression  & expression,
    uint32_t                     size,
    const ICLocationContext    & context,
    CValueBytes                & out)
{
    HRESULT   hr        = S_OK;
    bool      isSingle  = expression.pieces.size() == 1 && expression.pieces[0].size == 0;
    uint32_t  remaining = 0;



    out = CValueBytes();
    CBR (size <= CValueBytes::kMaxSize);

    for (const CLocationPiece & piece : expression.pieces)
    {
        remaining = size - (uint32_t) out.bytes.size();
        hr        = ReadPiece (piece, isSingle ? size : std::min (piece.size, remaining), context, out);
        CHR (hr);
    }

    if (out.bytes.size() < size)
    {
        AppendState (CByteState::OptimizedOut, size - (uint32_t) out.bytes.size(), out);
    }

    out.bytes.resize (size);
    out.states.resize (size);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadPiece
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DwarfLocation::ReadPiece (
    const CLocationPiece     & piece,
    uint32_t                   size,
    const ICLocationContext  & context,
    CValueBytes              & out)
{
    constexpr uint32_t  kAddressMask = 0xffff;
    HRESULT             hr           = S_OK;
    uint32_t            regValue     = 0;
    uint32_t            address      = 0;
    uint64_t            value        = 0;
    bool                isAvailable  = true;
    CByteState          missingState = CByteState::NotAvailable;



    switch (piece.kind)
    {
        case CPieceKind::Register:
            isAvailable = context.TryReadRegister (piece.reg, regValue);
            value       = regValue;
            break;

        case CPieceKind::Address:
            address = piece.address;
            break;

        case CPieceKind::RegisterOffset:
            isAvailable = context.TryReadRegister (piece.reg, regValue);
            address     = (uint32_t) (regValue + piece.offset);
            break;

        case CPieceKind::FrameOffset:
            isAvailable = context.TryGetFrameBase (regValue);
            address     = (uint32_t) (regValue + piece.offset);
            break;

        case CPieceKind::ComputedAddress:
            hr = Evaluate (piece.ops, context, value, isAvailable);
            CHR (hr);
            address = (uint32_t) value;
            break;

        case CPieceKind::Constant:
            value = piece.constant;
            break;

        case CPieceKind::Computed:
            hr = Evaluate (piece.ops, context, value, isAvailable);
            CHR (hr);
            break;

        case CPieceKind::Empty:
            isAvailable  = false;
            missingState = CByteState::OptimizedOut;
            break;

        case CPieceKind::NotAvailable:
            isAvailable = false;
            break;
    }

    if (!isAvailable)
    {
        AppendState (missingState, size, out);
    }
    else if (piece.kind == CPieceKind::Address || piece.kind == CPieceKind::RegisterOffset ||
             piece.kind == CPieceKind::FrameOffset || piece.kind == CPieceKind::ComputedAddress)
    {
        isAvailable = TryReadMemory (context, address & kAddressMask, size, out);
        IGNORE_RETURN_VALUE (isAvailable, false);
    }
    else
    {
        AppendValue (value, size, out);
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TryReadMemory
//
//  `size` bytes of memory into the value. Any byte that cannot be read makes
//  the whole piece not available.
//
////////////////////////////////////////////////////////////////////////////////

bool DwarfLocation::TryReadMemory (
    const ICLocationContext  & context,
    uint32_t                   address,
    uint32_t                   size,
    CValueBytes              & out)
{
    std::vector<Byte>  bytes (size);
    bool               isRead = true;



    for (uint32_t i = 0; i < size && isRead; i++)
    {
        isRead = context.TryReadMemory (address + i, bytes[i]);
    }

    if (!isRead)
    {
        AppendState (CByteState::NotAvailable, size, out);
        return false;
    }

    out.bytes.insert (out.bytes.end(), bytes.begin(), bytes.end());
    out.states.insert (out.states.end(), size, CByteState::Available);
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  AppendValue
//
////////////////////////////////////////////////////////////////////////////////

void DwarfLocation::AppendValue (uint64_t value, uint32_t size, CValueBytes & out)
{
    constexpr uint32_t  kValueBytes = sizeof (uint64_t);



    for (uint32_t i = 0; i < size; i++)
    {
        out.bytes.push_back (i < kValueBytes ? (Byte) (value >> (i * kBitsPerByte)) : (Byte) 0);
        out.states.push_back (CByteState::Available);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  AppendState
//
////////////////////////////////////////////////////////////////////////////////

void DwarfLocation::AppendState (CByteState state, uint32_t size, CValueBytes & out)
{
    out.bytes.insert  (out.bytes.end(),  size, (Byte) 0);
    out.states.insert (out.states.end(), size, state);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Evaluate
//
//  Runs computed operations on a stack and returns the top. isAvailable is
//  false when an operation reads a register or memory the context cannot
//  supply. A malformed sequence, such as one that pops an empty stack, fails.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DwarfLocation::Evaluate (
    const std::vector<CExpressionOp>  & ops,
    const ICLocationContext           & context,
    uint64_t                          & value,
    bool                              & isAvailable)
{
    HRESULT                hr        = S_OK;
    std::vector<uint64_t>  stack;
    bool                   isApplied = true;
    bool                   isEmpty   = false;



    isAvailable = true;

    for (const CExpressionOp & op : ops)
    {
        isApplied = TryApply (op, context, stack, isAvailable);
        CBR (isApplied);

        BAIL_OUT_IF (!isAvailable, S_OK);
    }

    isEmpty = stack.empty();
    CBR (!isEmpty);

    value = stack.back();

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TryApply
//
//  One operation on the stack. Returns false for a malformed one.
//
////////////////////////////////////////////////////////////////////////////////

bool DwarfLocation::TryApply (
    const CExpressionOp      & op,
    const ICLocationContext  & context,
    std::vector<uint64_t>    & stack,
    bool                     & isAvailable)
{
    constexpr uint32_t  kAddressMask = 0xffff;
    constexpr size_t    kBinaryArity = 2;
    constexpr uint32_t  kU64Bytes    = sizeof (uint64_t);
    uint32_t            regValue     = 0;
    uint64_t            a            = 0;
    uint64_t            b            = 0;
    uint64_t            mask         = 0;
    uint32_t            size         = 0;
    Byte                byte         = 0;
    bool      isBinary = op.opcode == DW_OP_and || op.opcode == DW_OP_minus || op.opcode == DW_OP_or  ||
                         op.opcode == DW_OP_plus || op.opcode == DW_OP_shl  || op.opcode == DW_OP_shr ||
                         op.opcode == DW_OP_xor;
    bool      isUnary  = op.opcode == DW_OP_neg || op.opcode == DW_OP_not || op.opcode == DW_OP_plus_uconst ||
                         op.opcode == DW_OP_deref || op.opcode == DW_OP_deref_size || op.opcode == DW_OP_dup ||
                         op.opcode == DW_OP_drop || op.opcode == DW_OP_convert;



    if ((isBinary && stack.size() < kBinaryArity) || (isUnary && stack.empty()) || stack.size() >= kMaxStack ||
        (op.opcode == DW_OP_deref_size && op.operand > kU64Bytes))
    {
        return false;
    }

    if (isBinary)
    {
        b = stack.back();
        stack.pop_back();
        a = stack.back();
        stack.pop_back();
    }

    switch (op.opcode)
    {
        case DW_OP_constu:
        case DW_OP_addr:
            stack.push_back (op.operand);
            break;

        case DW_OP_regx:
        case DW_OP_bregx:
            isAvailable = context.TryReadRegister (op.reg, regValue);
            stack.push_back ((uint64_t) ((int64_t) regValue + op.offset));
            break;

        case DW_OP_fbreg:
            isAvailable = context.TryGetFrameBase (regValue);
            stack.push_back ((uint64_t) ((int64_t) regValue + op.offset));
            break;

        case DW_OP_deref:
        case DW_OP_deref_size:
            size = op.opcode == DW_OP_deref ? kPointerSize : (uint32_t) op.operand;
            a    = stack.back();
            stack.back() = 0;

            for (uint32_t i = 0; i < size && isAvailable; i++)
            {
                isAvailable  = context.TryReadMemory ((uint32_t) ((a + i) & kAddressMask), byte);
                stack.back() |= (uint64_t) byte << (i * kBitsPerByte);
            }

            break;

        case DW_OP_convert:
            if (op.convertSize < kU64Bytes)
            {
                mask         = ((uint64_t) 1 << (op.convertSize * kBitsPerByte)) - 1;
                stack.back() &= mask;

                if (op.convertSigned && op.convertSize > 0 && (stack.back() & (mask ^ (mask >> 1))) != 0)
                {
                    stack.back() |= ~mask;
                }
            }

            break;

        case DW_OP_plus_uconst: stack.back() += op.operand;          break;
        case DW_OP_neg:         stack.back() = (uint64_t) -(int64_t) stack.back(); break;
        case DW_OP_not:         stack.back() = ~stack.back();         break;
        case DW_OP_dup:         stack.push_back (stack.back());       break;
        case DW_OP_drop:        stack.pop_back();                     break;
        case DW_OP_and:         stack.push_back (a & b);              break;
        case DW_OP_or:          stack.push_back (a | b);              break;
        case DW_OP_xor:         stack.push_back (a ^ b);              break;
        case DW_OP_plus:        stack.push_back (a + b);              break;
        case DW_OP_minus:       stack.push_back (a - b);              break;
        case DW_OP_shl:         stack.push_back (b < kU64Bytes * kBitsPerByte ? a << b : 0); break;
        case DW_OP_shr:         stack.push_back (b < kU64Bytes * kBitsPerByte ? a >> b : 0); break;
        case DW_OP_nop:
        case DW_OP_stack_value:
            break;

        default:
            return false;
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  EvaluateFrameBase
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DwarfLocation::EvaluateFrameBase (
    const CLocationExpression  & expression,
    const ICLocationContext    & context,
    uint32_t                   & value,
    bool                       & isAvailable)
{
    HRESULT                 hr       = S_OK;
    const CLocationPiece  * piece    = nullptr;
    uint64_t                computed = 0;
    bool                    isSingle = expression.pieces.size() == 1;



    isAvailable = false;
    BAIL_OUT_IF (!isSingle, S_OK);

    piece = &expression.pieces[0];

    switch (piece->kind)
    {
        case CPieceKind::Register:
            isAvailable = context.TryReadRegister (piece->reg, value);
            break;

        case CPieceKind::Address:
            isAvailable = true;
            value       = piece->address;
            break;

        case CPieceKind::RegisterOffset:
            isAvailable = context.TryReadRegister (piece->reg, value);
            value       = (uint32_t) (value + piece->offset);
            break;

        case CPieceKind::Computed:
        case CPieceKind::ComputedAddress:
            hr = Evaluate (piece->ops, context, computed, isAvailable);
            CHR (hr);
            value = (uint32_t) computed;
            break;

        default:
            break;
    }

Error:
    return hr;
}

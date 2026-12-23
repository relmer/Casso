#include "Pch.h"

#include "Debugger/CWatchContext.h"
#include "Debugger/CDebug/CDebugInfo.h"
#include "Debugger/CDebug/CTypeFormatter.h"
#include "Debugger/CDebug/DwarfLocation.h"
#include "Debugger/IDebugTarget.h"





////////////////////////////////////////////////////////////////////////////////
//
//  CWatchContext::CWatchContext
//
////////////////////////////////////////////////////////////////////////////////

CWatchContext::CWatchContext (IDebugTarget & target, const CDebugInfo & info, CWatchFrame frame) :
    m_target (target),
    m_info   (info),
    m_frame  (frame)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  CWatchContext::TryReadRegister
//
//  RS0 is the frame's soft stack pointer, and while it is 0, before
//  `main`'s prologue sets it up, nothing relative to it can be read. The
//  other RC and RS registers are in zero page. A caller's frame reads the
//  rest from the registers its call stored.
//
////////////////////////////////////////////////////////////////////////////////

bool CWatchContext::TryReadRegister (const CRegister & reg, uint32_t & value) const
{
    bool  isRs0  = reg.kind == CRegisterKind::Rs && reg.index == 0;
    bool  isRead = (m_frame.isOuter && !isRs0) ? TryReadCallRegister (reg, value) : TryReadLiveRegister (reg, value);



    if (isRead && reg.isBit)
    {
        value = (value >> reg.bit) & 1;
    }

    return isRead;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CWatchContext::TryGetCpuRegister
//
////////////////////////////////////////////////////////////////////////////////

bool CWatchContext::TryGetCpuRegister (const std::string & name, Word & value) const
{
    static constexpr std::pair<const char *, CRegisterKind>  kRegisters[] =
    {
        { "A", CRegisterKind::A }, { "X", CRegisterKind::X }, { "Y", CRegisterKind::Y }, { "P", CRegisterKind::P },
    };
    uint32_t                                                 read = 0;



    if (name == "PC")
    {
        value = (Word) m_frame.pc;
        return true;
    }

    if (name == "S")
    {
        value = m_target.GetRegisters().sp;
        return true;
    }

    for (const auto & [spelling, kind] : kRegisters)
    {
        if (name == spelling && TryReadRegister (CRegister { .kind = kind }, read))
        {
            value = (Word) read;
            return true;
        }
    }

    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CWatchContext::TryReadLiveRegister
//
////////////////////////////////////////////////////////////////////////////////

bool CWatchContext::TryReadLiveRegister (const CRegister & reg, uint32_t & value) const
{
    Cpu6502Registers  registers = m_target.GetRegisters();
    Word              address   = 0;
    Byte              low       = 0;
    Byte              high      = 0;
    bool              isRead    = true;



    switch (reg.kind)
    {
        case CRegisterKind::A: value = registers.a; break;
        case CRegisterKind::X: value = registers.x; break;
        case CRegisterKind::Y: value = registers.y; break;
        case CRegisterKind::P: value = registers.p; break;

        case CRegisterKind::Rs:
            if (reg.index == 0)
            {
                value  = m_frame.softStackPointer;
                isRead = value != 0;
                break;
            }

            isRead = m_info.registerMap.TryGetAddress (reg, address) && m_target.TryPeek (address, low) && m_target.TryPeek ((Word) (address + 1), high);
            value  = (uint32_t) (low | (high << kBitsPerByte));
            break;

        case CRegisterKind::Rc:
            isRead = m_info.registerMap.TryGetAddress (reg, address) && m_target.TryPeek (address, low);
            value  = low;
            break;

        default:
            isRead = false;
            break;
    }

    return isRead;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CWatchContext::TryReadMemory
//
////////////////////////////////////////////////////////////////////////////////

bool CWatchContext::TryReadMemory (uint32_t address, Byte & value) const
{
    if (address > kAddressMask)
    {
        return false;
    }

    return m_target.TryPeek ((Word) address, value);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CWatchContext::TryGetFrameBase
//
//  The frame base expression of the function whose code has the frame's PC.
//
////////////////////////////////////////////////////////////////////////////////

bool CWatchContext::TryGetFrameBase (uint32_t & value) const
{
    HRESULT  hr          = S_OK;
    int      function    = m_info.FindFunctionAt (m_frame.pc);
    bool     isAvailable = false;
    bool     hasBase     = false;



    CBR (function >= 0);

    hasBase = !m_info.functions[function].frameBase.pieces.empty();
    CBR (hasBase);

    hr = DwarfLocation::EvaluateFrameBase (m_info.functions[function].frameBase, *this, value, isAvailable);
    CHR (hr);

Error:
    return SUCCEEDED (hr) && isAvailable;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CWatchContext::TryReadCallRegister
//
//  A caller's A, X, Y, P, and RC registers, as its call stored them; not
//  available without them, or past the RC registers stored.
//
////////////////////////////////////////////////////////////////////////////////

bool CWatchContext::TryReadCallRegister (const CRegister & reg, uint32_t & value) const
{
    const std::optional<CallRegisters>  & stored = m_frame.registers;
    size_t                                rc     = (reg.kind == CRegisterKind::Rs) ? reg.index * 2 : reg.index;



    if (!stored.has_value())
    {
        return false;
    }

    switch (reg.kind)
    {
        case CRegisterKind::A: value = stored->a; return true;
        case CRegisterKind::X: value = stored->x; return true;
        case CRegisterKind::Y: value = stored->y; return true;
        case CRegisterKind::P: value = stored->p; return true;

        case CRegisterKind::Rc:
            if (rc >= CallRegisters::kRcCount)
            {
                return false;
            }

            value = stored->rc[rc];
            return true;

        case CRegisterKind::Rs:
            if (rc + 1 >= CallRegisters::kRcCount)
            {
                return false;
            }

            value = (uint32_t) (stored->rc[rc] | (stored->rc[rc + 1] << kBitsPerByte));
            return true;

        default:
            return false;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CWatchContext::ReadSoftStackPointer
//
////////////////////////////////////////////////////////////////////////////////

Word CWatchContext::ReadSoftStackPointer (const IDebugTarget & target, const CRegisterMap & map)
{
    Word  address = map.GetRc0();
    Byte  low     = 0;
    Byte  high    = 0;



    if (!target.TryPeek (address, low) || !target.TryPeek ((Word) (address + 1), high))
    {
        return 0;
    }

    return (Word) (low | (high << kBitsPerByte));
}





////////////////////////////////////////////////////////////////////////////////
//
//  CWatchContext::Read
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CWatchContext::Read (const CVariableLocation & location, uint32_t size, CValueBytes & out) const
{
    HRESULT                       hr         = S_OK;
    const CLocationExpression   * expression = DwarfLocation::FindExpression (location, m_frame.pc);



    out.bytes.assign (size, 0);
    out.states.assign (size, CByteState::OptimizedOut);

    if (expression != nullptr && !expression->pieces.empty())
    {
        hr = DwarfLocation::Read (*expression, size, *this, out);
        CHR (hr);
    }

    if (std::ranges::find (out.states, CByteState::OptimizedOut) != out.states.end())
    {
        out.missingText = CTypeFormatter::GetNotLiveDetail (location, m_frame.pc);
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CWatchContext::GetByteTargets
//
////////////////////////////////////////////////////////////////////////////////

void CWatchContext::GetByteTargets (const CVariableLocation & location, uint32_t size, std::vector<std::optional<CByteTarget>> & out) const
{
    const CLocationExpression  * expression = DwarfLocation::FindExpression (location, m_frame.pc);



    if (expression == nullptr)
    {
        out.assign (size, std::nullopt);
        return;
    }

    GetByteTargets (*expression, size, out);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CWatchContext::GetByteTargets
//
//  Each piece in turn; a location of one piece covers the whole value.
//  Bytes past the last piece have no target.
//
////////////////////////////////////////////////////////////////////////////////

void CWatchContext::GetByteTargets (const CLocationExpression & expression, uint32_t size, std::vector<std::optional<CByteTarget>> & out) const
{
    bool  isSingle = expression.pieces.size() == 1 && expression.pieces[0].size == 0;



    out.clear();

    for (const CLocationPiece & piece : expression.pieces)
    {
        AddPieceTargets (piece, isSingle ? size : piece.size, out);
    }

    out.resize (size);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CWatchContext::AddPieceTargets
//
//  A hardware register is one byte; a 1-bit register piece has no whole
//  byte to write. RC and RS registers are zero page bytes, and the
//  memory kinds are their address's bytes. A caller's frame reads a
//  register from what its call stored, which is not the live register the
//  routine it called is using, so there the register has no target.
//
////////////////////////////////////////////////////////////////////////////////

void CWatchContext::AddPieceTargets (const CLocationPiece & piece, uint32_t size, std::vector<std::optional<CByteTarget>> & out) const
{
    size_t    first   = out.size();
    uint32_t  address = 0;
    Word      zp      = 0;
    bool      isHw    = false;



    out.resize (first + size);

    switch (piece.kind)
    {
        case CPieceKind::Register:
            isHw = piece.reg.kind == CRegisterKind::A || piece.reg.kind == CRegisterKind::X ||
                   piece.reg.kind == CRegisterKind::Y || piece.reg.kind == CRegisterKind::P;

            if (piece.reg.isBit || size == 0 || (m_frame.isOuter && !(piece.reg.kind == CRegisterKind::Rs && piece.reg.index == 0)))
            {
                break;
            }

            if (isHw)
            {
                out[first] = CByteTarget { .isRegister = true, .reg = piece.reg.kind };
                break;
            }

            if (!m_info.registerMap.TryGetAddress (piece.reg, zp))
            {
                break;
            }

            for (uint32_t i = 0; i < size; i++)
            {
                out[first + i] = CByteTarget { .address = (Word) (zp + i) };
            }

            break;

        case CPieceKind::Address:
        case CPieceKind::RegisterOffset:
        case CPieceKind::FrameOffset:
        case CPieceKind::ComputedAddress:
            if (!TryGetPieceAddress (piece, address))
            {
                break;
            }

            for (uint32_t i = 0; i < size; i++)
            {
                out[first + i] = CByteTarget { .address = (Word) ((address + i) & kAddressMask) };
            }

            break;

        default:
            break;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CWatchContext::TryGetPieceAddress
//
////////////////////////////////////////////////////////////////////////////////

bool CWatchContext::TryGetPieceAddress (const CLocationPiece & piece, uint32_t & address) const
{
    HRESULT   hr          = S_OK;
    uint32_t  base        = 0;
    uint64_t  value       = 0;
    bool      isAvailable = false;



    switch (piece.kind)
    {
        case CPieceKind::Address:
            address     = piece.address;
            isAvailable = true;
            break;

        case CPieceKind::RegisterOffset:
            isAvailable = TryReadRegister (piece.reg, base);
            address     = (uint32_t) (base + piece.offset);
            break;

        case CPieceKind::FrameOffset:
            isAvailable = TryGetFrameBase (base);
            address     = (uint32_t) (base + piece.offset);
            break;

        case CPieceKind::ComputedAddress:
            hr = DwarfLocation::Evaluate (piece.ops, *this, value, isAvailable);
            CHR (hr);
            address = (uint32_t) value;
            break;

        default:
            break;
    }

    address &= kAddressMask;

Error:
    return SUCCEEDED (hr) && isAvailable;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CWatchContext::Write
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CWatchContext::Write (const std::vector<CByteTarget> & targets, std::span<const Byte> bytes)
{
    HRESULT           hr        = S_OK;
    Cpu6502Registers  registers = m_target.GetRegisters();
    bool              isPoked   = false;
    bool              isKnown   = true;
    size_t            count     = targets.size();
    size_t            byteCount = bytes.size();



    CBRAEx (count == byteCount, E_INVALIDARG);

    for (size_t i = 0; i < count; i++)
    {
        const CByteTarget  & target = targets[i];

        if (!target.isRegister)
        {
            isPoked = m_target.TryPoke (target.address, bytes[i]);
            CBR (isPoked);
            continue;
        }

        switch (target.reg)
        {
            case CRegisterKind::A: registers.a = bytes[i]; break;
            case CRegisterKind::X: registers.x = bytes[i]; break;
            case CRegisterKind::Y: registers.y = bytes[i]; break;
            case CRegisterKind::P: registers.p = bytes[i]; break;
            default:               isKnown = false; break;
        }

        CBRA (isKnown);
    }

    m_target.SetRegisters (registers);

Error:
    return hr;
}

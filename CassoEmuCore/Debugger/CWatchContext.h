#pragma once

#include "Debugger/CDebug/ICLocationContext.h"
#include "Debugger/CWatchRow.h"

class CDebugInfo;
class IDebugTarget;
struct CLocationExpression;
struct CLocationPiece;
struct CValueBytes;
struct CVariableLocation;





////////////////////////////////////////////////////////////////////////////////
//
//  CWatchContext
//
//  The machine state of one frame for reading and writing C values: the
//  frame's PC and soft stack pointer, the target's registers and memory
//  peeked without side effects, and the frame base of the function at the
//  PC. Writes go to a location's register and memory pieces; a constant or
//  computed piece has nowhere to write to.
//
////////////////////////////////////////////////////////////////////////////////

class CWatchContext : public ICLocationContext
{
public:
    CWatchContext (IDebugTarget & target, const CDebugInfo & info, CWatchFrame frame);

    bool  TryReadRegister (const CRegister & reg, uint32_t & value) const override;
    bool  TryReadMemory   (uint32_t address, Byte & value) const override;
    bool  TryGetFrameBase (uint32_t & value) const override;

    const CWatchFrame   & GetFrame       () const { return m_frame; }
    const CDebugInfo    & GetInfo        () const { return m_info; }

    //  A, X, Y, and P as the frame has them, S as the machine has it now, and
    //  the frame's PC.
    bool  TryGetCpuRegister (const std::string & name, Word & value) const;

    //  RS0 as the zero page has it now.
    static Word  ReadSoftStackPointer (const IDebugTarget & target, const CRegisterMap & map);

    //  A variable's value at the frame's PC: every byte optimized out where
    //  the location has no entry for the PC.
    HRESULT  Read (const CVariableLocation & location, uint32_t size, CValueBytes & out) const;

    //  Where each byte of a value is written, at the frame's PC; nullopt for
    //  a byte with nowhere to write to.
    void     GetByteTargets (const CVariableLocation & location, uint32_t size, std::vector<std::optional<CByteTarget>> & out) const;
    void     GetByteTargets (const CLocationExpression & expression, uint32_t size, std::vector<std::optional<CByteTarget>> & out) const;

    //  Bytes written, one per target.
    HRESULT  Write (const std::vector<CByteTarget> & targets, std::span<const Byte> bytes);

private:
    bool  TryReadLiveRegister (const CRegister & reg, uint32_t & value) const;
    bool  TryReadCallRegister (const CRegister & reg, uint32_t & value) const;
    void  AddPieceTargets     (const CLocationPiece & piece, uint32_t size, std::vector<std::optional<CByteTarget>> & out) const;
    bool  TryGetPieceAddress  (const CLocationPiece & piece, uint32_t & address) const;

    static constexpr uint32_t  kAddressMask = 0xFFFF;
    static constexpr int       kBitsPerByte = 8;

    IDebugTarget       & m_target;
    const CDebugInfo   & m_info;
    CWatchFrame          m_frame;
};

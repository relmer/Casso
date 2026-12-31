#pragma once

#include "Pch.h"

#include "ICpu.h"
#include "IZ80DebugInfo.h"
#include "Z80/Z80Registers.h"
#include "Z80/Z80State.h"





class IZ80Bus;





////////////////////////////////////////////////////////////////////////////////
//
//  CpuZ80
//
//  A Zilog NMOS Z80, with the undocumented instructions and flag bits. One Step
//  is one instruction or one interrupt acceptance, and its cycle count is in
//  T-states. Memory and ports are accessed only through the IZ80Bus.
//
//  Opcodes are decoded by their bit fields, xx yyy zzz with yyy also read as
//  pp q, because the instruction set is regular in them. A DD or FD prefix
//  selects IX or IY in place of HL for the instruction after it, so the DD and
//  FD groups are the unprefixed group with a different index register.
//
////////////////////////////////////////////////////////////////////////////////

class CpuZ80 : public ICpu, public IZ80DebugInfo
{
public:
    explicit                  CpuZ80 (IZ80Bus & bus);
                              ~CpuZ80() override = default;

    // ICpu
    HRESULT                   Reset            () override;
    HRESULT                   Step             (uint32_t & outCycles) override;
    void                      SetInterruptLine (CpuInterruptKind kind, bool asserted) override;
    uint64_t                  GetCycleCount    () const override { return m_totalTStates; }

    // IZ80DebugInfo
    Z80Registers              GetRegisters     () const override { return m_regs; }
    void                      SetRegisters     (const Z80Registers & registers) override;
    Byte                      PeekMemory       (Word address) override;
    void                      SetAccessSink    (IZ80AccessSink * sink) override { m_accessSink = sink; }

    // Everything the next step depends on, for a saved state.
    Z80State                  GetState         () const;
    void                      SetState         (const Z80State & state);

private:
    enum class Index
    {
        kHL,
        kIX,
        kIY,
    };

    // Bus cycles, each with its T-states
    Byte       FetchOpcode             ();
    Byte       ReadOpcode              ();
    Byte       FetchByte               ();
    Word       FetchWord               ();
    Byte       ReadByte                (Word address);
    void       WriteByte               (Word address, Byte value);
    Byte       ReadPort                (Word port);
    void       WritePort               (Word port, Byte value);
    void       Push                    (Word value);
    Word       Pop                     ();
    void       Idle                    (uint32_t tStates) { m_tStates += tStates; }

    // Registers
    static Byte    GetHigh           (Word pair)              { return (Byte) (pair >> 8); }
    static Byte    GetLow            (Word pair)              { return (Byte) pair; }
    static void    SetHigh           (Word & pair, Byte value) { pair = (Word) ((pair & 0x00FF) | (value << 8)); }
    static void    SetLow            (Word & pair, Byte value) { pair = (Word) ((pair & 0xFF00) | value); }
    Byte           GetA              () const                 { return GetHigh (m_regs.af); }
    Byte           GetF              () const                 { return GetLow  (m_regs.af); }
    void           SetA              (Byte value)             { SetHigh (m_regs.af, value); }
    void           SetF              (Byte value);
    Word         & GetIndexRegister  ();
    Byte           GetRegister       (int code, Word & hl);
    void           SetRegister       (int code, Word & hl, Byte value);
    Word         & GetPair           (int code);
    bool           IsConditionTrue   (int condition) const;
    Word           GetOperandAddress (uint32_t idleTStates);

    // Interrupts
    void       AcceptNonMaskable       ();
    void       AcceptMaskable          ();

    // Unprefixed group, and DD and FD with the index register selected
    void       ExecuteNext             ();
    void       ExecuteMain             (Byte opcode);
    void       ExecuteBlock0           (Byte opcode);
    void       ExecuteBlock3           (Byte opcode);
    void       ExecuteRelativeGroup    (int y);
    void       ExecuteIndirectLoad     (int y);
    void       ExecuteAccumulatorGroup (int y);
    void       ExecuteLoad             (int y, int z);
    void       ExecuteIncrementGroup   (int y, int z);
    void       ExecutePopGroup         (int y);
    void       ExecuteJumpGroup        (int y);
    void       ExecutePushGroup        (int y);
    void       ExchangeStackTop        ();
    void       JumpRelative            (Byte displacement);
    void       CallIf                  (bool isTaken);
    void       ApplyAlu                (int operation, Byte value);

    // CB group
    void       ExecuteCb               ();
    void       ExecuteIndexedCb        ();
    Byte       ApplyCb                 (Byte opcode, Byte value);

    // ED group
    void       ExecuteEd               ();
    void       ExecuteEdBlock1         (int y, int z);
    void       ExecuteEdMiscellaneous  (int y);
    void       ExecuteWordLoad         (int y);
    void       LoadFromInterruptPair   (Byte value);
    void       RotateDigit             (bool isLeft);
    void       ExecuteBlockLoad        (int step, bool isRepeating);
    void       ExecuteBlockCompare     (int step, bool isRepeating);
    void       ExecuteBlockInput       (int step, bool isRepeating);
    void       ExecuteBlockOutput      (int step, bool isRepeating);
    void       RepeatBlock             ();

    IZ80Bus       & m_bus;
    Z80Registers    m_regs;
    Index           m_index             = Index::kHL;
    Byte            m_lastQ             = 0;
    Byte            m_pendingPrefix     = 0;
    uint32_t        m_tStates           = 0;
    uint64_t        m_totalTStates      = 0;
    bool            m_isIntAsserted     = false;
    bool            m_isNmiAsserted     = false;
    bool            m_isNmiPending      = false;
    bool            m_isIff2InParity    = false;

    IZ80AccessSink  * m_accessSink = nullptr;
};

#pragma once

#include "IZ80Bus.h"
#include "Debugger/EffectiveAddress.h"
#include "Z80/Z80Registers.h"

class IDebugExpressionContext;





////////////////////////////////////////////////////////////////////////////////
//
//  Z80AccessPredictor
//
//  The memory the next Z80 instruction reads and writes, at Z80 addresses. A
//  second CpuZ80 executes the instruction from the same registers, on a bus
//  that reads through a debugger peek and stores nothing. The fetches of the
//  instruction's bytes aren't in the prediction.
//
////////////////////////////////////////////////////////////////////////////////

class Z80AccessPredictor : public IZ80Bus
{
public:
    static void  Predict   (const Z80Registers & registers, const IDebugExpressionContext & memory, AccessPrediction & prediction);

    //  The length of the instruction at an address.
    static Word  GetLength (Word address, const IDebugExpressionContext & memory);

    // IZ80Bus
    Byte  ReadMemory           (Word address) override;
    void  WriteMemory          (Word address, Byte value) override;
    Byte  ReadPort             (Word port) override;
    void  WritePort            (Word port, Byte value) override;
    Byte  PeekMemory           (Word address) override;
    Byte  AcknowledgeInterrupt () override { return kUndrivenByte; }

private:
    static constexpr Byte  kUndrivenByte = 0xFF;

    Z80AccessPredictor (const IDebugExpressionContext & memory, Word fetches, AccessPrediction & prediction);

    const IDebugExpressionContext  & m_memory;
    AccessPrediction               & m_prediction;
    Word                             m_fetchesLeft = 0;
};

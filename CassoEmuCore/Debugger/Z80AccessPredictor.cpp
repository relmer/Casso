#include "Pch.h"

#include "Debugger/Z80AccessPredictor.h"

#include "Debugger/IDebugExpressionContext.h"
#include "Z80/CpuZ80.h"
#include "Z80/Z80Disassembler.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Z80AccessPredictor::Z80AccessPredictor
//
////////////////////////////////////////////////////////////////////////////////

Z80AccessPredictor::Z80AccessPredictor (const IDebugExpressionContext & memory, Word fetches, AccessPrediction & prediction) :
    m_memory      (memory),
    m_prediction  (prediction),
    m_fetchesLeft (fetches)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  Z80AccessPredictor::Predict
//
//  An instruction that repeats, such as LDIR, is one iteration.
//
////////////////////////////////////////////////////////////////////////////////

void Z80AccessPredictor::Predict (const Z80Registers & registers, const IDebugExpressionContext & memory, AccessPrediction & prediction)
{
    Z80AccessPredictor  bus     (memory, GetLength (registers.pc, memory), prediction);
    CpuZ80              cpu     (bus);
    uint32_t            tStates = 0;
    HRESULT             hr      = S_OK;



    prediction.touches.clear();
    cpu.SetRegisters (registers);
    hr = cpu.Step (tStates);
    IGNORE_RETURN_VALUE (hr, S_OK);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Z80AccessPredictor::GetLength
//
////////////////////////////////////////////////////////////////////////////////

Word Z80AccessPredictor::GetLength (Word address, const IDebugExpressionContext & memory)
{
    std::array<Byte, Z80Disassembler::kMaxInstructionBytes>  bytes = {};
    Z80Instruction                                           instruction;



    for (size_t i = 0; i < bytes.size(); i++)
    {
        if (!memory.TryPeek ((Word) (address + i), bytes[i]))
        {
            bytes[i] = kUndrivenByte;
        }
    }

    return Z80Disassembler::TryDecode (address, bytes, instruction) ? (Word) instruction.line.bytes.size() : (Word) 1;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Z80AccessPredictor::ReadMemory
//
//  Every instruction fetches all of its bytes before it reads other memory.
//
////////////////////////////////////////////////////////////////////////////////

Byte Z80AccessPredictor::ReadMemory (Word address)
{
    Byte  value = kUndrivenByte;



    if (!m_memory.TryPeek (address, value))
    {
        value = kUndrivenByte;
    }

    if (m_fetchesLeft > 0)
    {
        m_fetchesLeft--;
        return value;
    }

    m_prediction.touches.push_back ({ address, PredictedAccess::Read });
    return value;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Z80AccessPredictor::PeekMemory
//
////////////////////////////////////////////////////////////////////////////////

Byte Z80AccessPredictor::PeekMemory (Word address)
{
    Byte  value = 0;



    (void) m_memory.TryPeek (address, value);
    return value;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Z80AccessPredictor::WriteMemory
//
////////////////////////////////////////////////////////////////////////////////

void Z80AccessPredictor::WriteMemory (Word address, Byte value)
{
    UNREFERENCED_PARAMETER (value);

    m_prediction.touches.push_back ({ address, PredictedAccess::Write });
}





////////////////////////////////////////////////////////////////////////////////
//
//  Z80AccessPredictor::ReadPort
//
////////////////////////////////////////////////////////////////////////////////

Byte Z80AccessPredictor::ReadPort (Word port)
{
    UNREFERENCED_PARAMETER (port);

    return kUndrivenByte;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Z80AccessPredictor::WritePort
//
////////////////////////////////////////////////////////////////////////////////

void Z80AccessPredictor::WritePort (Word port, Byte value)
{
    UNREFERENCED_PARAMETER (port);
    UNREFERENCED_PARAMETER (value);
}

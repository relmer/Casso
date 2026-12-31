#include "Pch.h"

#include "Debugger/TraceWrites.h"

#include "Debugger/Reply.h"
#include "Debugger/Z80AccessPredictor.h"
#include "Debugger/Z80TraceBytes.h"





////////////////////////////////////////////////////////////////////////////////
//
//  TraceWrites::IsWriteTo
//
////////////////////////////////////////////////////////////////////////////////

bool TraceWrites::IsWriteTo (const TraceRecord & record, const ProcessorAddress & address)
{
    const std::optional<Word>  & wanted = address.Get (record.processor);



    if (!record.isAvailable || !wanted.has_value())
    {
        return false;
    }

    return record.processor == DebugProcessor::Z80 ? IsZ80WriteTo (record, *wanted) : Is6502WriteTo (record, *wanted);
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceWrites::IsZ80WriteTo
//
////////////////////////////////////////////////////////////////////////////////

bool TraceWrites::IsZ80WriteTo (const TraceRecord & record, Word address)
{
    Z80TraceBytes     bytes (record);
    AccessPrediction  prediction;



    Z80AccessPredictor::Predict (bytes.GetRegisters(), bytes, prediction);

    return std::ranges::any_of (prediction.touches, [address] (const PredictedTouch & touch)
    {
        return touch.access != PredictedAccess::Read && touch.address == address;
    });
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceWrites::Is6502WriteTo
//
//  The stack pointer in an entry is the one before its instruction, so an
//  interrupt's pushes are above it.
//
////////////////////////////////////////////////////////////////////////////////

bool TraceWrites::Is6502WriteTo (const TraceRecord & record, Word address)
{
    if (record.hasAccess && record.accessIsWrite && record.accessAddress == address)
    {
        return true;
    }

    return (record.opcode == kJsr && IsPushedTo (address, record.sp, kJsrPushes)) ||
           (record.opcode == kBrk && record.dispatch == TraceInterrupt::None && IsPushedTo (address, record.sp, kInterruptBytes)) ||
           (record.interrupt != TraceInterrupt::None && IsPushedTo (address, (Byte) (record.sp + kInterruptBytes), kInterruptBytes));
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceWrites::IsPushedTo
//
////////////////////////////////////////////////////////////////////////////////

bool TraceWrites::IsPushedTo (Word address, Byte sp, Byte count)
{
    static constexpr Byte  kStackPage = 0x01;



    return (address >> 8) == kStackPage && (Byte) (sp - (Byte) address) < count;
}






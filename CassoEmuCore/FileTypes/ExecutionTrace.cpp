#include "Pch.h"

#include "FileTypes/ExecutionTrace.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ExecutionTrace::ExecutionTrace
//
////////////////////////////////////////////////////////////////////////////////

ExecutionTrace::ExecutionTrace() :
    m_ran    (kAddresses * kOpcodes, false),
    m_ranAny (kAddresses, false)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExecutionTrace::Read
//
//  A line with no instruction on it, such as the title and the interrupt
//  count at the top, is passed over. The instruction after a jump is the
//  jump's destination unless an interrupt came between them.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ExecutionTrace::Read (std::istream & input)
{
    HRESULT      hr       = S_OK;
    std::string  line;
    Step         previous;
    bool         hasStep  = false;



    while (std::getline (input, line))
    {
        Step  step;
        bool  isJump = previous.opcode == kJmpIndirect || previous.opcode == kJmpIndexed || previous.opcode == kRts;

        if (!TryParseLine (line, step))
        {
            continue;
        }

        if (hasStep && isJump && !step.isInterrupt)
        {
            m_destinations[previous.address].insert (step.address);
        }

        m_ran[GetIndex (step.address, step.opcode)] = true;
        m_ranAny[step.address]                      = true;
        previous                                    = step;
        hasStep                                     = true;
    }

    CBREx (hasStep, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExecutionTrace::GetDestinations
//
////////////////////////////////////////////////////////////////////////////////

std::set<Word> ExecutionTrace::GetDestinations (Word address) const
{
    auto  found = m_destinations.find (address);



    return (found == m_destinations.end()) ? std::set<Word>() : found->second;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExecutionTrace::TryParseLine
//
//      00000001  PC=$6000  op=$A9 OPS=$01 $20 (LDA)  A=$00 ...  [IRQ]
//
////////////////////////////////////////////////////////////////////////////////

bool ExecutionTrace::TryParseLine (const std::string & line, Step & outStep)
{
    constexpr size_t  kAddressDigits = 4;
    constexpr size_t  kOpcodeDigits  = 2;
    uint32_t          address        = 0;
    uint32_t          opcode         = 0;



    if (!TryParseHex (line, "PC=$", kAddressDigits, address) || !TryParseHex (line, "op=$", kOpcodeDigits, opcode))
    {
        return false;
    }

    outStep.address     = (Word) address;
    outStep.opcode      = (Byte) opcode;
    outStep.isInterrupt = line.find ("[IRQ]") != std::string::npos || line.find ("[NMI]") != std::string::npos;

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExecutionTrace::TryParseHex
//
//  The number with exactly `digits` hexadecimal digits after `label`.
//
////////////////////////////////////////////////////////////////////////////////

bool ExecutionTrace::TryParseHex (const std::string & line, const char * label, size_t digits, uint32_t & outValue)
{
    constexpr int           kHexBase = 16;
    size_t                  start    = line.find (label);
    const char            * first    = nullptr;
    std::from_chars_result  parsed   = {};



    if (start == std::string::npos)
    {
        return false;
    }

    start += strlen (label);

    if (start + digits > line.size())
    {
        return false;
    }

    first  = line.data() + start;
    parsed = std::from_chars (first, first + digits, outValue, kHexBase);

    return parsed.ec == std::errc() && parsed.ptr == first + digits;
}

#include "Pch.h"

#include "CassoLink/Diagnostics/ResultsBytes.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ResultsBytes::AppendWord
//
////////////////////////////////////////////////////////////////////////////////

void ResultsBytes::AppendWord (std::vector<Byte> & bytes, uint32_t value)
{
    for (size_t at = 0; at < kWordSize; at++)
    {
        bytes.push_back ((Byte) (value >> (kBitsPerByte * (int) at)));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ResultsBytes::ReadWord
//
//  The word at `offset`, which the caller has checked is within `bytes`.
//
////////////////////////////////////////////////////////////////////////////////

uint32_t ResultsBytes::ReadWord (std::span<const Byte> bytes, size_t offset)
{
    uint32_t  value = 0;



    for (size_t at = kWordSize; at > 0; at--)
    {
        value = (value << kBitsPerByte) | bytes[offset + at - 1];
    }

    return value;
}






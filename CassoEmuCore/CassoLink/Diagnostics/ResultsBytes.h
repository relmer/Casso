#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ResultsBytes
//
//  The little-endian 32-bit words that follow the results header of a saved
//  run's results area.
//
////////////////////////////////////////////////////////////////////////////////

class ResultsBytes
{
public:
    static constexpr size_t  kWordSize = 4;

    static void      AppendWord (std::vector<Byte> & bytes, uint32_t value);
    static uint32_t  ReadWord   (std::span<const Byte> bytes, size_t offset);

private:
    static constexpr int  kBitsPerByte = 8;
};

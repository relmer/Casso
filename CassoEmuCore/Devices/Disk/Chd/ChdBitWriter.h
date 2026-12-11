#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ChdBitWriter
//
//  Bits written most significant first, as a CHD file's compressed map
//  packs them. The last byte is padded with zeros.
//
////////////////////////////////////////////////////////////////////////////////

class ChdBitWriter
{
public:
    void                       Write    (uint32_t value, int count);
    const std::vector<Byte> &  GetBytes () const { return m_bytes; }

private:
    std::vector<Byte>  m_bytes;
    int                m_used = 0;
};

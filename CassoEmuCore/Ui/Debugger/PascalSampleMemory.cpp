#include "Pch.h"

#include "Ui/Debugger/PascalSampleMemory.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PascalSampleMemory::TryPeekSpan
//
////////////////////////////////////////////////////////////////////////////////

bool PascalSampleMemory::TryPeekSpan (size_t first, std::span<Byte> out) const
{
    if (first + out.size() > m_bytes.size())
    {
        return false;
    }

    std::ranges::copy (std::span (m_bytes).subspan (first, out.size()), out.begin());
    return true;
}

#include "Pch.h"

#include "CassoLink/Session/CaptureTurn.h"
#include "CassoLink/CassoLinkCodec.h"
#include "CassoLink/Session/CaptureStream.h"





////////////////////////////////////////////////////////////////////////////////
//
//  CaptureTurn::GetRequest
//
//  kStoreTurn on a position's first read and on the read after one whose
//  reply had no place in the stored turn; kCompareTurn when there is a
//  stored turn.
//
////////////////////////////////////////////////////////////////////////////////

Byte CaptureTurn::GetRequest (int position) const
{
    bool  store   = position != m_position || !m_placed;
    bool  compare = !m_stored.empty();



    return (Byte) ((store ? CassoLinkCodec::kStoreTurn : 0) | (compare ? CassoLinkCodec::kCompareTurn : 0));
}





////////////////////////////////////////////////////////////////////////////////
//
//  CaptureTurn::Update
//
//  A read stored with a revolution is the stored turn from here, its values
//  with the top bit set, as the module stores them.
//
////////////////////////////////////////////////////////////////////////////////

void CaptureTurn::Update (int position, Byte request, size_t length, size_t place, std::span<const Byte> bytes)
{
    static constexpr Byte    kTopBit = 0x80;
    static constexpr size_t  kBytes  = CassoLinkCodec::kStoredTurnPages * CassoLinkCodec::kPageSize;
    bool                     stored  = (request & CassoLinkCodec::kStoreTurn) != 0 && length != 0 && bytes.size() >= kBytes;



    m_position = position;
    m_placed   = place != CaptureStream::kNoPlace;

    if (stored)
    {
        m_stored.assign (bytes.begin(), bytes.begin() + (ptrdiff_t) kBytes);

        for (Byte & value : m_stored)
        {
            value |= kTopBit;
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CaptureTurn::Clear
//
////////////////////////////////////////////////////////////////////////////////

void CaptureTurn::Clear()
{
    m_stored.clear();
    m_position = -1;
    m_placed   = false;
}






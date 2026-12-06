#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  CaptureTurn
//
//  The stored turn of the capture module for a language card, as the PC has
//  it between reads: the values of the last read whose request had
//  kStoreTurn, CassoLinkCodec::kStoredTurnPages pages, when that read had a
//  revolution; empty for none.
//
////////////////////////////////////////////////////////////////////////////////

class CaptureTurn
{
public:
    //  The request's bits for a read of `position` (CassoLinkCodec).
    Byte                       GetRequest  (int position) const;

    //  After a read's reply decoded: its request's bits, its revolution's
    //  length, its place in the stored turn and its bytes.
    void                       Update      (int position, Byte request, size_t length, size_t place, std::span<const Byte> bytes);

    //  After a read that failed, which the Apple may or may not have stored.
    void                       Clear       ();

    const std::vector<Byte>  & GetStored   () const { return m_stored; }

private:
    std::vector<Byte>  m_stored;
    int                m_position = -1;      // the last read's position
    bool               m_placed   = false;   // and whether its reply had a place
};

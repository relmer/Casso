#pragma once

#include "Pch.h"

#include "TestMachine.h"
#include "Seams/IByteStream.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DelayedByteStream
//
//  The PC's end of the link, which runs the machine a pseudorandom count of
//  cycles, up to a revolution, before each request is written, so each read
//  starts at another angle. The counts depend only on the seed. Time on the
//  link is the inner stream's, so a timeout is the machine's time too.
//
////////////////////////////////////////////////////////////////////////////////

class DelayedByteStream : public IByteStream
{
public:
    DelayedByteStream (TestMachine & machine, std::shared_ptr<IByteStream> inner, uint32_t seed) : m_machine (machine), m_inner (std::move (inner)), m_state (seed * 2654435761u + 12345u) {}

    HRESULT  Write (const Byte * data, size_t count) override
    {
        m_state = m_state * 1664525u + 1013904223u;
        m_machine.GetRunner().RunCycles ((m_state >> 8) % s_kMostCycles);

        return m_inner->Write (data, count);
    }

    HRESULT   Read             (Byte * buffer, size_t capacity, DWORD timeoutMs, size_t & outRead) override { return m_inner->Read (buffer, capacity, timeoutMs, outRead); }
    size_t    GetReadableCount () override                                                                  { return m_inner->GetReadableCount(); }
    bool      IsClosed         () const override                                                            { return m_inner->IsClosed(); }
    void      Close            () override                                                                  { m_inner->Close(); }
    uint64_t  GetTickMs        () override                                                                  { return m_inner->GetTickMs(); }
    void      Pause            (uint64_t microseconds) override                                             { m_inner->Pause (microseconds); }
    bool      IsClockedByReads () const override                                                            { return m_inner->IsClockedByReads(); }

private:
    static constexpr uint32_t  s_kMostCycles = 204'000;   // a revolution

    TestMachine                   & m_machine;
    std::shared_ptr<IByteStream>    m_inner;
    uint32_t                        m_state;
};

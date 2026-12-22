#pragma once

#include "Pch.h"

#include "Seams/IByteStream.h"
#include "Seams/InProcessByteStream.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DatagramRecordingStream
//
//  One end of an in-process pair with each write also recorded whole, so a
//  test can check what went out as one datagram on a UDP stream.
//
////////////////////////////////////////////////////////////////////////////////

class DatagramRecordingStream : public IByteStream
{
public:
    DatagramRecordingStream (std::shared_ptr<InProcessByteStream> end) : m_end (std::move (end)) {}

    HRESULT  Read             (Byte * buffer, size_t capacity, DWORD timeoutMs, size_t & outRead) override { return m_end->Read (buffer, capacity, timeoutMs, outRead); }
    size_t   GetReadableCount () override                                                                  { return m_end->GetReadableCount(); }
    bool     IsClosed         () const override                                                            { return m_end->IsClosed(); }
    void     Close            () override                                                                  { m_end->Close(); }
    uint64_t GetTickMs        () override                                                                  { return m_end->GetTickMs(); }

    HRESULT  Write (const Byte * data, size_t count) override
    {
        {
            std::lock_guard<std::mutex>  guard (m_lock);

            m_writes.emplace_back (data, data + count);
        }

        return m_end->Write (data, count);
    }

    //  Each write so far, in order.
    std::vector<std::vector<Byte>>  GetWrites () const
    {
        std::lock_guard<std::mutex>  guard (m_lock);

        return m_writes;
    }

private:
    std::shared_ptr<InProcessByteStream>  m_end;
    mutable std::mutex                    m_lock;
    std::vector<std::vector<Byte>>        m_writes;
};

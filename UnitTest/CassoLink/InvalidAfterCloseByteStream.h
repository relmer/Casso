#pragma once

#include "Pch.h"

#include "Seams/IByteStream.h"
#include "Seams/InProcessByteStream.h"





////////////////////////////////////////////////////////////////////////////////
//
//  InvalidAfterCloseByteStream
//
//  One end of an in-process pair whose reads fail with ERROR_INVALID_HANDLE
//  once a close is requested, as a Win32 handle's do after CloseHandle.
//  IsClosed stays false, so only the failed read ends a wait on it. After
//  kMaxFailedReads failed reads, a read fails with ERROR_BROKEN_PIPE instead,
//  so a reader that retries every failure ends rather than spinning forever.
//
////////////////////////////////////////////////////////////////////////////////

class InvalidAfterCloseByteStream : public IByteStream
{
public:
    static constexpr int  kMaxFailedReads = 100;

    InvalidAfterCloseByteStream (std::shared_ptr<InProcessByteStream> end) : m_end (std::move (end)) {}

    HRESULT  Write            (const Byte * data, size_t count) override { return m_end->Write (data, count); }
    size_t   GetReadableCount () override                               { return m_end->GetReadableCount(); }
    bool     IsClosed         () const override                         { return false; }
    void     Close            () override                               { m_closeRequested = true; m_end->Close(); }
    uint64_t GetTickMs        () override                               { return m_end->GetTickMs(); }
    void     Pause            (uint64_t microseconds) override          { m_end->Pause (microseconds); }

    HRESULT  Read (Byte * buffer, size_t capacity, DWORD timeoutMs, size_t & outRead) override
    {
        HRESULT  hr = S_OK;



        outRead = 0;

        if (!m_closeRequested)
        {
            hr = m_end->Read (buffer, capacity, timeoutMs, outRead);
        }

        if (m_closeRequested)
        {
            m_failedReads++;
            outRead = 0;
            hr      = (m_failedReads > kMaxFailedReads) ? HRESULT_FROM_WIN32 (ERROR_BROKEN_PIPE) : HRESULT_FROM_WIN32 (ERROR_INVALID_HANDLE);
        }

        return hr;
    }

    //  The reads that failed after the close.
    int  GetFailedReads () const { return m_failedReads; }

private:
    std::shared_ptr<InProcessByteStream>  m_end;
    std::atomic<bool>                     m_closeRequested { false };
    std::atomic<int>                      m_failedReads    { 0 };
};

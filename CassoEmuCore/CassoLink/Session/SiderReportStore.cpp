#include "Pch.h"

#include "CassoLink/Session/SiderReportStore.h"
#include "CassoLink/Session/ISiderReportLink.h"





////////////////////////////////////////////////////////////////////////////////
//
//  SiderReportStore::SiderReportStore
//
////////////////////////////////////////////////////////////////////////////////

SiderReportStore::SiderReportStore (
    ISiderReportLink            & link,
    const CassoLinkBlockDevice  & device,
    ReadFn                        onRead,
    FailureFn                     onFailure) :
    m_link      (link),
    m_device    (device),
    m_onRead    (std::move (onRead)),
    m_onFailure (std::move (onFailure))
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  SiderReportStore::ReadBlocks
//
////////////////////////////////////////////////////////////////////////////////

HRESULT SiderReportStore::ReadBlocks (uint32_t first, uint32_t count, std::span<Byte> outBytes)
{
    HRESULT  hr     = S_OK;
    bool     inside = (uint64_t) first + count <= m_device.blocks;



    CBREx (inside, HRESULT_FROM_WIN32 (ERROR_HANDLE_EOF));

    hr = ReadAny (first, count, outBytes);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SiderReportStore::ReadAny
//
//  The blocks in requests of up to CassoLinkHost::kMaxBlocksARequest.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT SiderReportStore::ReadAny (uint32_t first, uint32_t count, std::span<Byte> outBytes)
{
    HRESULT            hr     = S_OK;
    std::vector<Byte>  data;
    CassoLinkStatus    status;
    uint32_t           done   = 0;
    bool               fits   = outBytes.size() >= (size_t) count * kBlockBytes;
    bool               failed = false;



    CBRAEx (fits, E_INVALIDARG);

    while (done < count)
    {
        Byte  run = (Byte) std::min<uint32_t> (count - done, (uint32_t) CassoLinkHost::kMaxBlocksARequest);

        hr = m_link.ReadBlocks (m_device, first + done, run, data, status);
        CHR (hr);

        failed = status.error != CassoLinkHost::kErrorNone || status.done != run || data.size() != (size_t) run * kBlockBytes;

        if (failed && m_onFailure)
        {
            m_onFailure (first + done + status.done, status.error);
        }

        CBREx (!failed, HRESULT_FROM_WIN32 (ERROR_READ_FAULT));

        if (m_onRead)
        {
            m_onRead (first + done, data);
        }

        std::copy (data.begin(), data.end(), outBytes.begin() + (ptrdiff_t) ((size_t) done * kBlockBytes));
        done += run;
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SiderReportStore::WriteBlocks
//
////////////////////////////////////////////////////////////////////////////////

HRESULT SiderReportStore::WriteBlocks (uint32_t, std::span<const Byte>)
{
    return HRESULT_FROM_WIN32 (ERROR_ACCESS_DENIED);
}






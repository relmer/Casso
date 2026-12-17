#include "Pch.h"

#include "CassoLink/Session/SiderReportLink.h"
#include "CassoLink/CassoLinkHost.h"





////////////////////////////////////////////////////////////////////////////////
//
//  SiderReportLink::ListBlockDevices
//
////////////////////////////////////////////////////////////////////////////////

HRESULT SiderReportLink::ListBlockDevices (std::vector<CassoLinkBlockDevice> & outDevices)
{
    HRESULT  hr = S_OK;



    outDevices.clear();

    hr = EnsureBlockModule();
    CHR (hr);

    hr = m_host.ListBlockDevices (outDevices);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SiderReportLink::ReadBlocks
//
////////////////////////////////////////////////////////////////////////////////

HRESULT SiderReportLink::ReadBlocks (
    const CassoLinkBlockDevice  & device,
    uint32_t                      first,
    Byte                          count,
    std::vector<Byte>           & outData,
    CassoLinkStatus             & outStatus)
{
    HRESULT  hr = S_OK;



    outData.clear();
    outStatus = {};

    hr = EnsureBlockModule();
    CHR (hr);

    hr = m_host.ReadBlocks (device, first, count, false, outData, outStatus);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SiderReportLink::SiderProbe
//
////////////////////////////////////////////////////////////////////////////////

HRESULT SiderReportLink::SiderProbe (Byte part, Byte slot, Byte page, std::array<Byte, kPageBytes> & outPage)
{
    HRESULT  hr = S_OK;



    outPage.fill (0);

    hr = EnsureSiderModule();
    CHR (hr);

    hr = m_host.SiderProbe (part, slot, page, outPage);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SiderReportLink::EnsureBlockModule
//
//  The module is loaded when the Apple reports another, as after a probe.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT SiderReportLink::EnsureBlockModule()
{
    HRESULT  hr = S_OK;



    if (m_blockModule.empty())
    {
        hr = m_host.BuildBlockModule (m_blockModule);
        CHR (hr);
    }

    hr = m_host.EnsureModule (m_blockModule);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SiderReportLink::EnsureSiderModule
//
////////////////////////////////////////////////////////////////////////////////

HRESULT SiderReportLink::EnsureSiderModule()
{
    HRESULT  hr = S_OK;



    if (m_siderModule.empty())
    {
        hr = m_host.BuildSiderModule (m_siderModule);
        CHR (hr);
    }

    hr = m_host.EnsureModule (m_siderModule);
    CHR (hr);

Error:
    return hr;
}






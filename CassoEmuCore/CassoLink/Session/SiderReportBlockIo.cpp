#include "Pch.h"

#include "CassoLink/Session/SiderReportBlockIo.h"
#include "CassoLink/Session/ISiderReportLink.h"





////////////////////////////////////////////////////////////////////////////////
//
//  SiderReportBlockIo::ReadBlocks
//
//  The report's link reads without a verify pass, so verify has no effect.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT SiderReportBlockIo::ReadBlocks (const CassoLinkBlockDevice & device, uint32_t first, Byte count, bool verify, std::vector<Byte> & outData, CassoLinkStatus & outStatus)
{
    UNREFERENCED_PARAMETER (verify);

    return m_link.ReadBlocks (device, first, count, outData, outStatus);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SiderReportBlockIo::WriteBlocks
//
////////////////////////////////////////////////////////////////////////////////

HRESULT SiderReportBlockIo::WriteBlocks (const CassoLinkBlockDevice & device, uint32_t first, std::span<const Byte> data, bool verify, CassoLinkStatus & outStatus)
{
    UNREFERENCED_PARAMETER (device);
    UNREFERENCED_PARAMETER (first);
    UNREFERENCED_PARAMETER (data);
    UNREFERENCED_PARAMETER (verify);

    outStatus = {};

    return E_ACCESSDENIED;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SiderReportBlockIo::EjectDisk
//
////////////////////////////////////////////////////////////////////////////////

HRESULT SiderReportBlockIo::EjectDisk (const CassoLinkBlockDevice & device, CassoLinkStatus & outStatus)
{
    UNREFERENCED_PARAMETER (device);

    outStatus = {};

    return E_ACCESSDENIED;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SiderReportBlockIo::WaitForDiskOrKey
//
////////////////////////////////////////////////////////////////////////////////

HRESULT SiderReportBlockIo::WaitForDiskOrKey (const std::vector<CassoLinkBlockDevice> & units, const std::vector<std::string> & lines, Byte & outKey, Byte & outUnit)
{
    UNREFERENCED_PARAMETER (units);
    UNREFERENCED_PARAMETER (lines);

    outKey  = 0;
    outUnit = 0;

    return E_ACCESSDENIED;
}

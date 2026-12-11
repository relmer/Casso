#pragma once

#include "Pch.h"

#include "CassoLink/CassoLinkHost.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ISiderReportLink
//
//  The link requests a Sider report makes: the block devices listed, a
//  device's blocks read, and a part of the Sider probe. There is no write:
//  a report only reads the drive.
//
////////////////////////////////////////////////////////////////////////////////

class ISiderReportLink
{
public:
    static constexpr size_t  kPageBytes = CassoLinkHost::kSiderPageBytes;

    virtual ~ISiderReportLink() = default;

    virtual HRESULT  ListBlockDevices (std::vector<CassoLinkBlockDevice> & outDevices)                                                                    = 0;
    virtual HRESULT  ReadBlocks       (const CassoLinkBlockDevice & device, uint32_t first, Byte count, std::vector<Byte> & outData, CassoLinkStatus & outStatus) = 0;
    virtual HRESULT  SiderProbe       (Byte part, Byte slot, Byte page, std::array<Byte, kPageBytes> & outPage)                                           = 0;
};

#pragma once

#include "Pch.h"

#include "CassoLink/Session/ISiderReportLink.h"

class CassoLinkHost;





////////////////////////////////////////////////////////////////////////////////
//
//  SiderReportLink
//
//  A Sider report's requests over a CassoLinkHost: the Sider module is
//  loaded before a probe, and the block module before a block request, as
//  each replaces the other on the Apple.
//
////////////////////////////////////////////////////////////////////////////////

class SiderReportLink : public ISiderReportLink
{
public:
    explicit SiderReportLink (CassoLinkHost & host) : m_host (host) {}

    HRESULT  ListBlockDevices (std::vector<CassoLinkBlockDevice> & outDevices) override;
    HRESULT  ReadBlocks       (const CassoLinkBlockDevice & device, uint32_t first, Byte count, std::vector<Byte> & outData, CassoLinkStatus & outStatus) override;
    HRESULT  SiderProbe       (Byte part, Byte slot, Byte page, std::array<Byte, kPageBytes> & outPage) override;

private:
    HRESULT  EnsureBlockModule ();
    HRESULT  EnsureSiderModule ();

    CassoLinkHost      & m_host;
    std::vector<Byte>    m_blockModule;
    std::vector<Byte>    m_siderModule;
};

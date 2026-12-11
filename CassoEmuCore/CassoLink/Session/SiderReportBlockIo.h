#pragma once

#include "Pch.h"

#include "CassoLink/CassoLinkHost.h"

class ISiderReportLink;





////////////////////////////////////////////////////////////////////////////////
//
//  SiderReportBlockIo
//
//  A Sider report's block reads as a block transfer takes them, for the
//  whole-drive pull. Every request but a read fails with E_ACCESSDENIED, so
//  the pull cannot write to the drive.
//
////////////////////////////////////////////////////////////////////////////////

class SiderReportBlockIo : public ICassoLinkBlockIo
{
public:
    explicit SiderReportBlockIo (ISiderReportLink & link) : m_link (link) {}

    HRESULT  ReadBlocks       (const CassoLinkBlockDevice & device, uint32_t first, Byte count, bool verify, std::vector<Byte> & outData, CassoLinkStatus & outStatus) override;
    HRESULT  WriteBlocks      (const CassoLinkBlockDevice & device, uint32_t first, std::span<const Byte> data, bool verify, CassoLinkStatus & outStatus)          override;
    HRESULT  EjectDisk        (const CassoLinkBlockDevice & device, CassoLinkStatus & outStatus)                                                                 override;
    HRESULT  WaitForDiskOrKey (const std::vector<CassoLinkBlockDevice> & units, const std::vector<std::string> & lines, Byte & outKey, Byte & outUnit)          override;

private:
    ISiderReportLink  & m_link;
};

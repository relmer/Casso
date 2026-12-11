#pragma once

#include "Pch.h"

#include "CassoLink/CassoLinkHost.h"





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkPartitionIo
//
//  A partition's blocks on a whole drive, such as a Sider's: block N of the
//  partition is block firstBlock + N of the drive. A request for the
//  partition's device is sent for the drive, so the catalogs, file
//  operations and whole-unit transfers of any unit apply to a partition.
//
////////////////////////////////////////////////////////////////////////////////

class CassoLinkPartitionIo : public ICassoLinkBlockIo
{
public:
    CassoLinkPartitionIo (ICassoLinkBlockIo & io, const CassoLinkBlockDevice & drive, uint32_t firstBlock) : m_io (io), m_drive (drive), m_firstBlock (firstBlock) {}

    HRESULT  ReadBlocks       (const CassoLinkBlockDevice & device, uint32_t first, Byte count, bool verify, std::vector<Byte> & outData, CassoLinkStatus & outStatus) override;
    HRESULT  WriteBlocks      (const CassoLinkBlockDevice & device, uint32_t first, std::span<const Byte> data, bool verify, CassoLinkStatus & outStatus) override;
    HRESULT  EjectDisk        (const CassoLinkBlockDevice & device, CassoLinkStatus & outStatus) override;
    HRESULT  WaitForDiskOrKey (const std::vector<CassoLinkBlockDevice> & units, const std::vector<std::string> & lines, Byte & outKey, Byte & outUnit) override;

private:
    ICassoLinkBlockIo     & m_io;
    CassoLinkBlockDevice    m_drive;
    uint32_t                m_firstBlock = 0;
};

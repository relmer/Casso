#include "Pch.h"

#include "CassoLink/Session/CassoLinkPartitionIo.h"





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkPartitionIo::ReadBlocks
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkPartitionIo::ReadBlocks (
    const CassoLinkBlockDevice  &,
    uint32_t                      first,
    Byte                          count,
    bool                          verify,
    std::vector<Byte>           & outData,
    CassoLinkStatus             & outStatus)
{
    return m_io.ReadBlocks (m_drive, m_firstBlock + first, count, verify, outData, outStatus);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkPartitionIo::WriteBlocks
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkPartitionIo::WriteBlocks (
    const CassoLinkBlockDevice  &,
    uint32_t                      first,
    std::span<const Byte>         data,
    bool                          verify,
    CassoLinkStatus             & outStatus)
{
    return m_io.WriteBlocks (m_drive, m_firstBlock + first, data, verify, outStatus);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkPartitionIo::EjectDisk
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkPartitionIo::EjectDisk (const CassoLinkBlockDevice &, CassoLinkStatus & outStatus)
{
    return m_io.EjectDisk (m_drive, outStatus);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkPartitionIo::WaitForDiskOrKey
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkPartitionIo::WaitForDiskOrKey (
    const std::vector<CassoLinkBlockDevice>  & units,
    const std::vector<std::string>           & lines,
    Byte                                     & outKey,
    Byte                                     & outUnit)
{
    return m_io.WaitForDiskOrKey (units, lines, outKey, outUnit);
}

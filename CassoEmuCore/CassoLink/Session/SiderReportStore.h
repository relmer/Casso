#pragma once

#include "Pch.h"

#include "CassoLink/CassoLinkHost.h"
#include "Devices/Disk/IBlockStore.h"

class ISiderReportLink;





////////////////////////////////////////////////////////////////////////////////
//
//  SiderReportStore
//
//  A Sider's whole-drive unit as a block store for a Sider report: each run
//  of blocks read is passed to OnRead, and a block whose read fails is
//  passed to OnFailure with the device's error before the read fails with
//  ERROR_READ_FAULT. A write fails with ERROR_ACCESS_DENIED and sends
//  nothing to the Apple.
//
////////////////////////////////////////////////////////////////////////////////

class SiderReportStore : public IBlockStore
{
public:
    using ReadFn    = std::function<void (uint32_t first, std::span<const Byte> bytes)>;
    using FailureFn = std::function<void (uint32_t block, Byte error)>;

    SiderReportStore (ISiderReportLink & link, const CassoLinkBlockDevice & device, ReadFn onRead, FailureFn onFailure);

    uint32_t  GetBlockCount () const override { return m_device.blocks; }
    HRESULT   ReadBlocks    (uint32_t first, uint32_t count, std::span<Byte> outBytes) override;
    HRESULT   WriteBlocks   (uint32_t first, std::span<const Byte> bytes) override;
    HRESULT   Commit        () override { return S_OK; }

    //  Blocks read with no limit at the store's end, so sectors 0 and 1 of a
    //  drive with no table, which lists 0 blocks, can be read.
    HRESULT   ReadAny       (uint32_t first, uint32_t count, std::span<Byte> outBytes);

private:
    ISiderReportLink      & m_link;
    CassoLinkBlockDevice    m_device;
    ReadFn                  m_onRead;
    FailureFn               m_onFailure;
};

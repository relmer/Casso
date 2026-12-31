#include "Pch.h"

#include "CassoLink/CassoLinkHost.h"
#include "CassoLink/CassoLinkCodec.h"
#include "CassoLink/LinkProgram.h"
#include "CassoLink/Host/CassoLinkVirtualDrives.h"
#include "Devices/Floppy35/Disk35Zones.h"
#include "Seams/IByteStream.h"





static constexpr size_t  s_kEntryBytes    = 23;     // slot, unit, SmartPort, blocks (3), kind, volume name (16)
static constexpr size_t  s_kNameBytes     = 16;
static constexpr size_t  s_kSosEntryBytes = s_kEntryBytes + s_kNameBytes;   // and the SOS device's name
static constexpr size_t  s_kUnitEntryBytes = s_kSosEntryBytes + 1;          // and the SmartPort unit's name and subtype
static constexpr Byte    s_kNameLength   = 0x0F;





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkBlockDevice::GetRunCount
//
////////////////////////////////////////////////////////////////////////////////

Byte CassoLinkBlockDevice::GetRunCount (uint32_t first, uint32_t most) const
{
    Disk35Place  place;
    uint32_t     left  = first < blocks ? blocks - first : 0;
    uint32_t     count = std::min ({ most, left, (uint32_t) CassoLinkHost::kMaxBlocksARequest });



    if (runBlocks != 0 && count != 0 && Disk35Zones::TryGetPlace (first, blocks, place))
    {
        count = Disk35Zones::GetRunEnd (first, blocks, std::min<uint32_t> (runBlocks, count)) - first + 1;
    }

    return (Byte) count;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkHost::BuildBlockModule
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkHost::BuildBlockModule (std::vector<Byte> & outModule) const
{
    return LinkProgram::BuildBlockModule (outModule, m_programChip, m_faultProgram);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkHost::ListBlockDevices
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkHost::ListBlockDevices (std::vector<CassoLinkBlockDevice> & outDevices)
{
    return ResendStream ([&] () { return ListBlockDevicesOnce (outDevices); });
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkHost::ListBlockDevicesOnce
//
//  Each entry has the device's name after the volume's, its length, then the
//  name: SOS's name, or a SmartPort unit's from its device information
//  block, with the unit's subtype after it. The block module's reply ends
//  with the blocks it reads before it sends them.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkHost::ListBlockDevicesOnce (std::vector<CassoLinkBlockDevice> & outDevices)
{
    HRESULT          hr         = S_OK;
    CassoLinkPacket  reply;
    size_t           count      = 0;
    size_t           entryBytes = m_client.isSos ? s_kSosEntryBytes : s_kUnitEntryBytes;
    bool             valid      = false;
    Byte             runBlocks  = 0;



    outDevices.clear();

    hr = RequestModule (CassoLinkCodec::kListBlocks, {}, reply);
    CHR (hr);

    valid = reply.command == CassoLinkCodec::kBlockDevices && !reply.payload.empty();
    CBREx (valid, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    count = reply.payload[0];
    valid = reply.payload.size() == 1 + count * entryBytes || reply.payload.size() == 2 + count * entryBytes;
    CBREx (valid, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    if (reply.payload.size() == 2 + count * entryBytes)
    {
        runBlocks = reply.payload.back();
    }

    for (size_t each = 0; each < count; each++)
    {
        const Byte            * entry  = reply.payload.data() + 1 + each * entryBytes;
        CassoLinkBlockDevice    device;
        size_t                  length = entry[7] & s_kNameLength;

        device.slot         = entry[0];
        device.unit         = entry[1];
        device.isSmartPort  = entry[2] != 0;
        device.blocks       = (uint32_t) entry[3] | ((uint32_t) entry[4] << 8) | ((uint32_t) entry[5] << 16);
        device.kind         = entry[6];
        device.isWholeDrive = device.kind == CassoLinkBlockDevice::kWholeDriveKind;
        device.runBlocks    = runBlocks;
        device.volume.assign ((const char *) entry + 8, std::min (length, s_kNameBytes - 1));

        length = entry[s_kEntryBytes] & s_kNameLength;
        device.device.assign ((const char *) entry + s_kEntryBytes + 1, std::min (length, s_kNameBytes - 1));
        device.device.erase (device.device.find_last_not_of (' ') + 1);

        if (entryBytes == s_kUnitEntryBytes)
        {
            device.subtype = entry[s_kSosEntryBytes];
        }

        outDevices.push_back (device);
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkHost::MakeBlockRequest
//
//  The slot, the unit, the SmartPort flag, the first block, the count, the
//  verify flag, the progress's percentages, the Full Send drive, and the
//  order's length and blocks.
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkHost::MakeBlockRequest (const CassoLinkBlockDevice & device, uint32_t first, Byte count, bool verify, std::span<const Byte> order, std::vector<Byte> & outRequest) const
{
    outRequest = { device.slot, device.unit, (Byte) (device.isSmartPort ? 1 : 0),
                   (Byte) (first & 0xFF), (Byte) ((first >> 8) & 0xFF), (Byte) ((first >> 16) & 0xFF),
                   count, (Byte) ((verify ? CassoLinkCodec::kBlockVerify : 0) | (m_blockCrc ? 0 : CassoLinkCodec::kBlockNoCrc)), m_progressStart, m_progressEnd, m_barDrive,
                   (Byte) order.size() };

    outRequest.insert (outRequest.end(), order.begin(), order.end());
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkHost::ReadBlocks
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkHost::ReadBlocks (const CassoLinkBlockDevice & device, uint32_t first, Byte count, bool verify, std::vector<Byte> & outData, CassoLinkStatus & outStatus)
{
    return ResendStream ([&] () { return ReadBlocksOnce (device, first, count, verify, outData, outStatus); });
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkHost::ReadBlocksOnce
//
//  Each Block plain or Block runs packet must be the next block, whole, and
//  with its CRC when the host checks them (SetBlockCrc). The module reads a
//  run whole before it sends its first block, so the time to the first
//  block is the read's, for the order's trial (BlockOrderTuner).
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkHost::ReadBlocksOnce (const CassoLinkBlockDevice & device, uint32_t first, Byte count, bool verify, std::vector<Byte> & outData, CassoLinkStatus & outStatus)
{
    HRESULT                 hr      = S_OK;
    CassoLinkPacket         packet;
    std::vector<Byte>       request;
    uint32_t                next    = first;
    BlockOrderTuner::Order  order   = m_orderTuner.GetOrder (device, first, count, BlockOrderTuner::Direction::Read);
    uint64_t                startUs = 0;



    outData.clear();
    outStatus = {};

    hr = AwaitReady();
    CHR (hr);

    MakeBlockRequest (device, first, count, verify, order.blocks, request);

    startUs = m_stream->GetTickUs();

    hr = SendPacket (CassoLinkCodec::kReadBlocks, request);
    CHR (hr);

    for (;;)
    {
        std::vector<Byte>  data;
        uint32_t           block = 0;
        bool               valid = false;

        hr = ReadReply (packet);
        CHR (hr);

        if (packet.command == CassoLinkCodec::kStatus)
        {
            hr = ReadStatus (packet, outStatus);
            CHR (hr);
            break;
        }

        hr = CassoLinkCodec::ParseBlock (packet, m_blockCrc, block, data);
        CHR (hr);

        valid = block == next;
        CBREx (valid, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

        if (block == first)
        {
            m_orderTuner.Record (device, count, BlockOrderTuner::Direction::Read, order.step, m_stream->GetTickUs() - startUs);
        }

        outData.insert (outData.end(), data.begin(), data.end());
        next++;
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkHost::EjectDisk
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkHost::EjectDisk (const CassoLinkBlockDevice & device, CassoLinkStatus & outStatus)
{
    return ResendStream ([&] () { return EjectDiskOnce (device, outStatus); });
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkHost::EjectDiskOnce
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkHost::EjectDiskOnce (const CassoLinkBlockDevice & device, CassoLinkStatus & outStatus)
{
    HRESULT            hr     = S_OK;
    CassoLinkPacket    packet;
    std::vector<Byte>  request;



    outStatus = {};

    hr = AwaitReady();
    CHR (hr);

    MakeBlockRequest (device, 0, 0, false, {}, request);

    hr = SendPacket (CassoLinkCodec::kEjectDisk, request);
    CHR (hr);

    hr = ReadReply (packet);
    CHR (hr);

    CBREx (packet.command == CassoLinkCodec::kStatus, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    hr = ReadStatus (packet, outStatus);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkHost::WaitForDiskOrKey
//
//  Wait for key's prompt, after the count of units and each one's slot and
//  unit.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkHost::WaitForDiskOrKey (const std::vector<CassoLinkBlockDevice> & units, const std::vector<std::string> & lines, Byte & outKey, Byte & outUnit)
{
    std::vector<Byte>  prompt = { (Byte) units.size() };



    for (const CassoLinkBlockDevice & unit : units)
    {
        prompt.push_back (unit.slot);
        prompt.push_back (unit.unit);
    }

    return Resend ([&] () { return WaitForKeyOnce (CassoLinkCodec::kWaitForDisk, prompt, lines, outKey, outUnit); });
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkHost::WriteBlocks
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkHost::WriteBlocks (const CassoLinkBlockDevice & device, uint32_t first, std::span<const Byte> data, bool verify, CassoLinkStatus & outStatus)
{
    return ResendStream ([&] () { return WriteBlocksOnce (device, first, data, verify, outStatus); });
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkHost::WriteBlocksOnce
//
//  The Apple requests each block with an Acknowledge of its index, and
//  requests it again with a NAK when it arrived damaged. The block module
//  collects a run whole before it writes it, so the time from the last block
//  to the Status is the write's, for the order's trial (BlockOrderTuner).
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkHost::WriteBlocksOnce (const CassoLinkBlockDevice & device, uint32_t first, std::span<const Byte> data, bool verify, CassoLinkStatus & outStatus)
{
    HRESULT                 hr     = S_OK;
    CassoLinkPacket         packet;
    std::vector<Byte>       request;
    BlockOrderTuner::Order  order;
    uint64_t                sentUs = 0;
    size_t                  count  = data.size() / CassoLinkCodec::kBlockSize;
    bool                    valid  = data.size() % CassoLinkCodec::kBlockSize == 0 && count > 0 && count <= kMaxBlocksARequest;



    outStatus = {};
    CBRAEx (valid, E_INVALIDARG);

    hr = AwaitReady();
    CHR (hr);

    order = m_orderTuner.GetOrder (device, first, (Byte) count, BlockOrderTuner::Direction::Write);
    MakeBlockRequest (device, first, (Byte) count, verify, order.blocks, request);

    hr = SendPacket (CassoLinkCodec::kWriteBlocks, request);
    CHR (hr);

    for (;;)
    {
        size_t  index = 0;

        hr = ReadReply (packet);
        CHR (hr);

        if (packet.command == CassoLinkCodec::kStatus)
        {
            hr = ReadStatus (packet, outStatus);
            CHR (hr);

            if (outStatus.error == kErrorNone)
            {
                m_orderTuner.Record (device, (Byte) count, BlockOrderTuner::Direction::Write, order.step, m_stream->GetTickUs() - sentUs);
            }

            break;
        }

        valid = packet.command == CassoLinkCodec::kAcknowledge && packet.payload.size() == 3 && packet.payload[1] < count;
        CBREx (valid, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

        StartTurn (false);

        index = packet.payload[1];
        ReportNak (packet, std::format ("block {}", first + (uint32_t) index));

        hr = SendBlock (first + (uint32_t) index, data.subspan (index * CassoLinkCodec::kBlockSize, CassoLinkCodec::kBlockSize));
        CHR (hr);

        sentUs = m_stream->GetTickUs();
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkHost::SendBlock
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkHost::SendBlock (uint32_t block, std::span<const Byte> data)
{
    Word               crc     = CassoLinkCodec::ComputeCrc (data);
    std::vector<Byte>  payload = { (Byte) (block & 0xFF), (Byte) ((block >> 8) & 0xFF), (Byte) ((block >> 16) & 0xFF) };



    payload.insert (payload.end(), data.begin(), data.end());
    payload.push_back ((Byte) (crc & 0xFF));
    payload.push_back ((Byte) (crc >> 8));

    return SendPacket (CassoLinkCodec::kBlockData, payload);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkHost::DescribeBlockError
//
////////////////////////////////////////////////////////////////////////////////

std::string CassoLinkHost::DescribeBlockError (Byte error, uint32_t block)
{
    std::string  text;



    switch (error)
    {
        case kErrorNone:         text = "";                                                                              break;
        case kBlockOffline:      text = std::format ("There's no disk in the drive (block {}).", block);                break;
        case kBlockWriteProtect: text = std::format ("The disk is write-protected (block {}).", block);                 break;
        case kBlockNoDevice:     text = std::format ("The device is offline (block {}).", block);                       break;
        case kBlockIoError:      text = std::format ("I/O error at block {}.", block);                                  break;
        case kErrorVerify:       text = std::format ("Block {} read back differently from what was written.", block);   break;
        case kErrorLink:         text = std::format ("Block {} arrived damaged on every attempt. Check the cable and the port's speed.", block); break;
        case kErrorDrive:        text = "There's no block device in that slot.";                                         break;
        default:                 text = std::format ("Error ${:02X} at block {}.", error, block);                       break;
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkHost::ServeVirtualBlock
//
//  A request whose size doesn't match its operation, or a write whose block
//  fails its CRC, has no reply, so the driver sends it again. A status
//  request has the ROM's identification bytes after the block, which
//  identify the model.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkHost::ServeVirtualBlock (const CassoLinkPacket & packet)
{
    HRESULT                hr        = S_OK;
    std::span<const Byte>  payload   = packet.payload;
    std::vector<Byte>      reply;
    std::vector<Byte>      data (CassoLinkVirtualDrives::kBlockSize, 0);
    int                    drive     = 0;
    Byte                   operation = 0;
    uint32_t               block     = 0;
    uint32_t               blocks    = 0;
    Byte                   error     = CassoLinkVirtualDrives::kNoDevice;
    bool                   sized     = false;
    Word                   crc       = 0;
    std::wstring           model;



    sized = payload.size() >= 4;
    ReportVirtualDrop (sized);
    BAIL_OUT_IF (!sized, S_OK);

    drive     = payload[0];
    operation = payload[1];
    block     = (uint32_t) payload[2] | ((uint32_t) payload[3] << 8);
    sized     = payload.size() == ((operation == CassoLinkCodec::kVirtualWrite) ? 4 + CassoLinkVirtualDrives::kBlockSize + 2 : 4)
             || (operation == CassoLinkCodec::kVirtualStatus && payload.size() == 4 + kVirtualIdSize);
    ReportVirtualDrop (sized);
    BAIL_OUT_IF (!sized, S_OK);

    if (operation == CassoLinkCodec::kVirtualWrite)
    {
        std::span<const Byte>  written = payload.subspan (4, CassoLinkVirtualDrives::kBlockSize);
        bool                   intact  = false;

        crc    = (Word) (payload[4 + CassoLinkVirtualDrives::kBlockSize] | (payload[5 + CassoLinkVirtualDrives::kBlockSize] << 8));
        intact = CassoLinkCodec::ComputeCrc (written) == crc;

        if (!intact)
        {
            ReportActivity (std::format ("Dropped virtual drive {}'s block {}: damaged, the computer sends it again", drive, block));
        }

        BAIL_OUT_IF (!intact, S_OK);

        if (m_virtualDrives != nullptr)
        {
            error = m_virtualDrives->WriteBlock (drive, block, written);
        }

        reply.push_back (error);
    }
    else if (operation == CassoLinkCodec::kVirtualRead)
    {
        if (m_virtualDrives != nullptr)
        {
            error = m_virtualDrives->ReadBlock (drive, block, data);
        }

        crc = CassoLinkCodec::ComputeCrc (data);

        reply.push_back (error);
        reply.insert (reply.end(), data.begin(), data.end());
        reply.push_back ((Byte) (crc & 0xFF));
        reply.push_back ((Byte) (crc >> 8));
    }
    else
    {
        if (payload.size() == 4 + kVirtualIdSize)
        {
            CassoLinkClient  id;

            id.hasRomId = true;
            std::copy_n (payload.begin() + 4, kVirtualIdSize, id.romId.begin());
            model = id.GetModelName();
        }

        if (m_virtualDrives != nullptr)
        {
            error = m_virtualDrives->GetBlocks (drive, blocks);
        }

        reply.push_back (error);
        reply.push_back ((Byte) (blocks & 0xFF));
        reply.push_back ((Byte) (blocks >> 8));
    }

    hr = SendPacket (CassoLinkCodec::kVirtualBlock, reply);
    CHR (hr);

    if (m_virtualServed)
    {
        m_virtualServed (model);
    }

Error:
    return hr;
}

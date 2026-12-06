#include "Pch.h"

#include "CassoLink/Session/CassoLinkBlockDevices.h"
#include "CassoLink/Session/CassoLinkBlockTransfer.h"
#include "CassoLink/Session/LinkImageSource.h"
#include "CassoLink/CassoLinkCodec.h"
#include "CassoLink/CassoLinkSession.h"
#include "CassoLink/FullSend/FullSendManifest.h"
#include "Devices/Disk/BlockBuffer.h"
#include "Machines/Apple2/Common/HfsVolume.h"
#include "Machines/Apple2/Common/ProDosSkeleton.h"
#include "Machines/Apple2/Common/ProDosVolume.h"





static constexpr size_t  s_kBlock            = CassoLinkCodec::kBlockSize;
static constexpr size_t  s_kVolumeHeaderAt   = 2 * s_kBlock + 4;
static constexpr Byte    s_kVolumeHeaderType = 0xF0;





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkBlockDevices::~CassoLinkBlockDevices
//
////////////////////////////////////////////////////////////////////////////////

CassoLinkBlockDevices::~CassoLinkBlockDevices() = default;





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkBlockDevices::Unit::~Unit
//
//  Defined here, where IVolume is complete. Defined inline, it is compiled
//  into every file that constructs CassoLinkBlockDevices, and those files
//  see only the forward declaration.
//
////////////////////////////////////////////////////////////////////////////////

CassoLinkBlockDevices::Unit::~Unit() = default;





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkBlockDevices::List
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkBlockDevices::List (LinkOperation & operation)
{
    HRESULT                            hr = S_OK;
    std::vector<CassoLinkBlockDevice>  devices;



    hr = EnsureModule();
    CHR (hr);

    hr = m_session.m_host->ListBlockDevices (devices);
    CHR (hr);

    //  A Sider's whole drive with no blocks has no Sider table.
    std::erase_if (devices, [] (const CassoLinkBlockDevice & device) { return device.isWholeDrive && device.blocks == 0; });

    operation.devicesFound = devices.size();
    m_units.clear();

    for (const CassoLinkBlockDevice & device : devices)
    {
        std::unique_ptr<Unit>  unit = std::make_unique<Unit>();

        unit->device = device;
        m_units.push_back (std::move (unit));
    }

    {
        std::lock_guard<std::mutex>  lock (m_lock);

        m_devices = std::move (devices);
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkBlockDevices::Execute
//
//  A change is made into a buffer over the volume, and the blocks it touched
//  are written; a catalog of the top opens the volume again, so a disk
//  changed on the Apple is read as it is now.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkBlockDevices::Execute (LinkOperation & operation)
{
    HRESULT     hr   = S_OK;
    Unit      * unit = nullptr;
    VolumeKind  kind = VolumeKind::Unknown;



    hr = FindUnit (operation.drive, unit);
    CHR (hr);

    hr = EnsureModule();
    CHR (hr);

    if (operation.kind == LinkOperationKind::ReadDisk || operation.kind == LinkOperationKind::WriteDisk)
    {
        hr = Transfer (operation, *unit, operation.kind == LinkOperationKind::ReadDisk);
        CHR (hr);
        BAIL_OUT_IF (true, S_OK);
    }

    hr = SendLabel (std::format ("{} {}", operation.kind == LinkOperationKind::Enumerate ? "CATALOG" : "FILES", DescribeDevice (unit->device)));
    CHR (hr);

    if (unit->volume == nullptr || (operation.kind == LinkOperationKind::Enumerate && operation.path.IsEmpty()))
    {
        hr = OpenVolume (*unit, true, kind);
        CHR (hr);
    }

    switch (operation.kind)
    {
        case LinkOperationKind::Enumerate:
            hr                   = unit->volume->EnumerateDirectory (operation.path, operation.listing);
            operation.volumeKind = kind;
            break;

        case LinkOperationKind::ReadFile:
            hr = unit->volume->Read (operation.path, operation.file);
            break;

        case LinkOperationKind::WriteFile:
            hr = RunChange (*unit, [&operation] (const IVolume & volume, BlockBuffer & buffer) { return volume.Write (operation.path, operation.payload, buffer); });
            break;

        case LinkOperationKind::Delete:
            hr = RunChange (*unit, [&operation] (const IVolume & volume, BlockBuffer & buffer)
            {
                DeleteOutcome  outcome;

                return volume.Delete (operation.path, buffer, outcome);
            });
            break;

        case LinkOperationKind::Rename:
            hr = RunChange (*unit, [&operation] (const IVolume & volume, BlockBuffer & buffer) { return volume.Rename (operation.path, operation.newName, buffer); });
            break;

        case LinkOperationKind::MakeDirectory:
            hr = RunChange (*unit, [&operation] (const IVolume & volume, BlockBuffer & buffer) { return volume.CreateDirectory (operation.path, buffer); });
            break;

        case LinkOperationKind::RemoveDirectory:
            hr = RunChange (*unit, [&operation] (const IVolume & volume, BlockBuffer & buffer)
            {
                DeleteOutcome  outcome;

                return volume.RemoveDirectory (operation.path, true, buffer, outcome);
            });
            break;

        default:
            hr = HRESULT_FROM_WIN32 (ERROR_NOT_SUPPORTED);
            break;
    }

    CHR (hr);

Error:
    //  A failure in any step, the volume's opening too, has the device's
    //  words.
    if (FAILED (hr) && unit != nullptr && unit->store != nullptr && !unit->store->GetError().empty())
    {
        operation.message = unit->store->GetError();
    }

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkBlockDevices::GetDevices
//
////////////////////////////////////////////////////////////////////////////////

std::vector<CassoLinkBlockDevice> CassoLinkBlockDevices::GetDevices() const
{
    std::lock_guard<std::mutex>  lock (m_lock);



    return m_devices;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkBlockDevices::Clear
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkBlockDevices::Clear()
{
    std::lock_guard<std::mutex>  lock (m_lock);



    m_devices.clear();
    m_units.clear();
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkBlockDevices::DescribePlace
//
//  Where DOS and BASIC.SYSTEM find the drive, as "S5,D1". A slot's third
//  and later SmartPort units have no drive number, so "S5,U3". A Sider's
//  whole drive is "S7,SIDER".
//
////////////////////////////////////////////////////////////////////////////////

std::string CassoLinkBlockDevices::DescribePlace (const CassoLinkBlockDevice & device)
{
    static constexpr Byte  kDrivesPerSlot = 2;
    std::string            unit           = device.isWholeDrive ? std::string ("SIDER") : std::format ("{}{}", device.unit <= kDrivesPerSlot ? 'D' : 'U', device.unit);



    return std::format ("S{},{}", device.slot, unit);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkBlockDevices::DescribeDevice
//
//  "S5,D1", or an Apple ///'s device by its SOS name, as ".D1".
//
////////////////////////////////////////////////////////////////////////////////

std::string CassoLinkBlockDevices::DescribeDevice (const CassoLinkBlockDevice & device)
{
    std::string  text = device.device.starts_with (".") ? device.device : DescribePlace (device);



    return device.volume.empty() ? text : text + " (/" + device.volume + ")";
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkBlockDevices::EnsureModule
//
//  The block module is loaded again whenever the Apple has another, as a
//  disk operation's buffers overwrite it.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkBlockDevices::EnsureModule()
{
    HRESULT  hr = S_OK;



    if (m_module.empty())
    {
        hr = m_session.m_host->BuildBlockModule (m_module);
        CHR (hr);
    }

    hr = m_session.m_host->EnsureModule (m_module);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkBlockDevices::FindUnit
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkBlockDevices::FindUnit (int drive, Unit *& outUnit)
{
    HRESULT  hr    = S_OK;
    size_t   index = (size_t) (drive - kFirstDrive);
    bool     found = drive >= kFirstDrive && index < m_units.size();



    outUnit = nullptr;
    CBREx (found, HRESULT_FROM_WIN32 (ERROR_INVALID_DRIVE));

    outUnit = m_units[index].get();

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkBlockDevices::OpenVolume
//
//  HFS first, as BlockVolumeOpener has it: a ProDOS volume header's storage
//  type byte is part of an HFS volume's creation date. A fresh open reads
//  the device again; any other opens the volume over the cached blocks, as
//  after a change, which a volume made before it doesn't see. A 140K
//  device's blocks are read in DOS order, as the volume layer reads a 140K
//  volume in that order.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkBlockDevices::OpenVolume (Unit & unit, bool isFresh, VolumeKind & outKind)
{
    HRESULT  hr       = S_OK;
    bool     isHfs    = false;
    bool     isProDos = false;
    size_t   header   = 0;



    outKind = VolumeKind::Unknown;

    unit.volume.reset();

    unit.image.reset();

    if (isFresh || unit.cache == nullptr)
    {
        unit.order.reset();
        unit.cache.reset();

        unit.store = std::make_unique<LinkStore> (*m_session.m_host, unit.device);
        unit.cache = std::make_unique<CachingBlockStore> (*unit.store);
        unit.view  = unit.cache.get();

        if (DosOrderBlockStore::IsDosOrderSize (unit.device.blocks))
        {
            unit.order = std::make_unique<DosOrderBlockStore> (*unit.cache);
            unit.view  = unit.order.get();
        }
    }

    unit.image = std::make_unique<BlockImage> (*unit.view);

    header   = ProDosSkeleton::GetBlockByteOffset (unit.image->size(), (int) (s_kVolumeHeaderAt / s_kBlock), s_kVolumeHeaderAt % s_kBlock);
    isHfs    = HfsVolume::IsFound (*unit.image);
    isProDos = !isHfs && unit.device.blocks > s_kVolumeHeaderAt / s_kBlock && ((*unit.image)[header] & 0xF0) == s_kVolumeHeaderType;

    if (!unit.store->GetError().empty())
    {
        hr = unit.store->GetResult();
        CHR (hr);
    }

    if (isHfs)
    {
        unit.volume = std::make_unique<HfsVolume> (*unit.image);
        outKind     = VolumeKind::Hfs;
    }
    else if (isProDos)
    {
        unit.volume = std::make_unique<ProDosVolume> (*unit.image);
        outKind     = VolumeKind::ProDos;
    }

    CBREx (unit.volume != nullptr, HRESULT_FROM_WIN32 (ERROR_UNRECOGNIZED_VOLUME));

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkBlockDevices::RunChange
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkBlockDevices::RunChange (Unit & unit, const ChangeFn & change)
{
    HRESULT      hr     = S_OK;
    BlockBuffer  buffer (*unit.image);
    VolumeKind   kind   = VolumeKind::Unknown;



    hr = change (*unit.volume, buffer);
    CHR (hr);

    for (const auto & [block, bytes] : buffer.GetTouchedBlocks())
    {
        hr = unit.view->WriteBlocks (block, bytes);
        CHR (hr);
    }

    hr = unit.view->Commit();
    CHR (hr);

    hr = OpenVolume (unit, false, kind);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkBlockDevices::Transfer
//
//  The Apple's label has the last block done, after each run of blocks; the
//  volume is opened again by the next operation, as a write changes it. The
//  job's status has the drive's blocks done and a line for its start and
//  its end, for the job window.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkBlockDevices::Transfer (LinkOperation & operation, Unit & unit, bool isRead)
{
    HRESULT                             hr      = S_OK;
    CassoLinkBlockTransfer::Result      result;
    CassoLinkBlockTransfer::ProgressFn  report;
    CassoLinkBlockTransfer::CancelFn    cancel;
    bool                                verify  = isRead ? operation.verifyReads : operation.verifyWrites;
    FullSendStatus                    * status  = operation.status.get();
    std::string                         file    = std::filesystem::path (operation.imagePath).filename().string();
    FullSendRow                         row;



    report = [this, &operation, &unit, isRead] (uint32_t done, uint32_t total) { ReportTransfer (operation, unit, isRead, done, total); };

    if (status != nullptr)
    {
        status->Begin();
        status->SetActivity (FullSendActivity::Sending, operation.drive);
        status->BeginBlockDisk (operation.drive, (int) unit.device.blocks);
        status->SetTitle (operation.drive, std::filesystem::path (operation.imagePath).stem().string(), std::string());

        if (!isRead)
        {
            status->SetWriting (operation.drive);
        }

        status->AddLine (isRead ? std::format ("Reading {} into {}", DescribePlace (unit.device), file)
                                : std::format ("Writing {} to {}", file, DescribePlace (unit.device)), operation.drive);
    }

    cancel = [this] () { return m_session.m_canceled.load(); };

    unit.volume.reset();

    CBRAEx (isRead || operation.source != nullptr, E_INVALIDARG);

    hr = isRead ? CassoLinkBlockTransfer::ReadDevice  (*m_session.m_host, m_session.m_fileIo, unit.device, operation.imagePath, verify, operation.resume, report, cancel, result)
                : CassoLinkBlockTransfer::WriteDevice (*m_session.m_host, m_session.m_fileIo, unit.device, *operation.source, verify, operation.resume, report, cancel, result);

    operation.message = result.message;

    if (SUCCEEDED (hr) && isRead)
    {
        m_session.m_sink.OnImageWritten (operation.imagePath, std::string());
    }

    //  Ending the disk stops its clock and marks it sent.
    if (status != nullptr && SUCCEEDED (hr))
    {
        row.file   = file;
        row.drive  = operation.drive;
        row.status = FullSendManifest::kStatusSent;

        status->MarkBlocks (operation.drive, (int) unit.device.blocks, 0);
        status->EndDisk    (operation.drive, row, (uint64_t) unit.device.blocks * CassoLinkCodec::kBlockSize);
        status->AddLine (std::format ("{} {} blocks", isRead ? "Read" : "Wrote", unit.device.blocks), operation.drive);
    }
    else if (status != nullptr)
    {
        status->FailDisk (operation.drive);
        status->AddLine (result.message.empty() ? std::string ("The transfer failed") : result.message, operation.drive);
    }

    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkBlockDevices::ReportTransfer
//
//  The Apple's label has the last block done, and the operation its share.
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkBlockDevices::ReportTransfer (LinkOperation & operation, const Unit & unit, bool isRead, uint32_t done, uint32_t total)
{
    HRESULT  hr = SendLabel (std::format ("{} {} BLOCK {} OF {}", isRead ? "READ" : "WRITE", DescribePlace (unit.device), done, total));



    IGNORE_RETURN_VALUE (hr, S_OK);

    if (operation.status != nullptr)
    {
        operation.status->MarkBlocks (operation.drive, (int) done, 0);
    }

    m_session.Report (operation, total > 0 ? (int) ((uint64_t) done * 100 / total) : 100);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkBlockDevices::SendLabel
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkBlockDevices::SendLabel (const std::string & text)
{
    return m_session.m_host->SendLabel (text.substr (0, CassoLinkCodec::kLabelLength));
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkBlockDevices::LinkStore::ReadBlocks
//
//  The blocks in requests of up to kMaxBlocksARequest; a device error fails
//  the read, with its words saved for the operation's message.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkBlockDevices::LinkStore::ReadBlocks (uint32_t first, uint32_t count, std::span<Byte> outBytes)
{
    HRESULT            hr     = S_OK;
    std::vector<Byte>  data;
    CassoLinkStatus    status;
    uint32_t           done   = 0;
    bool               fits   = outBytes.size() >= (size_t) count * s_kBlock;



    CBRAEx (fits, E_INVALIDARG);

    while (done < count)
    {
        Byte  run = m_device.GetRunCount (first + done, count - done);

        hr = m_io.ReadBlocks (m_device, first + done, run, false, data, status);
        CHR (hr);

        if (status.error != CassoLinkHost::kErrorNone || status.done != run)
        {
            m_error  = CassoLinkHost::DescribeBlockError (status.error, first + done + status.done);
            m_result = HRESULT_FROM_WIN32 (status.error == CassoLinkHost::kBlockOffline ? ERROR_NOT_READY : ERROR_READ_FAULT);
            hr       = m_result;
            CHR (hr);
        }

        std::copy (data.begin(), data.end(), outBytes.begin() + (ptrdiff_t) ((size_t) done * s_kBlock));
        done += run;
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkBlockDevices::LinkStore::WriteBlocks
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkBlockDevices::LinkStore::WriteBlocks (uint32_t first, std::span<const Byte> bytes)
{
    HRESULT          hr     = S_OK;
    CassoLinkStatus  status;
    size_t           blocks = bytes.size() / s_kBlock;
    size_t           done   = 0;



    while (done < blocks)
    {
        size_t  run = std::min (CassoLinkHost::kMaxBlocksARequest, blocks - done);

        hr = m_io.WriteBlocks (m_device, first + (uint32_t) done, bytes.subspan (done * s_kBlock, run * s_kBlock), true, status);
        CHR (hr);

        if (status.error != CassoLinkHost::kErrorNone || status.done != run)
        {
            m_error = CassoLinkHost::DescribeBlockError (status.error, first + (uint32_t) done + status.done);
            hr      = HRESULT_FROM_WIN32 (ERROR_WRITE_FAULT);
            CHR (hr);
        }

        done += run;
    }

Error:
    return hr;
}

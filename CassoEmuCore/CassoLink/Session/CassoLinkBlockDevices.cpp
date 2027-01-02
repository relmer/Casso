#include "Pch.h"

#include "CassoLink/Session/CassoLinkBlockDevices.h"
#include "CassoLink/Session/CassoLinkBlockTransfer.h"
#include "CassoLink/Session/CassoLinkPartitionIo.h"
#include "CassoLink/Session/LinkImageSource.h"
#include "CassoLink/CassoLinkCodec.h"
#include "CassoLink/CassoLinkSession.h"
#include "CassoLink/FullSend/FullSendManifest.h"
#include "Devices/Disk/BlockBuffer.h"
#include "Devices/Disk/Partitions/PartitionAccess.h"
#include "Machines/Apple2/Common/HfsVolume.h"
#include "Machines/Apple2/Common/ProDosSkeleton.h"
#include "Machines/Apple2/Common/ProDosVolume.h"
#include "Machines/Apple2/Common/VolumeImage.h"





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
    HRESULT                             hr = S_OK;
    std::vector<CassoLinkBlockDevice>   listed;
    std::vector<CassoLinkBlockDevice>   devices;
    std::vector<std::unique_ptr<Unit>>  units;
    std::set<Byte>                      siderSlots;



    hr = EnsureModule();
    CHR (hr);

    hr = m_session.m_host->ListBlockDevices (listed);
    CHR (hr);

    for (const CassoLinkBlockDevice & device : listed)
    {
        if (device.isWholeDrive)
        {
            hr = AddSider (device, listed, units);
            CHR (hr);
            continue;
        }

        units.push_back (std::make_unique<Unit>());
        units.back()->device = device;
    }

    //  The ProDOS drives of a Sider's slot are two of its partitions, which
    //  are listed after the whole drive.
    for (const std::unique_ptr<Unit> & unit : units)
    {
        if (unit->device.isWholeDrive)
        {
            siderSlots.insert (unit->device.slot);
        }
    }

    std::erase_if (units, [&siderSlots] (const std::unique_ptr<Unit> & unit) { return !unit->device.isWholeDrive && siderSlots.contains (unit->device.slot); });

    for (const std::unique_ptr<Unit> & unit : units)
    {
        devices.push_back (unit->device);
    }

    operation.devicesFound = devices.size();
    m_units                = std::move (units);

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
            hr = RunChange (*unit,
                            [&operation] (const IVolume & volume, BlockBuffer & buffer)        { return volume.Write (operation.path, operation.payload, buffer); },
                            [&operation] (const IVolume & volume, std::vector<Byte> & outNext) { return volume.Write (operation.path, operation.payload, outNext); });
            break;

        case LinkOperationKind::Delete:
            hr = RunChange (*unit,
                            [&operation] (const IVolume & volume, BlockBuffer & buffer)
                            {
                                DeleteOutcome  outcome;

                                return volume.Delete (operation.path, buffer, outcome);
                            },
                            [&operation] (const IVolume & volume, std::vector<Byte> & outNext) { return volume.Delete (operation.path, outNext); });
            break;

        case LinkOperationKind::Rename:
            hr = RunChange (*unit,
                            [&operation] (const IVolume & volume, BlockBuffer & buffer)        { return volume.Rename (operation.path, operation.newName, buffer); },
                            [&operation] (const IVolume & volume, std::vector<Byte> & outNext) { return volume.Rename (operation.path, operation.newName, outNext); });
            break;

        case LinkOperationKind::MakeDirectory:
            hr = RunChange (*unit,
                            [&operation] (const IVolume & volume, BlockBuffer & buffer)        { return volume.CreateDirectory (operation.path, buffer); },
                            [&operation] (const IVolume & volume, std::vector<Byte> & outNext) { return volume.CreateDirectory (operation.path, outNext); });
            break;

        case LinkOperationKind::RemoveDirectory:
            hr = RunChange (*unit,
                            [&operation] (const IVolume & volume, BlockBuffer & buffer)
                            {
                                DeleteOutcome  outcome;

                                return volume.RemoveDirectory (operation.path, true, buffer, outcome);
                            },
                            [&operation] (const IVolume & volume, std::vector<Byte> & outNext)
                            {
                                DeleteOutcome  outcome;

                                return volume.RemoveDirectory (operation.path, true, outNext, outcome);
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
//  whole drive is "S7,SIDER", and its third partition "S7,P3".
//
////////////////////////////////////////////////////////////////////////////////

std::string CassoLinkBlockDevices::DescribePlace (const CassoLinkBlockDevice & device)
{
    static constexpr Byte  kDrivesPerSlot = 2;
    std::string            unit           = device.partition != 0 ? std::format ("P{}", device.partition)
                                          : device.isWholeDrive   ? std::string ("SIDER")
                                                                  : std::format ("{}{}", device.unit <= kDrivesPerSlot ? 'D' : 'U', device.unit);



    return std::format ("S{},{}", device.slot, unit);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkBlockDevices::DescribeDevice
//
//  "S5,D1", or an Apple ///'s device by its SOS name, as ".D1". A Sider's
//  partition has its volume's label, as "S7,P1 (DOS 3.3 volume 254)".
//
////////////////////////////////////////////////////////////////////////////////

std::string CassoLinkBlockDevices::DescribeDevice (const CassoLinkBlockDevice & device)
{
    std::string  text = device.device.starts_with (".") ? device.device : DescribePlace (device);



    if (device.volume.empty())
    {
        return text;
    }

    return device.partition != 0 ? text + " (" + device.volume + ")" : text + " (/" + device.volume + ")";
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkBlockDevices::DescribeUnreadSectors
//
//  The drive's sectors in the blocks a Sider pull couldn't read, two a
//  block from the partition's first, with each run of sectors written as
//  its first and last. Past kMostRuns runs, the rest are counted.
//
////////////////////////////////////////////////////////////////////////////////

std::string CassoLinkBlockDevices::DescribeUnreadSectors (const CassoLinkBlockDevice & device, const std::string & file, const std::vector<uint32_t> & blocks)
{
    static constexpr size_t    kMostRuns        = 20;
    static constexpr uint32_t  kSectorsPerBlock = 2;



    std::vector<uint32_t>  sectors;
    std::string            list;
    size_t                 runs    = 0;
    size_t                 left    = 0;
    size_t                 at      = 0;



    for (uint32_t block : blocks)
    {
        sectors.push_back ((device.firstBlock + block) * kSectorsPerBlock);
        sectors.push_back ((device.firstBlock + block) * kSectorsPerBlock + 1);
    }

    std::sort (sectors.begin(), sectors.end());
    sectors.erase (std::unique (sectors.begin(), sectors.end()), sectors.end());

    while (at < sectors.size())
    {
        size_t  last = at;

        while (last + 1 < sectors.size() && sectors[last + 1] == sectors[last] + 1)
        {
            last++;
        }

        if (runs < kMostRuns)
        {
            list += (list.empty() ? "" : ", ") + (last == at ? std::to_string (sectors[at]) : std::format ("{}-{}", sectors[at], sectors[last]));
        }
        else
        {
            left += last - at + 1;
        }

        runs++;
        at = last + 1;
    }

    if (left > 0)
    {
        list += std::format (", and {} more", left);
    }

    return std::format ("{} was created, but these sectors couldn't be read and are zeros in the image: {}.", file, list);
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
//  CassoLinkBlockDevices::AddSider
//
//  A whole drive whose partition table is a Sider's, with a unit after it
//  for each partition, labeled as the partition of an image file is. A
//  whole drive with no blocks has no Sider table: with no ProDOS drive in
//  its slot it is a blank drive, listed with no partitions at the size
//  FindBlankSize finds, and with one it adds nothing. A whole drive with
//  blocks and no Sider table adds nothing.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkBlockDevices::AddSider (const CassoLinkBlockDevice & drive, const std::vector<CassoLinkBlockDevice> & listed, std::vector<std::unique_ptr<Unit>> & ioUnits)
{
    HRESULT                      hr       = S_OK;
    LinkStore                    store    (*m_session.m_host, drive);
    CachingBlockStore            cache    (store);
    PartitionLayoutKind          kind     = PartitionLayoutKind::None;
    std::vector<PartitionEntry>  entries;
    uint32_t                     blank    = 0;
    bool                         hasDrive = std::any_of (listed.begin(), listed.end(), [&drive] (const CassoLinkBlockDevice & d) { return !d.isWholeDrive && d.slot == drive.slot; });



    if (drive.blocks == 0)
    {
        BAIL_OUT_IF (hasDrive, S_OK);

        hr = FindBlankSize (drive, blank);
        CHR (hr);
        BAIL_OUT_IF (blank == 0, S_OK);

        ioUnits.push_back (std::make_unique<Unit>());
        ioUnits.back()->device        = drive;
        ioUnits.back()->device.blocks = blank;
        ioUnits.back()->device.device = "Sider";
        ioUnits.back()->isBlank       = true;
        BAIL_OUT_IF (true, S_OK);
    }

    hr = PartitionAccess::ListStore (cache, kind, entries, PartitionAccess::LabelReads::Minimal);
    CHR (hr);
    BAIL_OUT_IF (kind != PartitionLayoutKind::Sider, S_OK);

    ioUnits.push_back (std::make_unique<Unit>());
    ioUnits.back()->device        = drive;
    ioUnits.back()->device.device = "Sider";

    for (const PartitionEntry & entry : entries)
    {
        std::unique_ptr<Unit>  unit = std::make_unique<Unit>();

        unit->device            = drive;
        unit->device.partition  = (Byte) entry.partition.index;
        unit->device.firstBlock = entry.partition.firstBlock;
        unit->device.blocks     = entry.partition.blockCount;
        unit->device.dosSectors = entry.partition.dosSectors;
        unit->device.volume     = PartitionAccess::GetVolumeLabel (entry);
        unit->device.device     = PartitionAccess::GetLabel (entry, true);
        unit->partition         = entry.partition;
        unit->partitionIo       = std::make_unique<CassoLinkPartitionIo> (*m_session.m_host, drive, entry.partition.firstBlock);

        ioUnits.push_back (std::move (unit));
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkBlockDevices::FindBlankSize
//
//  A blank drive's blocks, from reads of one block: the size is one past
//  the last block the controller reads, found by halving the range between
//  a block it reads and one it fails. The module's sector address is 21
//  bits, so kMostBlocks is past any drive. 0 when block 0 can't be read.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkBlockDevices::FindBlankSize (const CassoLinkBlockDevice & drive, uint32_t & outBlocks)
{
    static constexpr uint32_t  kMostBlocks = 1u << 20;



    HRESULT   hr       = S_OK;
    uint32_t  readable = 0;
    uint32_t  failed   = kMostBlocks;
    uint32_t  middle   = 0;
    bool      isRead   = false;



    outBlocks = 0;

    hr = TryReadBlock (drive, 0, isRead);
    CHR (hr);
    BAIL_OUT_IF (!isRead, S_OK);

    while (failed - readable > 1)
    {
        middle = readable + (failed - readable) / 2;

        hr = TryReadBlock (drive, middle, isRead);
        CHR (hr);

        readable = isRead ? middle : readable;
        failed   = isRead ? failed : middle;
    }

    outBlocks = readable + 1;

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkBlockDevices::TryReadBlock
//
//  Whether the drive's controller reads the block. A failure of the link
//  is the HRESULT.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkBlockDevices::TryReadBlock (const CassoLinkBlockDevice & drive, uint32_t block, bool & outIsRead)
{
    HRESULT            hr     = S_OK;
    std::vector<Byte>  data;
    CassoLinkStatus    status;



    outIsRead = false;

    hr = m_session.m_host->ReadBlocks (drive, block, 1, false, data, status);
    CHR (hr);

    outIsRead = status.error == CassoLinkHost::kErrorNone && status.done == 1;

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
//  volume in that order, unless they are a DOS partition's sectors, which
//  are in that order on the blocks. A partition's volume is the one its
//  table has.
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
    unit.sectors.clear();

    unit.image.reset();

    if (isFresh || unit.cache == nullptr)
    {
        unit.order.reset();
        unit.cache.reset();

        unit.store = std::make_unique<LinkStore> (GetIo (unit), unit.device);
        unit.cache = std::make_unique<CachingBlockStore> (*unit.store);
        unit.view  = unit.cache.get();

        if (DosOrderBlockStore::IsDosOrderSize (unit.device.blocks) && !unit.device.dosSectors)
        {
            unit.order = std::make_unique<DosOrderBlockStore> (*unit.cache);
            unit.view  = unit.order.get();
        }
    }

    unit.image = std::make_unique<BlockImage> (*unit.view);

    if (unit.partition.index != 0)
    {
        hr = OpenPartition (unit, outKind);
        CHR (hr);
        BAIL_OUT_IF (true, S_OK);
    }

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
//  CassoLinkBlockDevices::OpenPartition
//
//  A ProDOS or HFS volume is read through its blocks as an operation
//  touches them. A DOS 3.3, CP/M or Pascal volume is read whole, as those
//  volumes read a buffer of the volume's bytes; a change writes only the
//  blocks it touched.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkBlockDevices::OpenPartition (Unit & unit, VolumeKind & outKind)
{
    HRESULT     hr   = S_OK;
    VolumeKind  kind = unit.partition.volumeKind;



    if (unit.partition.isHfs)
    {
        unit.volume = std::make_unique<HfsVolume> (*unit.image);
        outKind     = VolumeKind::Hfs;
    }
    else if (kind == VolumeKind::ProDos)
    {
        unit.volume = std::make_unique<ProDosVolume> (*unit.image);
        outKind     = kind;
    }
    else if (kind != VolumeKind::Unknown)
    {
        unit.sectors = unit.image->ToVector();
        unit.volume  = VolumeImage::CreatePartitionVolume (kind, unit.sectors, unit.partition.cpm);
        outKind      = kind;
    }

    if (!unit.store->GetError().empty())
    {
        hr = unit.store->GetResult();
        CHR (hr);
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

HRESULT CassoLinkBlockDevices::RunChange (Unit & unit, const ChangeFn & change, const SectorChangeFn & sectorChange)
{
    HRESULT            hr     = S_OK;
    BlockBuffer        buffer (*unit.image);
    VolumeKind         kind   = VolumeKind::Unknown;
    std::vector<Byte>  next;
    bool               sized  = false;



    if (unit.sectors.empty())
    {
        hr = change (*unit.volume, buffer);
        CHR (hr);

        for (const auto & [block, bytes] : buffer.GetTouchedBlocks())
        {
            hr = unit.view->WriteBlocks (block, bytes);
            CHR (hr);
        }
    }
    else
    {
        hr = sectorChange (*unit.volume, next);
        CHR (hr);

        sized = next.size() == unit.sectors.size();
        CBRAEx (sized, E_UNEXPECTED);

        hr = WriteChangedBlocks (unit, next);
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
//  CassoLinkBlockDevices::WriteChangedBlocks
//
//  Each run of blocks whose bytes differ from the volume's is written, and
//  no other block.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkBlockDevices::WriteChangedBlocks (Unit & unit, const std::vector<Byte> & next)
{
    HRESULT   hr     = S_OK;
    uint32_t  blocks = (uint32_t) (next.size() / s_kBlock);
    uint32_t  block  = 0;
    uint32_t  first  = 0;



    while (block < blocks)
    {
        if (IsSameBlock (unit.sectors, next, block))
        {
            block++;
            continue;
        }

        first = block;

        while (block < blocks && !IsSameBlock (unit.sectors, next, block))
        {
            block++;
        }

        hr = unit.view->WriteBlocks (first, std::span<const Byte> (next).subspan ((size_t) first * s_kBlock, (size_t) (block - first) * s_kBlock));
        CHR (hr);
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkBlockDevices::IsSameBlock
//
////////////////////////////////////////////////////////////////////////////////

bool CassoLinkBlockDevices::IsSameBlock (const std::vector<Byte> & a, const std::vector<Byte> & b, uint32_t block)
{
    size_t  at = (size_t) block * s_kBlock;



    return std::equal (a.begin() + (ptrdiff_t) at, a.begin() + (ptrdiff_t) (at + s_kBlock), b.begin() + (ptrdiff_t) at);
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
    CassoLinkBlockTransfer::ContinueFn  goOn;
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

    //  A Sider's pull goes on past a sector the controller fails, with the
    //  unread sectors listed when it ends.
    if (unit.device.isWholeDrive)
    {
        goOn = [] (const CassoLinkBlockTransfer::Result &) { return true; };
    }

    unit.volume.reset();

    CBRAEx (isRead || operation.source != nullptr, E_INVALIDARG);

    hr = isRead ? S_OK : CheckSource (operation, unit);

    if (SUCCEEDED (hr))
    {
        hr = isRead ? CassoLinkBlockTransfer::ReadDevice  (GetIo (unit), m_session.m_fileIo, unit.device, operation.imagePath, verify, operation.resume, report, cancel, goOn, result)
                    : CassoLinkBlockTransfer::WriteDevice (GetIo (unit), m_session.m_fileIo, unit.device, *operation.source, verify, operation.resume, report, cancel, result);

        operation.message = result.message;

        if (!result.skippedBlocks.empty())
        {
            operation.message = DescribeUnreadSectors (unit.device, file, result.skippedBlocks);
        }
    }

    result.message = operation.message;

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

        if (!result.skippedBlocks.empty())
        {
            status->AddLine (operation.message, operation.drive);
        }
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
//  CassoLinkBlockDevices::CheckSource
//
//  An image for a Sider's partition is put in the partition's order, and
//  declined when its size differs from the partition's. An image already in
//  that order is written from its file, so a write cut short can continue. An
//  image for the whole drive is checked by CheckDrive.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkBlockDevices::CheckSource (LinkOperation & operation, Unit & unit)
{
    HRESULT            hr    = S_OK;
    std::vector<Byte>  image;
    std::vector<Byte>  converted;
    std::string        error;
    std::string        name;



    BAIL_OUT_IF (!unit.device.isWholeDrive, S_OK);

    name = operation.source->GetName();

    hr = operation.source->ReadImage (image);
    CHRF (hr, operation.message = std::format ("{} couldn't be read.", name));

    if (unit.partition.index == 0)
    {
        hr = CheckDrive (operation, unit, image);
        CHR (hr);
        BAIL_OUT_IF (true, S_OK);
    }

    hr = PartitionAccess::ConvertImage (unit.partition, image, name, converted, error);
    CHRF (hr, operation.message = error);

    if (converted != image)
    {
        operation.source = std::make_shared<MemoryImageSource> (name, std::move (converted));
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkBlockDevices::CheckDrive
//
//  A whole-drive image is written only to a drive of its size whose
//  parameters in sector 1, the cylinders and the heads, are the image's. A
//  blank drive has no parameters, so its size alone is checked.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkBlockDevices::CheckDrive (LinkOperation & operation, Unit & unit, const std::vector<Byte> & image)
{
    static constexpr size_t  kCylindersAt = s_kBlock / 2 + 0x19;
    static constexpr size_t  kHeadsAt     = kCylindersAt + 2;



    HRESULT            hr         = S_OK;
    LinkStore          store      (GetIo (unit), unit.device);
    std::vector<Byte>  table      (s_kBlock, 0);
    uint64_t           driveBytes = (uint64_t) unit.device.blocks * s_kBlock;
    std::string        name       = operation.source->GetName();
    bool               sameSize   = image.size() == driveBytes;
    bool               sameDrive  = false;



    CBRFEx (sameSize,
            HRESULT_FROM_WIN32 (ERROR_BAD_LENGTH),
            operation.message = std::format ("{} is {} and the drive is {}. The disk image size must match the drive size.",
                                             name, PartitionAccess::FormatSize (image.size()), PartitionAccess::FormatSize (driveBytes)));

    //  A blank drive has no parameters to compare.
    BAIL_OUT_IF (unit.isBlank, S_OK);

    hr = store.ReadBlocks (0, 1, table);
    CHRF (hr, operation.message = store.GetError());

    sameDrive = std::equal (table.begin() + kCylindersAt, table.begin() + kHeadsAt + 1, image.begin() + kCylindersAt);

    CBRFEx (sameDrive,
            HRESULT_FROM_WIN32 (ERROR_INVALID_DATA),
            operation.message = std::format ("{} is an image of a drive with {} cylinders and {} heads, and this drive has {} cylinders and {} heads. "
                                             "The drive parameters must match.",
                                             name, (image[kCylindersAt] << 8) | image[kCylindersAt + 1], (int) image[kHeadsAt],
                                             (table[kCylindersAt] << 8) | table[kCylindersAt + 1], (int) table[kHeadsAt]));

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkBlockDevices::GetIo
//
//  A partition's blocks are read on its whole drive.
//
////////////////////////////////////////////////////////////////////////////////

ICassoLinkBlockIo & CassoLinkBlockDevices::GetIo (Unit & unit)
{
    if (unit.partitionIo != nullptr)
    {
        return *unit.partitionIo;
    }

    return *m_session.m_host;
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
        size_t  run = std::max<size_t> (1, m_device.GetRunCount (first + (uint32_t) done, (uint32_t) (blocks - done)));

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

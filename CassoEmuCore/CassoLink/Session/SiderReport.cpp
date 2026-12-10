#include "Pch.h"

#include "CassoLink/Session/SiderReport.h"
#include "CassoLink/Session/ISiderReportOutput.h"
#include "CassoLink/Session/SiderReportStore.h"
#include "Devices/Disk/Partitions/PartitionLayout.h"
#include "Update/ZipArchive.h"





//  Every string the report writes, in one place for review.
static constexpr const char *  s_kpszLineEnd           = "\r\n";
static constexpr const char *  s_kpszIndent            = "  ";

static constexpr const char *  s_kpszHeadReport        = "Report";
static constexpr const char *  s_kpszHeadSlots         = "Slots";
static constexpr const char *  s_kpszHeadCard          = "Card";
static constexpr const char *  s_kpszHeadStatus        = "Status register";
static constexpr const char *  s_kpszHeadDrive         = "Drive";
static constexpr const char *  s_kpszHeadPartitions    = "Partitions";
static constexpr const char *  s_kpszHeadAlternates    = "Alternate tracks";
static constexpr const char *  s_kpszHeadTiming        = "Timing";
static constexpr const char *  s_kpszHeadWholeDrive    = "Whole drive";

static constexpr const char *  s_kpszStepSlots         = "Reading the slots";
static constexpr const char *  s_kpszStepCard          = "Reading the card's ROM and status";
static constexpr const char *  s_kpszStepDrive         = "Reading the drive's table";
static constexpr const char *  s_kpszStepPartitions    = "Checking the partitions";
static constexpr const char *  s_kpszStepAlternates    = "Reading the alternate tracks";
static constexpr const char *  s_kpszStepTiming        = "Timing a run of blocks";
static constexpr const char *  s_kpszStepDone          = "Done";

static constexpr const char *  s_kpszExplorerVersion   = "Casso Explorer: {}";
static constexpr const char *  s_kpszDate              = "Date: {}";
static constexpr const char *  s_kpszLink              = "Link: {} at {}";
static constexpr const char *  s_kpszProgramVersion    = "Link program: version {}";
static constexpr const char *  s_kpszModuleVersion     = "Block module: version {}";

static constexpr const char *  s_kpszSlotLine          = "Slot {}: {}, {}";
static constexpr const char *  s_kpszSlotNoSignature   = "no ProDOS signature";
static constexpr const char *  s_kpszSlotDisk2         = "Disk II";
static constexpr const char *  s_kpszSlotSmartPort     = "SmartPort";
static constexpr const char *  s_kpszSlotBlockDevice   = "ProDOS block device";
static constexpr const char *  s_kpszSlotSider         = "{}, Multi-OS Sider ROM";
static constexpr const char *  s_kpszNoSider           = "No Sider was found, so the report ends here.";

static constexpr const char *  s_kpszCardSlot          = "Slot: {}";
static constexpr const char *  s_kpszRomSize           = "ROM size: {} bytes";
static constexpr const char *  s_kpszRomCrc            = "ROM CRC-32: {:08x}";
static constexpr const char *  s_kpszRomSha1           = "ROM SHA-1: {}";
static constexpr const char *  s_kpszRomKnown          = "This is the known Multi-OS ROM.";
static constexpr const char *  s_kpszRomUnknown        = "This is an unknown ROM.";
static constexpr const char *  s_kpszRomFailed         = "The ROM couldn't be read: {}";

static constexpr const char *  s_kpszStatusFailed      = "The status register couldn't be read: {}";
static constexpr const char *  s_kpszStatusByte        = "{}: ${:02X}";
static constexpr const char *  s_kpszStatusWord        = "{}: ${:04X}";
static constexpr const char *  s_kpszStatusResult      = "Result: ${:02X}, {}";
static constexpr const char *  s_kpszResultDone        = "the command completed";
static constexpr const char *  s_kpszResultNoSelect    = "no REQ after selection";
static constexpr const char *  s_kpszResultNoCommand   = "no REQ after the command";
static constexpr const char *  s_kpszResultNoStatus    = "a REQ with no status phase";
static constexpr const char *  s_kpszResultNoMessage   = "no REQ for the message byte";
static constexpr const char *  s_kpszResultUnknown     = "an unknown result";
static constexpr const char *  s_kpszStatusIdle        = "Bus idle";
static constexpr const char *  s_kpszStatusSelected    = "After select";
static constexpr const char *  s_kpszStatusSelectPolls = "Polls until REQ after select";
static constexpr const char *  s_kpszStatusSelectReq   = "At REQ after select";
static constexpr const char *  s_kpszStatusCommand     = "Before command byte {}";
static constexpr const char *  s_kpszStatusAfterLast   = "After the last command byte";
static constexpr const char *  s_kpszStatusPhase       = "At the next REQ";
static constexpr const char *  s_kpszStatusPhasePolls  = "Polls until that REQ";
static constexpr const char *  s_kpszStatusCompletion  = "Completion byte";
static constexpr const char *  s_kpszStatusAfterDone   = "At REQ after the completion byte";
static constexpr const char *  s_kpszStatusMessage     = "Message byte";
static constexpr const char *  s_kpszStatusAfterMsg    = "After the message byte";

static constexpr const char *  s_kpszUnitFailed        = "The block devices couldn't be listed: {}";
static constexpr const char *  s_kpszUnitMissing       = "The whole-drive unit wasn't listed. Sectors 0 and 1 are read from slot {} anyway.";
static constexpr const char *  s_kpszUnitLine          = "Whole-drive unit: slot {}, {} blocks";
static constexpr const char *  s_kpszDriveFailed       = "Sectors 0 and 1 couldn't be read: {}";
static constexpr const char *  s_kpszCylinders         = "Cylinders: {}";
static constexpr const char *  s_kpszHeads             = "Heads: {}";
static constexpr const char *  s_kpszAlternateCount    = "Alternate tracks: {}";
static constexpr const char *  s_kpszDriveSize         = "Size: {} sectors, {} bytes";
static constexpr const char *  s_kpszSector0Unknown    = "Sector 0 was not recognized: it doesn't have FIRST CLASS PERIPHERIALS at $D0.";
static constexpr const char *  s_kpszSector1Unknown    = "Sector 1 was not recognized as a Sider partition table.";
static constexpr const char *  s_kpszDetectFailed      = "The partition table couldn't be read: {}";
static constexpr const char *  s_kpszHexHeading        = "Sector {}:";
static constexpr const char *  s_kpszHexLine           = "{:04X}: {}";

static constexpr const char *  s_kpszNoTable           = "There is no partition table.";
static constexpr const char *  s_kpszPartitionLine     = "{} {}, sector {}, {} blocks: {}";
static constexpr const char *  s_kpszFound             = "found";
static constexpr const char *  s_kpszNotChecked        = "not checked";
static constexpr const char *  s_kpszDosVtoc           = "the VTOC has ${:02X} in byte 1 and ${:02X} in byte 3";
static constexpr const char *  s_kpszDosVtocFailed     = "the VTOC couldn't be read: {}";
static constexpr const char *  s_kpszDosCatalogFailed  = "the first catalog sector couldn't be read: {}";
static constexpr const char *  s_kpszCpmEntry          = "directory entry {} starts with ${:02X}";
static constexpr const char *  s_kpszCpmFailed         = "the first directory sector couldn't be read: {}";
static constexpr const char *  s_kpszProDosType        = "block 2 has storage type ${:X}";
static constexpr const char *  s_kpszProDosFailed      = "block 2 couldn't be read: {}";
static constexpr const char *  s_kpszPascalName        = "block 2 has a volume name length of {}";
static constexpr const char *  s_kpszPascalFailed      = "block 2 couldn't be read: {}";

static constexpr const char *  s_kpszNoAlternates      = "There is no partition table, so no alternate tracks were read.";
static constexpr const char *  s_kpszTrackRead         = "Track {}: read";
static constexpr const char *  s_kpszTrackFailed       = "Track {}: {}";

static constexpr const char *  s_kpszTimingBlocks      = "Blocks: {}, from block {}";
static constexpr const char *  s_kpszTimingSeconds     = "Seconds: {:.3f}";
static constexpr const char *  s_kpszTimingRate        = "Bytes a second: {}";
static constexpr const char *  s_kpszTimingFailed      = "The run couldn't be read: {}";

static constexpr const char *  s_kpszPulled            = "The whole drive was pulled.";
static constexpr const char *  s_kpszNotPulled         = "The whole drive was not pulled.";
static constexpr const char *  s_kpszPullSeconds       = "Seconds: {:.1f}";
static constexpr const char *  s_kpszUnreadNone        = "Unread sectors: none";
static constexpr const char *  s_kpszUnread            = "Unread sectors: {}";

static constexpr const char *  s_kpszDeviceError       = "error ${:02X} at sector {}, sense {}";
static constexpr const char *  s_kpszSenseFailed       = "error ${:02X} at sector {}, and request sense failed (0x{:08X})";
static constexpr const char *  s_kpszLinkError         = "the request failed (0x{:08X})";





////////////////////////////////////////////////////////////////////////////////
//
//  SiderReport::SiderReport
//
////////////////////////////////////////////////////////////////////////////////

SiderReport::SiderReport (
    ISiderReportLink         & link,
    ISiderReportOutput       & output,
    const SiderReportInfo    & info,
    ClockFn                    clock,
    ProgressFn                 progress,
    CancelFn                   isCanceled) :
    m_link       (link),
    m_output     (output),
    m_info       (info),
    m_clock      (std::move (clock)),
    m_progress   (std::move (progress)),
    m_isCanceled (std::move (isCanceled))
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  SiderReport::~SiderReport
//
////////////////////////////////////////////////////////////////////////////////

SiderReport::~SiderReport() = default;





////////////////////////////////////////////////////////////////////////////////
//
//  SiderReport::Run
//
//  Each step writes its section, its failures included, so only a cancel or
//  the files' write fails the report.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT SiderReport::Run()
{
    HRESULT  hr       = S_OK;
    HRESULT  written  = S_OK;
    bool     found    = false;
    bool     canceled = false;



    m_text.clear();
    m_binary.clear();
    m_sectorsSaved.clear();
    m_partitions.clear();
    m_failure.reset();
    m_table    = {};
    m_slot     = 0;
    m_hasSider = false;
    m_hasUnit  = false;

    WriteReportSection();

    ReportProgress (s_kpszStepSlots, 0.0);
    hr = ProbeSlots (found);
    IGNORE_RETURN_VALUE (hr, S_OK);

    m_hasSider = found;
    BAIL_OUT_IF (!found, S_OK);

    canceled = IsCanceled();
    CBREx (!canceled, HRESULT_FROM_WIN32 (ERROR_CANCELLED));

    ReportProgress (s_kpszStepCard, 1.0 / 6);
    ReadRom();
    ReadStatus();

    canceled = IsCanceled();
    CBREx (!canceled, HRESULT_FROM_WIN32 (ERROR_CANCELLED));

    ReportProgress (s_kpszStepDrive, 2.0 / 6);
    AddHeading (s_kpszHeadDrive);
    hr = FindUnit();
    IGNORE_RETURN_VALUE (hr, S_OK);
    ReadDrive();

    canceled = IsCanceled();
    CBREx (!canceled, HRESULT_FROM_WIN32 (ERROR_CANCELLED));

    ReportProgress (s_kpszStepPartitions, 3.0 / 6);
    CheckPartitions();

    canceled = IsCanceled();
    CBREx (!canceled, HRESULT_FROM_WIN32 (ERROR_CANCELLED));

    ReportProgress (s_kpszStepAlternates, 4.0 / 6);
    ReadAlternateTracks();

    canceled = IsCanceled();
    CBREx (!canceled, HRESULT_FROM_WIN32 (ERROR_CANCELLED));

    ReportProgress (s_kpszStepTiming, 5.0 / 6);
    TimeRun();

    ReportProgress (s_kpszStepDone, 1.0);

Error:
    written = WriteFiles();

    if (SUCCEEDED (hr))
    {
        hr = written;
    }

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SiderReport::IsCanceled
//
////////////////////////////////////////////////////////////////////////////////

bool SiderReport::IsCanceled()
{
    return m_isCanceled && m_isCanceled();
}





////////////////////////////////////////////////////////////////////////////////
//
//  SiderReport::ReportProgress
//
////////////////////////////////////////////////////////////////////////////////

void SiderReport::ReportProgress (const std::string & step, double fraction)
{
    if (m_progress)
    {
        m_progress (step, fraction);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SiderReport::AddHeading
//
//  A blank line before every heading but the first.
//
////////////////////////////////////////////////////////////////////////////////

void SiderReport::AddHeading (const std::string & heading)
{
    if (!m_text.empty())
    {
        m_text += s_kpszLineEnd;
    }

    m_text += heading + s_kpszLineEnd;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SiderReport::AddLine
//
////////////////////////////////////////////////////////////////////////////////

void SiderReport::AddLine (const std::string & line)
{
    m_text += s_kpszIndent + line + s_kpszLineEnd;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SiderReport::WriteReportSection
//
////////////////////////////////////////////////////////////////////////////////

void SiderReport::WriteReportSection()
{
    AddHeading (s_kpszHeadReport);
    AddLine (std::format (s_kpszExplorerVersion, m_info.explorerVersion));
    AddLine (std::format (s_kpszDate,            m_info.date));
    AddLine (std::format (s_kpszLink,            m_info.linkKind, m_info.linkSpeed));
    AddLine (std::format (s_kpszProgramVersion,  m_info.programVersion));
    AddLine (std::format (s_kpszModuleVersion,   m_info.blockModuleVersion));
}





////////////////////////////////////////////////////////////////////////////////
//
//  SiderReport::ProbeSlots
//
//  Part 0: five signature bytes a slot, and the Sider's slot in byte 35.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT SiderReport::ProbeSlots (bool & outFound)
{
    static constexpr Byte    kSlots     = 7;
    static constexpr size_t  kSlotBytes = 5;
    static constexpr size_t  kFoundAt   = 35;
    HRESULT                  hr         = S_OK;
    Page                     page       = {};



    outFound = false;

    AddHeading (s_kpszHeadSlots);

    hr = m_link.SiderProbe (0, 0, 0, page);
    CHRF (hr, AddLine (DescribeFailure (hr)));

    m_slot = page[kFoundAt];

    for (Byte slot = 1; slot <= kSlots; slot++)
    {
        std::span<const Byte>  signature = std::span<const Byte> (page).subspan ((size_t) (slot - 1) * kSlotBytes, kSlotBytes);

        AddLine (std::format (s_kpszSlotLine, slot, FormatHex (signature), DescribeSlot (signature, slot == m_slot)));
    }

    outFound = m_slot >= 1 && m_slot <= kSlots;

    if (!outFound)
    {
        AddLine (s_kpszNoSider);
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SiderReport::DescribeSlot
//
//  $Cn01, $Cn03 and $Cn05 are $20, $00 and $03 for a ProDOS device. Then
//  $Cn07 is $00 for a SmartPort, and a Disk II has $3C there and $00 at
//  $CnFF.
//
////////////////////////////////////////////////////////////////////////////////

std::string SiderReport::DescribeSlot (std::span<const Byte> signature, bool isSider)
{
    static constexpr Byte  kId1      = 0x20;
    static constexpr Byte  kId2      = 0x00;
    static constexpr Byte  kId3      = 0x03;
    static constexpr Byte  kDisk2Id4 = 0x3C;
    std::string            kind;
    bool                   isProDos  = signature[0] == kId1 && signature[1] == kId2 && signature[2] == kId3;



    if (!isProDos)
    {
        kind = s_kpszSlotNoSignature;
    }
    else if (signature[3] == kDisk2Id4 && signature[4] == 0)
    {
        kind = s_kpszSlotDisk2;
    }
    else if (signature[3] == 0)
    {
        kind = s_kpszSlotSmartPort;
    }
    else
    {
        kind = s_kpszSlotBlockDevice;
    }

    return isSider ? std::format (s_kpszSlotSider, kind) : kind;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SiderReport::ReadRom
//
//  Part 1's pages: page 0 is the slot's page and pages 1 to 7 are
//  $C800-$CEFF. A ROM file has $C800-$CEFF first, then the slot's page.
//
////////////////////////////////////////////////////////////////////////////////

void SiderReport::ReadRom()
{
    static constexpr Byte      kPages    = 8;
    static constexpr size_t    kSlotPage = 0x700;
    static constexpr uint32_t  kKnownCrc = 0x9e62e15f;
    HRESULT                    hr        = S_OK;
    Page                       page      = {};
    std::vector<Byte>  rom (kRomBytes, 0);
    std::vector<Byte>  sha1;
    uint32_t           crc    = 0;



    AddHeading (s_kpszHeadCard);
    AddLine (std::format (s_kpszCardSlot, m_slot));

    for (Byte index = 0; index < kPages; index++)
    {
        size_t  at = index == 0 ? kSlotPage : (size_t) (index - 1) * page.size();

        hr = m_link.SiderProbe (1, m_slot, index, page);
        CHRF (hr, AddLine (std::format (s_kpszRomFailed, DescribeFailure (hr))));

        std::copy (page.begin(), page.end(), rom.begin() + (ptrdiff_t) at);
    }

    AppendEntry (kTagRom, 0, rom, m_binary);

    crc = ZipArchive::ComputeCrc32 (rom);

    hr = ComputeSha1 (rom, sha1);
    CHRA (hr);

    AddLine (std::format (s_kpszRomSize, rom.size()));
    AddLine (std::format (s_kpszRomCrc,  crc));
    AddLine (std::format (s_kpszRomSha1, FormatHex (sha1)));
    AddLine (crc == kKnownCrc ? s_kpszRomKnown : s_kpszRomUnknown);

Error:
    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SiderReport::ReadStatus
//
//  Part 2, its fields as Sider.s lays them out.
//
////////////////////////////////////////////////////////////////////////////////

void SiderReport::ReadStatus()
{
    static constexpr size_t    kCommandBytes = 6;
    static constexpr size_t    kFirstCommand = 6;
    static constexpr Byte      kNoMessage    = 4;
    HRESULT                    hr            = S_OK;
    Page                       page          = {};
    static const char * const  kResults[]    = { s_kpszResultDone, s_kpszResultNoSelect, s_kpszResultNoCommand, s_kpszResultNoStatus, s_kpszResultNoMessage };



    AddHeading (s_kpszHeadStatus);

    hr = m_link.SiderProbe (2, m_slot, 0, page);
    CHRF (hr, AddLine (std::format (s_kpszStatusFailed, DescribeFailure (hr))));

    AppendEntry (kTagStatus, 0, page, m_binary);

    AddLine (std::format (s_kpszStatusResult, page[0], page[0] <= kNoMessage ? kResults[page[0]] : s_kpszResultUnknown));
    AddLine (std::format (s_kpszStatusByte, s_kpszStatusIdle,        page[1]));
    AddLine (std::format (s_kpszStatusByte, s_kpszStatusSelected,    page[2]));
    AddLine (std::format (s_kpszStatusWord, s_kpszStatusSelectPolls, page[3] | (page[4] << 8)));
    AddLine (std::format (s_kpszStatusByte, s_kpszStatusSelectReq,   page[5]));

    for (size_t i = 0; i < kCommandBytes; i++)
    {
        AddLine (std::format (s_kpszStatusByte, std::format (s_kpszStatusCommand, i + 1), page[kFirstCommand + i]));
    }

    AddLine (std::format (s_kpszStatusByte, s_kpszStatusAfterLast,   page[12]));
    AddLine (std::format (s_kpszStatusByte, s_kpszStatusPhase,       page[13]));
    AddLine (std::format (s_kpszStatusWord, s_kpszStatusPhasePolls,  page[14] | (page[15] << 8)));
    AddLine (std::format (s_kpszStatusByte, s_kpszStatusCompletion,  page[16]));
    AddLine (std::format (s_kpszStatusByte, s_kpszStatusAfterDone,   page[17]));
    AddLine (std::format (s_kpszStatusByte, s_kpszStatusMessage,     page[18]));
    AddLine (std::format (s_kpszStatusByte, s_kpszStatusAfterMsg,    page[19]));

Error:
    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SiderReport::FindUnit
//
//  The Sider's slot's whole-drive unit. A drive whose sector 0 or 1 the
//  module didn't recognize lists 0 blocks, or isn't listed; its sectors 0
//  and 1 are read from unit 0 of the slot all the same.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT SiderReport::FindUnit()
{
    HRESULT                            hr      = S_OK;
    std::vector<CassoLinkBlockDevice>  devices;
    auto                               isUnit  = [this] (const CassoLinkBlockDevice & d) { return d.isWholeDrive && d.slot == m_slot; };



    m_unit              = {};
    m_unit.slot         = m_slot;
    m_unit.unit         = 0;
    m_unit.isWholeDrive = true;
    m_unit.kind         = CassoLinkBlockDevice::kWholeDriveKind;

    hr = m_link.ListBlockDevices (devices);
    CHRF (hr, AddLine (std::format (s_kpszUnitFailed, DescribeFailure (hr))));

    {
        auto  found = std::find_if (devices.begin(), devices.end(), isUnit);

        m_hasUnit = found != devices.end();

        if (m_hasUnit)
        {
            m_unit = *found;
        }
    }

Error:
    if (m_hasUnit)
    {
        AddLine (std::format (s_kpszUnitLine, m_unit.slot, m_unit.blocks));
    }
    else
    {
        AddLine (std::format (s_kpszUnitMissing, m_slot));
    }

    m_store = std::make_unique<SiderReportStore> (m_link, m_unit,
                                                  [this] (uint32_t first, std::span<const Byte> bytes) { OnRead (first, bytes); },
                                                  [this] (uint32_t block, Byte error) { OnFailure (block, error); });

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SiderReport::ReadDrive
//
//  Sectors 0 and 1, then the table's drive parameters: cylinders at $19,
//  high byte first, heads at $1B and the alternate tracks at $FF.
//
////////////////////////////////////////////////////////////////////////////////

void SiderReport::ReadDrive()
{
    static constexpr char      kBootText[]     = "FIRST CLASS PERIPHERIALS";
    static constexpr size_t    kBootTextAt    = 0xD0;
    static constexpr size_t    kCylindersAt   = 0x19;
    static constexpr size_t    kHeadsAt       = 0x1B;
    static constexpr size_t    kAlternatesAt  = 0xFF;
    static constexpr uint32_t  kSectorsATrack = 32;
    HRESULT                    hr             = S_OK;
    std::vector<Byte>          sector0;
    std::vector<Byte>          sector1;
    PartitionLayoutKind        kind           = PartitionLayoutKind::None;
    uint64_t                   sectors        = 0;



    hr = ReadSector (0, sector0);
    CHRF (hr, AddLine (std::format (s_kpszDriveFailed, DescribeFailure (hr))));

    hr = ReadSector (1, sector1);
    CHRF (hr, AddLine (std::format (s_kpszDriveFailed, DescribeFailure (hr))));

    m_table.hasBootText     = std::equal (kBootText, kBootText + sizeof (kBootText) - 1, sector0.begin() + kBootTextAt);
    m_table.cylinders       = (uint32_t) ((sector1[kCylindersAt] << 8) | sector1[kCylindersAt + 1]);
    m_table.heads           = sector1[kHeadsAt];
    m_table.alternateTracks = sector1[kAlternatesAt];

    if (m_table.hasBootText)
    {
        hr = PartitionLayout::Detect (*m_store, kind, m_partitions);

        if (FAILED (hr))
        {
            AddLine (std::format (s_kpszDetectFailed, DescribeFailure (hr)));
            m_partitions.clear();
            hr = S_OK;
        }

        m_table.isSider = kind == PartitionLayoutKind::Sider;
    }

    if (m_table.isSider)
    {
        sectors = (uint64_t) m_table.cylinders * m_table.heads * kSectorsATrack;

        AddLine (std::format (s_kpszCylinders,      m_table.cylinders));
        AddLine (std::format (s_kpszHeads,          m_table.heads));
        AddLine (std::format (s_kpszAlternateCount, m_table.alternateTracks));
        AddLine (std::format (s_kpszDriveSize,      sectors, sectors * ISiderReportLink::kPageBytes));
    }
    else
    {
        m_partitions.clear();
        AddLine (m_table.hasBootText ? s_kpszSector1Unknown : s_kpszSector0Unknown);
        AddHexDump (0, sector0);
        AddHexDump (1, sector1);
    }

Error:
    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SiderReport::AddHexDump
//
////////////////////////////////////////////////////////////////////////////////

void SiderReport::AddHexDump (uint32_t sector, const std::vector<Byte> & bytes)
{
    static constexpr size_t  kRowBytes = 16;



    AddLine (std::format (s_kpszHexHeading, sector));

    for (size_t at = 0; at < bytes.size(); at += kRowBytes)
    {
        std::span<const Byte>  row = std::span<const Byte> (bytes).subspan (at, std::min (kRowBytes, bytes.size() - at));

        AddLine (std::format (s_kpszHexLine, at, FormatHex (row)));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SiderReport::CheckPartitions
//
////////////////////////////////////////////////////////////////////////////////

void SiderReport::CheckPartitions()
{
    AddHeading (s_kpszHeadPartitions);

    if (!m_table.isSider)
    {
        AddLine (s_kpszNoTable);
        return;
    }

    for (const Partition & partition : m_partitions)
    {
        CheckPartition (partition);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SiderReport::CheckPartition
//
////////////////////////////////////////////////////////////////////////////////

void SiderReport::CheckPartition (const Partition & partition)
{
    std::string  result;



    switch (partition.volumeKind)
    {
        case VolumeKind::Dos33:   result = CheckDos    (partition); break;
        case VolumeKind::Cpm:     result = CheckCpm    (partition); break;
        case VolumeKind::ProDos:  result = CheckProDos (partition); break;
        case VolumeKind::Pascal:  result = CheckPascal (partition); break;
        default:                  result = s_kpszNotChecked;        break;
    }

    AddLine (std::format (s_kpszPartitionLine, partition.type, partition.name, (uint64_t) partition.firstBlock * 2, partition.blockCount, result));
}





////////////////////////////////////////////////////////////////////////////////
//
//  SiderReport::CheckDos
//
//  The VTOC, track 17 sector 0, has $11 in byte 1 and 3 in byte 3; it
//  points to the first catalog sector, which is read too. A 140K volume has
//  16 sectors a track and a larger one 32.
//
////////////////////////////////////////////////////////////////////////////////

std::string SiderReport::CheckDos (const Partition & partition)
{
    static constexpr uint32_t  kSmallBlocks  = 280;
    static constexpr uint32_t  kVtocTrack    = 17;
    static constexpr Byte      kCatalogTrack = 0x11;
    static constexpr Byte      kDosRelease   = 3;
    HRESULT                    hr            = S_OK;
    uint32_t                   perTrack      = partition.blockCount == kSmallBlocks ? 16 : 32;
    uint32_t                   first         = partition.firstBlock * 2;
    std::vector<Byte>          vtoc;
    std::vector<Byte>          catalog;
    std::string                result;
    bool                       valid         = false;



    hr = ReadSector (first + kVtocTrack * perTrack, vtoc);
    CHRF (hr, result = std::format (s_kpszDosVtocFailed, DescribeFailure (hr)));

    valid = vtoc[1] == kCatalogTrack && vtoc[3] == kDosRelease;
    CBRF (valid, result = std::format (s_kpszDosVtoc, vtoc[1], vtoc[3]));

    hr = ReadSector (first + vtoc[1] * perTrack + vtoc[2], catalog);
    CHRF (hr, result = std::format (s_kpszDosCatalogFailed, DescribeFailure (hr)));

    result = s_kpszFound;

Error:
    return result;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SiderReport::CheckCpm
//
//  The first directory sector's entries each start with $E5, unused, or a
//  user number from 0 to 31.
//
////////////////////////////////////////////////////////////////////////////////

std::string SiderReport::CheckCpm (const Partition & partition)
{
    static constexpr size_t  kEntryBytes = 32;
    static constexpr Byte    kUnused     = 0xE5;
    static constexpr Byte    kMaxUser    = 31;
    HRESULT                  hr          = S_OK;
    std::vector<Byte>        sector;
    std::string              result      = s_kpszFound;



    hr = ReadSector (partition.firstBlock * 2, sector);
    CHRF (hr, result = std::format (s_kpszCpmFailed, DescribeFailure (hr)));

    for (size_t at = 0; at < sector.size(); at += kEntryBytes)
    {
        if (sector[at] != kUnused && sector[at] > kMaxUser)
        {
            result = std::format (s_kpszCpmEntry, at / kEntryBytes, sector[at]);
            break;
        }
    }

Error:
    return result;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SiderReport::CheckProDos
//
//  Block 2 is the volume directory key block, whose header's storage type,
//  the high nibble of byte 4, is $F.
//
////////////////////////////////////////////////////////////////////////////////

std::string SiderReport::CheckProDos (const Partition & partition)
{
    static constexpr uint32_t  kKeyBlock   = 2;
    static constexpr size_t    kTypeAt     = 4;
    static constexpr Byte      kVolumeType = 0x0F;
    HRESULT                    hr          = S_OK;
    std::vector<Byte>          sector;
    std::string                result;
    Byte                       type        = 0;



    hr = ReadSector ((partition.firstBlock + kKeyBlock) * 2, sector);
    CHRF (hr, result = std::format (s_kpszProDosFailed, DescribeFailure (hr)));

    type   = (Byte) (sector[kTypeAt] >> 4);
    result = type == kVolumeType ? std::string (s_kpszFound) : std::format (s_kpszProDosType, type);

Error:
    return result;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SiderReport::CheckPascal
//
//  Block 2 is the directory, whose volume name length, byte 6, is 1 to 7.
//
////////////////////////////////////////////////////////////////////////////////

std::string SiderReport::CheckPascal (const Partition & partition)
{
    static constexpr uint32_t  kDirectoryBlock = 2;
    static constexpr size_t    kLengthAt       = 6;
    static constexpr Byte      kMaxLength      = 7;
    HRESULT                    hr              = S_OK;
    std::vector<Byte>          sector;
    std::string                result;
    Byte                       length          = 0;



    hr = ReadSector ((partition.firstBlock + kDirectoryBlock) * 2, sector);
    CHRF (hr, result = std::format (s_kpszPascalFailed, DescribeFailure (hr)));

    length = sector[kLengthAt];
    result = length >= 1 && length <= kMaxLength ? std::string (s_kpszFound) : std::format (s_kpszPascalName, length);

Error:
    return result;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SiderReport::ReadAlternateTracks
//
//  The last N tracks of the drive, N from the table; the first sector of
//  each, in the block that has it.
//
////////////////////////////////////////////////////////////////////////////////

void SiderReport::ReadAlternateTracks()
{
    static constexpr uint32_t  kSectorsATrack = 32;
    HRESULT                    hr             = S_OK;
    std::vector<Byte>          sector;
    uint32_t                   tracks         = m_table.cylinders * m_table.heads;
    uint32_t                   first          = tracks - std::min (tracks, m_table.alternateTracks);



    AddHeading (s_kpszHeadAlternates);

    if (!m_table.isSider)
    {
        AddLine (s_kpszNoAlternates);
        return;
    }

    for (uint32_t track = first; track < tracks; track++)
    {
        hr = ReadSector (track * kSectorsATrack, sector);

        if (FAILED (hr))
        {
            AddLine (std::format (s_kpszTrackFailed, track, DescribeFailure (hr)));
            continue;
        }

        AddLine (std::format (s_kpszTrackRead, track));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SiderReport::TimeRun
//
//  kRunBlocks blocks from the first ProDOS volume, or from block 0 with no
//  table, read straight from the link so none of them is saved.
//
////////////////////////////////////////////////////////////////////////////////

void SiderReport::TimeRun()
{
    static constexpr uint32_t  kRunBlocks = 256;
    HRESULT                    hr         = S_OK;
    uint32_t                   first      = 0;
    uint32_t                   done       = 0;
    std::vector<Byte>          data;
    CassoLinkStatus            status;
    double                     start      = 0;
    double                     seconds    = 0;
    bool                       valid      = false;
    auto               prodos  = std::find_if (m_partitions.begin(), m_partitions.end(), [] (const Partition & p) { return p.volumeKind == VolumeKind::ProDos; });



    AddHeading (s_kpszHeadTiming);

    if (prodos != m_partitions.end())
    {
        first = prodos->firstBlock;
    }

    start = m_clock();

    while (done < kRunBlocks)
    {
        Byte  run = (Byte) std::min<uint32_t> (kRunBlocks - done, (uint32_t) CassoLinkHost::kMaxBlocksARequest);

        hr = m_link.ReadBlocks (m_unit, first + done, run, data, status);
        CHRF (hr, AddLine (std::format (s_kpszTimingFailed, DescribeFailure (hr))));

        valid = status.error == CassoLinkHost::kErrorNone && status.done == run;
        CBRF (valid, AddLine (std::format (s_kpszTimingFailed, CassoLinkHost::DescribeBlockError (status.error, first + done + status.done))));

        done += run;
    }

    seconds = m_clock() - start;

    AddLine (std::format (s_kpszTimingBlocks,  kRunBlocks, first));
    AddLine (std::format (s_kpszTimingSeconds, seconds));

    if (seconds > 0)
    {
        AddLine (std::format (s_kpszTimingRate, (uint64_t) (kRunBlocks * IBlockStore::kBlockBytes / seconds)));
    }

Error:
    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SiderReport::ReadSector
//
//  A sector, through the block that has it, which saves both of its
//  sectors.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT SiderReport::ReadSector (uint32_t sector, std::vector<Byte> & outSector)
{
    HRESULT            hr    = S_OK;
    std::vector<Byte>  block (IBlockStore::kBlockBytes, 0);
    size_t             at    = (size_t) (sector % 2) * ISiderReportLink::kPageBytes;



    outSector.clear();
    m_failure.reset();

    CBRA (m_store);

    hr = m_store->ReadAny (sector / 2, 1, block);
    CHR (hr);

    outSector.assign (block.begin() + (ptrdiff_t) at, block.begin() + (ptrdiff_t) (at + ISiderReportLink::kPageBytes));

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SiderReport::OnRead
//
//  Each sector read is saved once.
//
////////////////////////////////////////////////////////////////////////////////

void SiderReport::OnRead (uint32_t first, std::span<const Byte> bytes)
{
    size_t  sectors = bytes.size() / ISiderReportLink::kPageBytes;



    for (size_t i = 0; i < sectors; i++)
    {
        uint32_t  sector = first * 2 + (uint32_t) i;

        if (m_sectorsSaved.insert (sector).second)
        {
            AppendEntry (kTagSector, sector, bytes.subspan (i * ISiderReportLink::kPageBytes, ISiderReportLink::kPageBytes), m_binary);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SiderReport::OnFailure
//
//  Request sense is sent at once, before any other command is sent to
//  the controller. The SENS entry has the reply's first five bytes: 1 when the
//  call failed, then the four sense bytes.
//
////////////////////////////////////////////////////////////////////////////////

void SiderReport::OnFailure (uint32_t block, Byte error)
{
    static constexpr size_t  kSenseEntryBytes = 5;
    Failure                  failure;



    failure.block   = block;
    failure.error   = error;
    failure.senseHr = m_link.SiderProbe (3, m_slot, 0, failure.sense);

    if (SUCCEEDED (failure.senseHr))
    {
        AppendEntry (kTagSense, block * 2, std::span<const Byte> (failure.sense).first (kSenseEntryBytes), m_binary);
    }

    m_failure = failure;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SiderReport::DescribeFailure
//
//  A device error with its sense bytes, or a failed request's HRESULT.
//
////////////////////////////////////////////////////////////////////////////////

std::string SiderReport::DescribeFailure (HRESULT hr) const
{
    static constexpr size_t  kSenseBytes = 4;



    if (hr == HRESULT_FROM_WIN32 (ERROR_READ_FAULT) && m_failure)
    {
        if (FAILED (m_failure->senseHr))
        {
            return std::format (s_kpszSenseFailed, m_failure->error, m_failure->block * 2, (uint32_t) m_failure->senseHr);
        }

        return std::format (s_kpszDeviceError, m_failure->error, m_failure->block * 2, FormatHex (std::span<const Byte> (m_failure->sense).subspan (1, kSenseBytes)));
    }

    return std::format (s_kpszLinkError, (uint32_t) hr);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SiderReport::WriteFiles
//
////////////////////////////////////////////////////////////////////////////////

HRESULT SiderReport::WriteFiles()
{
    HRESULT  hr = S_OK;



    hr = m_output.WriteFile (kTextFile, std::span<const Byte> ((const Byte *) m_text.data(), m_text.size()));
    CHR (hr);

    hr = m_output.WriteFile (kBinaryFile, m_binary);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SiderReport::AppendWholeDrive
//
////////////////////////////////////////////////////////////////////////////////

HRESULT SiderReport::AppendWholeDrive (bool pulled, double seconds, const std::vector<uint32_t> & unreadSectors)
{
    HRESULT      hr     = S_OK;
    std::string  unread;



    AddHeading (s_kpszHeadWholeDrive);
    AddLine (pulled ? s_kpszPulled : s_kpszNotPulled);

    if (pulled)
    {
        AddLine (std::format (s_kpszPullSeconds, seconds));

        for (uint32_t sector : unreadSectors)
        {
            unread += (unread.empty() ? "" : ", ") + std::to_string (sector);
        }

        AddLine (unread.empty() ? std::string (s_kpszUnreadNone) : std::format (s_kpszUnread, unread));
    }

    hr = m_output.WriteFile (kTextFile, std::span<const Byte> ((const Byte *) m_text.data(), m_text.size()));
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SiderReport::FormatHex
//
//  Bytes as two hex digits each, a space apart.
//
////////////////////////////////////////////////////////////////////////////////

std::string SiderReport::FormatHex (std::span<const Byte> bytes)
{
    std::string  text;



    for (Byte b : bytes)
    {
        text += std::format ("{}{:02X}", text.empty() ? "" : " ", b);
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SiderReport::ComputeSha1
//
////////////////////////////////////////////////////////////////////////////////

HRESULT SiderReport::ComputeSha1 (std::span<const Byte> bytes, std::vector<Byte> & outDigest)
{
    static constexpr size_t  kDigestBytes = 20;
    HRESULT                  hr           = S_OK;
    BCRYPT_ALG_HANDLE        hAlg         = nullptr;
    BCRYPT_HASH_HANDLE       hHash        = nullptr;
    NTSTATUS                 status       = 0;



    outDigest.assign (kDigestBytes, 0);

    status = BCryptOpenAlgorithmProvider (&hAlg, BCRYPT_SHA1_ALGORITHM, nullptr, 0);
    CBRA (BCRYPT_SUCCESS (status));

    status = BCryptCreateHash (hAlg, &hHash, nullptr, 0, nullptr, 0, 0);
    CBRA (BCRYPT_SUCCESS (status));

    status = BCryptHashData (hHash, const_cast<PUCHAR> (bytes.data()), static_cast<ULONG> (bytes.size()), 0);
    CBRA (BCRYPT_SUCCESS (status));

    status = BCryptFinishHash (hHash, outDigest.data(), static_cast<ULONG> (outDigest.size()), 0);
    CBRA (BCRYPT_SUCCESS (status));

Error:
    if (hHash != nullptr)
    {
        BCryptDestroyHash (hHash);
    }

    if (hAlg != nullptr)
    {
        BCryptCloseAlgorithmProvider (hAlg, 0);
    }

    if (FAILED (hr))
    {
        outDigest.clear();
    }

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SiderReport::AppendEntry
//
////////////////////////////////////////////////////////////////////////////////

void SiderReport::AppendEntry (const char * tag, uint32_t number, std::span<const Byte> bytes, std::vector<Byte> & ioFile)
{
    static constexpr size_t  kTagBytes = 4;
    uint32_t                 length    = (uint32_t) bytes.size();



    ioFile.insert (ioFile.end(), tag, tag + kTagBytes);

    for (uint32_t value : { number, length })
    {
        ioFile.insert (ioFile.end(), { (Byte) value, (Byte) (value >> 8), (Byte) (value >> 16), (Byte) (value >> 24) });
    }

    ioFile.insert (ioFile.end(), bytes.begin(), bytes.end());
}





////////////////////////////////////////////////////////////////////////////////
//
//  SiderReport::ReadEntries
//
//  ERROR_INVALID_DATA for an entry that runs past the file's end.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT SiderReport::ReadEntries (std::span<const Byte> file, std::vector<SiderReportEntry> & outEntries)
{
    static constexpr size_t  kHeaderBytes = 12;
    static constexpr size_t  kTagBytes    = 4;
    HRESULT                  hr           = S_OK;
    size_t                   at           = 0;



    outEntries.clear();

    while (at < file.size())
    {
        SiderReportEntry  entry;
        uint32_t          length = 0;
        bool              fits   = file.size() - at >= kHeaderBytes;

        CBREx (fits, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

        entry.tag.assign ((const char *) file.data() + at, kTagBytes);
        entry.number = (uint32_t) file[at + 4] | ((uint32_t) file[at + 5] << 8) | ((uint32_t) file[at + 6] << 16) | ((uint32_t) file[at + 7] << 24);
        length       = (uint32_t) file[at + 8] | ((uint32_t) file[at + 9] << 8) | ((uint32_t) file[at + 10] << 16) | ((uint32_t) file[at + 11] << 24);
        at          += kHeaderBytes;

        fits = file.size() - at >= length;
        CBREx (fits, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

        entry.bytes.assign (file.begin() + (ptrdiff_t) at, file.begin() + (ptrdiff_t) (at + length));
        at += length;

        outEntries.push_back (std::move (entry));
    }

Error:
    if (FAILED (hr))
    {
        outEntries.clear();
    }

    return hr;
}






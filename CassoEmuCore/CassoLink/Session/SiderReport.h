#pragma once

#include "Pch.h"

#include "CassoLink/CassoLinkHost.h"
#include "CassoLink/Session/ISiderReportLink.h"
#include "Devices/Disk/IBlockStore.h"

class ISiderReportOutput;
class SiderReportStore;
struct Partition;





//  What the Report section lists, as the caller has it.
struct SiderReportInfo
{
    std::string  explorerVersion;
    std::string  date;
    std::string  linkKind;
    std::string  linkSpeed;
    std::string  programVersion;
    std::string  blockModuleVersion;
};

//  An entry of SiderReport.bin: its four-character tag, its number (a
//  sector, or 0) and its bytes.
struct SiderReportEntry
{
    std::string        tag;
    uint32_t           number = 0;
    std::vector<Byte>  bytes;
};





////////////////////////////////////////////////////////////////////////////////
//
//  SiderReport
//
//  Facts about a tester's Sider for Casso Explorer, gathered over the link
//  by reads alone: the slots and the card's ROM and status register from
//  the Sider probe, the drive's table, each partition's structural sectors,
//  the first sector of each alternate track, and a timed run of blocks.
//  SiderReport.txt has the findings and SiderReport.bin the bytes read.
//  The whole-drive pull is the caller's; its section is appended after.
//
////////////////////////////////////////////////////////////////////////////////

class SiderReport
{
public:
    static constexpr const char *  kTextFile   = "SiderReport.txt";
    static constexpr const char *  kBinaryFile = "SiderReport.bin";

    static constexpr const char *  kTagRom     = "ROM ";
    static constexpr const char *  kTagSector  = "SECT";
    static constexpr const char *  kTagSense   = "SENS";
    static constexpr const char *  kTagStatus  = "STAT";

    static constexpr size_t        kRomBytes   = 2048;

    //  Seconds from any fixed point; the step's text and the part of the
    //  report done; and true to stop at the next step.
    using ClockFn    = std::function<double ()>;
    using ProgressFn = std::function<void (const std::string & step, double fraction)>;
    using CancelFn   = std::function<bool ()>;

    SiderReport (ISiderReportLink & link, ISiderReportOutput & output, const SiderReportInfo & info, ClockFn clock, ProgressFn progress = nullptr, CancelFn isCanceled = nullptr);
    ~SiderReport ();

    //  Steps 1 to 6, then both files written. A step that fails has its
    //  error in its section. ERROR_CANCELLED when canceled, with the files
    //  written as far as the report went.
    HRESULT  Run ();

    //  Whether the probe found a Sider card in any slot.
    bool                          HasSider      () const { return m_hasSider; }

    //  The whole-drive unit found, for the pull; false with no Sider or no
    //  unit.
    bool                          HasWholeDrive () const { return m_hasUnit; }
    const CassoLinkBlockDevice &  GetWholeDrive () const { return m_unit; }
    uint64_t                      GetDriveBytes () const { return (uint64_t) m_unit.blocks * IBlockStore::kBlockBytes; }

    //  The Whole drive section, appended to SiderReport.txt, which is written
    //  again.
    HRESULT  AppendWholeDrive (bool pulled, double seconds, const std::vector<uint32_t> & unreadSectors);

    const std::string &  GetText () const { return m_text; }

    //  SiderReport.bin's entries: a four-byte tag, a four-byte number and a
    //  four-byte length, both little-endian, then the bytes.
    static void     AppendEntry (const char * tag, uint32_t number, std::span<const Byte> bytes, std::vector<Byte> & ioFile);
    static HRESULT  ReadEntries (std::span<const Byte> file, std::vector<SiderReportEntry> & outEntries);

private:
    using Page = std::array<Byte, ISiderReportLink::kPageBytes>;

    //  The last read that failed: its block, the device's error and the
    //  request sense reply, or the probe's error.
    struct Failure
    {
        uint32_t  block   = 0;
        Byte      error   = 0;
        Page      sense   = {};
        HRESULT   senseHr = S_OK;
    };

    //  Sector 1's drive parameters.
    struct DriveTable
    {
        bool      hasBootText     = false;
        bool      isSider         = false;
        uint32_t  cylinders       = 0;
        uint32_t  heads           = 0;
        uint32_t  alternateTracks = 0;
    };

    bool     IsCanceled      ();
    void     ReportProgress  (const std::string & step, double fraction);
    void     AddHeading      (const std::string & heading);
    void     AddLine         (const std::string & line);

    void     WriteReportSection  ();
    HRESULT  ProbeSlots          (bool & outFound);
    void     ReadRom             ();
    void     ReadStatus          ();
    HRESULT  FindUnit            ();
    void     ReadDrive           ();
    void     CheckPartitions     ();
    void     CheckPartition      (const Partition & partition);
    void     ReadAlternateTracks ();
    void     TimeRun             ();
    HRESULT  WriteFiles          ();

    HRESULT  ReadSector     (uint32_t sector, std::vector<Byte> & outSector);
    void     OnRead         (uint32_t first, std::span<const Byte> bytes);
    void     OnFailure      (uint32_t block, Byte error);

    std::string  DescribeFailure      (HRESULT hr) const;
    std::string  CheckDos             (const Partition & partition);
    std::string  CheckCpm             (const Partition & partition);
    std::string  CheckProDos          (const Partition & partition);
    std::string  CheckPascal          (const Partition & partition);
    void         AddHexDump           (uint32_t sector, const std::vector<Byte> & bytes);

    static std::string  DescribeSlot  (std::span<const Byte> signature, bool isSider);
    static std::string  FormatHex     (std::span<const Byte> bytes);
    static HRESULT      ComputeSha1   (std::span<const Byte> bytes, std::vector<Byte> & outDigest);

    ISiderReportLink                  & m_link;
    ISiderReportOutput                & m_output;
    SiderReportInfo                     m_info;
    ClockFn                             m_clock;
    ProgressFn                          m_progress;
    CancelFn                            m_isCanceled;

    std::string                         m_text;
    std::vector<Byte>                   m_binary;
    std::set<uint32_t>                  m_sectorsSaved;
    Byte                                m_slot      = 0;
    bool                                m_hasSider  = false;
    bool                                m_hasUnit   = false;
    CassoLinkBlockDevice                m_unit;
    std::unique_ptr<SiderReportStore>   m_store;
    DriveTable                          m_table;
    std::vector<Partition>              m_partitions;
    std::optional<Failure>              m_failure;
};

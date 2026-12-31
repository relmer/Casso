#pragma once

#include "Pch.h"

class StateReader;
class StateWriter;
#include "Devices/BlockDevice/DriveTiming.h"

#include "Devices/BlockDevice/BlockDeviceMedia.h"
#include "Devices/BlockDevice/BlockTransferStats.h"
#include "Devices/BlockDevice/ICassoBlockUnit.h"
#include "Devices/BlockDevice/IBlockDeviceEventSink.h"
#include "Devices/BlockDevice/IScsiTarget.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ScsiHardDisk
//
//  An Apple Hard Disk 20SC, or any SCSI hard disk, over an image. It runs
//  TEST UNIT READY, REQUEST SENSE, INQUIRY, READ and WRITE in their 6- and
//  10-byte forms, READ CAPACITY, MODE SENSE, MODE SELECT, START STOP UNIT,
//  VERIFY, SEEK, REZERO UNIT, FORMAT UNIT and PREVENT ALLOW MEDIUM REMOVAL. A
//  drive with no image does not answer selection.
//
//  With real timing off, the drive is ready at power-on and each command
//  completes at once. With it on, the drive reports NOT READY until it has
//  spun up, and each read or write waits for an average seek and half a
//  revolution.
//
////////////////////////////////////////////////////////////////////////////////

class ScsiHardDisk : public IScsiTarget, public IBlockDeviceEventSource, public ICassoBlockUnit
{
public:
    static constexpr Byte  kSenseNoSense        = 0x00;
    static constexpr Byte  kSenseNotReady       = 0x02;
    static constexpr Byte  kSenseMediumError    = 0x03;
    static constexpr Byte  kSenseIllegalRequest = 0x05;
    static constexpr Byte  kSenseUnitAttention  = 0x06;
    static constexpr Byte  kSenseDataProtect    = 0x07;

    static constexpr Byte  kAscInvalidOpcode    = 0x20;
    static constexpr Byte  kAscLbaOutOfRange    = 0x21;
    static constexpr Byte  kAscWriteProtected   = 0x27;
    static constexpr Byte  kAscNotReady         = 0x04;
    static constexpr Byte  kAscReadError        = 0x11;

    ScsiHardDisk (int scsiId, int slot);

    // IScsiTarget
    int         GetScsiId     () const override { return m_scsiId; }
    bool        IsSelectable  () const override { return m_media.IsAttached(); }
    void        BeginCommand  (std::span<const Byte> cdb, uint64_t now, ScsiCommandResult & outResult) override;
    ScsiStatus  FinishDataOut (std::span<const Byte> data, uint64_t now, uint64_t & outDelayCycles) override;
    void        ResetTarget   () override;

    // IBlockDeviceEventSource
    void  SetBlockDeviceEventSink (IBlockDeviceEventSink * sink, ObserverSlot slot = ObserverSlot::Panel) override { m_sinks.Set (slot, sink); }

    BlockDeviceMedia        & GetMedia ()       override { return m_media; }
    const BlockDeviceMedia  & GetMedia () const { return m_media; }

    //  The cylinder the head is over, which the next seek's time is counted from.
    uint32_t  GetCylinder () const             { return m_timing.GetCylinder(); }
    void      SetCylinder (uint32_t cylinder)  { m_timing.SetCylinder (cylinder); }

    //  The sense data, the write under way, the cycle the drive powered on
    //  at and the disk's written blocks, written into and read from the
    //  card's state section.
    HRESULT  SaveState (StateWriter & writer) const;
    HRESULT  LoadState (StateReader & reader);

    //  Real timing at the CPU's clock rate. `powerOnCycle` is when the drive
    //  starts spinning up.
    // ICassoBlockUnit
    void  RecordFastAccess (BlockDeviceOp op, uint32_t block, Byte result, std::span<const Byte> data, uint64_t now) override;

    void  SetRealTiming (bool isOn, uint32_t cpuClockHz, uint64_t powerOnCycle);
    bool  IsRealTiming  () const { return m_realTiming; }

    //  "20SC" for an empty drive; otherwise the image's size in MB, rounded,
    //  then "SC".
    std::wstring  GetModelLabel () const;

    //  The label for a drive with an image of `imageBlocks`, or for an empty
    //  one with 0.
    static std::wstring  FormatModelLabel (uint32_t imageBlocks);

    Byte  GetSenseKey () const { return m_senseKey; }

    //  The CPU cycle of the last command, for the drive's lamp; read on the
    //  UI thread.
    uint64_t  GetLastActivityCycle () const { return m_lastActivity.load (std::memory_order_relaxed); }

    //  The commands received since the drive was made, for a log.
    const std::vector<Byte> & GetCommandLog () const { return m_commandLog; }

    // The last read or write, by a SCSI command or Casso's block firmware,
    // for the debugger's panel.
    const BlockTransferStats & GetActivity () const { return m_activity; }

    // The last command in words: "Read blocks 64 to 71".
    std::string  FormatLastCommand () const;

private:
    static constexpr size_t  kBlock = BlockDeviceMedia::kBlockBytes;

    void      SetSense        (Byte key, Byte asc);
    void      Fail            (ScsiCommandResult & outResult, Byte key, Byte asc);
    bool      IsSpunUp        (uint64_t now) const;
    uint64_t  GetAccessDelay  (uint32_t lba, uint32_t count, uint64_t now);
    void      Emit            (BlockDeviceOp op, uint32_t first, uint32_t count, Byte result, uint64_t now, std::span<const Byte> data = {});
    void      Read            (uint32_t lba, uint32_t count, uint64_t now, ScsiCommandResult & outResult);
    void      BeginWrite      (uint32_t lba, uint32_t count, ScsiCommandResult & outResult);
    void      Inquiry         (std::span<const Byte> cdb, ScsiCommandResult & outResult);
    void      RequestSense    (std::span<const Byte> cdb, ScsiCommandResult & outResult);
    void      ModeSense       (std::span<const Byte> cdb, ScsiCommandResult & outResult);
    void      ReadCapacity    (ScsiCommandResult & outResult);
    void      FlushWrites     ();

    int                                   m_scsiId       = 0;
    int                                   m_slot         = 0;
    BlockDeviceMedia                      m_media;
    ObserverSlots<IBlockDeviceEventSink>  m_sinks;
    bool                                  m_realTiming   = false;
    uint32_t                              m_clockHz      = 0;
    DriveTiming                           m_timing;
    uint64_t                              m_powerOnCycle = 0;
    Byte                                  m_senseKey     = 0;
    Byte                                  m_senseAsc     = 0;
    uint32_t                              m_writeLba     = 0;
    uint32_t                              m_writeCount   = 0;
    std::vector<Byte>                     m_commandLog;
    uint32_t                              m_lastLba      = 0;       // of a READ or WRITE, for the panel
    uint32_t                              m_lastCount    = 0;
    std::atomic<uint64_t>                 m_lastActivity { 0 };
    BlockTransferStats                    m_activity;
};

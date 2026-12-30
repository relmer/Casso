#pragma once

#include "Pch.h"

#include "Devices/BlockDevice/BlockDeviceMedia.h"
#include "Devices/BlockDevice/BlockTransferStats.h"
#include "Devices/BlockDevice/DriveTiming.h"
#include "Devices/BlockDevice/IBlockDeviceEventSink.h"
#include "Devices/BlockDevice/ISasiController.h"

class StateReader;
class StateWriter;
struct DiagnosticsGroup;





////////////////////////////////////////////////////////////////////////////////
//
//  XebecS1410
//
//  The Xebec S1410 SASI controller of a Sider and its drive, over an image
//  of 256-byte sectors in order. A command is six bytes: the code, then the
//  logical unit in bits 5-7 of byte 1 and a 21-bit sector number in the rest
//  of bytes 1 to 3, a count or interleave in byte 4, and a control byte.
//  Each command completes when its last byte is taken, with a status byte
//  whose bit 1 indicates an error, then a message byte of 0. After an error,
//  request sense returns the error code, with bit 7 set when the address is
//  valid, and the sector.
//
//  The drive's size follows cylinders x heads x 32 sectors, from the drive
//  model until initialize drive characteristics sets them.
//
////////////////////////////////////////////////////////////////////////////////

class XebecS1410 : public ISasiController, public IBlockDeviceEventSource
{
public:
    static constexpr size_t    kSectorBytes     = 256;
    static constexpr uint32_t  kSectorsPerTrack = 32;
    static constexpr size_t    kCommandBytes    = 6;
    static constexpr size_t    kSenseBytes      = 4;
    static constexpr size_t    kParameterBytes  = 8;
    static constexpr size_t    kEccBytes        = 4;
    static constexpr size_t    kAlternateBytes  = 3;
    static constexpr Byte      kFormatFill      = 0x6C;
    static constexpr Byte      kIdBit           = 0x01;
    static constexpr Byte      kSecondIdBit     = 0x02;
    static constexpr Byte      kStatusError     = 0x02;

    static constexpr Byte  kCmdTestDriveReady     = 0x00;
    static constexpr Byte  kCmdRecalibrate        = 0x01;
    static constexpr Byte  kCmdRequestSense       = 0x03;
    static constexpr Byte  kCmdFormatDrive        = 0x04;
    static constexpr Byte  kCmdCheckTrackFormat   = 0x05;
    static constexpr Byte  kCmdFormatTrack        = 0x06;
    static constexpr Byte  kCmdRead               = 0x08;
    static constexpr Byte  kCmdWrite              = 0x0A;
    static constexpr Byte  kCmdSeek               = 0x0B;
    static constexpr Byte  kCmdInitializeDrive    = 0x0C;
    static constexpr Byte  kCmdReadEccBurst       = 0x0D;
    static constexpr Byte  kCmdFormatAlternate    = 0x0E;
    static constexpr Byte  kCmdWriteBuffer        = 0x0F;
    static constexpr Byte  kCmdReadBuffer         = 0x10;
    static constexpr Byte  kCmdRamDiagnostic      = 0xE0;
    static constexpr Byte  kCmdDriveDiagnostic    = 0xE3;
    static constexpr Byte  kCmdControllerDiagnose = 0xE4;
    static constexpr Byte  kCmdReadLong           = 0xE5;
    static constexpr Byte  kCmdWriteLong          = 0xE6;

    static const char *  GetCommandName (Byte command);

    static constexpr Byte  kSenseNone           = 0x00;
    static constexpr Byte  kSenseWriteFault     = 0x03;
    static constexpr Byte  kSenseNotReady       = 0x04;
    static constexpr Byte  kSenseDataError      = 0x11;
    static constexpr Byte  kSenseInvalidCommand = 0x20;
    static constexpr Byte  kSenseIllegalAddress = 0x21;
    static constexpr Byte  kSenseAddressValid   = 0x80;

    XebecS1410 (int slot, uint16_t cylinders, Byte heads);

    // ISasiController
    void       Select          (Byte dataLines) override;
    void       ResetController () override;
    SasiPhase  GetPhase        () const override { return m_phase; }
    bool       IsRequesting    () const override;
    void       WriteByte       (Byte value) override;
    Byte       ReadByte        () override;

    // IBlockDeviceEventSource
    void  SetBlockDeviceEventSink (IBlockDeviceEventSink * sink, ObserverSlot slot = ObserverSlot::Panel) override { m_sinks.Set (slot, sink); }

    BlockDeviceMedia        & GetMedia       ()       { return m_media; }
    const BlockDeviceMedia  & GetMedia       () const { return m_media; }
    int                       GetSlot        () const { return m_slot; }
    uint16_t                  GetCylinders   () const { return m_parameters.cylinders; }
    Byte                      GetHeads       () const { return m_parameters.heads; }
    uint32_t                  GetSectorCount () const;
    void                      SetGeometry    (uint16_t cylinders, Byte heads);
    void                      SetClock       (const uint64_t * clock) { m_clock = clock; }

    //  With real timing on, a command takes the time the drive's head and
    //  platters take, and REQ waits for it.
    void                      SetRealTiming  (bool isOn, uint32_t cpuClockHz);
    bool                      IsRealTiming   () const { return m_realTiming; }

    //  The ID bit that selects the controller, kIdBit or kSecondIdBit, and the
    //  unit its events report, 0 or 1.
    void                      SetAddress     (Byte idBit, Byte unit) { m_idBit = idBit; m_unit = unit; }

    //  The cycle of the last read, write, format or seek, for the desk's
    //  activity lamp; 0 before the first.
    uint64_t                  GetLastActivityCycle () const { return m_lastActivity.load (std::memory_order_relaxed); }

    //  The last read or write, for the debugger's panel.
    const BlockTransferStats & GetActivity () const { return m_activity; }

    //  The bus phase, the transfer under way, the drive parameters, the
    //  head's cylinder and the disk's writes.
    HRESULT  SaveState (StateWriter & writer) const;
    HRESULT  LoadState (StateReader & reader);

    //  The bus phase and the command, for the debugger's hard disk panel.
    //  Nothing is changed by reading them.
    void  AddDiagnostics (DiagnosticsGroup & group) const;

private:
    struct Parameters
    {
        uint16_t  cylinders           = 0;
        Byte      heads               = 0;
        uint16_t  reducedWriteCurrent = 0;
        uint16_t  precompensation     = 0;
        Byte      eccBurst            = 0;
    };

    void      RunCommand        ();
    void      FinishDataOut     ();
    void      Complete          (Byte sense, uint32_t sector, bool isAddressValid);
    void      StartDataIn       ();
    void      StartDataOut      ();
    Byte      CheckRange        (uint32_t sector, uint32_t count) const;
    Byte      ReadSectors       (uint32_t sector, uint32_t count, size_t trailing);
    Byte      WriteSectors      (uint32_t sector, uint32_t count, size_t stride);
    Byte      FillSectors       (uint32_t sector, uint32_t count);
    HRESULT   ReadSector        (uint32_t sector, std::span<Byte> outBytes);
    HRESULT   WriteSector       (uint32_t sector, std::span<const Byte> bytes);
    void      RunTransfer       (Byte code, uint32_t sector, uint32_t count);
    void      RunFormat         (Byte code, uint32_t sector);
    void      RunSeek           (uint32_t sector);
    void      EmitNotReady      (Byte code, uint32_t sector, uint32_t count);
    void      Emit              (BlockDeviceOp op, uint32_t sector, uint32_t count, Byte result, std::span<const Byte> data = {});

    std::span<const Byte>  GetData          (Byte sense, uint32_t count) const;
    void                   Delay            (uint64_t cycles);
    void                   ApplyMechanics   ();
    uint32_t               GetCommandSector () const;
    size_t                 GetDataOutLength () const;
    uint32_t               GetImageSectors  () const { return m_media.GetBlockCount() * 2; }
    uint64_t               GetNow           () const { return m_clock != nullptr ? *m_clock : 0; }

    int                                     m_slot               = 0;
    Byte                                    m_idBit              = kIdBit;
    Byte                                    m_unit               = 0;
    BlockDeviceMedia                        m_media;
    ObserverSlots<IBlockDeviceEventSink>    m_sinks;
    const uint64_t                        * m_clock              = nullptr;
    SasiPhase                               m_phase              = SasiPhase::Idle;
    std::vector<Byte>                       m_command;
    std::vector<Byte>                       m_buffer;
    size_t                                  m_position           = 0;
    Byte                                    m_status             = 0;
    Byte                                    m_sense[kSenseBytes] = {};
    Parameters                              m_parameters;
    std::vector<Byte>                       m_sectorBuffer;
    std::atomic<uint64_t>                   m_lastActivity       { 0 };
    DriveTiming                             m_timing;
    bool                                    m_realTiming         = false;
    uint32_t                                m_clockHz            = 0;
    uint64_t                                m_readyCycle         = 0;
    BlockTransferStats                      m_activity;
};

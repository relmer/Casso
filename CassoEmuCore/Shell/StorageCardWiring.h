#pragma once

#include "Pch.h"

#include "Shell/MachineBuilder.h"



class BlockDeviceMedia;





////////////////////////////////////////////////////////////////////////////////
//
//  StorageCardWiring
//
//  The machine build's storage devices: the SCSI, ProFile, Sider, 3.5-inch and
//  UniDisk 3.5 cards in their slots, a SmartPort chain on the //c disk port,
//  the //c Plus's internal drive and MIG, and the drive sounds for each.
//  Factored out of MachineBuilder, which calls it at each step.
//
////////////////////////////////////////////////////////////////////////////////

class StorageCardWiring
{
public:
    StorageCardWiring (MachineBuilder & builder, MachineHost & host, MachineBuildServices & services);

    void  WireAppleScsiCard     (const SlotConfig & slot, AppleScsiCard & card);
    void  WireProFileCard       (const SlotConfig & slot, ProFileCard & card);
    void  WireApple35Card       (const SlotConfig & slot, Apple35ControllerCard & card);
    void  WireLironCard         (const SlotConfig & slot, LironCard & card);
    void  WireSiderCard         (const SlotConfig & slot, SiderCard & card);
    void  WireSiderPort         (int slotNumber, SiderCard & card, size_t portIndex, PortConfig & port);
    void  WireDiskPortChain     (Disk2Controller & controller);
    void  WireApple2cPlusDrives (Apple2cPlusDiskPort & port);
    void  WireMig               ();
    void  WireDeviceAudio       ();

    //  Detaches a floppy-size image from a hard disk. Returns true when it
    //  was one, with the reason in `outError`.
    static bool  RejectFloppyImage (BlockDeviceMedia & media, std::wstring & outError);

    //  The Sider drive model for an image of `imageBytes`: the port's model
    //  when the size is its own, and the other model, with a notice, when the
    //  size is the other model's. Fails for any other size, with both sizes in
    //  `outError`.
    static HRESULT  ChooseSiderModel (uint64_t imageBytes, std::string & ioDevice, std::wstring & outNotice, std::wstring & outError);

    //  The size of the drive in a Sider image: the file's size, or for a CHD
    //  file, the size of the data in it.
    static HRESULT  GetSiderImageBytes (IDiskFileIo & fileIo, const std::string & path, uint64_t & outBytes);

    //  For a CHD file, fails with the reason in `outError` when the disk in
    //  it doesn't suit the drive: a Sider card takes a Sider drive, and any
    //  other hard disk takes 512-byte sectors. `driveLabel` is the drive's
    //  label for the message.
    static HRESULT  CheckChdImage (IDiskFileIo & fileIo, const std::string & path, bool isSider, std::string_view driveLabel, std::wstring & outError);

private:
    void  AddChainDrives (const PortConfig & port, SmartPortHost & host, int firstDrive);

    template <typename TCard>
    void  UseCassoFirmware (const SlotConfig & slot, TCard & card, const wchar_t * cardName);

    MachineBuilder        & m_builder;
    MachineHost           & m_host;
    MachineBuildServices  & m_services;
};

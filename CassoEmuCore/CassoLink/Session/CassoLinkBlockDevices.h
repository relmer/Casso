#pragma once

#include "Pch.h"

#include "CassoLink/CassoLinkHost.h"
#include "Devices/Disk/BlockImage.h"
#include "Devices/Disk/CachingBlockStore.h"
#include "Devices/Disk/DosOrderBlockStore.h"
#include "Devices/Disk/IBlockStore.h"
#include "Devices/Disk/Partitions/PartitionLayout.h"
#include "Machines/Apple2/Common/IVolume.h"

class BlockBuffer;
class CassoLinkPartitionIo;
class CassoLinkSession;
struct LinkOperation;
enum class VolumeKind;





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkBlockDevices
//
//  The Apple's ProDOS block devices and SmartPort units over the link, by
//  the block module, as the session's drives from kFirstDrive in the order
//  List found them (FR-191, FR-192). A drive's volume is read through its
//  blocks as an operation touches them, with the blocks cached until the
//  next catalog of its top, and a change writes only the blocks it touched.
//  A 140K device, as each of an Apple ///'s drives is, is read in DOS order
//  through DosOrderBlockStore, as the volume layer reads a 140K volume.
//  A whole device is read to an image or written from one by
//  CassoLinkBlockTransfer. The Apple's label has the device and the block.
//  A Sider's whole drive is listed with its partitions after it, each a
//  separate unit read through CassoLinkPartitionIo, and the slot's ProDOS
//  drives, which are partitions of that drive, are left out. A blank whole
//  drive, with no table and no ProDOS drive in its slot, is listed with no
//  partitions. Any other whole drive with no Sider partition table is left
//  out, and the slot's ProDOS drives are listed.
//
////////////////////////////////////////////////////////////////////////////////

class CassoLinkBlockDevices
{
public:
    static constexpr int  kFirstDrive = 3;

    explicit CassoLinkBlockDevices (CassoLinkSession & session) : m_session (session) {}
    ~CassoLinkBlockDevices ();

    CassoLinkBlockDevices (const CassoLinkBlockDevices &)             = delete;
    CassoLinkBlockDevices & operator= (const CassoLinkBlockDevices &) = delete;

    //  List block devices: the devices the drives are, from now on.
    HRESULT  List    (LinkOperation & operation);

    //  An operation on a drive from kFirstDrive.
    HRESULT  Execute (LinkOperation & operation);

    //  The devices, by drive from kFirstDrive; any thread.
    std::vector<CassoLinkBlockDevice>  GetDevices () const;

    //  The devices forgotten, as a dropped line makes them unknown.
    void     Clear   ();

    //  A device as the Apple's label has it: S5,D1, and its volume.
    static std::string  DescribeDevice (const CassoLinkBlockDevice & device);
    static std::string  DescribePlace  (const CassoLinkBlockDevice & device);

    //  The report of a Sider pull's unread blocks, as the drive's sectors.
    static std::string  DescribeUnreadSectors (const CassoLinkBlockDevice & device, const std::string & file, const std::vector<uint32_t> & blocks);

    //  The block module loaded, as a disk operation overwrites it.
    HRESULT  EnsureModule ();

private:
    //  A device's blocks over the link, as the session's thread reads them.
    class LinkStore : public IBlockStore
    {
    public:
        LinkStore (ICassoLinkBlockIo & io, const CassoLinkBlockDevice & device) : m_io (io), m_device (device) {}

        uint32_t  GetBlockCount () const override { return m_device.blocks; }
        HRESULT   ReadBlocks    (uint32_t first, uint32_t count, std::span<Byte> outBytes) override;
        HRESULT   WriteBlocks   (uint32_t first, std::span<const Byte> bytes) override;
        HRESULT   Commit        () override { return S_OK; }

        //  The device's error in words, for the last failure; empty with none.
        //  GetResult returns ERROR_NOT_READY for a read of a drive with no
        //  disk, and ERROR_READ_FAULT for any other failed read.
        const std::string &  GetError  () const { return m_error; }
        HRESULT              GetResult () const { return m_result; }

    private:
        ICassoLinkBlockIo           & m_io;
        CassoLinkBlockDevice          m_device;
        std::string                   m_error;
        HRESULT                       m_result = S_OK;
    };

    struct Unit
    {
        ~Unit();

        CassoLinkBlockDevice                   device;
        Partition                              partition;               // a Sider partition's, index 0 for any other unit
        std::unique_ptr<CassoLinkPartitionIo>  partitionIo;             // a partition's blocks on its drive
        std::unique_ptr<LinkStore>             store;
        std::unique_ptr<CachingBlockStore>     cache;
        std::unique_ptr<DosOrderBlockStore>    order;
        IBlockStore                          * view        = nullptr;   // order for a 140K device, or cache
        std::unique_ptr<BlockImage>            image;
        std::vector<Byte>                      sectors;                 // a DOS, CP/M or Pascal partition's bytes
        std::unique_ptr<IVolume>               volume;
        bool                                   isBlank     = false;     // a Sider's whole drive with no table
    };

    //  A change to a ProDOS or HFS volume made in a buffer over its blocks,
    //  and to any other volume, in a copy of its bytes.
    using ChangeFn       = std::function<HRESULT (const IVolume & volume, BlockBuffer & buffer)>;
    using SectorChangeFn = std::function<HRESULT (const IVolume & volume, std::vector<Byte> & outNext)>;

    HRESULT  AddSider           (const CassoLinkBlockDevice & drive, const std::vector<CassoLinkBlockDevice> & listed, std::vector<std::unique_ptr<Unit>> & ioUnits);
    HRESULT  FindBlankSize      (const CassoLinkBlockDevice & drive, uint32_t & outBlocks);
    HRESULT  TryReadBlock       (const CassoLinkBlockDevice & drive, uint32_t block, bool & outIsRead);
    HRESULT  FindUnit           (int drive, Unit *& outUnit);
    HRESULT  OpenVolume         (Unit & unit, bool isFresh, VolumeKind & outKind);
    HRESULT  OpenPartition      (Unit & unit, VolumeKind & outKind);
    HRESULT  RunChange          (Unit & unit, const ChangeFn & change, const SectorChangeFn & sectorChange);
    HRESULT  WriteChangedBlocks (Unit & unit, const std::vector<Byte> & next);
    HRESULT  Transfer           (LinkOperation & operation, Unit & unit, bool isRead);
    HRESULT  CheckSource        (LinkOperation & operation, Unit & unit);
    HRESULT  CheckDrive         (LinkOperation & operation, Unit & unit, const std::vector<Byte> & image);
    void     ReportTransfer     (LinkOperation & operation, const Unit & unit, bool isRead, uint32_t done, uint32_t total);
    HRESULT  SendLabel          (const std::string & text);

    ICassoLinkBlockIo &  GetIo (Unit & unit);

    static bool  IsSameBlock (const std::vector<Byte> & a, const std::vector<Byte> & b, uint32_t block);

    CassoLinkSession                     & m_session;
    std::vector<Byte>                      m_module;
    mutable std::mutex                     m_lock;
    std::vector<CassoLinkBlockDevice>      m_devices;      // any thread, under m_lock
    std::vector<std::unique_ptr<Unit>>     m_units;        // the session's thread alone
};

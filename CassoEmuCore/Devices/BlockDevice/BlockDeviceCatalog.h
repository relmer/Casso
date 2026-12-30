#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Device ids of the SmartPort and hard disk cards and drives, as the
//  machine JSON lists them.
//
////////////////////////////////////////////////////////////////////////////////

static constexpr const char *  kpszAppleScsiCardDevice   = "apple-scsi-card";
static constexpr const char *  kpszHd20scDevice          = "hd20sc";
static constexpr const char *  kpszProFileCardDevice     = "profile-card";
static constexpr const char *  kpszProFile5Device        = "profile-5mb";
static constexpr const char *  kpszProFile10Device       = "profile-10mb";
static constexpr const char *  kpszLironCardDevice       = "liron-card";
static constexpr const char *  kpszUniDisk35Device       = "unidisk35";
static constexpr const char *  kpszApple35CardDevice     = "apple35-card";
static constexpr const char *  kpszApple35DriveDevice    = "apple35-drive";
static constexpr const char *  kpszDiskIicDevice         = "disk-iic";
static constexpr const char *  kpszSiderCardDevice       = "sider-card";
static constexpr const char *  kpszSider10Device         = "sider-10mb";
static constexpr const char *  kpszSider20Device         = "sider-20mb";
static constexpr const char *  kpszStockImage            = "stock";

// The Apple ///'s ProFile interface card. It has no firmware, so it isn't in
// the catalog's cards, and its port takes the ProFile drives above.
static constexpr const char *  kpszApple3ProFileCardDevice = "apple3-profile-card";





////////////////////////////////////////////////////////////////////////////////
//
//  BlockCardSpec
//
//  A card's properties, for the configuration and the Machine tab: its
//  firmware's folder and size, how many ports it has and what attaches to
//  them, and the machines that can host it.
//
////////////////////////////////////////////////////////////////////////////////

struct BlockCardSpec
{
    const char                     * device           = nullptr;
    const char                     * label            = nullptr;
    const char                     * firmwareDir      = nullptr;
    size_t                           firmwareSize     = 0;
    const char                     * defaultFirmware  = nullptr;
    int                              portCount        = 0;
    bool                             isChain          = false;
    std::span<const char * const>    drives;
    std::span<const char * const>    hosts;
    bool                             hasCassoFirmware = false;   // runs Casso's block firmware on request or without its ROM
};





////////////////////////////////////////////////////////////////////////////////
//
//  BlockDriveSpec
//
////////////////////////////////////////////////////////////////////////////////

struct BlockDriveSpec
{
    const char  * device        = nullptr;
    const char  * label         = nullptr;
    // Whether the Machine tab offers the drive's real timing switch. No drive
    // has it until there are seek sound samples to go with the delays.
    bool          hasRealTiming = false;
    uint32_t      maxBlocks     = 0;

    //  A drive with a separate controller runs firmware from a ROM under
    //  `Devices/`; null for a drive without one.
    const char  * firmwareDir   = nullptr;
    const char  * firmware      = nullptr;
    size_t        firmwareSize  = 0;
};





////////////////////////////////////////////////////////////////////////////////
//
//  BlockDeviceCatalog
//
//  The SmartPort and hard disk cards and drives Casso emulates.
//
////////////////////////////////////////////////////////////////////////////////

class BlockDeviceCatalog
{
public:
    static constexpr uint32_t  kProDosMaxBlocks = 65535;

    static std::span<const BlockCardSpec>   GetCards  ();
    static std::span<const BlockDriveSpec>  GetDrives ();

    static const BlockCardSpec   * FindCard  (const std::string & device);
    static const BlockDriveSpec  * FindDrive (const std::string & device);

    //  A card with drives to choose: any of the cards above, or the
    //  Apple ///'s ProFile card.
    static const BlockCardSpec   * FindPortCard (const std::string & device);

    //  True when the card can be hosted by the machine, or when the machine
    //  is not one Casso ships, whose hardware Casso cannot judge.
    static bool  CanHost       (const BlockCardSpec & card, const std::string & machineId);
    static bool  AcceptsDrive  (const BlockCardSpec & card, const std::string & drive);

    //  The machines that can host the card, as display names separated by
    //  commas, for an error or a tip.
    static std::string  GetHostList (const BlockCardSpec & card);

    static const char *  GetMachineLabel (const std::string & machineId);
};

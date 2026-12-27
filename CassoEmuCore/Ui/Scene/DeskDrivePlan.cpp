#include "Pch.h"

#include "Ui/Scene/DeskDrivePlan.h"

#include "Core/MachineConfig.h"
#include "Devices/BlockDevice/BlockDeviceCatalog.h"
#include "Devices/Disk/DriveImageRule.h"





////////////////////////////////////////////////////////////////////////////////
//
//  GetClass
//
////////////////////////////////////////////////////////////////////////////////

DeskDriveClass DeskDrivePlan::GetClass (DeskDriveModel model)
{
    return (model == DeskDriveModel::HardDisk20SC || model == DeskDriveModel::ProFile || model == DeskDriveModel::Sider) ? DeskDriveClass::HardDisk
                                                                                                                          : DeskDriveClass::Floppy;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetReceivingKind
//
//  No default arm, so a model added without a kind is a compiler warning
//  and fails the sweep in DriveImageRuleTests.
//
////////////////////////////////////////////////////////////////////////////////

ReceivingDriveKind DeskDrivePlan::GetReceivingKind (DeskDriveModel model)
{
    switch (model)
    {
        case DeskDriveModel::DiskII:        return ReceivingDriveKind::Floppy525;
        case DeskDriveModel::Disk2c:        return ReceivingDriveKind::Floppy525;
        case DeskDriveModel::UniDisk35:     return ReceivingDriveKind::UniDisk35;
        case DeskDriveModel::Apple35Drive:  return ReceivingDriveKind::Apple35;
        case DeskDriveModel::Apple35Plus:   return ReceivingDriveKind::Apple35;
        case DeskDriveModel::HardDisk20SC:  return ReceivingDriveKind::HardDisk;
        case DeskDriveModel::ProFile:       return ReceivingDriveKind::HardDisk;
        case DeskDriveModel::Sider:         return ReceivingDriveKind::HardDisk;
        case DeskDriveModel::Disk3:         return ReceivingDriveKind::Floppy525;
        case DeskDriveModel::Apple3Body:    return ReceivingDriveKind::Floppy525;
    }

    return ReceivingDriveKind::Floppy525;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetCaseWidthMm
//
//  The width of each desk model's case, from its CAD script.
//
////////////////////////////////////////////////////////////////////////////////

float DeskDrivePlan::GetCaseWidthMm (DeskDriveModel model)
{
    float  width = 0.0f;



    switch (model)
    {
        case DeskDriveModel::DiskII:       width = 156.0f; break;
        case DeskDriveModel::Disk2c:       width = 152.0f; break;
        case DeskDriveModel::UniDisk35:    width = 121.0f; break;
        case DeskDriveModel::Apple35Drive: width = 121.0f; break;
        case DeskDriveModel::Apple35Plus:  width = 121.0f; break;
        case DeskDriveModel::HardDisk20SC: width = 245.0f; break;
        case DeskDriveModel::ProFile:      width = 439.0f; break;
        case DeskDriveModel::Sider:        width = 86.0f;  break;
        case DeskDriveModel::Disk3:        width = 159.9f; break;
        case DeskDriveModel::Apple3Body:   width = 444.5f; break;
    }

    return width;
}





////////////////////////////////////////////////////////////////////////////////
//
//  IsOnDesk
//
////////////////////////////////////////////////////////////////////////////////

bool DeskDrivePlan::IsOnDesk (DeskClassPlace place, size_t count, size_t mostByDefault)
{
    return place == DeskClassPlace::Desk || (place == DeskClassPlace::Auto && count <= mostByDefault);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Place
//
////////////////////////////////////////////////////////////////////////////////

std::vector<DeskDrivePlacement> DeskDrivePlan::Place (const std::vector<DeskDrive> & drives,
                                                      DeskClassPlace                 floppies,
                                                      DeskClassPlace                 hardDisks,
                                                      float                          monitorWidthMm,
                                                      bool                           floppyPairBeside,
                                                      DeskDriveSpot                  proFileSpot,
                                                      bool                           hideApple3Case)
{
    std::vector<DeskDrivePlacement>  out;
    std::vector<DeskDrive>           floppy;
    std::vector<DeskDrive>           hard;
    bool                             floppyOnDesk = false;
    bool                             hardOnDesk   = false;
    bool                             wideHardDisk = false;
    bool                             diskIiPair   = false;
    bool                             isApple3     = false;
    bool                             hasBody      = false;
    size_t                           mostOnDesk   = kMostOnDeskByDefault;



    isApple3 = std::any_of (drives.begin(), drives.end(), [] (const DeskDrive & drive) { return drive.model == DeskDriveModel::Apple3Body; });
    hasBody  = isApple3 && !hideApple3Case;

    if (isApple3)
    {
        mostOnDesk = hasBody ? kMostBesideApple3 : kMostWithoutCase;
    }

    for (const DeskDrive & drive : drives)
    {
        // The Apple /// goes under the monitor, and it stands in for its
        // built-in drive, which is a separate Disk /// while the case is
        // hidden.
        if (drive.model == DeskDriveModel::Apple3Body)
        {
            if (hasBody)
            {
                out.push_back ({ drive, DeskDriveSpot::UnderMonitor, 0 });
            }

            continue;
        }

        if (hasBody && drive.builtIn)
        {
            continue;
        }

        (GetClass (drive.model) == DeskDriveClass::Floppy ? floppy : hard).push_back (drive);
    }

    floppyOnDesk = !floppy.empty() && IsOnDesk (floppies, floppy.size(), mostOnDesk);
    hardOnDesk   = !hard.empty()   && hardDisks == DeskClassPlace::Desk;
    wideHardDisk = !isApple3 && hardOnDesk && hard.size() == 1 && GetCaseWidthMm (hard[0].model) >= monitorWidthMm - kUnderMonitorSlackMm;

    if (isApple3 && hardDisks != DeskClassPlace::Bar)
    {
        // One ProFile is on the Apple ///, level 1 of the stack under the
        // monitor, or on the desk while the case is hidden. More of them go
        // beside it.
        if (proFileSpot == DeskDriveSpot::UnderMonitor && hard.size() == 1)
        {
            out.push_back ({ hard[0], DeskDriveSpot::UnderMonitor, hasBody ? 1 : 0 });
        }
        else
        {
            Stack (out, hard, (proFileSpot == DeskDriveSpot::DriveBar) ? DeskDriveSpot::DriveBar : DeskDriveSpot::LeftStack);
        }
    }
    else if (wideHardDisk)
    {
        out.push_back ({ hard[0], DeskDriveSpot::UnderMonitor, 0 });
    }
    else if (hardOnDesk)
    {
        Stack (out, hard, DeskDriveSpot::LeftStack);
    }
    else
    {
        Stack (out, hard, DeskDriveSpot::DriveBar);
    }

    // The scene draws a pair under the monitor as its Disk II pair, so a
    // pair with another drive in it, such as the //c Plus's 3.5-inch drive
    // and a Disk IIc, goes beside the monitor.
    diskIiPair = floppy.size() == 2 && IsPairDrive (floppy[0]) && IsPairDrive (floppy[1]);

    if (!floppyOnDesk)
    {
        Stack (out, floppy, DeskDriveSpot::DriveBar);
    }
    else if (isApple3 || wideHardDisk || !diskIiPair || floppyPairBeside)
    {
        Stack (out, floppy, DeskDriveSpot::RightStack);
    }
    else
    {
        for (size_t i = 0; i < floppy.size(); i++)
        {
            out.push_back ({ floppy[i], DeskDriveSpot::UnderMonitor, (int) i });
        }
    }

    return out;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DeskDrivePlan::HasDiskIiPairUnderMonitor
//
////////////////////////////////////////////////////////////////////////////////

bool DeskDrivePlan::HasDiskIiPairUnderMonitor (const std::vector<DeskDrivePlacement> & plan)
{
    int  count = 0;



    for (const DeskDrivePlacement & placed : plan)
    {
        count += (placed.spot == DeskDriveSpot::UnderMonitor && IsMainDiskII (placed.drive)) ? 1 : 0;
    }

    return count == 2;
}





////////////////////////////////////////////////////////////////////////////////
//
//  IsDiskII
//
////////////////////////////////////////////////////////////////////////////////

bool DeskDrivePlan::IsDiskII (DeskDriveModel model)
{
    return model == DeskDriveModel::DiskII || model == DeskDriveModel::Disk2c || model == DeskDriveModel::Disk3;
}





////////////////////////////////////////////////////////////////////////////////
//
//  IsMainDiskII
//
////////////////////////////////////////////////////////////////////////////////

bool DeskDrivePlan::IsMainDiskII (const DeskDrive & drive)
{
    constexpr int  kMainSlot = 6;



    return IsDiskII (drive.model) && drive.slot == kMainSlot;
}





////////////////////////////////////////////////////////////////////////////////
//
//  IsPairDrive
//
////////////////////////////////////////////////////////////////////////////////

bool DeskDrivePlan::IsPairDrive (const DeskDrive & drive)
{
    constexpr int  kPairCount = 2;



    return IsMainDiskII (drive) && drive.drive < kPairCount;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetMountDrive
//
////////////////////////////////////////////////////////////////////////////////

DeskDrive DeskDrivePlan::GetMountDrive (const DeskDrive & drive)
{
    DeskDrive  mount = drive;



    if (mount.model == DeskDriveModel::Apple3Body)
    {
        mount.model = DeskDriveModel::Disk3;
    }

    return mount;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Stack
//
//  The widest case at level 0, the bottom; drives of one width are in the
//  order given. On the desk, the towers share the level above the rest and
//  stand side by side.
//
////////////////////////////////////////////////////////////////////////////////

void DeskDrivePlan::Stack (std::vector<DeskDrivePlacement> & out, const std::vector<DeskDrive> & drives, DeskDriveSpot spot)
{
    std::vector<DeskDrive>  sorted = drives;
    bool                    onDesk = spot == DeskDriveSpot::LeftStack || spot == DeskDriveSpot::RightStack;
    int                     level  = 0;



    std::stable_sort (sorted.begin(), sorted.end(), [] (const DeskDrive & a, const DeskDrive & b)
    {
        return GetCaseWidthMm (a.model) > GetCaseWidthMm (b.model);
    });

    for (const DeskDrive & drive : sorted)
    {
        if (!onDesk || !IsTower (drive.model))
        {
            out.push_back ({ drive, spot, level++ });
        }
    }

    for (const DeskDrive & drive : sorted)
    {
        if (onDesk && IsTower (drive.model))
        {
            out.push_back ({ drive, spot, level });
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  IsTower
//
////////////////////////////////////////////////////////////////////////////////

bool DeskDrivePlan::IsTower (DeskDriveModel model)
{
    return model == DeskDriveModel::Sider;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetCompactPlaces
//
////////////////////////////////////////////////////////////////////////////////

void DeskDrivePlan::GetCompactPlaces (const std::vector<DeskDrive> & drives, DeskClassPlace & outFloppies, DeskClassPlace & outHardDisks)
{
    bool  beyondDiskIi = std::any_of (drives.begin(), drives.end(), [] (const DeskDrive & drive) { return !IsPairDrive (drive) && drive.model != DeskDriveModel::Apple3Body; });



    outFloppies  = beyondDiskIi ? DeskClassPlace::Bar : DeskClassPlace::Desk;
    outHardDisks = outFloppies;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ParsePlace
//
////////////////////////////////////////////////////////////////////////////////

DeskClassPlace DeskDrivePlan::ParsePlace (const std::string & text)
{
    return (text == "desk") ? DeskClassPlace::Desk : (text == "bar") ? DeskClassPlace::Bar : DeskClassPlace::Auto;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FormatPlace
//
////////////////////////////////////////////////////////////////////////////////

const char * DeskDrivePlan::FormatPlace (DeskClassPlace place)
{
    return (place == DeskClassPlace::Desk) ? "desk" : (place == DeskClassPlace::Bar) ? "bar" : "auto";
}





////////////////////////////////////////////////////////////////////////////////
//
//  Collect
//
////////////////////////////////////////////////////////////////////////////////

std::vector<DeskDrive> DeskDrivePlan::Collect (const MachineConfig & config, int diskIiCount, DeskDriveModel floppyModel)
{
    std::vector<DeskDrive>  out;
    int                     chainFirst = 0;
    bool                    hasInner35 = false;
    bool                    isC        = floppyModel == DeskDriveModel::Disk2c;
    bool                    hasBuiltIn = false;



    for (const PortConfig & port : config.ports)
    {
        hasInner35 = hasInner35 || (port.name == "internal" && port.device == kpszApple35DriveDevice);
    }

    // The //c's and the Apple ///'s drive 1 is built in; the //c Plus's
    // built-in drive is its 3.5-inch drive, so both of its 5.25-inch drives
    // are on the port.
    hasBuiltIn = (isC && !hasInner35) || floppyModel == DeskDriveModel::Disk3;

    for (int i = 0; i < diskIiCount; i++)
    {
        out.push_back ({ floppyModel, 6, i, hasBuiltIn && i == 0, hasInner35 });
    }

    // The Apple /// itself is the desk model of its built-in drive.
    if (floppyModel == DeskDriveModel::Disk3 && diskIiCount > 0)
    {
        out.push_back ({ DeskDriveModel::Apple3Body, 6, 0, true });
    }

    AddSecondDiskIiCards (out, config);

    if (hasInner35)
    {
        out.push_back ({ DeskDriveModel::Apple35Plus, 0, 0 });
        chainFirst = 1;
    }

    for (const PortConfig & port : config.ports)
    {
        for (size_t i = 0; i < port.chain.size(); i++)
        {
            const std::string  & device = port.chain[i].device;
            int                  drive  = chainFirst + (int) i;



            if (device == kpszUniDisk35Device)
            {
                out.push_back ({ DeskDriveModel::UniDisk35, 0, drive });
            }
            else if (device == kpszApple35DriveDevice)
            {
                out.push_back ({ DeskDriveModel::Apple35Drive, 0, drive });
            }
        }
    }

    for (const SlotConfig & slot : config.slots)
    {
        if (!slot.enabled || (BlockDeviceCatalog::FindCard (slot.device) == nullptr && slot.device != kpszApple3ProFileCardDevice))
        {
            continue;
        }

        for (size_t i = 0; i < slot.ports.size(); i++)
        {
            const std::string  & device = slot.ports[i].device;



            if (device == kpszHd20scDevice)
            {
                out.push_back ({ DeskDriveModel::HardDisk20SC, slot.slot, (int) i });
            }
            else if (device == kpszProFile5Device || device == kpszProFile10Device)
            {
                out.push_back ({ DeskDriveModel::ProFile, slot.slot, (int) i });
            }
            else if (device == kpszSider10Device || device == kpszSider20Device)
            {
                out.push_back ({ DeskDriveModel::Sider, slot.slot, (int) i });
            }
            else if (device == kpszUniDisk35Device)
            {
                out.push_back ({ DeskDriveModel::UniDisk35, slot.slot, (int) i });
            }
            else if (device == kpszApple35DriveDevice)
            {
                out.push_back ({ DeskDriveModel::Apple35Drive, slot.slot, (int) i });
            }
        }
    }

    return out;
}





////////////////////////////////////////////////////////////////////////////////
//
//  AddSecondDiskIiCards
//
//  The drives of each turned-on Disk II card after the main one, and the slot
//  in every Disk II drive's label when there is one.
//
////////////////////////////////////////////////////////////////////////////////

void DeskDrivePlan::AddSecondDiskIiCards (std::vector<DeskDrive> & out, const MachineConfig & config)
{
    int     mainSlot  = config.GetDiskIiSlot();
    size_t  mainCount = out.size();
    bool    hasSecond = false;



    for (const SlotConfig & slot : config.slots)
    {
        if (!slot.enabled || slot.device != kpszDiskIiDevice || slot.slot == mainSlot)
        {
            continue;
        }

        hasSecond = true;

        for (int drive = 0; drive < kDiskIiPortCount; drive++)
        {
            if (config.IsDiskDriveAttached (slot.slot, drive))
            {
                out.push_back ({ DeskDriveModel::DiskII, slot.slot, drive, false, false, slot.slot });
            }
        }
    }

    for (size_t i = 0; hasSecond && i < mainCount; i++)
    {
        out[i].labelSlot = mainSlot;
    }
}

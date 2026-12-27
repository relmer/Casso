#pragma once

#include "Pch.h"

struct MachineConfig;
enum class ReceivingDriveKind;





//  The drive models the desk and the drive bar draw.
enum class DeskDriveModel
{
    DiskII,
    Disk2c,          // the //c's drive, built in or external, and the //c Plus's
    UniDisk35,
    Apple35Drive,
    Apple35Plus,     // the //c Plus's built-in drive, drawn as an Apple 3.5 Drive
    HardDisk20SC,
    ProFile,
    Sider,
    Disk3,           // the Apple ///'s drives: its built-in drive and the Disk /// drives
    Apple3Body,      // the Apple /// itself, drawn for its built-in drive

    //  Not a model. It bounds a sweep over the models, so the test of each
    //  model's images fails to compile when a model is added. Keep it last.
    Count,
};

//  The two classes the desk places as a whole.
enum class DeskDriveClass
{
    Floppy,
    HardDisk,
};

//  Where a class goes, from the drives' right-click menu. Auto puts the hard
//  disks on the drive bar, and puts the floppies there when there are more
//  than two of them and on the desk otherwise.
enum class DeskClassPlace
{
    Auto,
    Desk,
    Bar,
};

//  Where one drive goes.
enum class DeskDriveSpot
{
    UnderMonitor,
    LeftStack,
    RightStack,
    DriveBar,
};





////////////////////////////////////////////////////////////////////////////////
//
//  DeskDrive
//
//  One drive of the machine: its model and its address, the card's slot (0
//  for the //c disk port) and the drive on the card (a drive number, a SCSI
//  ID or a chain position).
//
////////////////////////////////////////////////////////////////////////////////

struct DeskDrive
{
    DeskDriveModel  model     = DeskDriveModel::DiskII;
    int             slot      = 0;
    int             drive     = 0;

    //  The //c's drive 1, soldered in.
    bool            builtIn   = false;

    //  A 5.25-inch drive on the //c Plus's disk port, behind its built-in
    //  3.5-inch drive.
    bool            onPort    = false;

    //  The card's slot for the label of a Disk II drive on a machine with two
    //  Disk II cards, and 0 on any other. It is `slot` for a second card,
    //  while the main card's drives are slot 6 whichever slot it is in.
    int             labelSlot = 0;

    bool  operator== (const DeskDrive & other) const = default;
};


struct DeskDrivePlacement
{
    DeskDrive      drive;
    DeskDriveSpot  spot  = DeskDriveSpot::DriveBar;

    //  In a stack and on the drive bar, 0 is the bottom; drives at one level
    //  of a stack stand side by side. Under the monitor, 0 is the left drive
    //  and 1 the right.
    int            level = 0;
};





////////////////////////////////////////////////////////////////////////////////
//
//  DeskDrivePlan
//
//  Where each of a machine's drives goes, from the two classes' settings:
//
//    - A class of more than two drives goes on the drive bar unless it is
//      set to the desk; a class set to the drive bar goes there whatever
//      its size.
//    - On the desk, each class is one stack, the widest case at the bottom
//      and the narrowest on top. Towers share the stack's top level, side
//      by side.
//    - A single hard disk at least as wide as the monitor, less a few
//      millimeters, goes under it, and the floppies stack on the right.
//    - Otherwise two floppies sit side by side under the monitor, or stack
//      on the right with `floppyPairBeside`, and the hard disks stack on the
//      left.
//    - The Apple /// goes under the monitor, and its floppies stack on
//      the right. With its case hidden, its built-in drive is one of them.
//    - A single floppy, or more than two, stacks on the right, the hard
//      disks on the left, and nothing is under the monitor.
//
////////////////////////////////////////////////////////////////////////////////

class DeskDrivePlan
{
public:
    static constexpr float   kUnderMonitorSlackMm = 10.0f;

    //  How many floppy drives are on the desk rather than the drive bar when
    //  the user hasn't chosen. The Apple ///'s Disk /// drives are one stack
    //  beside it.
    static constexpr size_t  kMostOnDeskByDefault = 2;
    static constexpr size_t  kMostBesideApple3    = 3;
    static constexpr size_t  kMostWithoutCase     = 4;

    static DeskDriveClass      GetClass         (DeskDriveModel model);
    static float               GetCaseWidthMm   (DeskDriveModel model);
    static bool                IsOnDesk         (DeskClassPlace place, size_t count, size_t mostByDefault = kMostOnDeskByDefault);
    static bool                IsDiskII         (DeskDriveModel model);

    //  A drive of the main Disk II card, or a //c family 5.25-inch drive: the
    //  pair with the Disk II widgets, the name strips and the scene's drive
    //  models. A second card's drives are placed and labeled one by one, as
    //  the 3.5-inch drives are.
    static bool                IsMainDiskII     (const DeskDrive & drive);

    //  Whether the drive is one of the scene's pair of drives. The
    //  Apple ///'s drives 3 and 4 are main drives that are placed one by one.
    static bool                IsPairDrive      (const DeskDrive & drive);

    //  The drive a disk goes in: the Apple ///'s built-in drive for the desk's
    //  Apple ///, and `drive` for any other.
    static DeskDrive           GetMountDrive    (const DeskDrive & drive);

    //  A drive that stands upright, so a second one goes beside it rather
    //  than on top.
    static bool                IsTower          (DeskDriveModel model);

    //  The images the model mounts, as the picker and a drop check them.
    static ReceivingDriveKind  GetReceivingKind (DeskDriveModel model);

    //  "auto", "desk" or "bar", as the global preferences store a class's
    //  place; anything else is Auto.
    static DeskClassPlace  ParsePlace     (const std::string & text);
    static const char *    FormatPlace    (DeskClassPlace place);

    //  The machine's drives: `diskIiCount` 5.25-inch drives of `floppyModel`
    //  in slot 6, a second Disk II card's drives, the //c Plus's built-in
    //  drive and the //c disk port's chain, and the drives on the enabled
    //  storage cards' ports.
    static std::vector<DeskDrive>  Collect (const MachineConfig & config, int diskIiCount, DeskDriveModel floppyModel);

    //  `proFileSpot` is where a ProFile on the Apple /// goes: on the machine
    //  for UnderMonitor, beside it for LeftStack, or on the drive bar.
    //  With `hideApple3Case`, the Apple /// itself is not in the plan.
    static std::vector<DeskDrivePlacement>  Place (const std::vector<DeskDrive> & drives,
                                                   DeskClassPlace                 floppies,
                                                   DeskClassPlace                 hardDisks,
                                                   float                          monitorWidthMm,
                                                   bool                           floppyPairBeside = false,
                                                   DeskDriveSpot                  proFileSpot      = DeskDriveSpot::UnderMonitor,
                                                   bool                           hideApple3Case   = false);

    //  Whether `plan` has two Disk II drives under the monitor.
    static bool  HasDiskIiPairUnderMonitor (const std::vector<DeskDrivePlacement> & plan);

    //  The classes' places in the compact themes, whose drive band has the
    //  Disk II widgets or the drive bar: both classes on the bar when the
    //  machine has a drive other than its Disk II drives, and otherwise on
    //  the desk, which in a compact theme is the band's Disk II widgets.
    static void  GetCompactPlaces (const std::vector<DeskDrive> & drives, DeskClassPlace & outFloppies, DeskClassPlace & outHardDisks);

private:
    static void  AddSecondDiskIiCards (std::vector<DeskDrive> & out, const MachineConfig & config);
    static void  Stack                (std::vector<DeskDrivePlacement> & out, const std::vector<DeskDrive> & drives, DeskDriveSpot spot);
};

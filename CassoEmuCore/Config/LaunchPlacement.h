#pragma once

#include "Pch.h"

#include "Config/StockMachines.h"
#include "Core/MachineConfig.h"

class IDiskFileIo;
struct ImageClass;





////////////////////////////////////////////////////////////////////////////////
//
//  LaunchImageKind
//
//  Which drive a temporary machine boots an image from.
//
//  Floppy525       A Disk II image: .dsk, .do, .po, .woz, .nib, .nb2, or a
//                  2IMG file of a 5.25-inch disk.
//  ThirteenSector  A .d13, also in drive 1, with the 13-sector ROM.
//  FloppyBlocks    A 140K, 400K or 800K block image, or a WOZ image of a
//                  3.5-inch disk, for a UniDisk 3.5 or an Apple 3.5 Drive.
//                  The SCSI card's drive detaches an image of these sizes.
//  HardDisk        Any other block count, for the SCSI card.
//  Unsupported     Anything else.
//
////////////////////////////////////////////////////////////////////////////////

enum class LaunchImageKind
{
    Unsupported,
    Floppy525,
    ThirteenSector,
    FloppyBlocks,
    HardDisk,
};





////////////////////////////////////////////////////////////////////////////////
//
//  DiskImageFacts
//
//  An image's kind and block count, from ImageClassifier's reading of its
//  extension, length and header.
//
////////////////////////////////////////////////////////////////////////////////

struct DiskImageFacts
{
    LaunchImageKind  kind   = LaunchImageKind::Unsupported;
    uint32_t         blocks = 0;

    bool  IsFloppy525 () const { return kind == LaunchImageKind::Floppy525 || kind == LaunchImageKind::ThirteenSector; }

    //  `extension` includes the dot. `head` is the file's first bytes, up to
    //  ImageClassifier::kHeadBytes.
    static DiskImageFacts  FromHeader (std::wstring_view extension, uint64_t fileBytes, std::span<const Byte> head);
    static DiskImageFacts  Read       (IDiskFileIo & fileIo, const std::string & path);

private:
    static DiskImageFacts  FromClass  (const ImageClass & imageClass);
};





////////////////////////////////////////////////////////////////////////////////
//
//  LaunchPlan
//
//  config      The machine to boot, with a block image on its drive. A
//              temporary copy has `isTemporary` set.
//  disk1Path   Drive 1's image, for a 5.25-inch or 13-sector image.
//  disk2Path   Drive 2's image, from PlaceSecond.
//  addedSlots  The slots of cards added to the copy. ResolveFirmware looks
//              up their firmware.
//  removed     The cards the copy's added cards replaced, such as "the SCSI
//              card in slot 7".
//  refusal     Why the machine can't open the image; empty when it can.
//
////////////////////////////////////////////////////////////////////////////////

struct LaunchPlan
{
    MachineConfig              config;
    std::string                disk1Path;
    std::string                disk2Path;
    std::vector<int>           addedSlots;
    std::vector<std::wstring>  removed;
    std::wstring               refusal;

    bool  IsRefused () const { return !refusal.empty(); }
};





////////////////////////////////////////////////////////////////////////////////
//
//  MachineFit
//
//  AsIs            A drive the machine has takes the image.
//  NeedsAdditions  A temporary copy of the machine, with cards or drives
//                  added, takes the image.
//  CantBoot        No setup of the machine boots the image.
//
////////////////////////////////////////////////////////////////////////////////

enum class MachineFit
{
    AsIs,
    NeedsAdditions,
    CantBoot,
};





////////////////////////////////////////////////////////////////////////////////
//
//  MachineCheck
//
//  fit      Whether the machine takes the image.
//  added    What a temporary copy adds, such as "a 3.5-inch drive and
//           controller in slot 7"; empty unless NeedsAdditions.
//  removed  The cards the additions replace.
//  warning  The line beside the machine in the picker; empty for AsIs.
//
////////////////////////////////////////////////////////////////////////////////

struct MachineCheck
{
    MachineFit                 fit = MachineFit::CantBoot;
    std::vector<std::wstring>  added;
    std::vector<std::wstring>  removed;
    std::wstring               warning;
};





////////////////////////////////////////////////////////////////////////////////
//
//  LaunchPlacement
//
//  Where a saved machine, or a temporary copy of it, mounts an image, and
//  what the copy gains to mount it.
//
////////////////////////////////////////////////////////////////////////////////

class LaunchPlacement
{
public:
    static constexpr int  kBootSlot      = 7;
    static constexpr int  kDiskIiSlot    = 6;
    static constexpr int  kMinimumRamK   = 64;

    //  A temporary copy of the machine, with the cards and drives the image
    //  requires added.
    static LaunchPlan    Place     (const DiskImageFacts  & facts,
                                    const std::string     & imagePath,
                                    const StockMachine    & machine,
                                    const MachineConfig   & savedConfig);

    //  Adds a second 5.25-inch image to a plan from Place, in drive 2. A
    //  machine without a drive 2 gets one. When the image can't go there, the
    //  plan has a refusal in place of its config.
    static void          PlaceSecond (LaunchPlan            & plan,
                                      const DiskImageFacts  & facts,
                                      const std::string     & imagePath,
                                      const StockMachine    & machine);

    //  The saved machine with the image on a drive it has. Nothing is added.
    static LaunchPlan    PlaceAsIs (const DiskImageFacts  & facts,
                                    const std::string     & imagePath,
                                    const StockMachine    & machine,
                                    const MachineConfig   & savedConfig);

    static MachineCheck  Check     (const DiskImageFacts  & facts,
                                    const std::string     & imagePath,
                                    const StockMachine    & machine,
                                    const MachineConfig   & savedConfig);

    //  The picker's checkbox for a temporary copy.
    static std::wstring  FormatTemporaryLabel (const MachineCheck & check, const StockMachine & machine);

    //  The picker's note beside a machine once its temporary copy is chosen;
    //  empty when the copy adds nothing.
    static std::wstring  FormatAddingNote     (const MachineCheck & check);

    //  Looks up the firmware of the cards the plan added and of the drives
    //  on the disk port, which the stock config's load didn't include.
    static HRESULT     ResolveFirmware (LaunchPlan                                & plan,
                                        const std::string                         & machineId,
                                        const std::vector<fs::path>               & searchPaths,
                                        const MachineConfigLoader::FileResolver   & resolver,
                                        std::string                               & outError);

private:
    static bool                       TryAddDrive2      (MachineConfig & config, const StockMachine & machine);
    static void                       PlaceOnPort       (LaunchPlan & plan, const DiskImageFacts & facts, const std::string & imagePath, std::wstring & outReason);
    static void                       PlaceOnCard       (LaunchPlan & plan, const DiskImageFacts & facts, const std::string & imagePath, const StockMachine & machine, std::wstring & outReason);
    static SlotConfig               & PutCardInBootSlot (LaunchPlan & plan, const char * device, bool is6502);
    static void                       AddLanguageCard   (MachineConfig & config);
    static bool                       EnableDiskIi      (MachineConfig & config);
    static void                       PlaceDisk525AsIs  (LaunchPlan & plan, const std::string & imagePath, const StockMachine & machine, std::wstring & outReason);
    static void                       PlaceBlocksAsIs   (LaunchPlan & plan, const DiskImageFacts & facts, const std::string & imagePath, const StockMachine & machine, std::wstring & outReason);
    static int                        FindEnabledSlot   (const MachineConfig & config, const char * device);
    static bool                       HasDiskPortDrive  (const MachineConfig & config, const char * device, size_t & outPosition);
    static std::vector<std::wstring>  ListAdditions     (const DiskImageFacts & facts, const StockMachine & machine, const MachineConfig & savedConfig, const LaunchPlan & copy);
    static std::wstring               JoinList          (const std::vector<std::wstring> & items);
};

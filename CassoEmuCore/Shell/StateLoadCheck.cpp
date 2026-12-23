#include "Pch.h"

#include "Shell/StateLoadCheck.h"

#include "Core/MachineConfig.h"
#include "Core/Prng.h"
#include "Devices/Disk/DiskImageStore.h"
#include "Devices/Disk/MemoryImageFileIo.h"
#include "Shell/HeadlessMachineFactory.h"
#include "Shell/MachineBuilder.h"
#include "Shell/MachineHost.h"
#include "Shell/MachineStateFile.h"
#include "Shell/MachineStorage.h"





////////////////////////////////////////////////////////////////////////////////
//
//  StateLoadCheck::Run
//
//  The debugger can have changed the running machine's ROM, and the machine
//  built here has the ROM files' bytes. The running machine is checked first,
//  and when only it matches the state, nothing more can be checked.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT StateLoadCheck::Run (
    const MachineConfig         & config,
    const MachineStateContents  & contents,
    const MachineHost           * running,
    MachineStateError           & outError)
{
    HRESULT                          hr       = S_OK;
    MachineConfig                    built    = RemoveImages (config);
    MemoryImageFileIo                noFiles  { std::string(), {} };
    std::unique_ptr<MachineHost>     machine  = std::make_unique<MachineHost>();
    MachineBuildServices             services;
    std::unique_ptr<MachineBuilder>  builder  = std::make_unique<MachineBuilder> (*machine, services);
    bool                             isBuilt  = false;
    bool                             isSame   = false;



    if (running != nullptr)
    {
        hr = MachineStateFile::Check (*running, contents, outError);
        CHR (hr);
    }

    machine->SetPrng               (std::make_unique<Prng> (HeadlessMachineFactory::kDefaultSeed));
    machine->SetVideoTiming        (std::make_unique<VideoTiming>());
    machine->SetCurrentMachineName (contents.machineName);
    machine->GetStorage().SetBlockMediaFileIo (&noFiles);
    machine->GetConfig() = built;

    hr      = builder->Build (built);
    isBuilt = SUCCEEDED (hr);
    BAIL_OUT_IF (!isBuilt && running != nullptr, S_OK);
    CHRF (hr, outError = MachineStateFile::MakeError ("machine not opened", "The machine that saved the state could not be opened with the cards it was saved with."));

    isSame = machine->HasRomIdentity (contents.romIdentity);
    BAIL_OUT_IF (!isSame && running != nullptr, S_OK);

    machine->GetDiskStore().SetFlushSink ([] (const std::string &, const std::vector<Byte> &) { return S_OK; });
    machine->GetOutputMute().SetMuted (true);

    hr = Load (*machine, contents, outError);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  StateLoadCheck::Load
//
//  A state from before disk images were in it loads over the disks in the
//  drives, which this machine doesn't have, so only its ROMs and 5.25-inch
//  disks are checked.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT StateLoadCheck::Load (
    MachineHost                 & machine,
    const MachineStateContents  & contents,
    MachineStateError           & outError)
{
    HRESULT                     hr      = S_OK;
    bool                        hasAll  = true;
    std::vector<RestoredImage>  images;



    hr = MachineStateFile::Check (machine, contents, outError);
    CHR (hr);

    for (const SavedImage & image : contents.images)
    {
        hasAll = hasAll && machine.GetStorage().FindImageDrive (image.kind == SavedImageKind::HardDisk, image.slot, image.drive) != nullptr;
    }

    BAIL_OUT_IF (!contents.hasImages || !hasAll, S_OK);

    hr = MachineStateFile::Apply (machine, RemoveFiles (contents), images, outError);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  StateLoadCheck::RemoveImages
//
//  The config with an empty drive in place of each disk image.
//
////////////////////////////////////////////////////////////////////////////////

MachineConfig StateLoadCheck::RemoveImages (const MachineConfig & config)
{
    MachineConfig  result = config;



    RemoveImages (result.ports);

    for (SlotConfig & slot : result.slots)
    {
        RemoveImages (slot.ports);
    }

    return result;
}





////////////////////////////////////////////////////////////////////////////////
//
//  StateLoadCheck::RemoveImages
//
////////////////////////////////////////////////////////////////////////////////

void StateLoadCheck::RemoveImages (std::vector<PortConfig> & ports)
{
    for (PortConfig & port : ports)
    {
        port.image.clear();
        RemoveImages (port.chain);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  StateLoadCheck::RemoveFiles
//
//  The state's disks with no file behind them, so the load reads and writes
//  no disk image file. A hard disk's path is also in the machine's state, so
//  it is in the result, and no file is there for the machine built here.
//
////////////////////////////////////////////////////////////////////////////////

MachineStateContents StateLoadCheck::RemoveFiles (const MachineStateContents & contents)
{
    MachineStateContents  result = contents;



    for (SavedDisk & disk : result.disks)
    {
        disk.path               = std::format ("state-check-s{}d{}", disk.slot, disk.drive + 1);
        disk.identity           = {};
        disk.hasUnflushedWrites = false;
    }

    for (SavedImage & image : result.images)
    {
        image.identity           = {};
        image.hasUnflushedWrites = false;
    }

    return result;
}

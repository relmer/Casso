#include "Pch.h"

#include "Shell/MachineStorage.h"
#include "Shell/ScratchReplayMachine.h"

#include "Core/Prng.h"
#include "Devices/Disk/DiskImage.h"
#include "Shell/HeadlessMachineFactory.h"
#include "Shell/MachineHost.h"
#include "Debugger/Reverse/ReplayDiskCopier.h"
#include "Debugger/Reverse/Replayer.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ScratchReplayMachine::~ScratchReplayMachine
//
////////////////////////////////////////////////////////////////////////////////

ScratchReplayMachine::~ScratchReplayMachine()
{
    Release();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ScratchReplayMachine::SetMachine
//
//  Without the disk images. MountDisks puts copies of the running machine's
//  disks in the drives, and attaching the files here could reserve one that
//  the running machine is about to attach.
//
////////////////////////////////////////////////////////////////////////////////

void ScratchReplayMachine::SetMachine (
    const MachineConfig  & config,
    const std::wstring   & name)
{
    std::lock_guard<std::mutex>  held (m_configLock);



    m_config = config;
    m_config.RemoveDiskImages();
    m_name   = name;
    m_configGeneration++;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ScratchReplayMachine::Build
//
//  As the headless factory builds a machine, again whenever the running
//  machine's configuration changed: a Prng and a video timing model before
//  the devices. Its disk store never writes a file, and replays only. Its
//  output is muted: its replays repeat sound, printing and serial output
//  made live. A machine that does not build is dropped, and the next replay
//  builds it again.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ScratchReplayMachine::Build()
{
    HRESULT        hr         = S_OK;
    MachineConfig  config;
    std::wstring   name;
    uint64_t       generation = 0;



    {
        std::lock_guard<std::mutex>  held (m_configLock);

        generation = m_configGeneration;

        if (generation != m_builtGeneration)
        {
            config = m_config;
            name   = m_name;
        }
    }

    CBR (generation != 0);

    BAIL_OUT_IF (generation == m_builtGeneration && m_machine != nullptr, S_OK);

    Release();

    m_machine = std::make_unique<MachineHost>();
    m_builder = std::make_unique<MachineBuilder> (*m_machine, m_services);

    m_machine->SetPrng               (std::make_unique<Prng> (HeadlessMachineFactory::kDefaultSeed));
    m_machine->SetVideoTiming        (std::make_unique<VideoTiming>());
    m_machine->SetCurrentMachineName (name);
    m_machine->GetConfig() = config;

    hr = m_builder->Build (config);
    CHR (hr);

    //  A scratch machine's disks have no file: its saves write nothing.
    m_machine->GetDiskStore().SetFileBacked (false);
    m_machine->GetOutputMute().SetMuted (true);

    m_replayer = std::make_unique<Replayer> (*m_machine, m_noKeyframes);
    m_replayer->SetOverMountedMedia (true);

    m_builtGeneration = generation;

Error:
    if (FAILED (hr))
    {
        Release();
    }

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ScratchReplayMachine::MountDisks
//
//  Each bay holds the medium given for it, mounted from its image only when
//  a different one is there, with as many track slots as the medium has,
//  and bays not on the list are emptied. Each hard disk, ProFile and
//  3.5-inch drive gets its copy of the running machine's disk.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ScratchReplayMachine::MountDisks (const std::vector<ReplayDisk> & disks, const std::vector<ReplayBlockMedia> & blockMedia)
{
    HRESULT       hr       = S_OK;
    DiskImage   * image    = nullptr;
    BayIds        wanted   = {};
    size_t        bay      = 0;
    bool          hasImage = false;



    CBRA (m_machine);

    for (const ReplayDisk & disk : disks)
    {
        wanted[(size_t) disk.slot * DiskBayTable::kDriveCount + (size_t) disk.drive] = disk.mediaId;
    }

    for (bay = 0; bay < wanted.size(); bay++)
    {
        if (wanted[bay] == 0 && m_mounted[bay] != 0)
        {
            m_machine->GetDiskStore().Eject ((int) (bay / DiskBayTable::kDriveCount), (int) (bay % DiskBayTable::kDriveCount));
            m_mounted[bay] = 0;
        }
    }

    for (const ReplayDisk & disk : disks)
    {
        bay = (size_t) disk.slot * DiskBayTable::kDriveCount + (size_t) disk.drive;

        if (m_mounted[bay] == disk.mediaId)
        {
            continue;
        }

        hasImage = disk.image != nullptr;
        CBRA (hasImage);

        m_mounted[bay] = 0;

        hr = m_machine->GetDiskStore().MountFromBytes (disk.slot, disk.drive, std::format ("history-replay-s{}d{}", disk.slot, disk.drive + 1), disk.format, *disk.image);
        CHR (hr);

        image = m_machine->GetDiskStore().GetImage (disk.slot, disk.drive);
        CBRA (image);

        image->EnsureTrackSlots (disk.trackCount);

        m_mounted[bay] = disk.mediaId;
    }

    hr = m_machine->GetStorage().MountReplayMedia (blockMedia, m_mountedBlocks);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ScratchReplayMachine::Release
//
//  The replayer and the builder go before the machine they hold.
//
////////////////////////////////////////////////////////////////////////////////

void ScratchReplayMachine::Release()
{
    m_replayer.reset();
    m_builder.reset();
    m_machine.reset();
    m_mounted.fill (0);
    m_mountedBlocks.clear();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ScratchReplayMachine::IsSavedWith
//
//  Whether saved, the media in a keyframe's bays, are the disks' media, bay
//  for bay, and no others.
//
////////////////////////////////////////////////////////////////////////////////

bool ScratchReplayMachine::IsSavedWith (
    const MachineStateStream::MediaIds    & saved,
    const std::vector<ReplayDisk>  & disks)
{
    MachineStateStream::MediaIds  given = {};



    for (const ReplayDisk & disk : disks)
    {
        given[(size_t) disk.slot * DiskBayTable::kDriveCount + (size_t) disk.drive] = disk.mediaId;
    }

    return given == saved;
}

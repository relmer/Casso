#include "Pch.h"

#include "Config/TemporaryLaunchCheck.h"

#include "AssetBootstrap.h"
#include "Assets/AssetCatalog.h"
#include "Config/GlobalUserPrefs.h"
#include "Config/LaunchPlacement.h"
#include "Config/StockMachines.h"
#include "Config/Win32FileSystem.h"
#include "Core/JsonValue.h"
#include "Core/MachineConfig.h"
#include "Core/PathResolver.h"
#include "Core/TextEncoding.h"
#include "Devices/BlockDevice/BlockDeviceCatalog.h"
#include "Seams/Win32DiskFileIo.h"





////////////////////////////////////////////////////////////////////////////////
//
//  TemporaryLaunchCheck::FindProblem
//
////////////////////////////////////////////////////////////////////////////////

std::string TemporaryLaunchCheck::FindProblem (const fs::path & cassoExe, const TemporaryLaunchRequest & request)
{
    HRESULT      hr      = S_OK;
    HMODULE      module  = LoadLibraryExW (cassoExe.c_str(), nullptr, LOAD_LIBRARY_AS_DATAFILE | LOAD_LIBRARY_AS_IMAGE_RESOURCE);
    std::string  problem;



    if (module != nullptr)
    {
        hr = FindInModule (module, cassoExe, request, problem);
        IGNORE_RETURN_VALUE (hr, S_OK);

        FreeLibrary (module);
    }

    return problem;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TemporaryLaunchCheck::FindInModule
//
//  The checks --launch makes, in its order. A failure to load a configuration
//  is a problem too, with the error as its text.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT TemporaryLaunchCheck::FindInModule (HINSTANCE module, const fs::path & cassoExe, const TemporaryLaunchRequest & request, std::string & outProblem)
{
    HRESULT                   hr           = S_OK;
    const StockMachine      * machine      = nullptr;
    fs::path                  assetFolder  = AssetBootstrap::GetAssetBaseDirectory();
    fs::path                  cassoFolder  = cassoExe.parent_path();
    std::vector<fs::path>     searchPaths  = PathResolver::BuildSearchPaths (cassoFolder, cassoFolder);
    fs::path                  configPath;
    std::wstring              machineName;
    std::vector<std::string>  romFiles;
    std::vector<std::string>  missing;
    GlobalUserPrefs           prefs;
    Win32FileSystem           fileSystem;
    Win32DiskFileIo           fileIo;
    MachineConfig             saved;
    JsonValue                 defaultJson;
    LaunchPlan                plan;
    std::error_code           ec;
    std::string               error;



    outProblem.clear();

    hr = prefs.Load (assetFolder.wstring(), fileSystem);
    IGNORE_RETURN_VALUE (hr, S_OK);

    machine = StockMachines::Find (request.machine.empty() ? prefs.lastSelectedMachine : request.machine);
    machine = (machine == nullptr && request.machine.empty()) ? &StockMachines::GetDefault() : machine;

    if (machine == nullptr)
    {
        outProblem = TextEncoding::WideToUtf8 (StockMachines::FormatUnknown (request.machine));
        BAIL_OUT_IF (true, S_OK);
    }

    for (const std::string & image : { request.disk1, request.disk2 })
    {
        if (!image.empty() && !fs::exists (fs::path (TextEncoding::Utf8ToWide (image)), ec))
        {
            outProblem = "Disk image not found: " + image;
            BAIL_OUT_IF (true, S_OK);
        }
    }

    machineName = TextEncoding::NarrowToWide (machine->id);

    hr = AssetBootstrap::GetRequiredRoms (module, machineName, romFiles, error);
    CHRF (hr, outProblem = error);

    for (const std::string & rom : romFiles)
    {
        const AssetSpec  * spec = AssetCatalog::FindRom (machine->id, rom);

        if (spec != nullptr && PathResolver::FindFile (searchPaths, fs::path (spec->dir) / spec->file).empty())
        {
            missing.push_back (rom);
        }
    }

    outProblem = FormatMissingRoms (machine->label, missing);
    BAIL_OUT_IF (!outProblem.empty(), S_OK);

    //  Casso writes the configurations when it starts, so without them there
    //  are no saved changes to check the images against.
    configPath = PathResolver::FindFile (searchPaths, fs::path ("Machines") / machine->id / (std::string (machine->id) + ".json"));
    BAIL_OUT_IF (configPath.empty(), S_OK);

    hr = StockMachines::LoadSavedConfig (module, machineName, configPath, assetFolder.wstring(), searchPaths, saved, defaultJson, error,
                                         MissingRomPolicy::Allow);
    CHRF (hr, outProblem = error);

    plan = LaunchPlacement::Place (DiskImageFacts::Read (fileIo, request.disk1), request.disk1, *machine, saved);

    if (!plan.IsRefused() && !request.disk2.empty())
    {
        LaunchPlacement::PlaceSecond (plan, DiskImageFacts::Read (fileIo, request.disk2), request.disk2, *machine);
    }

    if (plan.IsRefused())
    {
        outProblem = TextEncoding::WideToUtf8 (plan.refusal);
        BAIL_OUT_IF (true, S_OK);
    }

    hr = LaunchPlacement::ResolveFirmware (plan, machine->id, searchPaths, PathResolver::FindFile, error);
    CHRF (hr, outProblem = error);

    outProblem = FormatMissingRoms (machine->label, ListMissingDriveRoms (plan.config, request.disk1));

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TemporaryLaunchCheck::FormatMissingRoms
//
////////////////////////////////////////////////////////////////////////////////

std::string TemporaryLaunchCheck::FormatMissingRoms (std::wstring_view machineLabel, const std::vector<std::string> & roms)
{
    std::string  list;



    if (roms.empty())
    {
        return {};
    }

    for (const std::string & rom : roms)
    {
        list += (list.empty() ? "" : ", ") + rom;
    }

    return std::format ("The {} is missing these ROMs: {}. To get them, start Casso once by hand and download them, or run scripts\\FetchRoms.ps1 in a source tree.",
                        TextEncoding::WideToUtf8 (std::wstring (machineLabel)), list);
}





////////////////////////////////////////////////////////////////////////////////
//
//  TemporaryLaunchCheck::ListMissingDriveRoms
//
//  A card the machine can't host runs Casso's firmware, so only its drives'
//  ROMs count. Other cards and drives are left out: the machine boots without
//  their ROMs.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<std::string> TemporaryLaunchCheck::ListMissingDriveRoms (const MachineConfig & config, const std::string & imagePath)
{
    std::vector<std::string>  missing;
    auto                      addDrive = [&missing, &imagePath] (const PortConfig & port)
    {
        const BlockDriveSpec  * drive  = BlockDeviceCatalog::FindDrive (port.device);
        bool                    isHere = !imagePath.empty() && port.image == imagePath;



        if (isHere && drive != nullptr && drive->firmware != nullptr && port.firmwarePath.empty())
        {
            missing.push_back (drive->firmware);
        }

        return isHere;
    };



    for (const SlotConfig & slot : config.slots)
    {
        const BlockCardSpec  * card    = BlockDeviceCatalog::FindCard (slot.device);
        bool                   hasDisk = false;



        for (const PortConfig & port : slot.ports)
        {
            hasDisk = addDrive (port) || hasDisk;
        }

        if (hasDisk && card != nullptr && !slot.cassoFirmware && slot.firmwareStatus != SlotFirmwareStatus::Present &&
            BlockDeviceCatalog::CanHost (*card, config.machineId))
        {
            missing.push_back (slot.firmware.empty() ? std::string (card->defaultFirmware) : slot.firmware);
        }
    }

    for (const PortConfig & port : config.ports)
    {
        (void) addDrive (port);

        for (const PortConfig & entry : port.chain)
        {
            (void) addDrive (entry);
        }
    }

    return missing;
}






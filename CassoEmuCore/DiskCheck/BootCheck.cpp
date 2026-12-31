#include "Pch.h"

#include "DiskCheck/BootCheck.h"
#include "Config/LaunchPlacement.h"
#include "Config/StockMachines.h"
#include "Config/Win32FileSystem.h"
#include "Devices/BlockDevice/BlockDeviceMedia.h"
#include "DiskCheck/BootImage.h"
#include "DiskCheck/UnemulatedHardware.h"
#include "Core/JsonParser.h"
#include "Core/JsonWriter.h"
#include "Core/MachineConfig.h"
#include "Core/MachineConfigSource.h"
#include "Core/PathResolver.h"
#include "Core/Prng.h"
#include "Core/TextEncoding.h"
#include "Machines/Apple2/Apple2c/ZRam.h"
#include "Machines/Apple2/Common/WozLoader.h"
#include "Core/JsonValue.h"





////////////////////////////////////////////////////////////////////////////////
//
//  BootMachine::BootMachine
//
////////////////////////////////////////////////////////////////////////////////

BootMachine::BootMachine() :
    m_builder (*this, m_nothingListening)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  BootMachine::Build
//
//  The machine's JSON and ROMs from where Casso finds them. The user's
//  changes to the machine, such as a card added to a slot, aren't applied:
//  the boot is of the machine as shipped.
//
//  Every card but the Disk II is dropped from the slots: a boot doesn't use one,
//  and a card this build can't make, such as one a newer build of Casso
//  added to the JSON, or one whose ROM isn't installed, would fail the whole
//  machine. An Apple /// has 256K, so a program that requires it runs, and
//  its ProFile card is dropped. A Mockingboard is left out too: a title that finds one can
//  install an interrupt handler in the language card, which the enhanced
//  //e's firmware switches to ROM before it jumps to the handler, as
//  One-on-One does.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT BootMachine::Build (const std::string & machineId, std::string & outError)
{
    HRESULT                hr          = S_OK;
    Win32FileSystem        files;
    bool                   thirteen    = machineId.ends_with (BootCheck::kThirteen);
    bool                   isHardDisk  = machineId.ends_with (BootCheck::kHardDisk);
    std::string            baseId      = machineId.substr (0, machineId.find ('/'));
    std::vector<fs::path>  searchPaths = PathResolver::BuildSearchPaths (PathResolver::GetExecutableDirectory(), PathResolver::GetWorkingDirectory());
    fs::path               configPath  = PathResolver::FindFile (searchPaths, fs::path ("Machines") / baseId / (baseId + ".json"));
    bool                   hasConfig   = !configPath.empty();
    std::string            jsonText;
    MachineConfig          config;



    outError = hasConfig ? std::string() : std::format ("The machine {} isn't installed.", machineId);

    CBREx (hasConfig, HRESULT_FROM_WIN32 (ERROR_FILE_NOT_FOUND));

    hr = MachineConfigSource::ReadConfigText (GetModuleHandleW (nullptr), TextEncoding::NarrowToWide (machineId), configPath, jsonText);
    CHR (hr);

    hr = KeepDiskSlots (jsonText, thirteen);
    CHRF (hr, outError = std::format ("The machine {}'s configuration couldn't be read.", baseId));

    hr = MachineConfigLoader::Load (jsonText, baseId, searchPaths, config, outError);
    CHR (hr);

    if (baseId == BootCheck::kApple3)
    {
        config.memoryK = s_kApple3MemoryK;
    }

    if (isHardDisk)
    {
        hr = AddHardDiskCard (baseId, searchPaths, config, outError);
        CHR (hr);
    }

    AddZ80Card (machineId, config);

    SetPrng (std::make_unique<Prng> (s_kSeed));
    SetCurrentMachineName (TextEncoding::NarrowToWide (baseId));

    GetConfig() = config;

    hr = m_builder.Build (config);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BootMachine::KeepDiskSlots
//
//  The machine's JSON again, with only its Disk II cards in its slots, and
//  each card's ROM the 13-sector one when `thirteen` is set.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT BootMachine::KeepDiskSlots (std::string & ioJson, bool thirteen)
{
    HRESULT                                         hr      = S_OK;
    JsonValue                                       root;
    JsonParseError                                  error;
    std::vector<std::pair<std::string, JsonValue>>  entries;



    hr = JsonParser::Parse (ioJson, root, error);
    CHR (hr);

    for (const auto & [key, value] : root.GetObjectEntries())
    {
        std::vector<JsonValue>  disks;
        std::string             device;

        if (key != "slots" || value.GetType() != JsonType::Array)
        {
            entries.emplace_back (key, value);
            continue;
        }

        for (size_t at = 0; at < value.GetArraySize(); at++)
        {
            const JsonValue                                 & slot = value.GetArrayElement (at);
            std::vector<std::pair<std::string, JsonValue>>    card;

            if (!slot.HasString ("device", device) || device != "disk-ii")
            {
                continue;
            }

            if (!thirteen)
            {
                disks.push_back (slot);
                continue;
            }

            for (const auto & [name, field] : slot.GetObjectEntries())
            {
                card.emplace_back (name, name == "rom" ? JsonValue (std::string (BootCheck::kRom13)) : field);
            }

            disks.push_back (JsonValue (std::move (card)));
        }

        entries.emplace_back (key, JsonValue (std::move (disks)));
    }

    ioJson = JsonWriter::Write (JsonValue (std::move (entries)));

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BootMachine::AddHardDiskCard
//
//  LaunchPlacement places a hard disk as --launch does, at kHdImage. The
//  card keeps its drive and loses the image: BootProbe attaches the image
//  from memory, so the file on the PC is never opened.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT BootMachine::AddHardDiskCard (const std::string & machineId, const std::vector<fs::path> & searchPaths, MachineConfig & ioConfig, std::string & outError)
{
    HRESULT               hr        = S_OK;
    const StockMachine  * machine   = StockMachines::Find (machineId);
    DiskImageFacts        facts;
    LaunchPlan            plan;
    bool                  isRefused = false;



    CBREx (machine != nullptr, HRESULT_FROM_WIN32 (ERROR_NOT_FOUND));

    facts.kind   = LaunchImageKind::HardDisk;
    facts.blocks = (uint32_t) (BootImage::kMaxHardDiskBytes / BlockDeviceMedia::kBlockBytes);
    plan         = LaunchPlacement::Place (facts, BootCheck::kHdImage, *machine, ioConfig);

    outError  = TextEncoding::WideToUtf8 (plan.refusal);
    isRefused = plan.IsRefused();
    CBREx (!isRefused, HRESULT_FROM_WIN32 (ERROR_NOT_SUPPORTED));

    hr = LaunchPlacement::ResolveFirmware (plan, machineId, searchPaths, PathResolver::FindFile, outError);
    CHR (hr);

    for (SlotConfig & slot : plan.config.slots)
    {
        for (PortConfig & port : slot.ports)
        {
            if (port.image == BootCheck::kHdImage)
            {
                port.image.clear();
            }
        }
    }

    ioConfig = std::move (plan.config);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BootMachine::AddZ80Card
//
////////////////////////////////////////////////////////////////////////////////

void BootMachine::AddZ80Card (const std::string & machineId, MachineConfig & ioConfig)
{
    bool        hasCard = machineId.ends_with (BootCheck::kZ80Card);
    SlotConfig  card;



    if (machineId.ends_with (BootCheck::kPremiumCard))
    {
        ioConfig.auxCard = kpszPremiumSoftCard;
    }
    else if (hasCard && machineId == std::string (BootCheck::kTwoC) + BootCheck::kZ80Card)
    {
        ioConfig.zramModel = (int) ZRam::Model::kZRam2;
    }
    else if (hasCard)
    {
        card.slot   = s_kZ80Slot;
        card.device = kpszSoftCardDevice;

        ioConfig.slots.push_back (std::move (card));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BootCheck::BuildInstalled
//
////////////////////////////////////////////////////////////////////////////////

HRESULT BootCheck::BuildInstalled (const std::string & machineId, Built & outBuilt, std::string & outError)
{
    HRESULT                       hr      = S_OK;
    std::shared_ptr<BootMachine>  machine = std::make_shared<BootMachine>();



    hr = machine->Build (machineId, outError);
    CHR (hr);

    outBuilt.builder = &machine->GetBuilder();
    outBuilt.host    = machine;

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BootCheck::GetMachineId
//
////////////////////////////////////////////////////////////////////////////////

std::string BootCheck::GetMachineId (const std::string & model)
{
    std::string  id;



    if (model.starts_with ("Apple ///"))
    {
        id = kApple3;
    }
    else if (model.starts_with ("Apple //c Plus"))
    {
        id = "Apple2cPlus";
    }
    else if (model.starts_with ("Apple IIgs"))
    {
        id.clear();
    }
    else if (model.starts_with ("Apple //c"))
    {
        id = "Apple2c";
    }
    else if (model.starts_with ("Apple //e enhanced"))
    {
        id = kEnhanced;
    }
    else if (model.starts_with ("Apple //e"))
    {
        id = "Apple2e";
    }
    else if (model.starts_with ("Apple ][+"))
    {
        id = kPlus;
    }
    else if (model.starts_with ("Apple ]["))
    {
        id = "Apple2";
    }

    return id;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BootCheck::GetMachineName
//
////////////////////////////////////////////////////////////////////////////////

std::string BootCheck::GetMachineName (const std::string & machineId)
{
    if (machineId.ends_with (kThirteen))
    {
        return GetMachineName (machineId.substr (0, machineId.size() - std::strlen (kThirteen))) + " with a 13-sector Disk II";
    }

    if (machineId.ends_with (kHardDisk))
    {
        return GetMachineName (machineId.substr (0, machineId.size() - std::strlen (kHardDisk))) + " with a SCSI card";
    }

    if (machineId.ends_with (kPremiumCard))
    {
        return GetMachineName (machineId.substr (0, machineId.size() - std::strlen (kPremiumCard))) + " with a Premium SoftCard";
    }

    if (machineId.ends_with (kZ80Card))
    {
        std::string  base = machineId.substr (0, machineId.size() - std::strlen (kZ80Card));

        return GetMachineName (base) + (base == kTwoC ? " with a Z-RAM II" : " with a SoftCard");
    }

    return machineId == "Apple2cPlus" ? "Apple //c Plus"
         : machineId == "Apple2c"     ? "Apple //c"
         : machineId == kEnhanced     ? "enhanced Apple //e"
         : machineId == "Apple2e"     ? "Apple //e"
         : machineId == kPlus         ? "Apple ][ plus"
         : machineId == "Apple2"      ? "Apple ]["
         : machineId == kApple3       ? "Apple ///"
                                      : machineId;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BootCheck::GetMachines
//
////////////////////////////////////////////////////////////////////////////////

std::vector<std::string> BootCheck::GetMachines (const std::string & capturedFrom, bool isThirteen, bool isThreeAndAHalf, bool isHardDisk, bool isAppleIII)
{
    std::vector<std::string>  machines;
    std::string               first    = GetMachineId (capturedFrom);
    std::string               thirteen = isThirteen ? std::string (kPlus) + kThirteen : std::string();



    if (isHardDisk)
    {
        machines.push_back (std::string (kEnhanced) + kHardDisk);
    }
    else if (isThreeAndAHalf)
    {
        machines.push_back (kCPlus);
    }
    else if (isAppleIII)
    {
        machines.push_back (kApple3);
    }
    else
    {
        //  An Apple II disk an Apple /// sent.
        first = (first == kApple3) ? std::string() : first;

        for (const std::string & id : { thirteen, first, std::string (kEnhanced), std::string (kPlus) })
        {
            if (!id.empty() && std::find (machines.begin(), machines.end(), id) == machines.end())
            {
                machines.push_back (id);
            }
        }
    }

    return machines;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BootCheck::GetCpmMachines
//
////////////////////////////////////////////////////////////////////////////////

std::vector<std::string> BootCheck::GetCpmMachines (const std::string & capturedFrom, bool isPremium)
{
    std::vector<std::string>  machines;
    std::string               first = GetMachineId (capturedFrom);



    if (isPremium)
    {
        return { (first == kTwoE ? first : std::string (kEnhanced)) + kPremiumCard };
    }

    for (const std::string & id : { first, std::string (kEnhanced), std::string (kTwoC) })
    {
        if (!id.empty() && id != kCPlus && std::find (machines.begin(), machines.end(), id + kZ80Card) == machines.end())
        {
            machines.push_back (id + kZ80Card);
        }
    }

    return machines;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BootCheck::IsThirteenSector
//
////////////////////////////////////////////////////////////////////////////////

bool BootCheck::IsThirteenSector (const std::vector<Byte> & image, DiskFormat format)
{
    WozLoader::Description  woz;



    if (format != DiskFormat::Woz)
    {
        return false;
    }

    WozLoader::Describe (image, woz);

    return woz.isWoz && woz.hasBootSectorFormat && woz.bootSectorFormat == WozLoader::kBootSector13;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BootCheck::IsFinal
//
////////////////////////////////////////////////////////////////////////////////

bool BootCheck::IsFinal (BootVerdict verdict)
{
    return verdict == BootVerdict::Booted || verdict == BootVerdict::NotBootable || verdict == BootVerdict::NotTested;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BootCheck::IsFinalFor
//
////////////////////////////////////////////////////////////////////////////////

bool BootCheck::IsFinalFor (BootVerdict verdict, const std::string & machineId)
{
    bool  isWrongCard = verdict == BootVerdict::NotTested && machineId.ends_with (kZ80Card);



    return IsFinal (verdict) && !isWrongCard;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BootCheck::IsBetter
//
////////////////////////////////////////////////////////////////////////////////

bool BootCheck::IsBetter (BootVerdict verdict, BootVerdict than)
{
    auto  rank = [] (BootVerdict each)
    {
        switch (each)
        {
            case BootVerdict::Booted:      return 4;
            case BootVerdict::NotTested:   return 3;
            case BootVerdict::NotBootable: return 2;
            case BootVerdict::Unclear:     return 1;
            default:                       return 0;
        }
    };



    return rank (verdict) > rank (than);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BootCheck::Run
//
//  A disk for hardware Casso doesn't emulate is found from its contents,
//  with no machine built. A CP/M disk whose sectors can't be read is booted
//  on machines with no Z80 card first, where its loader prints that it
//  found none.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT BootCheck::Run (const std::vector<Byte> & image, DiskFormat format, const std::string & capturedFrom, const BootProbe::Limits & limits,
                        const MachineFn & build, BootReport & outReport, std::string & outMachine, std::vector<std::string> & outMissing)
{
    HRESULT                   hr         = S_OK;
    HRESULT                   hrZ80      = S_OK;
    bool                      isCpm      = false;
    BootReport                z80Report;
    std::string               z80Machine;
    std::vector<std::string>  machines;
    std::string               needs      = UnemulatedHardware::Find (image, format);



    outReport = BootReport();
    outMachine.clear();
    outMissing.clear();

    if (!needs.empty())
    {
        outReport.verdict = BootVerdict::NotTested;
        outReport.reason  = needs;
        BAIL_OUT_IF (true, S_OK);
    }

    isCpm    = UnemulatedHardware::IsCpmDisk (image, format);
    machines = isCpm ? GetCpmMachines (capturedFrom, UnemulatedHardware::IsPremiumSoftCardDisk (image, format))
                     : GetMachines (capturedFrom, IsThirteenSector (image, format), BootProbe::IsThreeAndAHalf (image, format), BootImage::IsHardDisk (image, format), BootImage::IsAppleIII (image, format));

    hr = RunOn (machines, image, format, limits, build, outReport, outMachine, outMissing);
    CHR (hr);

    if (!isCpm && outReport.reason == BootProbe::kpszNoZ80)
    {
        hrZ80 = RunOn (GetCpmMachines (capturedFrom), image, format, limits, build, z80Report, z80Machine, outMissing);

        if (SUCCEEDED (hrZ80))
        {
            outReport  = std::move (z80Report);
            outMachine = z80Machine;
        }
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BootCheck::RunOn
//
////////////////////////////////////////////////////////////////////////////////

HRESULT BootCheck::RunOn (const std::vector<std::string> & machines, const std::vector<Byte> & image, DiskFormat format, const BootProbe::Limits & limits,
                          const MachineFn & build, BootReport & outReport, std::string & outMachine, std::vector<std::string> & outMissing)
{
    struct Attempt
    {
        std::string        id;
        Built              built;
        BootReport         report;
        HRESULT            hrProbe = E_FAIL;
        std::atomic<bool>  stop    { false };
    };

    HRESULT                   hr     = S_OK;
    bool                      hasAny = false;
    bool                      isDone = false;
    std::deque<Attempt>       attempts;
    std::vector<std::thread>  threads;
    std::string               unbuilt;



    //  The machines are built on this thread, and each boots on another.
    for (const std::string & id : machines)
    {
        Built        built;
        std::string  error;
        HRESULT      hrBuild = build (id, built, error);

        //  A 13-sector disk's machine missing is the 13-sector ROM missing, as
        //  the ][+'s ROMs are checked with the plain ][+.
        if (FAILED (hrBuild) || built.host == nullptr || built.builder == nullptr)
        {
            unbuilt = unbuilt.empty() ? id : unbuilt;
            outMissing.push_back (id.ends_with (kThirteen) ? std::string (kRom13) : error.empty() ? id : error);
            continue;
        }

        attempts.emplace_back();
        attempts.back().id    = id;
        attempts.back().built = built;
    }

    //  Each machine's disks move to the thread that boots it, and back here
    //  once it is done, for the teardown.
    for (size_t at = 0; at < attempts.size(); at++)
    {
        attempts[at].built.host->ReleaseDiskOwnership();

        threads.emplace_back ([&attempts, &image, &limits, format, at] ()
        {
            Attempt  & attempt = attempts[at];
            bool       isLast  = false;

            if (limits.isBackground)
            {
                SetThreadPriority (GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
            }

            attempt.built.host->ClaimDiskOwnership();

            attempt.hrProbe = BootProbe::Probe (*attempt.built.host, *attempt.built.builder, image, format, limits, attempt.report, &attempt.stop);
            isLast          = SUCCEEDED (attempt.hrProbe) && IsFinalFor (attempt.report.verdict, attempt.id);

            for (size_t after = at + 1; isLast && after < attempts.size(); after++)
            {
                attempts[after].stop = true;
            }

            attempt.built.host->ReleaseDiskOwnership();
        });
    }

    for (std::thread & thread : threads)
    {
        thread.join();
    }

    for (Attempt & attempt : attempts)
    {
        attempt.built.host->ClaimDiskOwnership();
    }

    for (Attempt & attempt : attempts)
    {
        if (isDone || FAILED (attempt.hrProbe))
        {
            continue;
        }

        if (!hasAny || IsBetter (attempt.report.verdict, outReport.verdict))
        {
            outReport  = std::move (attempt.report);
            outMachine = attempt.id;
        }

        hasAny = true;
        isDone = IsFinalFor (outReport.verdict, outMachine);
    }

    outMachine = hasAny ? outMachine : unbuilt;
    CBREx (hasAny, HRESULT_FROM_WIN32 (ERROR_NOT_READY));

Error:
    return hr;
}

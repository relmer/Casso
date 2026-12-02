#include "Pch.h"

#include "TestMachine.h"

#include "Core/Prng.h"
#include "Core/TextEncoding.h"
#include "Devices/BlockDevice/BlockDeviceCatalog.h"
#include "EmbeddedMachineConfigs.h"

#include "EmbeddedMachineJson.h"
#include "FixtureProvider.h"
#include "Machines/MachineDefinitions.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace fs = std::filesystem;





////////////////////////////////////////////////////////////////////////////////
//
//  TestMachine::TestMachine
//
////////////////////////////////////////////////////////////////////////////////

TestMachine::TestMachine (const std::string & machineId, Slots slots)
    : m_builder (*this, m_nothingListening)
{
    SetVideoTiming (nullptr);     // untimed unless built with Video::Timed
    Construct (machineId, slots, nullptr);
}





////////////////////////////////////////////////////////////////////////////////
//
//  TestMachine::~TestMachine
//
////////////////////////////////////////////////////////////////////////////////

TestMachine::~TestMachine()
{
    GetRefs() = {};
    GetOwnedDevices().clear();
}





////////////////////////////////////////////////////////////////////////////////
//
//  TestMachine::TestMachine (customized)
//
//  The builder copies its services when it is constructed, so they are
//  customized up front through a first, throwaway config load.
//
////////////////////////////////////////////////////////////////////////////////

TestMachine::TestMachine (
    const std::string  & machineId,
    Slots                slots,
    const Customize    & customize)
    : m_nothingListening (MakeServices (machineId, customize)),
      m_builder          (*this, m_nothingListening)
{
    SetVideoTiming (nullptr);     // untimed unless built with Video::Timed
    Construct (machineId, slots, customize);
}





////////////////////////////////////////////////////////////////////////////////
//
//  TestMachine::TestMachine (block cards)
//
////////////////////////////////////////////////////////////////////////////////

TestMachine::TestMachine (
    const std::string             & machineId,
    Slots                           slots,
    const std::vector<BlockCard>  & cards,
    IDiskFileIo                   & fileIo,
    const Customize               & customize)
    : m_nothingListening (MakeServices (machineId, customize)),
      m_builder          (*this, m_nothingListening)
{
    SetVideoTiming (nullptr);     // untimed unless built with Video::Timed
    FixtureProvider  fixtures;
    fs::path         root = fs::path (fixtures.GetRoot());



    SetBlockMediaFileIo (&fileIo);
    m_hasOwnBlockFiles = true;

    Construct (machineId, slots, [&] (MachineConfig & config, MachineBuildServices & services)
    {
        if (customize)
        {
            customize (config, services);
        }

        for (const BlockCard & card : cards)
        {
            const BlockCardSpec  * spec = BlockDeviceCatalog::FindCard (card.device);
            SlotConfig             slot;



            Assert::IsNotNull (spec, L"a block card the catalog lists");

            slot.slot     = card.slot;
            slot.device   = card.device;
            slot.ports         = card.ports;
            slot.firmware      = spec->defaultFirmware;
            slot.cassoFirmware = card.cassoFirmware;

            std::erase_if (config.slots, [&card] (const SlotConfig & existing) { return existing.slot == card.slot; });

            MachineConfigLoader::ResolveBlockCard (machineId, { root }, MakeFixtureResolver(), slot);
            config.slots.push_back (slot);
        }
    });
}





////////////////////////////////////////////////////////////////////////////////
//
//  TestMachine::TestMachine (machine ports)
//
////////////////////////////////////////////////////////////////////////////////

TestMachine::TestMachine (
    const std::string              & machineId,
    const std::vector<PortConfig>  & ports,
    IDiskFileIo                    & fileIo)
    : m_builder (*this, m_nothingListening)
{
    SetVideoTiming (nullptr);     // untimed unless built with Video::Timed
    FixtureProvider  fixtures;
    fs::path         root = fs::path (fixtures.GetRoot());



    SetBlockMediaFileIo (&fileIo);
    m_hasOwnBlockFiles = true;

    Construct (machineId, Slots::AsShipped, [&] (MachineConfig & config, MachineBuildServices &)
    {
        std::string  error;



        for (const PortConfig & given : ports)
        {
            for (PortConfig & port : config.ports)
            {
                port = (port.name == given.name) ? given : port;
            }
        }

        Assert::AreEqual (S_OK, MachineConfigLoader::ResolveDiskPortChains ({ root }, MakeFixtureResolver(), config.ports, error,
                                                                           (size_t) MachineDefinitions::Find (machineId)->diskPortFloppyCount,
                                                                           (size_t) MachineDefinitions::Find (machineId)->diskPortApple35Count));
    });
}





////////////////////////////////////////////////////////////////////////////////
//
//  TestMachine::TestMachine (configure)
//
////////////////////////////////////////////////////////////////////////////////

TestMachine::TestMachine (
    const std::string                         & machineId,
    const std::function<void (MachineConfig &)> & configure)
    : m_builder (*this, m_nothingListening)
{
    SetVideoTiming (nullptr);     // untimed unless built with Video::Timed
    MachineConfig  config;



    LoadConfig (machineId, config);
    configure  (config);
    BuildFrom  (machineId, config);
}





////////////////////////////////////////////////////////////////////////////////
//
//  TestMachine::TestMachine (video, configure)
//
////////////////////////////////////////////////////////////////////////////////

TestMachine::TestMachine (
    const std::string                         & machineId,
    Video                                       video,
    const std::function<void (MachineConfig &)> & configure)
    : m_builder (*this, m_nothingListening)
{
    MachineConfig  config;



    if (video == Video::Untimed)
    {
        SetVideoTiming (nullptr);
    }

    LoadConfig (machineId, config);

    if (configure)
    {
        configure (config);
    }

    BuildFrom (machineId, config);
}





////////////////////////////////////////////////////////////////////////////////
//
//  TestMachine::MakeServices
//
////////////////////////////////////////////////////////////////////////////////

MachineBuildServices TestMachine::MakeServices (
    const std::string  & machineId,
    const Customize    & customize)
{
    MachineConfig         config;
    MachineBuildServices  services;



    if (customize)
    {
        LoadConfig (machineId, config);
        customize (config, services);
    }

    return services;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TestMachine::Construct
//
////////////////////////////////////////////////////////////////////////////////

void TestMachine::Construct (
    const std::string  & machineId,
    Slots                slots,
    const Customize    & customize)
{
    //  Built FROM a config of its own, and the host keeps a copy of what
    //  it was built from. Handing the builder the host's own config makes
    //  it walk a list the build is entitled to rewrite as it goes.
    MachineConfig         config;
    MachineBuildServices  unused;
    bool                  hasDiskPort = false;



    LoadConfig (machineId, config);

    if (slots == Slots::Empty)
    {
        config.slots.clear();
    }
    else if (slots == Slots::DiskOnly)
    {
        std::erase_if (config.slots,
                       [] (const SlotConfig & slot) { return slot.slot != 6; });
    }

    //  A //c test machine has a Disk IIc on its disk port, so drive 2 takes a
    //  disk. The shipped //c has nothing there.
    hasDiskPort = config.SetDiskPortAttached (true);
    IGNORE_RETURN_VALUE (hasDiskPort, false);

    if (customize)
    {
        customize (config, unused);
    }

    BuildFrom (machineId, config);
}





////////////////////////////////////////////////////////////////////////////////
//
//  TestMachine::BuildFrom
//
////////////////////////////////////////////////////////////////////////////////

void TestMachine::BuildFrom (const std::string & machineId, const MachineConfig & config)
{
    std::wstring  wide = TextEncoding::NarrowToWide (machineId);
    HRESULT       hr   = S_OK;



    SetPrng (std::make_unique<Prng> (kSeed));
    SetCurrentMachineName (wide);
    SetStockImageFolder (kpszStockFolder);

    if (!m_hasOwnBlockFiles)
    {
        SetBlockMediaFileIo (&m_blockFiles);
    }

    GetConfig() = config;

    hr = m_builder.Build (config);

    AssertSucceeded (hr, std::format (L"{} must build", wide).c_str());
}





////////////////////////////////////////////////////////////////////////////////
//
//  TestMachine::LoadConfig
//
//  The shipped JSON, through the shipped loader, with the ROMs resolved out
//  of UnitTest/Fixtures.
//
//  Fixtures hold the ROMs flat while the product keeps each machine's assets
//  in its own directory, so the resolver answers on the file name and
//  ignores the subdirectory. That the loader takes a resolver at all is the
//  point: where a ROM lives is the host's business, not the configuration's.
//
////////////////////////////////////////////////////////////////////////////////

void TestMachine::LoadConfig (const std::string & machineId, MachineConfig & outConfig)
{
    FixtureProvider  fixtures;
    fs::path         root       = fs::path (fixtures.GetRoot());
    int              resourceId = 0;
    std::string      jsonText;
    std::string      error;
    HRESULT          hr         = S_OK;



    for (const EmbeddedConfig & cfg : s_kEmbeddedConfigs)
    {
        if (cfg.machineName == machineId)
        {
            resourceId = cfg.resourceId;
            break;
        }
    }

    Assert::AreNotEqual (0, resourceId,
        std::format (L"'{}' is not a machine Casso ships",
                     TextEncoding::NarrowToWide (machineId)).c_str());

    jsonText = EmbeddedMachineJson::Load (resourceId);

    auto  resolveFlat = MakeFixtureResolver();

    hr = MachineConfigLoader::Load (jsonText,
                                    machineId,
                                    { root },
                                    resolveFlat,
                                    outConfig,
                                    error);

    AssertSucceeded (hr,
        std::format (L"{} config must load: {}",
                     TextEncoding::NarrowToWide (machineId),
                     TextEncoding::NarrowToWide (error)).c_str());
}





////////////////////////////////////////////////////////////////////////////////
//
//  TestMachine::MakeFixtureResolver
//
//  Resolves a ROM by its file name in UnitTest/Fixtures, which keeps the
//  ROMs flat.
//
////////////////////////////////////////////////////////////////////////////////

MachineConfigLoader::FileResolver TestMachine::MakeFixtureResolver()
{
    FixtureProvider  fixtures;
    fs::path         root = fs::path (fixtures.GetRoot());



    return [root] (const std::vector<fs::path> &, const fs::path & romRelPath) -> fs::path
    {
        fs::path  candidate = root / romRelPath.filename();



        return (fs::exists (candidate) ? candidate : fs::path());
    };
}






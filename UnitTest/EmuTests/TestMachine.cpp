#include "Pch.h"

#include "TestMachine.h"

#include "Core/Prng.h"
#include "Core/TextEncoding.h"
#include "Devices/BlockDevice/BlockDeviceCatalog.h"
#include "EmbeddedMachineConfigs.h"

#include "EmbeddedMachineJson.h"
#include "FixtureProvider.h"
#include "HResultAssert.h"
#include "Machines/MachineDefinition.h"
#include "Machines/MachineDefinitions.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace fs = std::filesystem;





////////////////////////////////////////////////////////////////////////////////
//
//  TestMachine::TestMachine
//
////////////////////////////////////////////////////////////////////////////////

TestMachine::TestMachine (const std::string & machineId, Slots slots)
    : m_nothingListening (std::make_unique<MachineBuildServices>()),
      m_builder          (std::make_unique<MachineBuilder> (*this, *m_nothingListening))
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
    : m_nothingListening (std::make_unique<MachineBuildServices> (MakeServices (machineId, customize))),
      m_builder          (std::make_unique<MachineBuilder> (*this, *m_nothingListening))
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
    : m_nothingListening (std::make_unique<MachineBuildServices> (MakeServices (machineId, customize))),
      m_builder          (std::make_unique<MachineBuilder> (*this, *m_nothingListening))
{
    SetVideoTiming (nullptr);     // untimed unless built with Video::Timed
    FixtureProvider  fixtures;
    fs::path         root = fs::path (fixtures.GetRoot());



    GetStorage().SetBlockMediaFileIo (&fileIo);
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
    : m_nothingListening (std::make_unique<MachineBuildServices>()),
      m_builder          (std::make_unique<MachineBuilder> (*this, *m_nothingListening))
{
    SetVideoTiming (nullptr);     // untimed unless built with Video::Timed
    FixtureProvider  fixtures;
    fs::path         root = fs::path (fixtures.GetRoot());



    GetStorage().SetBlockMediaFileIo (&fileIo);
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
    : m_nothingListening (std::make_unique<MachineBuildServices>()),
      m_builder          (std::make_unique<MachineBuilder> (*this, *m_nothingListening))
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
    : m_nothingListening (std::make_unique<MachineBuildServices>()),
      m_builder          (std::make_unique<MachineBuilder> (*this, *m_nothingListening))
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

    //  The emulator gives every machine a video timing model before it is
    //  built, so $C019 and the //c mouse see the frame; so does a test
    //  machine built this way, as HeadlessMachineFactory::Build does.
    SetVideoTiming (std::make_unique<VideoTiming>());

    BuildFrom (machineId, config);
}





////////////////////////////////////////////////////////////////////////////////
//
//  TestMachine::EnsureVideoTiming
//
////////////////////////////////////////////////////////////////////////////////

void TestMachine::EnsureVideoTiming()
{
    bool  isUntimed = GetVideoTiming() == nullptr;



    if (isUntimed)
    {
        SetVideoTiming (std::make_unique<VideoTiming>());
    }

    GetCpu()->SetVideoTiming (GetVideoTiming());

    //  The build wired the floating bus with no timing, so it reads the last
    //  byte on the bus; rewired, it reads what the video scanner reads.
    if (isUntimed)
    {
        m_builder->WireFloatingBus();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  TestMachine::BuildFrom
//
////////////////////////////////////////////////////////////////////////////////

void TestMachine::BuildFrom (const std::string & machineId, const MachineConfig & config)
{
    std::wstring  wide = TextEncoding::NarrowToWide (GetShippedId (machineId));
    HRESULT       hr   = S_OK;



    SetPrng (std::make_unique<Prng> (kSeed));
    SetCurrentMachineName (wide);
    GetStorage().SetStockImageFolder (kpszStockFolder);

    if (!m_hasOwnBlockFiles)
    {
        GetStorage().SetBlockMediaFileIo (m_blockFiles.get());
    }

    GetConfig() = config;

    hr = m_builder->Build (config);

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
    LoadConfigJson (machineId, GetShippedJson (machineId), outConfig);
}





////////////////////////////////////////////////////////////////////////////////
//
//  TestMachine::GetShippedJson
//
////////////////////////////////////////////////////////////////////////////////

std::string TestMachine::GetShippedJson (const std::string & machineId)
{
    std::string  shippedId  = GetShippedId (machineId);
    int          resourceId = 0;



    for (const EmbeddedConfig & cfg : s_kEmbeddedConfigs)
    {
        if (cfg.machineName == shippedId)
        {
            resourceId = cfg.resourceId;
            break;
        }
    }

    Assert::AreNotEqual (0, resourceId,
        std::format (L"'{}' is not a machine Casso ships",
                     TextEncoding::NarrowToWide (machineId)).c_str());

    return EmbeddedMachineJson::Load (resourceId);
}





////////////////////////////////////////////////////////////////////////////////
//
//  TestMachine::LoadConfigJson
//
//  A config's JSON through the shipped loader, with the ROMs resolved as
//  LoadConfig resolves them.
//
////////////////////////////////////////////////////////////////////////////////

void TestMachine::LoadConfigJson (
    const std::string  & machineId,
    const std::string  & jsonText,
    MachineConfig      & outConfig)
{
    FixtureProvider  fixtures;
    fs::path         root       = fs::path (fixtures.GetRoot());
    std::string      shippedId  = GetShippedId (machineId);
    std::string      error;
    HRESULT          hr         = S_OK;
    auto             resolver   = MakeFixtureResolver();



    hr = MachineConfigLoader::Load (jsonText,
                                    shippedId,
                                    { root },
                                    resolver,
                                    outConfig,
                                    error);

    AssertSucceeded (hr,
        std::format (L"{} config must load: {}",
                     TextEncoding::NarrowToWide (machineId),
                     TextEncoding::NarrowToWide (error)).c_str());
}





////////////////////////////////////////////////////////////////////////////////
//
//  TestMachine::PlugInSerialLoopbacks
//
////////////////////////////////////////////////////////////////////////////////

void TestMachine::PlugInSerialLoopbacks (MachineConfig & config)
{
    for (PortConfig & port : config.ports)
    {
        if (port.name == kpszSerialPort1Name || port.name == kpszSerialPort2Name)
        {
            port.device = kpszSerialLoopback;
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  TestMachine::GetShippedId
//
//  The shipped id a name matches when case is ignored, or the name unchanged,
//  as HeadlessMachineFactory matches it.
//
////////////////////////////////////////////////////////////////////////////////

std::string TestMachine::GetShippedId (const std::string & machineId)
{
    for (const EmbeddedConfig & cfg : s_kEmbeddedConfigs)
    {
        std::string  name (cfg.machineName);



        if (_stricmp (name.c_str(), machineId.c_str()) == 0)
        {
            return name;
        }
    }

    return machineId;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TestMachine::ResolveCard
//
////////////////////////////////////////////////////////////////////////////////

void TestMachine::ResolveCard (const std::string & machineId, SlotConfig & slot)
{
    FixtureProvider  fixtures;
    fs::path         root = fs::path (fixtures.GetRoot());



    MachineConfigLoader::ResolveBlockCard (machineId, { root }, MakeFixtureResolver(), slot);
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






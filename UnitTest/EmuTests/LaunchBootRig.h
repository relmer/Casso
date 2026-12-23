#pragma once

#include "Pch.h"

#include "../EhmTestHelper.h"
#include "BootMarker.h"
#include "FakeDiskFileIo.h"
#include "TestMachine.h"
#include "Woz35Builder.h"
#include "Config/LaunchPlacement.h"
#include "Config/StockMachines.h"
#include "Core/TextEncoding.h"
#include "Devices/BlockDevice/BlockDeviceMedia.h"
#include "Devices/Floppy35/Gcr35Track.h"
#include "Machines/Apple2/Common/NibbleFormat.h"





////////////////////////////////////////////////////////////////////////////////
//
//  LaunchBootRig
//
//  Opens an image on a stock model, in the temporary machine `--launch`
//  builds, and boots it. Each image has only BootMarker's program.
//
////////////////////////////////////////////////////////////////////////////////

class LaunchBootRig
{
public:
    static constexpr size_t  kBlockBytes = BlockDeviceMedia::kBlockBytes;
    static constexpr size_t  kBlocks800K = 1600;
    static constexpr size_t  kBlocks32M  = 65535;

    static constexpr const char *  kDskPath = "C:\\disks\\a.dsk";
    static constexpr const char *  kPoPath  = "C:\\disks\\a.po";
    static constexpr const char *  kWozPath = "C:\\disks\\a.woz";
    static constexpr const char *  kHdvPath = "C:\\disks\\a.hdv";


    static void  AddFile (FakeDiskFileIo & io, const std::string & path, const std::vector<Byte> & image)
    {
        io.files[path]  = image;
        io.stamps[path] = FileStamp { image.size(), 1 };
    }


    //  A 3.5-inch WOZ with a boot program in block 0. Only the first track is
    //  in it, so building it takes milliseconds.
    static std::vector<Byte>  MakeWoz()
    {
        std::set<int>  omitted;



        for (int entry = 1; entry < Gcr35Track::kTracks * 2; entry++)
        {
            omitted.insert (entry);
        }

        return Woz35Builder::Build (BootMarker::MakeDisk (kBlocks800K * kBlockBytes), omitted);
    }


    static LaunchPlan  Place (FakeDiskFileIo & io, const std::string & path, const char * modelId)
    {
        MachineConfig  stock;



        TestMachine::LoadConfig (modelId, stock);

        return LaunchPlacement::Place (DiskImageFacts::Read (io, path), path, *StockMachines::Find (modelId), stock);
    }


    //  Opens `path` on a model as --launch does, and runs it until its boot
    //  program does. `floppy` is what goes in the Disk II, when the plan has
    //  the image there.
    static void  AssertBoots (FakeDiskFileIo & io, const std::string & path, const char * modelId, const std::vector<Byte> & floppy = {})
    {
        LaunchPlan                    plan  = Place (io, path, modelId);
        std::wstring                  name  = TextEncoding::NarrowToWide (modelId);
        std::unique_ptr<TestMachine>  machine;
        uint64_t                      spent = 0;



        Assert::IsTrue (plan.refusal.empty(), plan.refusal.c_str());

        machine = Build (io, plan, modelId);

        Assert::AreEqual (floppy.empty(), plan.disk1Path.empty(), L"a 5.25-inch image, and no other, goes in the Disk II");

        if (!plan.disk1Path.empty())
        {
            AssertSucceeded (machine->GetDiskStore().MountFromBytes (6, 0, path, DiskFormat::Dsk, floppy));
        }

        //  Power on alone, as Casso starts the machine: the ROM, or the
        //  boot slot the plan sets, starts the image.
        machine->PowerCycle();
        spent = BootMarker::RunUntilBooted (*machine, kBootCap, name + L" boots the image");

        Microsoft::VisualStudio::CppUnitTestFramework::Logger::WriteMessage (std::format ("{}: {} cycles\n", modelId, spent).c_str());
    }


    static void  AssertRefused (FakeDiskFileIo & io, const std::string & path, const char * modelId)
    {
        LaunchPlan  plan = Place (io, path, modelId);



        Assert::IsTrue (plan.IsRefused(), TextEncoding::NarrowToWide (modelId).c_str());
        Assert::IsFalse (plan.refusal.empty(), L"with a reason");
    }


    static void  Boot140K (const char * modelId)
    {
        FakeDiskFileIo     io;
        std::vector<Byte>  disk = BootMarker::MakeDisk (NibbleFormat::kImageByteSize);



        AddFile     (io, kDskPath, disk);
        AssertBoots (io, kDskPath, modelId, disk);
    }


    static void  Boot800K (const char * modelId)
    {
        FakeDiskFileIo  io;



        AddFile     (io, kPoPath, BootMarker::MakeDisk (kBlocks800K * kBlockBytes));
        AssertBoots (io, kPoPath, modelId);
    }


    static void  BootWoz (const char * modelId)
    {
        FakeDiskFileIo  io;



        AddFile     (io, kWozPath, MakeWoz());
        AssertBoots (io, kWozPath, modelId);
    }


    static void  Boot32MB (const char * modelId)
    {
        FakeDiskFileIo  io;



        AddFile     (io, kHdvPath, BootMarker::MakeDisk (kBlocks32M * kBlockBytes));
        AssertBoots (io, kHdvPath, modelId);
    }


private:
    using Assert = Microsoft::VisualStudio::CppUnitTestFramework::Assert;

    static constexpr uint64_t  kBootCap = 10'000'000ULL;


    static std::unique_ptr<TestMachine>  Build (FakeDiskFileIo & io, const LaunchPlan & plan, const char * modelId)
    {
        std::vector<TestMachine::BlockCard>  cards;



        if (!StockMachines::Find (modelId)->hasSlots)
        {
            return std::make_unique<TestMachine> (modelId, plan.config.ports, io);
        }

        for (const SlotConfig & entry : plan.config.slots)
        {
            bool  isAdded = std::ranges::find (plan.addedSlots, entry.slot) != plan.addedSlots.end();



            //  A card on Casso's firmware stays in the config, as --launch builds it;
            //  the others have their firmware looked up out of the fixtures.
            if (isAdded && !entry.cassoFirmware)
            {
                cards.push_back (TestMachine::BlockCard { entry.slot, entry.device, entry.ports, entry.cassoFirmware });
            }
        }

        return std::make_unique<TestMachine> (modelId, TestMachine::Slots::AsShipped, cards, io,
                                              [&plan] (MachineConfig & config, MachineBuildServices &) { config = plan.config; });
    }
};

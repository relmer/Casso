#include "Pch.h"

#include "DiskLossBench.h"
#include "DiskManagerRig.h"
#include "HResultAssert.h"
#include "TestMachine.h"
#include "Config/DiskSettings.h"
#include "Core/PathResolver.h"
#include "Shell/DiskManager.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  SavedDiskPathsTests
//
//  The disk path a drive has in the settings, for the next launch, against a
//  store whose saves can fail.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (SavedDiskPathsTests)
{
public:

    static constexpr int  kSlot  = SharedImageRig::kSlot;
    static constexpr int  kDrive = SharedImageRig::kDrive;



    struct Rig
    {
        TestMachine                      machine { "Apple2e" };
        std::unique_ptr<DiskManagerRig>  shell   = std::make_unique<DiskManagerRig>();
        DiskLossBench                    bench   { BenchDisk::Dsk };
        std::unique_ptr<DiskManager>     manager;

        Rig()
        {
            std::filesystem::path  folder;



            shell->machineName = L"Apple2e";
            folder             = PathResolver::GetDataFolder() / L"Machines" / shell->machineName;

            AssertSucceeded (shell->fs.WriteAllText ((folder / L"Apple2e.json").wstring(), "{}"));
            AssertSucceeded (DiskSettings::WriteSavedDiskPath (shell->config, shell->fs, kSlot, kDrive, shell->machineName, ToWide (bench.rig.imagePath)));

            manager = std::make_unique<DiskManager> (machine, bench.rig.store, shell->audioSources, shell->audio, shell->widgets,
                                                     shell->widgetState, shell->chrome, shell->cpuManager, shell->machineName,
                                                     shell->config, shell->fs, shell->writeProtect, shell->workingDirectory);

            bench.rig.store.SetBayChangeSink ([this] (int slot, int drive, BayChange change)
            {
                bench.drive.SetDiskImage (bench.rig.store.GetImageInDrive (slot, drive));
                manager->OnBayChange     (slot, drive, change);
            });

            bench.rig.store.SetBayMovedSink ([this] (int slot, int drive, const std::string & path)
            {
                manager->OnBayMoved (slot, drive, path);
            });
        }

        //  The manager is destroyed before the store.
        ~Rig()
        {
            bench.rig.store.SetBayChangeSink (nullptr);
            bench.rig.store.SetBayMovedSink  (nullptr);
        }

        void  Do (BenchStep step)
        {
            bench.Do (step);
        }

        std::string  GetSaved()
        {
            std::wstring  path;



            AssertSucceeded (DiskSettings::ReadSavedDiskPath (shell->config, shell->fs, kSlot, kDrive, shell->machineName, path));

            return std::filesystem::path (path).string();
        }

        static std::wstring  ToWide (const std::string & text) { return std::filesystem::path (text).wstring(); }
    };



    TEST_METHOD (AnEject_ClearsThePath)
    {
        std::unique_ptr<Rig>    owner = std::make_unique<Rig>();
        Rig                   & rig   = *owner;



        rig.manager->EjectDisk (kSlot, kDrive);

        Assert::AreEqual (std::string(), rig.GetSaved());
    }


    TEST_METHOD (AnEjectThatEndsWithAQuestion_ClearsThePathWithTheAnswer)
    {
        for (BenchStep answer : { BenchStep::SaveAs, BenchStep::Discard })
        {
            std::unique_ptr<Rig>    owner = std::make_unique<Rig>();
            Rig                   & rig   = *owner;



            rig.Do (BenchStep::SavesFail);
            rig.Do (BenchStep::Write);
            rig.manager->EjectDisk (kSlot, kDrive);

            Assert::IsTrue   (rig.bench.rig.store.IsMounted (kSlot, kDrive));
            Assert::AreEqual (rig.bench.rig.imagePath, rig.GetSaved(), L"the disk is in the drive");

            rig.Do (answer);

            Assert::IsFalse  (rig.bench.rig.store.IsMounted (kSlot, kDrive));
            Assert::AreEqual (std::string(), rig.GetSaved());
        }
    }


    TEST_METHOD (ADiscardedDiskWhoseFileIsGone_ClearsThePath)
    {
        std::unique_ptr<Rig>    owner = std::make_unique<Rig>();
        Rig                   & rig   = *owner;



        rig.Do (BenchStep::DeleteFile);
        rig.Do (BenchStep::Settle);
        rig.Do (BenchStep::Discard);

        Assert::AreEqual (std::string(), rig.GetSaved());
    }


    //  The next launch puts the disk that is in the drive now back in it.
    TEST_METHOD (ADiskMovedToAnotherFile_SavesThePathOfThatFile)
    {
        using enum BenchStep;

        const std::vector<std::vector<BenchStep>>  kMoves =
        {
            { ChangeFile, Settle, Write, Keep },
            { DeleteFile, Settle, SaveAs },
            { HalfTrackWrite, DeleteFile, Settle, SaveAs },
        };

        std::wstring  failures;
        size_t        i        = 0;



        for (i = 0; i < kMoves.size(); i++)
        {
            std::unique_ptr<Rig>  rig     = std::make_unique<Rig>();
            std::string           path;
            std::wstring          problem;



            for (BenchStep step : kMoves[i])
            {
                rig->Do (step);
            }

            path = rig->bench.rig.store.GetSourcePath (kSlot, kDrive);

            if (path != rig->GetSaved())
            {
                problem = std::format (L"the drive has {}, and the saved path is {}", Rig::ToWide (path), Rig::ToWide (rig->GetSaved()));
            }

            failures += DiskLossBench::JudgeRow (std::format (L"saved path, list {}", i + 1).c_str(), RowMark::None, problem);
        }

        Assert::IsTrue (failures.empty(), failures.c_str());
    }


    //  An eject with a changed file saves the guest's disk to a copy first.
    TEST_METHOD (AnEjectThatMovesTheDiskFirst_ClearsThePath)
    {
        std::unique_ptr<Rig>    owner = std::make_unique<Rig>();
        Rig                   & rig   = *owner;



        rig.Do (BenchStep::Write);
        rig.Do (BenchStep::ChangeFile);
        rig.manager->EjectDisk (kSlot, kDrive);

        Assert::IsFalse  (rig.bench.rig.store.IsMounted (kSlot, kDrive));
        Assert::AreEqual (std::string(), rig.GetSaved());
    }
};

#include "Pch.h"

#include "Core/TextEncoding.h"
#include "Debugger/Pascal/PascalCodeFiles.h"
#include "Debugger/Pascal/PascalListingFinder.h"
#include "DebuggerTests/Pascal/PascalListingRig.h"
#include "DebuggerTests/Pascal/PascalPaneRig.h"
#include "Devices/Disk/FilePath.h"
#include "Machines/Apple2/Common/NibbleFormat.h"
#include "Machines/Apple2/Common/PascalVolume.h"
#include "Machines/Apple2/Common/ProDosSkeleton.h"
#include "Machines/Apple2/Common/ProDosVolume.h"
#include "Machines/Apple2/Common/VolumeTypes.h"
#include "Ui/Debugger/PascalNoticeInfobar.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  PascalListingFinderTests
//
//  Listings on Pascal disks built in memory, with a program stopped that is on one
//  of them.
//
////////////////////////////////////////////////////////////////////////////////

namespace DebuggerTests
{
    TEST_CLASS (PascalListingFinderTests)
    {
    public:

        using Rig = PascalListingRig;

        static constexpr const char  * kListing = "SYSTEM.LST.TEXT";
        static constexpr const char  * kUsed    = "Using the listing SYSTEM.LST.TEXT from the disk.";

        struct DiskRig : PascalSessionRig
        {
            static DebugMountedDisk MakeDisk (const std::string & text, int listingDay = 0, int codeDay = 0, const BuiltSegment & segment = MakeLoops())
            {
                DebugMountedDisk  disk;



                disk.path    = "C:\\Disks\\Work.dsk";
                disk.sectors = PascalImageBuilder::MakeDisk ("WORK");
                PascalImageBuilder::AddCode (disk.sectors, "LOOPS.CODE", segment, codeDay);
                PascalImageBuilder::AddText (disk.sectors, "NOTES.TEXT", "Nothing here.\r");
                PascalImageBuilder::AddText (disk.sectors, "LOOPS.TEXT", "PROGRAM LOOPS;\rBEGIN\rEND.\r");

                if (!text.empty())
                {
                    PascalImageBuilder::AddText (disk.sectors, kListing, text, listingDay);
                }

                return disk;
            }

            void Insert (std::vector<DebugMountedDisk> disks)
            {
                target.mountedDisks = std::move (disks);
                target.mountedDisksStamp++;
            }

            //  The file the top frame's line is in, and the infobar's text.
            std::string GetFile()
            {
                std::shared_ptr<const PascalView>  view = session.GetPascalView();



                Assert::IsTrue (view != nullptr && !view->frames.empty());
                return view->frames.front().file;
            }
        };

        //  A SOS disk of an Apple ///, with a program and its listing in a folder.
        TEST_METHOD (The_listing_and_the_program_are_found_on_a_SOS_disk)
        {
            constexpr Byte       kText   = 4;
            BuiltSegment         segment = DiskRig::MakeLoops();
            DebugMountedDisk     disk;
            PascalListingFinder  finder;
            PascalCodeFiles      files;
            std::vector<Byte>    listing;
            std::string          plain   = Rig::MakeLoops();
            size_t               bad     = 0;
            auto                 write   = [&disk] (const char * path, Byte type, std::vector<Byte> bytes)
            {
                FilePayload        payload;
                std::vector<Byte>  changed;



                payload.type  = type;
                payload.bytes = std::move (bytes);
                Assert::AreEqual (S_OK, ProDosVolume (disk.sectors).Write (FilePath::Parse (path), payload, changed), TextEncoding::NarrowToWide (path).c_str());
                disk.sectors = std::move (changed);
            };



            Assert::AreEqual (S_OK, PascalVolume::EncodeText (plain, listing, bad));
            disk.sectors.resize (NibbleFormat::kImageByteSize);
            Assert::AreEqual (S_OK, ProDosSkeleton::Write (disk.sectors, "WORK"));
            {
                std::vector<Byte>  changed;



                Assert::AreEqual (S_OK, ProDosVolume (disk.sectors).CreateDirectory (FilePath::Parse ("SUB"), changed));
                disk.sectors = std::move (changed);
            }

            write ("SUB/LOOPS.CODE", PascalVolume::kKindCode, PascalImageBuilder::MakeCodeFile ({ &segment, 1 }));
            write ("SUB/LOOPS.TEXT", PascalVolume::kKindText, listing);
            write ("SYSTEM.PASCAL",  PascalVolume::kKindData, PascalImageBuilder::MakeCodeFile ({ &segment, 1 }));
            write ("DATA",           PascalVolume::kKindData, PascalImageBuilder::MakeCodeFile ({ &segment, 1 }));
            write ("PLAIN",          kText,                   std::vector<Byte> (plain.begin(), plain.end()));
            write ("NOTES",          kText,                   { 'N', 'O', '\r' });

            finder.SetDisks ({ disk });
            files.SetDisks  ({ disk });

            Assert::AreEqual ((size_t) 2, finder.GetFound().size());
            Assert::AreEqual (std::string ("WORK:PLAIN"),          finder.GetFound()[0].path);
            Assert::AreEqual (std::string ("WORK:SUB/LOOPS.TEXT"), finder.GetFound()[1].path);
            Assert::IsTrue   (finder.HasVolume ("WORK"));
            Assert::AreEqual ((size_t) 2, files.GetFiles().size());
            Assert::AreEqual (std::string ("SYSTEM.PASCAL"),  files.GetFiles()[0].GetId().file);
            Assert::AreEqual (std::string ("SUB/LOOPS.CODE"), files.GetFiles()[1].GetId().file);
        }

        TEST_METHOD (The_listings_are_found_among_the_text_files)
        {
            PascalListingFinder  finder;
            DebugMountedDisk     disk  = DiskRig::MakeDisk (Rig::MakeLoops(), 3);
            DebugMountedDisk     other;
            std::string          plain = Rig::MakeLoops();



            //  One with no .TEXT at the end of its name is a data file, and a disk of
            //  another system isn't read.
            other.sectors = PascalImageBuilder::MakeDisk ("OTHER");
            PascalImageBuilder::AddFile (other.sectors, "LOOPS.LST", std::vector<Byte> (plain.begin(), plain.end()));
            finder.SetDisks ({ disk, other, { .sectors = std::vector<Byte> (disk.sectors.size(), 0) } });

            Assert::AreEqual ((size_t) 2, finder.GetFound().size());
            Assert::AreEqual (std::string ("WORK:SYSTEM.LST.TEXT"), finder.GetFound()[0].path);
            Assert::AreEqual ((int) PascalVolume::MakeDate (1984, 1, 3), (int) finder.GetFound()[0].date);
            Assert::AreEqual (std::string ("OTHER:LOOPS.LST"),      finder.GetFound()[1].path);
            Assert::AreEqual (plain,                                finder.GetFound()[1].text);
            Assert::IsTrue   (finder.HasVolume ("WORK") && finder.HasVolume ("OTHER") && !finder.HasVolume ("LOOPS"));
        }

        TEST_METHOD (The_program_that_runs_has_its_listing_with_no_command)
        {
            DiskRig  rig;



            rig.Insert ({ DiskRig::MakeDisk (Rig::MakeLoops()) });

            Assert::AreEqual (std::string (kListing), rig.GetFile());
            Assert::AreEqual (5,                      rig.session.GetPascalView()->frames.front().line);
            Assert::AreEqual (std::string (kUsed),    rig.session.GetPascalNotice());
            Assert::IsTrue   (rig.GetText (rig.RunOk ("PASCAL LISTING")).contains ("WORK:SYSTEM.LST.TEXT: in use"));
        }

        TEST_METHOD (A_program_that_does_not_run_has_no_infobar)
        {
            DiskRig       rig;
            BuiltSegment  other = PascalSessionRig::MakeLoops();



            other.procedures[1].code[1] = 3;
            rig.Insert ({ DiskRig::MakeDisk (Rig::MakeLoops (20), 0, 0, other) });
            rig.GetFile();
            Assert::AreEqual (std::string(), rig.session.GetPascalNotice());
        }

        TEST_METHOD (The_listing_is_read_again_after_the_file_changes)
        {
            DiskRig      rig;
            std::string  changed = Rig::MakeLoops();



            rig.Insert ({ DiskRig::MakeDisk (Rig::MakeLoops()) });
            rig.GetFile();
            rig.RunOk ("BP PASCAL SYSTEM.LST.TEXT:5");

            //  A line more before the breakpoint's line, which has other code now.
            changed = Rig::MakeRow (1,  1, 1, {}, 1,  "PROGRAM LOOPS;")   +
                      Rig::MakeRow (2,  1, 1, {}, 3,  "VAR X : INTEGER;") +
                      Rig::MakeRow (3,  1, 2, {}, 1,  "PROCEDURE ADD; VAR X : INTEGER;") +
                      Rig::MakeRow (4,  1, 2, 0,  0,  "BEGIN")            +
                      Rig::MakeRow (5,  1, 2, 1,  0,  "  X := X + 2;")    +
                      Rig::MakeRow (6,  1, 2, 0,  5,  "END; (* CHANGED *)") +
                      Rig::MakeRow (7,  1, 2, 0,  18, "")                 +
                      Rig::MakeRow (8,  1, 1, 0,  0,  "BEGIN")            +
                      Rig::MakeRow (9,  1, 1, 1,  0,  "  X := X + 2;")    +
                      Rig::MakeRow (10, 1, 1, 0,  5,  "END.");
            rig.Insert ({ DiskRig::MakeDisk (changed) });

            Assert::AreEqual (std::string (kListing), rig.GetFile());
            Assert::AreEqual ((size_t) 1, rig.session.GetPascal().GetSources().GetListings().size());
            Assert::IsTrue   (rig.session.GetPascalSources()->front()->text.contains ("CHANGED"));
            Assert::AreEqual (5, rig.session.GetBreakpoints().GetAll().front().pascalSpec->line);
            Assert::IsTrue   (rig.session.GetBreakpoints().GetAll().front().pascalSpec->hasPosition);

            //  Taken out, the listing stays. Deleted, it doesn't.
            rig.Insert ({});
            Assert::AreEqual (std::string (kListing), rig.GetFile());
            rig.Insert ({ DiskRig::MakeDisk ("") });
            Assert::AreNotEqual (std::string (kListing), rig.GetFile());
            Assert::IsTrue (rig.session.GetPascal().GetSources().GetListings().empty());
        }

        TEST_METHOD (A_listing_that_fails_the_check_is_not_used)
        {
            for (const auto & [length, listingDay, codeDay, notice] : { std::tuple (20, 0, 0, "The listing SYSTEM.LST.TEXT is from a different version of LOOPS.CODE. Casso is showing decompiled Pascal."),
                                                                        std::tuple (18, 3, 4, "The listing SYSTEM.LST.TEXT is older than LOOPS.CODE. Casso is showing decompiled Pascal."),
                                                                        std::tuple (18, 4, 4, kUsed) })
            {
                DiskRig  rig;
                bool     isUsed = std::string (notice) == kUsed;



                rig.Insert ({ DiskRig::MakeDisk (Rig::MakeLoops (length), listingDay, codeDay) });
                Assert::AreEqual (isUsed, rig.GetFile() == kListing);
                Assert::AreEqual (std::string (notice), rig.session.GetPascalNotice());
                Assert::AreEqual (!isUsed, rig.session.GetPascalSources()->front()->IsDecompiled());
            }
        }

        TEST_METHOD (A_loaded_listing_takes_the_place_of_the_disks)
        {
            DiskRig  rig;



            AssertSucceeded (rig.files.WriteAllText (rig.session.GetHostFiles().ResolvePath ("host.lst"),  Rig::MakeLoops()),   L"host.lst");
            AssertSucceeded (rig.files.WriteAllText (rig.session.GetHostFiles().ResolvePath ("stale.lst"), Rig::MakeLoops (20)), L"stale.lst");

            for (bool isDiskFirst : { true, false })
            {
                rig.Insert (isDiskFirst ? std::vector<DebugMountedDisk> { DiskRig::MakeDisk (Rig::MakeLoops()) } : std::vector<DebugMountedDisk>());
                rig.GetFile();
                rig.RunOk ("PASCAL LISTING host.lst");
                rig.Insert ({ DiskRig::MakeDisk (Rig::MakeLoops()) });
                Assert::AreEqual (std::string ("host.lst"), rig.GetFile());
                Assert::AreEqual (std::string(), rig.session.GetPascalNotice());
                Assert::IsTrue   (rig.GetText (rig.RunOk ("PASCAL LISTING")).contains ("WORK:SYSTEM.LST.TEXT: not used"));
            }

            //  With one of another version loaded, the disk's is used.
            rig.RunOk ("PASCAL LISTING stale.lst");
            Assert::AreEqual (std::string (kListing), rig.GetFile());
            Assert::AreEqual (std::string (kUsed), rig.session.GetPascalNotice());
        }

        TEST_METHOD (Two_disks_with_a_listing_of_the_same_file_name)
        {
            DiskRig           rig;
            DebugMountedDisk  other;



            other.sectors = PascalImageBuilder::MakeDisk ("OTHER");
            PascalImageBuilder::AddText (other.sectors, kListing, Rig::MakeRow (1, 1, 1, {}, 1, "PROGRAM Q;") + Rig::MakeRow (2, 1, 1, 0, 0, "BEGIN") + Rig::MakeRow (3, 1, 1, 0, 0, "END."));
            rig.Insert ({ other, DiskRig::MakeDisk (Rig::MakeLoops()) });
            rig.GetFile();

            rig.RunOk ("BP PASCAL WORK:SYSTEM.LST.TEXT:5");
            Assert::AreEqual (std::string ("WORK:SYSTEM.LST.TEXT"), rig.session.GetBreakpoints().GetAll().front().pascalSpec->file);
            Assert::IsTrue   (rig.session.GetBreakpoints().GetAll().front().pascalSpec->hasPosition);
        }

        TEST_METHOD (The_infobar_that_was_closed_stays_down_for_the_next_run)
        {
            DiskRig                              rig;
            std::unique_ptr<PascalPaneWindow>    window  = std::make_unique<PascalPaneWindow>();
            PascalNoticeInfobar                * infobar = nullptr;



            rig.Insert ({ DiskRig::MakeDisk (Rig::MakeLoops()) });
            window->OnCreate();
            window->Show (window->MakeSnapshot (rig.session));
            infobar = window->GetPascalNoticeForTest();
            Assert::IsTrue  (infobar->IsShown());

            infobar->GetCloseButton()->Click();
            infobar->Apply  ("");
            infobar->Apply  (kUsed);
            Assert::IsFalse (infobar->IsShown());
            infobar->Apply  ("Another text.");
            Assert::IsTrue  (infobar->IsShown());
        }
    };
}

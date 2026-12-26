#include "Pch.h"

#include "HResultAssert.h"
#include "ReverseSessionRig.h"
#include "TestMachine.h"
#include "Core/StateReader.h"
#include "Debugger/Reverse/ReverseHost.h"
#include "Devices/Disk/DiskImage.h"
#include "Devices/Disk/PackedImage.h"
#include "Machines/Apple2/Common/Disk2Controller.h"
#include "Machines/Apple2/Common/NibbleFormat.h"
#include "Shell/SavedHistory.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





namespace SavedHistoryTests
{
    static constexpr uint64_t  kRecordCycles = 400'000;
    static constexpr uint64_t  kBranchCycles = 120'000;
    static constexpr uint64_t  kBack         = 2'000;
    static constexpr uint64_t  kErasedCycles = 60'000;
    static constexpr int       kBelow        = 12;
    static constexpr int       kErased       = 20;   // quarter tracks
    static constexpr int       kWide         = 22;
    static constexpr int       kAbove        = 28;





    ////////////////////////////////////////////////////////////////////////////////
    //
    //  SavedHistoryTests
    //
    //  A machine's history saved in a state file's section and read back:
    //  every field survives the trip, Parse fails on a damaged section, and
    //  a history with a fork loads into another machine at the same live
    //  end, where a switch to the branch lands exactly as on the machine it
    //  was saved from.
    //
    ////////////////////////////////////////////////////////////////////////////////

    TEST_CLASS (SavedHistoryTests)
    {
    public:

        //  The machine run cycles on, with keys and paddle moves fed to it a
        //  slice at a time.
        static void Run (TestMachine & machine, uint64_t cycles)
        {
            constexpr uint64_t  kSlice = 1000;



            for (uint64_t slice = 0; slice < cycles / kSlice; slice++)
            {
                ReverseSessionRig::Feed (machine, static_cast<size_t> (slice));
                machine.GetHostInput().Sample();
                machine.GetRunner().RunCycles (kSlice);
            }
        }


        //  A //e with history, forked kBack instructions before its live
        //  end, then run on from the fork.
        static void RecordWithFork (TestMachine & machine, ReverseHost & host)
        {
            ReverseResult  result;
            HRESULT        hr = S_OK;



            ReverseSessionRig::Prepare (machine);

            hr = host.StartRecording (ReverseSessionRig::MakeSettings (1));
            AssertSucceeded (hr, L"StartRecording");

            Run (machine, kRecordCycles);

            hr = host.Execute (ReverseCommand::Seek, machine.GetRunner().GetPosition() - kBack, nullptr, result);
            AssertSucceeded (hr, L"Seek");

            hr = host.Fork();
            AssertSucceeded (hr, L"Fork");

            Run (machine, kBranchCycles);
        }


        static SavedImageHistory::RetainedDisk MakeRetainedDisk (bool isWoz)
        {
            SavedImageHistory::RetainedDisk  disk;
            std::vector<Byte>                bytes (2048, 0x5A);
            HRESULT                          hr    = PackedImage::Pack (bytes, disk.image);



            AssertSucceeded (hr, L"Pack");

            disk.paths                       = { "Earlier.po", "Later.po" };
            disk.protect.imageFlag           = true;
            disk.protect.readOnlyFile        = true;
            disk.protect.flagKind            = WriteProtectFlagKind::TwoImg;
            disk.identity.recorded           = true;
            disk.identity.stamp.sizeBytes    = 2048;
            disk.identity.stamp.modifiedUnix = 1234;
            disk.isWoz                       = isWoz;
            disk.mediaId                     = 8;
            disk.writes                      = { 3, { 0, 3, 0 }, { 0x41, 0x42 } };

            return disk;
        }


        //  Two segments, each with keyframes and journal entries, a medium
        //  and a point to resume at, every field set to a distinct value.
        static SavedHistoryContents MakeContents()
        {
            SavedHistoryContents  contents;
            SavedKeyframeSegment  active;
            SavedKeyframeSegment  branch;
            KeyframeInfo          info;
            InputRecord           record;



            contents.fingerprint = 0x1234'5678'9ABC'DEF0;

            contents.keyframes.settings.intervalCycles = 170'300;
            contents.keyframes.settings.wholeEvery     = 30;
            contents.keyframes.settings.longestGroup   = 1800;
            contents.keyframes.nextBranchId            = 2;

            info.position     = 10;
            info.cycle        = 100;
            info.journalIndex = 3;
            info.checksum     = 0xAAAA;
            info.stateBytes   = 64;
            info.storedBytes  = 8;
            info.sideBytes    = 2;
            info.wallTime     = 77;
            info.isWhole      = true;
            active.infos.push_back   (info);
            active.offsets.push_back (0);

            info              = KeyframeInfo();
            info.position     = 20;
            info.cycle        = 200;
            info.checksum     = 0xBBBB;
            info.stateBytes   = 64;
            info.storedBytes  = 4;
            info.gapStart     = 15;
            info.hasGapBefore = true;
            info.isLiveEnd    = true;
            info.diskFiles    = std::make_shared<const DiskFilePaths> (DiskFilePaths { { DiskFileDrive::Floppy525, 6, 1, "C:\\Disks\\A.dsk" }, { DiskFileDrive::HardDisk, 7, 0, "C:\\Disks\\B.hdv" } });
            active.infos.push_back   (info);
            active.offsets.push_back (8);

            record.position   = 12;
            record.cycle      = 120;
            record.kind       = InputKind::DiskMount;
            record.value      = 6;
            record.detail     = 1;
            record.data       = 99;
            record.isObserved = true;
            record.payload    = "disk.dsk";

            active.firstJournalIndex    = 3;
            active.info.liveEndPosition = 25;
            active.info.liveEndCycle    = 250;
            active.records.push_back (record);

            info              = KeyframeInfo();
            info.position     = 30;
            info.cycle        = 300;
            info.checksum     = 0xCCCC;
            info.stateBytes   = 64;
            info.storedBytes  = 4;
            info.isBoundary   = true;
            branch.infos.push_back   (info);
            branch.offsets.push_back (12);

            branch.info.id              = 1;
            branch.info.forkPosition    = 15;
            branch.info.forkCycle       = 150;
            branch.info.liveEndPosition = 30;
            branch.info.liveEndCycle    = 300;
            branch.info.leftAtWallTime  = 88;
            branch.firstJournalIndex    = 4;

            record         = InputRecord();
            record.kind    = InputKind::KeyPress;
            record.value   = 0xC1;
            branch.records.push_back (record);

            contents.keyframes.segments.push_back (std::move (active));
            contents.keyframes.segments.push_back (std::move (branch));

            for (size_t i = 0; i < 16; i++)
            {
                contents.keyframes.arena.push_back (static_cast<Byte> (i * 7));
            }

            contents.media.push_back (SavedBayMedium { 6, 1, 42 });

            contents.keyframes.images.hardDisks.push_back  ({ { "First.hdv", "Second.hdv" }, { 7, { 5, 0, 7 }, { 0x4C, 0x4F, 0x47 } }, { MakeRetainedDisk (false) } });
            contents.keyframes.images.floppies35.push_back ({ { "Floppy.po" }, 9, { 8, 8, 9 }, { MakeRetainedDisk (true) } });

            contents.resumePosition = 22;
            contents.resumeCycle    = 220;

            return contents;
        }


        static void AssertSameLog (const SavedImageHistory::WriteLog & expected, const SavedImageHistory::WriteLog & actual)
        {
            Assert::AreEqual<uint64_t> (expected.version, actual.version,                   L"version");
            Assert::IsTrue             (expected.keyframeVersions == actual.keyframeVersions, L"keyframe versions");
            Assert::IsTrue             (expected.log == actual.log,                         L"write log");
        }


        static void AssertSameRetained (const std::vector<SavedImageHistory::RetainedDisk> & expected, const std::vector<SavedImageHistory::RetainedDisk> & actual)
        {
            Assert::AreEqual (expected.size(), actual.size(), L"retained disks");

            for (size_t i = 0; i < expected.size(); i++)
            {
                Assert::IsTrue             (expected[i].paths    == actual[i].paths,                                             L"retained paths");
                Assert::IsTrue             (expected[i].protect  == actual[i].protect,                                           L"write protection");
                Assert::AreEqual           (expected[i].identity.recorded,           actual[i].identity.recorded,                L"recorded");
                Assert::AreEqual<uint64_t> (expected[i].identity.stamp.sizeBytes,    actual[i].identity.stamp.sizeBytes,         L"file size");
                Assert::AreEqual<int64_t>  (expected[i].identity.stamp.modifiedUnix, actual[i].identity.stamp.modifiedUnix,      L"file time");
                Assert::AreEqual           (expected[i].isWoz,                       actual[i].isWoz,                            L"isWoz");
                Assert::AreEqual<uint64_t> (expected[i].mediaId,                     actual[i].mediaId,                          L"retained number");
                Assert::AreEqual<uint64_t> (expected[i].image->imageBytes,           actual[i].image->imageBytes,                L"image size");
                Assert::AreEqual<uint64_t> (expected[i].image->hash,                 actual[i].image->hash,                      L"image hash");
                Assert::IsTrue             (expected[i].image->packed == actual[i].image->packed,                                L"image");
                AssertSameLog              (expected[i].writes, actual[i].writes);
            }
        }


        static void AssertSameInfo (const KeyframeInfo & expected, const KeyframeInfo & actual)
        {
            Assert::AreEqual<uint64_t> (expected.position,     actual.position,     L"position");
            Assert::AreEqual<uint64_t> (expected.cycle,        actual.cycle,        L"cycle");
            Assert::AreEqual<size_t>   (expected.journalIndex, actual.journalIndex, L"journalIndex");
            Assert::AreEqual<uint64_t> (expected.checksum,     actual.checksum,     L"checksum");
            Assert::AreEqual<size_t>   (expected.stateBytes,   actual.stateBytes,   L"stateBytes");
            Assert::AreEqual<size_t>   (expected.storedBytes,  actual.storedBytes,  L"storedBytes");
            Assert::AreEqual<size_t>   (expected.sideBytes,    actual.sideBytes,    L"sideBytes");
            Assert::AreEqual<uint64_t> (expected.wallTime,     actual.wallTime,     L"wallTime");
            Assert::AreEqual<uint64_t> (expected.gapStart,     actual.gapStart,     L"gapStart");
            Assert::AreEqual           (expected.isWhole,      actual.isWhole,      L"isWhole");
            Assert::AreEqual           (expected.isBoundary,   actual.isBoundary,   L"isBoundary");
            Assert::AreEqual           (expected.isLiveEnd,    actual.isLiveEnd,    L"isLiveEnd");
            Assert::AreEqual           (expected.hasGapBefore, actual.hasGapBefore, L"hasGapBefore");
            Assert::AreEqual           (expected.diskFiles != nullptr, actual.diskFiles != nullptr, L"has disk files");

            if (expected.diskFiles != nullptr)
            {
                Assert::IsTrue (*expected.diskFiles == *actual.diskFiles, L"diskFiles");
            }
        }


        static void AssertSameRecord (const InputRecord & expected, const InputRecord & actual)
        {
            Assert::AreEqual<uint64_t> (expected.position,   actual.position, L"record position");
            Assert::AreEqual<uint64_t> (expected.cycle,      actual.cycle,    L"record cycle");
            Assert::IsTrue             (expected.kind == actual.kind,         L"record kind");
            Assert::AreEqual           (expected.value,      actual.value,    L"record value");
            Assert::AreEqual           (expected.detail,     actual.detail,   L"record detail");
            Assert::AreEqual<uint64_t> (expected.data,       actual.data,     L"record data");
            Assert::AreEqual           (expected.isObserved, actual.isObserved, L"record isObserved");
            Assert::AreEqual           (expected.payload,    actual.payload,  L"record payload");
        }


        static void AssertRefused (const std::vector<Byte> & section, const wchar_t * what)
        {
            SavedHistoryContents  contents;
            HRESULT               hr = SavedHistory::Parse (section.data(), section.size(), contents);



            Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_INVALID_DATA), hr, what);
            Assert::IsTrue   (contents.keyframes.segments.empty(), what);
        }


        TEST_METHOD (EveryFieldSurvivesTheTrip)
        {
            SavedHistoryContents  expected = MakeContents();
            SavedHistoryContents  actual;
            std::vector<Byte>     section;
            HRESULT               hr       = S_OK;



            hr = SavedHistory::Build (expected, section);
            AssertSucceeded (hr, L"Build");

            hr = SavedHistory::Parse (section.data(), section.size(), actual);
            AssertSucceeded (hr, L"Parse");

            Assert::AreEqual<uint64_t> (expected.fingerprint,                          actual.fingerprint,                          L"fingerprint");
            Assert::AreEqual<uint64_t> (expected.keyframes.settings.intervalCycles,    actual.keyframes.settings.intervalCycles,    L"intervalCycles");
            Assert::AreEqual<uint32_t> (expected.keyframes.settings.wholeEvery,        actual.keyframes.settings.wholeEvery,        L"wholeEvery");
            Assert::AreEqual<uint32_t> (expected.keyframes.settings.longestGroup,      actual.keyframes.settings.longestGroup,      L"longestGroup");
            Assert::AreEqual<uint32_t> (expected.keyframes.nextBranchId,               actual.keyframes.nextBranchId,               L"nextBranchId");
            Assert::IsTrue             (expected.keyframes.arena == actual.keyframes.arena,                                         L"arena");
            Assert::AreEqual<uint64_t> (expected.resumePosition,                       actual.resumePosition,                       L"resumePosition");
            Assert::AreEqual<uint64_t> (expected.resumeCycle,                          actual.resumeCycle,                          L"resumeCycle");
            Assert::AreEqual<size_t>   (expected.keyframes.segments.size(),            actual.keyframes.segments.size(),            L"segments");

            for (size_t s = 0; s < expected.keyframes.segments.size(); s++)
            {
                const SavedKeyframeSegment  & from = expected.keyframes.segments[s];
                const SavedKeyframeSegment  & to   = actual.keyframes.segments[s];



                Assert::AreEqual<uint32_t> (from.info.id,              to.info.id,              L"id");
                Assert::AreEqual<uint32_t> (from.info.parent,          to.info.parent,          L"parent");
                Assert::AreEqual<uint64_t> (from.info.forkPosition,    to.info.forkPosition,    L"forkPosition");
                Assert::AreEqual<uint64_t> (from.info.forkCycle,       to.info.forkCycle,       L"forkCycle");
                Assert::AreEqual<uint64_t> (from.info.liveEndPosition, to.info.liveEndPosition, L"liveEndPosition");
                Assert::AreEqual<uint64_t> (from.info.liveEndCycle,    to.info.liveEndCycle,    L"liveEndCycle");
                Assert::AreEqual<uint64_t> (from.info.leftAtWallTime,  to.info.leftAtWallTime,  L"leftAtWallTime");
                Assert::AreEqual<size_t>   (from.firstJournalIndex,    to.firstJournalIndex,    L"firstJournalIndex");
                Assert::IsTrue             (from.offsets == to.offsets,                         L"offsets");
                Assert::AreEqual<size_t>   (from.infos.size(),         to.infos.size(),         L"keyframes");
                Assert::AreEqual<size_t>   (from.records.size(),       to.records.size(),       L"records");

                for (size_t i = 0; i < from.infos.size(); i++)
                {
                    AssertSameInfo (from.infos[i], to.infos[i]);
                }

                for (size_t i = 0; i < from.records.size(); i++)
                {
                    AssertSameRecord (from.records[i], to.records[i]);
                }
            }

            Assert::AreEqual<size_t>   (1,  actual.media.size(),       L"media");
            Assert::AreEqual           (6,  actual.media[0].slot,      L"slot");
            Assert::AreEqual           (1,  actual.media[0].drive,     L"drive");
            Assert::AreEqual<uint64_t> (42, actual.media[0].mediaId,   L"mediaId");

            Assert::AreEqual<size_t>   (1,  actual.keyframes.images.hardDisks.size(),     L"hard disks");
            Assert::IsTrue             (expected.keyframes.images.hardDisks[0].paths == actual.keyframes.images.hardDisks[0].paths, L"a hard disk's paths");
            AssertSameLog              (expected.keyframes.images.hardDisks[0].writes, actual.keyframes.images.hardDisks[0].writes);
            AssertSameRetained         (expected.keyframes.images.hardDisks[0].retained, actual.keyframes.images.hardDisks[0].retained);

            Assert::AreEqual<size_t>   (1,  actual.keyframes.images.floppies35.size(),     L"3.5-inch drives");
            Assert::IsTrue             (expected.keyframes.images.floppies35[0].paths == actual.keyframes.images.floppies35[0].paths, L"a 3.5-inch disk's paths");
            Assert::AreEqual<uint64_t> (9,  actual.keyframes.images.floppies35[0].mediaId, L"a 3.5-inch disk's number");
            Assert::IsTrue             (expected.keyframes.images.floppies35[0].keyframeIds == actual.keyframes.images.floppies35[0].keyframeIds, L"the disk at each keyframe");
            AssertSameRetained         (expected.keyframes.images.floppies35[0].retained, actual.keyframes.images.floppies35[0].retained);
        }


        //  A section with the version from before a branch's disk files were in
        //  it.
        TEST_METHOD (ParseFailsOnTheEarlierVersion)
        {
            constexpr size_t   kVersionAt = 4;
            std::vector<Byte>  section;
            HRESULT            hr         = SavedHistory::Build (MakeContents(), section);



            AssertSucceeded  (hr, L"Build");
            Assert::AreEqual ((Byte) SavedHistory::kVersion, section[kVersionAt]);

            section[kVersionAt] = SavedHistory::kVersion - 1;
            AssertRefused (section, L"the earlier version");
        }


        //  A path longer than any Windows has, and a write-protect kind that
        //  isn't one, are bad data.
        TEST_METHOD (ParseFailsOnADamagedRetainedDisk)
        {
            SavedHistoryContents  contents = MakeContents();
            std::vector<Byte>     section;



            contents.keyframes.images.hardDisks[0].retained[0].paths[0].assign (MAX_PATH * 4 + 1, 'x');
            AssertSucceeded (SavedHistory::Build (contents, section), L"Build with a long path");
            AssertRefused   (section, L"a long path");

            contents = MakeContents();
            contents.keyframes.images.floppies35[0].retained[0].protect.flagKind = static_cast<WriteProtectFlagKind> (3);
            AssertSucceeded (SavedHistory::Build (contents, section), L"Build with an unknown kind");
            AssertRefused   (section, L"an unknown kind");
        }


        //  The file of a disk in a drive that isn't of a known kind, or with a
        //  path longer than any Windows has.
        TEST_METHOD (ParseFailsOnADamagedDiskFile)
        {
            SavedHistoryContents  contents = MakeContents();
            KeyframeInfo        & info     = contents.keyframes.segments[0].infos.back();
            std::vector<Byte>     section;



            info.diskFiles = std::make_shared<const DiskFilePaths> (DiskFilePaths { { DiskFileDrive::HardDisk, 7, 0, std::string (MAX_PATH * 4 + 1, 'x') } });
            AssertSucceeded (SavedHistory::Build (contents, section), L"Build with a long path");
            AssertRefused   (section, L"a long path");

            info.diskFiles = std::make_shared<const DiskFilePaths> (DiskFilePaths { { static_cast<DiskFileDrive> (3), 7, 0, "C:\\Disks\\B.hdv" } });
            AssertSucceeded (SavedHistory::Build (contents, section), L"Build with an unknown kind");
            AssertRefused   (section, L"an unknown kind");
        }


        //  Parse fails on a wrong tag, version, size or hash, and on a
        //  section cut short or run long, and returns nothing.
        TEST_METHOD (ParseFailsOnADamagedSection)
        {
            std::vector<Byte>  section;
            std::vector<Byte>  damaged;
            HRESULT            hr      = SavedHistory::Build (MakeContents(), section);



            AssertSucceeded (hr, L"Build");

            AssertRefused (std::vector<Byte>(), L"no bytes");

            damaged = section;
            damaged[0] ^= 1;
            AssertRefused (damaged, L"a wrong tag");

            damaged = section;
            damaged[4] = SavedHistory::kVersion + 1;
            AssertRefused (damaged, L"a newer version");

            damaged = section;
            damaged[4] = SavedHistory::kVersion - 1;
            AssertRefused (damaged, L"an older version");

            damaged = section;
            damaged.pop_back();
            AssertRefused (damaged, L"cut short");

            damaged = section;
            damaged.push_back (0);
            AssertRefused (damaged, L"run long");

            damaged = section;
            damaged[SavedHistory::kHeaderSize + 20] ^= 1;
            AssertRefused (damaged, L"a body that does not match its hash");
        }


        //  An input kind past kLastInputKind is bad data, though the hash
        //  matches.
        TEST_METHOD (ParseFailsOnAnUnknownInputKind)
        {
            SavedHistoryContents  contents = MakeContents();
            std::vector<Byte>     section;
            HRESULT               hr       = S_OK;



            contents.keyframes.segments[0].records[0].kind = static_cast<InputKind> (0xEE);

            hr = SavedHistory::Build (contents, section);
            AssertSucceeded (hr, L"Build");

            AssertRefused (section, L"an unknown input kind");
        }


        //  The last input kind survives the trip, so a history with a
        //  network call in it loads.
        TEST_METHOD (TheLastInputKindSurvivesTheTrip)
        {
            SavedHistoryContents  expected = MakeContents();
            SavedHistoryContents  actual;
            std::vector<Byte>     section;
            HRESULT               hr       = S_OK;



            expected.keyframes.segments[0].records[0].kind = kLastInputKind;

            hr = SavedHistory::Build (expected, section);
            AssertSucceeded (hr, L"Build");

            hr = SavedHistory::Parse (section.data(), section.size(), actual);
            AssertSucceeded (hr, L"Parse");

            AssertSameRecord (expected.keyframes.segments[0].records[0], actual.keyframes.segments[0].records[0]);
        }


        //  A switch to a branch that is gone, as one dropped after its row
        //  was drawn, succeeds and does nothing.
        TEST_METHOD (ASwitchToABranchThatIsGoneLeavesTheMachineWhereItIs)
        {
            TestMachine    machine ("Apple2e");
            ReverseHost    host    (machine);
            ReverseResult  result;
            uint64_t       before  = 0;
            uint64_t       sum     = 0;
            HRESULT        hr      = S_OK;



            RecordWithFork (machine, host);

            before = machine.GetRunner().GetPosition();
            sum    = ReverseSessionRig::Checksum (machine);

            hr = host.Execute (ReverseCommand::SwitchBranch, 0xFFFF, nullptr, result);
            AssertSucceeded (hr, L"SwitchBranch");

            Assert::IsTrue             (result.outcome == ReverseOutcome::Stopped,   L"the switch stopped");
            Assert::AreEqual<uint64_t> (before, machine.GetRunner().GetPosition(),               L"at the same position");
            Assert::AreEqual<uint64_t> (sum,    ReverseSessionRig::Checksum (machine), L"with the same machine");
            Assert::AreEqual<size_t>   (1,      host.GetController().GetKeyframes().GetArena().GetBranchCount(), L"the branch left behind is kept");
        }


        //  History cut before a fork, as a divergence cuts it, drops the
        //  branch forked there, since its fork is no longer on the path. A
        //  branch forked at the cut is not dropped.
        TEST_METHOD (ACutBeforeAForkDropsTheBranch)
        {
            TestMachine                  machine ("Apple2e");
            ReverseHost                  host    (machine);
            std::vector<KeyframeBranch>  branches;
            KeyframeStore              * store   = nullptr;
            HRESULT                      hr      = S_OK;



            RecordWithFork (machine, host);

            store = &host.GetController().GetKeyframes();
            store->GetArena().GetBranches (branches);
            Assert::AreEqual<size_t> (1, branches.size(), L"a branch left behind");

            store->DropBranchesForkedAfter (branches[0].forkPosition);
            Assert::AreEqual<size_t> (1, store->GetArena().GetBranchCount(), L"a cut at the fork keeps the branch");

            store->DropBranchesForkedAfter (branches[0].forkPosition - 1);
            Assert::AreEqual<size_t> (0, store->GetArena().GetBranchCount(), L"a cut before it drops the branch");
        }

        //  The history of a machine with a fork, saved and loaded into
        //  another machine given the same state: the second machine is at
        //  the same live end, with the same keyframes and branch, and a
        //  switch to the branch puts both machines in the same state
        //  (SC-004).
        TEST_METHOD (AHistoryWithAForkLoadsIntoAnotherMachineAndSwitchesExactly)
        {
            TestMachine                  source     ("Apple2e");
            TestMachine                  target     ("Apple2e");
            ReverseHost                  sourceHost (source);
            ReverseHost                  targetHost (target);
            SavedHistoryContents         saved;
            SavedHistoryContents         parsed;
            std::vector<Byte>            section;
            std::vector<Byte>            state;
            std::vector<KeyframeBranch>  sourceBranches;
            std::vector<KeyframeBranch>  targetBranches;
            ReverseResult                result;
            uint64_t                     oldest      = 0;
            HRESULT                      hr          = S_OK;



            RecordWithFork (source, sourceHost);

            hr = sourceHost.GetController().SaveHistory (saved.keyframes);
            AssertSucceeded (hr, L"SaveHistory");

            hr = SavedHistory::Build (saved, section);
            AssertSucceeded (hr, L"Build");

            hr = SavedHistory::Parse (section.data(), section.size(), parsed);
            AssertSucceeded (hr, L"Parse");

            //  The other machine, loaded with the state at the live end and
            //  its disk given the id the keyframes use for it.
            ReverseSessionRig::Prepare (target);
            target.GetDiskStore().GetImage (ReverseSessionRig::kDiskSlot, ReverseSessionRig::kDiskDrive)->SetImageId (source.GetDiskStore().GetMediaId (ReverseSessionRig::kDiskSlot, ReverseSessionRig::kDiskDrive));

            state = ReverseSessionRig::Save (source);

            {
                StateReader  reader (state);



                hr = target.GetStateStream().LoadState (reader);
                AssertSucceeded (hr, L"LoadState");
            }

            hr = targetHost.StartRecordingFromSaved (ReverseSessionRig::MakeSettings (1), parsed.keyframes);
            AssertSucceeded (hr, L"StartRecordingFromSaved");

            Assert::IsTrue             (targetHost.IsRecording(),                                             L"recording from the saved history");
            Assert::AreEqual<uint64_t> (source.GetRunner().GetPosition(), target.GetRunner().GetPosition(),                           L"at the same live end");
            Assert::AreEqual<uint64_t> (ReverseSessionRig::Checksum (source), ReverseSessionRig::Checksum (target), L"with the same machine");
            Assert::AreEqual<uint64_t> (sourceHost.GetController().GetSeeker().GetOldestPosition(), targetHost.GetController().GetSeeker().GetOldestPosition(), L"and the same oldest point");

            for (size_t i = 0; i < sourceHost.GetController().GetKeyframes().GetArena().GetCount(); i++)
            {
                Assert::AreEqual<uint64_t> (sourceHost.GetController().GetKeyframes().GetArena().GetInfo (i).checksum,
                                            targetHost.GetController().GetKeyframes().GetArena().GetInfo (i).checksum, L"the same keyframe");
            }

            sourceHost.GetController().GetKeyframes().GetArena().GetBranches (sourceBranches);
            targetHost.GetController().GetKeyframes().GetArena().GetBranches (targetBranches);

            Assert::AreEqual<size_t>   (1, targetBranches.size(),                                    L"the branch came with it");
            Assert::AreEqual<uint32_t> (sourceBranches[0].id,              targetBranches[0].id,              L"the same branch");
            Assert::AreEqual<uint64_t> (sourceBranches[0].forkPosition,    targetBranches[0].forkPosition,    L"forked at the same position");
            Assert::AreEqual<uint64_t> (sourceBranches[0].liveEndPosition, targetBranches[0].liveEndPosition, L"ending at the same position");

            hr = sourceHost.Execute (ReverseCommand::SwitchBranch, sourceBranches[0].id, nullptr, result);
            AssertSucceeded (hr, L"the first machine's switch");

            hr = targetHost.Execute (ReverseCommand::SwitchBranch, targetBranches[0].id, nullptr, result);
            AssertSucceeded (hr, L"the second machine's switch");

            Assert::AreEqual<uint64_t> (source.GetRunner().GetPosition(), target.GetRunner().GetPosition(),                           L"both at the branch's live end");
            Assert::AreEqual<uint64_t> (ReverseSessionRig::Checksum (source), ReverseSessionRig::Checksum (target), L"with the same machine");

            oldest = targetHost.GetController().GetSeeker().GetOldestPosition() + kBack;

            hr = sourceHost.Execute (ReverseCommand::Seek, oldest, nullptr, result);
            AssertSucceeded (hr, L"the first machine's seek");

            hr = targetHost.Execute (ReverseCommand::Seek, oldest, nullptr, result);
            AssertSucceeded (hr, L"the second machine's seek");

            Assert::AreEqual<uint64_t> (ReverseSessionRig::Checksum (source), ReverseSessionRig::Checksum (target), L"and the same machine near the oldest point");
        }


        static Disk2NibbleEngine & GetEngine (TestMachine & machine)
        {
            return machine.GetRefs().diskController->GetDrive (ReverseSessionRig::kDiskDrive).GetEngine();
        }


        //  Steps away from the erased track and back from above, where the head
        //  reads the wide track, and to it from below, where it reads nothing.
        static void AssertErasedTrackReads (TestMachine & machine)
        {
            Disk2NibbleEngine  & engine = GetEngine (machine);
            const DiskImage    & disk   = *machine.GetDiskStore().GetImage (ReverseSessionRig::kDiskSlot, ReverseSessionRig::kDiskDrive);



            Assert::AreNotEqual (disk.ResolveQuarterTrack (kWide), disk.ResolveQuarterTrack (kErased));
            Assert::AreEqual    (disk.ResolveQuarterTrack (kWide), engine.GetSlot(), L"as saved, the head reads the wide track");

            engine.SetCurrentTrack (kAbove);
            engine.SetCurrentTrack (kErased);
            Assert::AreEqual (disk.ResolveQuarterTrack (kWide), engine.GetSlot(), L"from above");

            engine.SetCurrentTrack (kBelow);
            engine.SetCurrentTrack (kErased);
            Assert::AreEqual (disk.ResolveQuarterTrack (kErased), engine.GetSlot(), L"from below");
        }


        static void WriteTurn (Disk2NibbleEngine & engine, int position, uint8_t bit)
        {
            size_t  cells = 0;
            size_t  i     = 0;



            engine.SetCurrentTrack (position);
            engine.SetWriteMode    (true);

            cells = engine.GetCurrentTrackBits();

            for (i = 0; i < cells; i++)
            {
                engine.StepCell (true, bit);
            }

            engine.SetWriteMode (false);
        }


        //  The rig's loop without its disk write, reading an erased track that
        //  the head came down to, beside a track written at a half track.
        static void PrepareErasedTrack (TestMachine & machine)
        {
            static constexpr Byte  kNop     = 0xEA;
            Disk2NibbleEngine    & engine   = GetEngine (machine);



            ReverseSessionRig::Prepare (machine);

            for (Word at = ReverseSessionRig::kCallSite; at < ReverseSessionRig::kReturnSite; at++)
            {
                machine.GetMemoryBus().WriteByte (at, kNop);
            }

            engine.SetMotorOn (true);

            for (int position : { 18, 20, 22, 24, 26 })
            {
                WriteTurn (engine, position, 0);
            }

            WriteTurn (engine, kWide, 1);

            engine.SetCurrentTrack (kAbove);
            engine.SetCurrentTrack (kErased);

            //  The controller moves the engine's head to the drive's when the
            //  guest selects the drive.
            machine.GetRefs().diskController->GetDrive (ReverseSessionRig::kDiskDrive).SetQuarterTrack (kErased);
        }


        //  A head over an erased track reads the track beside it or nothing,
        //  by the direction of its last step. A rewind restores that, and so
        //  does the history in a state file.
        TEST_METHOD (AnErasedTrackReadsTheSameInHistory)
        {
            TestMachine           source     ("Apple2e");
            TestMachine           target     ("Apple2e");
            ReverseHost           sourceHost (source);
            ReverseHost           targetHost (target);
            SavedHistoryContents  saved;
            SavedHistoryContents  parsed;
            std::vector<Byte>     section;
            std::vector<Byte>     state;
            ReverseResult         result;
            uint64_t              early       = 0;
            uint64_t              earlySum    = 0;
            uint64_t              live        = 0;
            uint64_t              liveSum     = 0;
            HRESULT               hr          = S_OK;



            PrepareErasedTrack (source);

            hr = sourceHost.StartRecording (ReverseSessionRig::MakeSettings (1));
            AssertSucceeded (hr, L"StartRecording");

            Run (source, kErasedCycles);
            early    = source.GetRunner().GetPosition();
            earlySum = ReverseSessionRig::Checksum (source);
            Run (source, kErasedCycles);
            live     = source.GetRunner().GetPosition();
            liveSum  = ReverseSessionRig::Checksum (source);

            hr = sourceHost.GetController().SaveHistory (saved.keyframes);
            AssertSucceeded (hr, L"SaveHistory");
            hr = SavedHistory::Build (saved, section);
            AssertSucceeded (hr, L"Build");
            hr = SavedHistory::Parse (section.data(), section.size(), parsed);
            AssertSucceeded (hr, L"Parse");

            state = ReverseSessionRig::Save (source);

            for (uint64_t position : { early, live })
            {
                hr = sourceHost.Execute (ReverseCommand::Seek, position, nullptr, result);
                AssertSucceeded  (hr, L"the seek");
                Assert::AreEqual (position == early ? earlySum : liveSum, ReverseSessionRig::Checksum (source), L"the machine after a rewind");
            }

            hr = sourceHost.Execute (ReverseCommand::Seek, early, nullptr, result);
            AssertSucceeded (hr, L"the rewind");
            AssertErasedTrackReads (source);

            ReverseSessionRig::Prepare (target);
            target.GetDiskStore().GetImage (ReverseSessionRig::kDiskSlot, ReverseSessionRig::kDiskDrive)->SetImageId (source.GetDiskStore().GetMediaId (ReverseSessionRig::kDiskSlot, ReverseSessionRig::kDiskDrive));

            {
                StateReader  reader (state);



                hr = target.GetStateStream().LoadState (reader);
                AssertSucceeded (hr, L"LoadState");
            }

            hr = targetHost.StartRecordingFromSaved (ReverseSessionRig::MakeSettings (1), parsed.keyframes);
            AssertSucceeded (hr, L"StartRecordingFromSaved");

            hr = targetHost.Execute (ReverseCommand::Seek, early, nullptr, result);
            AssertSucceeded  (hr, L"a rewind in the loaded history");
            Assert::AreEqual (earlySum, ReverseSessionRig::Checksum (target), L"the machine in the loaded history");
            AssertErasedTrackReads (target);
        }


        //  StartRecordingFromSaved fails on history taken with another
        //  interval, and nothing is recording.
        TEST_METHOD (StartingFromHistoryWithAnotherIntervalFails)
        {
            TestMachine           machine ("Apple2e");
            ReverseHost           host    (machine);
            SavedKeyframes        saved;
            HRESULT               hr      = S_OK;



            RecordWithFork (machine, host);

            hr = host.GetController().SaveHistory (saved);
            AssertSucceeded (hr, L"SaveHistory");

            hr = host.StartRecordingFromSaved (ReverseSessionRig::MakeSettings (2), saved);

            Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_INVALID_DATA), hr, L"refused");
            Assert::IsFalse  (host.IsRecording(), L"nothing is recording");
        }


        //  Saved history over the budget is cut to fit: the branches are
        //  dropped, and the active path's newest group stays.
        TEST_METHOD (HistoryOverTheBudgetIsCutToFit)
        {
            TestMachine       machine ("Apple2e");
            ReverseHost       host    (machine);
            SavedKeyframes    saved;
            KeyframeStore     store;
            InputJournal      journal;
            KeyframeSettings  settings;
            HRESULT           hr      = S_OK;



            RecordWithFork (machine, host);

            hr = host.GetController().SaveHistory (saved);
            AssertSucceeded (hr, L"SaveHistory");

            settings             = saved.settings;
            settings.budgetBytes = 1;
            store.Configure (settings);

            hr = store.Import (saved, journal);
            AssertSucceeded (hr, L"Import");

            Assert::AreEqual<size_t>   (0, store.GetArena().GetBranchCount(),  L"no branch left");
            Assert::IsTrue             (store.GetArena().GetCount() > 0,       L"the active path's newest group kept");
            Assert::AreEqual<uint64_t> (saved.segments[0].infos.back().position, store.GetArena().GetInfo (store.GetArena().GetCount() - 1).position, L"its newest keyframe");
        }


        //  When the keyframes' bytes do not lie end to end in the arena,
        //  Import empties the store and the journal.
        TEST_METHOD (ImportEmptiesTheStoreOnInconsistentHistory)
        {
            TestMachine     machine ("Apple2e");
            ReverseHost     host    (machine);
            SavedKeyframes  saved;
            KeyframeStore   store;
            InputJournal    journal;
            HRESULT         hr      = S_OK;



            RecordWithFork (machine, host);

            hr = host.GetController().SaveHistory (saved);
            AssertSucceeded (hr, L"SaveHistory");

            saved.segments[0].offsets[1]++;

            store.Configure (saved.settings);

            hr = store.Import (saved, journal);

            Assert::AreEqual         (HRESULT_FROM_WIN32 (ERROR_INVALID_DATA), hr, L"refused");
            Assert::AreEqual<size_t> (0, store.GetArena().GetCount(), L"no keyframe");
            Assert::AreEqual<size_t> (journal.GetBeginIndex(), journal.GetEndIndex(), L"no record");
        }


        //  A branch whose parent is itself has no chain to the active path,
        //  so Import fails with ERROR_INVALID_DATA.
        TEST_METHOD (ImportRefusesABranchThatIsItsOwnParent)
        {
            TestMachine     machine ("Apple2e");
            ReverseHost     host    (machine);
            SavedKeyframes  saved;
            KeyframeStore   store;
            InputJournal    journal;
            HRESULT         hr      = S_OK;



            RecordWithFork (machine, host);

            hr = host.GetController().SaveHistory (saved);
            AssertSucceeded (hr, L"SaveHistory");

            Assert::IsTrue (saved.segments.size() > 1, L"a branch was saved");

            saved.segments[1].info.parent = saved.segments[1].info.id;

            store.Configure (saved.settings);

            hr = store.Import (saved, journal);

            Assert::AreEqual         (HRESULT_FROM_WIN32 (ERROR_INVALID_DATA), hr, L"refused");
            Assert::AreEqual<size_t> (0, store.GetArena().GetCount(), L"no keyframe");
        }


        //  A medium given back its saved id moves later ids past it.
        TEST_METHOD (AnIdGivenBackMovesTheNextIdsPastIt)
        {
            TestMachine        machine ("Apple2e");
            DiskImageStore   & store   = machine.GetDiskStore();
            std::vector<Byte>  raw     (NibbleFormat::kImageByteSize, 0);
            uint64_t           saved   = 0;
            HRESULT            hr      = S_OK;



            ReverseSessionRig::Prepare (machine);

            saved = store.GetMediaId (ReverseSessionRig::kDiskSlot, ReverseSessionRig::kDiskDrive) + 1'000'000;

            store.GetImage (ReverseSessionRig::kDiskSlot, ReverseSessionRig::kDiskDrive)->SetImageId (saved);

            hr = store.MountFromBytes (ReverseSessionRig::kDiskSlot, 1, "second.dsk", DiskFormat::Dsk, raw);
            AssertSucceeded (hr, L"MountFromBytes");

            Assert::AreEqual<uint64_t> (saved, store.GetMediaId (ReverseSessionRig::kDiskSlot, ReverseSessionRig::kDiskDrive), L"the id given back");
            Assert::IsTrue             (store.GetMediaId (ReverseSessionRig::kDiskSlot, 1) > saved,                           L"the next medium's is past it");
        }


        //  The fingerprint covers how the machine saves, not its contents:
        //  running the machine does not change it, and another kind of
        //  machine has a different one.
        TEST_METHOD (TheFingerprintDependsOnTheMachineKindNotItsState)
        {
            TestMachine  iie   ("Apple2e");
            TestMachine  iic   ("Apple2c");
            uint64_t     first = 0;
            uint64_t     later = 0;
            uint64_t     other = 0;
            HRESULT      hr    = S_OK;



            ReverseSessionRig::Prepare (iie);

            hr = iie.GetStateStream().ComputeFingerprint (first);
            AssertSucceeded (hr, L"the //e's fingerprint");

            Run (iie, kBranchCycles);

            hr = iie.GetStateStream().ComputeFingerprint (later);
            AssertSucceeded (hr, L"the //e's fingerprint, later");

            hr = iic.GetStateStream().ComputeFingerprint (other);
            AssertSucceeded (hr, L"the //c's fingerprint");

            Assert::AreEqual<uint64_t> (first, later, L"running on keeps it");
            Assert::AreNotEqual        (first, other, L"another kind of machine has another");
        }
    };
}

#include "Pch.h"
#include "../EhmTestHelper.h"
#include "../FileTypes/WizardryMazeBuilder.h"
#include "../FileTypes/WizardrySaveSlotBuilder.h"
#include "../FileTypes/WizardryScenarioBuilder.h"
#include "BrowserPartsFixture.h"
#include "CassoExplorer/Browser/Preview/DiskImagePreviewer.h"
#include "CassoExplorer/Model/PreviewText.h"
#include "FileTypes/WizardryRoster.h"
#include "Machines/Apple2/Common/PascalVolume.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  PreviewMapsTests
//
//  A Wizardry disk's preview has its text at once, and its maps are added to
//  the same preview as they are drawn on another thread.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (PreviewMapsTests)
{
public:

    static constexpr const char *  kScenarioPath = "C:\\Disks\\scenario.dsk";
    static constexpr const char *  kOtherPath    = "C:\\Disks\\other.dsk";
    static constexpr const char *  kNotesPath    = "C:\\Disks\\notes.dsk";
    static constexpr const char *  kRosterPath   = "C:\\Wiz5\\scenario.dsk";
    static constexpr const char *  kSidePath     = "C:\\Wiz5\\side.dsk";
    static constexpr const char *  kLonePath     = "C:\\Lone\\scenario.dsk";
    static constexpr const char *  kSlotsPath    = "C:\\Wiz4\\save.dsk";
    static constexpr const char *  kSlotsSide    = "C:\\Wiz4\\side.dsk";
    static constexpr size_t        kDiskBytes    = 143360;
    static constexpr int           kRosterBlock  = 6;
    static constexpr DWORD         kWaitMs       = 30000;

    using Sides = std::vector<std::vector<Byte>>;


    struct Host
    {
        BrowserPartsFixture  fixture;
        DiskImagePreviewer   previewer { fixture.parts, fixture.previewParts };

        //  With a window to post to, the maps are drawn on another thread. The
        //  messages are WM_NULL to a window that doesn't exist.
        explicit Host (bool hasWindow)
        {
            if (hasWindow)
            {
                previewer.GetMaps().SetTarget (reinterpret_cast<HWND> ((INT_PTR) 1), WM_NULL);
            }

            previewer.GetMaps().SetSideReader (nullptr);
        }

        //  The preview of the image at the path, made as the browser makes it.
        const PreviewContent & Select (const char * path)
        {
            fixture.preview = PreviewContent();

            previewer.GetMaps().BeginPreview();
            previewer.PreviewImageCatalog (TextEncoding::NarrowToWide (path));
            previewer.GetMaps().EndPreview();

            return fixture.preview;
        }

        //  Adds each map as it arrives until the last one has.
        PreviewMaps::Change Finish()
        {
            PreviewMaps::Change  most  = PreviewMaps::Change::None;
            ULONGLONG            start = GetTickCount64();

            while (previewer.GetMaps().IsPending() && GetTickCount64() - start < kWaitMs)
            {
                most = (std::max) (most, previewer.GetMaps().TakeArrived (fixture.preview));
                Sleep (1);
            }

            Assert::IsFalse (previewer.GetMaps().IsPending(), L"The maps arrived");

            return most;
        }
    };


    //  A blank Pascal disk with one data file on it.
    static std::vector<Byte> MakeDisk (const char * name, const std::vector<Byte> & bytes)
    {
        std::vector<Byte>  disk (kDiskBytes, 0);
        std::vector<Byte>  next;
        FilePayload        payload;



        PascalVolume::WriteBlank ("WIZ", PascalVolume::MakeDate (1981, 9, 1), disk);

        payload.bytes = bytes;
        payload.type  = PascalVolume::kKindData;

        AssertSucceeded (PascalVolume (disk).Write (FilePath::Parse (name), payload, next));

        return next;
    }


    //  ALDRIC, out in the maze on level 1, and a slot not in use.
    static std::vector<Byte> MakeRosterDisk()
    {
        std::vector<Byte>  roster (2 * WizardryRoster::kCharacterBytes, 0);



        memcpy (&roster[WizardryRoster::kNameAt], "\x06" "ALDRIC", 7);
        roster[WizardryRoster::kRaceAt]          = 3;
        roster[WizardryMaze::kLocationAt]        = 0x51;
        roster[WizardryMaze::kLocationAt + 1]    = 0x05;
        roster[WizardryMaze::kLocationAt + 2]    = 1;

        memcpy (&roster[WizardryRoster::kCharacterBytes + WizardryRoster::kNameAt], "\x05" "UNSET", 6);
        roster[WizardryRoster::kCharacterBytes + WizardryRoster::kStatusAt] = WizardryRoster::kStatusLost;

        return MakeDisk ("PLAYER.DATA", roster);
    }


    //  A word of ALDRIC's record, in the first block after the directory.
    static void PutRosterWord (std::vector<Byte> & disk, size_t at, int value)
    {
        WizardryVolumeBuilder::PutWord (disk, kRosterBlock, at, value);
    }


    static std::wstring GetText (const Paragraph & paragraph)
    {
        std::wstring  text;

        for (const Run & run : paragraph.runs)
        {
            text += run.text;
        }

        return text;
    }


    static bool HasText (const PreviewContent & preview, const std::wstring & text)
    {
        std::vector<Paragraph>  paragraphs = FlattenRecordTables (preview.paragraphs);

        return std::any_of (paragraphs.begin(), paragraphs.end(), [&text] (const Paragraph & p) { return GetText (p).find (text) != std::wstring::npos; });
    }


    static size_t CountPictures (const PreviewContent & preview)
    {
        return (size_t) std::count_if (preview.paragraphs.begin(), preview.paragraphs.end(), [] (const Paragraph & p) { return !p.picture.empty(); });
    }


    //  The roster's tables are separate copies, so each preview's is compared
    //  as its cards.
    static void AssertSame (const PreviewContent & expected, const PreviewContent & actual)
    {
        std::vector<Paragraph>  expectedParagraphs = FlattenRecordTables (expected.paragraphs);
        std::vector<Paragraph>  actualParagraphs   = FlattenRecordTables (actual.paragraphs);



        Assert::AreEqual (expectedParagraphs.size(), actualParagraphs.size());

        for (size_t i = 0; i < expectedParagraphs.size(); i++)
        {
            Assert::IsTrue (expectedParagraphs[i] == actualParagraphs[i], std::format (L"paragraph {}", i).c_str());
        }
    }


    //  The text has the roster and each level's heading, with a space under
    //  the heading the size of its map.
    TEST_METHOD (Scenario_TextIsFirst_WithSpaceForEachMap)
    {
        Host    host   { true };
        size_t  levels = 0;



        host.fixture.Seed (kScenarioPath, MakeDisk ("SCENARIO.DATA", WizardryScenarioBuilder::MakeScenarioWithLevels (3)));

        const PreviewContent &  preview = host.Select (kScenarioPath);

        Assert::IsTrue   (preview.kind == PreviewContent::Kind::Document);
        Assert::IsTrue   (HasText (preview, L"GANDALF"));
        Assert::AreEqual ((size_t) 0, CountPictures (preview), L"no map is drawn during the selection");
        Assert::IsTrue   (host.previewer.GetMaps().IsPending());

        for (size_t i = 0; i + 1 < preview.paragraphs.size(); i++)
        {
            if (GetText (preview.paragraphs[i]) == std::format (L"Level {}", levels + 1))
            {
                levels++;
                Assert::IsTrue (preview.paragraphs[i + 1].width > 0 && preview.paragraphs[i + 1].height > 0);
            }
        }

        Assert::AreEqual ((size_t) 3, levels);
    }


    //  The maps are added where their spaces were, and the finished preview is
    //  the one made in a single pass.
    TEST_METHOD (Scenario_Finished_EqualsTheSinglePass)
    {
        //  On the heap, since a host is too large for the stack.
        std::unique_ptr<Host>  host   = std::make_unique<Host> (true);
        std::unique_ptr<Host>  single = std::make_unique<Host> (false);
        std::vector<Byte>      disk   = MakeDisk ("SCENARIO.DATA", WizardryScenarioBuilder::MakeScenarioWithLevels (3));
        PreviewMaps::Change    change = PreviewMaps::Change::None;



        host->fixture.Seed   (kScenarioPath, disk);
        single->fixture.Seed (kScenarioPath, disk);

        host->Select (kScenarioPath);
        change = host->Finish();

        Assert::IsTrue   (change == PreviewMaps::Change::Pictures, L"The text isn't laid out again");
        Assert::AreEqual ((size_t) 3, CountPictures (single->Select (kScenarioPath)));
        AssertSame       (single->fixture.preview, host->fixture.preview);
    }


    //  Wizardry V's text doesn't wait for the maze sides.
    TEST_METHOD (Roster_TextIsBeforeTheSidesAreRead)
    {
        Host                      host     { true };
        std::promise<void>        release;
        std::shared_future<void>  released = release.get_future().share();



        host.fixture.Seed (kRosterPath, MakeRosterDisk());
        host.fixture.Seed (kSidePath,   std::vector<Byte> (kDiskBytes, 1));
        host.previewer.GetMaps().SetSideReader ([released] (const std::wstring &, Sides & outSides)
        {
            released.wait_for (std::chrono::milliseconds (kWaitMs));
            outSides = { WizardryMazeBuilder::MakeSide (1) };
        });

        const PreviewContent &  preview = host.Select (kRosterPath);

        Assert::IsTrue   (HasText (preview, L"ALDRIC"));
        Assert::IsTrue   (HasText (preview, L"Party: Level 1"));
        Assert::IsFalse  (HasText (preview, L"Add that side's disk image"), L"The side may be in the folder");
        Assert::IsTrue   (HasText (preview, std::format (L"Level {}", WizardryMaze::kLevels)));
        Assert::AreEqual ((size_t) 0, CountPictures (preview));

        release.set_value();

        Assert::IsTrue   (host.Finish() == PreviewMaps::Change::Document);
        Assert::AreEqual ((size_t) 2, CountPictures (host.fixture.preview), L"a map for each group of blocks");
        Assert::IsFalse  (HasText (host.fixture.preview, L"Level 2"), L"a level with no side has no heading");
    }


    //  The finished roster is the one decoded in a single pass with the sides.
    TEST_METHOD (Roster_Finished_EqualsTheSinglePass)
    {
        Host               host  { true };
        std::vector<Byte>  disk  = MakeRosterDisk();
        Sides              sides { WizardryMazeBuilder::MakeSide (3), WizardryMazeBuilder::MakeSide (1) };
        FilePayload        payload;
        DecodeOptions      options;
        DecodedFile        file;
        PreviewContent     expected;
        std::wstring       error;
        FileFacts          facts;



        facts.volume        = VolumeKind::Pascal;
        facts.name          = "PLAYER.DATA";
        options.diskSectors = disk;
        options.otherDisks  = sides;

        AssertSucceeded (PascalVolume (disk).Read (FilePath::Parse ("PLAYER.DATA"), payload));
        AssertSucceeded (WizardryRoster::Decode (payload.bytes, facts, options, file, error));
        PreviewDecoder::FromDecoded (file, expected);

        host.fixture.Seed (kRosterPath, disk);
        host.fixture.Seed (kSidePath,   std::vector<Byte> (kDiskBytes, 1));
        host.previewer.GetMaps().SetSideReader ([sides] (const std::wstring &, Sides & outSides) { outSides = sides; });

        host.Select (kRosterPath);
        host.Finish();

        Assert::AreEqual ((size_t) 4, CountPictures (host.fixture.preview));
        AssertSame       (expected, host.fixture.preview);
    }


    //  PLAYER.DATA selected in an opened image has the item names and maps of
    //  the disk's preview.
    TEST_METHOD (RosterInAnImage_HasItsItemsAndMaps)
    {
        //  On the heap, since a host is too large for the stack.
        std::unique_ptr<Host>   host    = std::make_unique<Host> (true);
        std::vector<Byte>       disk    = MakeRosterDisk();
        VolumeListing           listing;



        AssertSucceeded  (PascalVolume (disk).Enumerate (listing));
        Assert::AreEqual ((size_t) 1, listing.entries.size());

        WizardryVolumeBuilder::PutItemNames (disk, { { "BROKEN ITEM", "BROKEN ITEM" }, { "SWORD", "LONG SWORD" } });
        PutRosterWord (disk, WizardryRoster::kItemCountAt, 1);
        PutRosterWord (disk, WizardryRoster::kItemsAt,     1);
        PutRosterWord (disk, WizardryRoster::kItemsAt + 2, 2);

        host->fixture.Seed (kRosterPath, disk);
        host->fixture.Seed (kSidePath,   std::vector<Byte> (kDiskBytes, 1));
        host->previewer.GetMaps().SetSideReader ([] (const std::wstring &, Sides & outSides) { outSides = { WizardryMazeBuilder::MakeSide (1) }; });

        host->previewer.GetMaps().BeginPreview();
        host->previewer.PreviewEntry (TextEncoding::NarrowToWide (kRosterPath), "PLAYER.DATA", listing.entries[0], VolumeKind::Pascal);
        host->previewer.GetMaps().EndPreview();
        host->Finish();

        Assert::IsTrue   (HasText (host->fixture.preview, L"Out, in the maze"));
        Assert::IsTrue   (HasText (host->fixture.preview, L"Long Sword"));
        Assert::AreEqual ((size_t) 2, CountPictures (host->fixture.preview), L"a map for each group of blocks");
    }


    //  Wizardry IV's text doesn't wait for the maze sides either.
    TEST_METHOD (Slots_MapsArriveAfterTheText)
    {
        using Volume = WizardryVolumeBuilder;

        //  On the heap, since a host is too large for the stack.
        std::unique_ptr<Host>  host  = std::make_unique<Host> (true);
        std::vector<Byte>      disk  = WizardryMazeBuilder::MakeWizardry4Disk();
        std::vector<Byte>      slots = WizardrySaveSlotBuilder::MakeFile();



        WizardrySaveSlotBuilder::FillSlot (slots, 0);
        Volume::PutFile (disk, 0, "WIZBOOT",       0,   Volume::kReloc);
        Volume::PutFile (disk, 2, "WERDNA.DATA",   20,  44);
        Volume::PutFile (disk, 3, "SCENARIO.DATA", 413, 557);
        Volume::PutWord (disk, Volume::kDirectory, 16, 3);

        for (size_t entry = 1; entry <= 3; entry++)
        {
            Volume::PutWord (disk, Volume::kDirectory, 26 * entry + 4,  PascalVolume::kKindData);
            Volume::PutWord (disk, Volume::kDirectory, 26 * entry + 22, 512);
        }

        for (size_t i = 0; i < slots.size(); i++)
        {
            Volume::PutByte (disk, 20, i, slots[i]);
        }

        host->fixture.Seed (kSlotsPath, disk);
        host->fixture.Seed (kSlotsSide, std::vector<Byte> (kDiskBytes, 1));
        host->previewer.GetMaps().SetSideReader ([] (const std::wstring &, Sides & outSides)
        {
            outSides = { WizardryMazeBuilder::MakeWizardry4Side (2, 262, WizardryMazeBuilder::MakeWizardry4Level()) };
        });

        const PreviewContent &  preview = host->Select (kSlotsPath);

        Assert::IsTrue   (HasText (preview, L"Position\tLevel 10, 9 east, 5 north, facing South"));
        Assert::IsFalse  (HasText (preview, L"Add that side's disk image"), L"The side may be in the folder");
        Assert::AreEqual ((size_t) 0, CountPictures (preview));

        host->Finish();

        Assert::AreEqual ((size_t) 1, CountPictures (host->fixture.preview));
        Assert::IsTrue   (HasText (host->fixture.preview, L"Level 10"));
        Assert::IsTrue   (std::none_of (host->fixture.preview.paragraphs.begin(), host->fixture.preview.paragraphs.end(), [] (const Paragraph & p) { return GetText (p) == L"Level 1"; }), L"a level with no side has no heading");
    }


    //  With no other images in the folder there are no maps to draw.
    TEST_METHOD (Roster_AloneInItsFolder_HasNothingPending)
    {
        Host  host { true };



        host.fixture.Seed (kLonePath, MakeRosterDisk());

        Assert::IsTrue  (HasText (host.Select (kLonePath), L"That level's map is on disk side B. Add that side's disk image to this folder to see the map."));
        Assert::IsFalse (host.previewer.GetMaps().IsPending());
    }


    //  Maps that finish after another disk is selected aren't added to its
    //  preview. The drawing for the first disk is over once nothing has a
    //  reference to its token.
    TEST_METHOD (LateMaps_AreNotAddedToAnotherPreview)
    {
        //  On the heap, since a host is too large for the stack.
        std::unique_ptr<Host>     host     = std::make_unique<Host> (true);
        std::unique_ptr<Host>     single   = std::make_unique<Host> (false);
        std::vector<Byte>         other    = MakeDisk ("SCENARIO.DATA", WizardryScenarioBuilder::MakeScenarioWithLevels (2));
        std::promise<void>        release;
        std::shared_future<void>  released = release.get_future().share();
        std::shared_ptr<int>      token    = std::make_shared<int> (0);
        std::weak_ptr<int>        drawing  = token;
        ULONGLONG                 start    = GetTickCount64();



        host->fixture.Seed   (kRosterPath, MakeRosterDisk());
        host->fixture.Seed   (kSidePath,   std::vector<Byte> (kDiskBytes, 1));
        host->fixture.Seed   (kOtherPath,  other);
        single->fixture.Seed (kOtherPath,  other);
        host->previewer.GetMaps().SetSideReader ([released, token] (const std::wstring &, Sides & outSides)
        {
            released.wait_for (std::chrono::milliseconds (kWaitMs));
            outSides = { WizardryMazeBuilder::MakeSide (1) };
        });
        token.reset();

        host->Select (kRosterPath);
        host->previewer.GetMaps().SetSideReader (nullptr);
        host->Select (kOtherPath);
        release.set_value();

        while (!drawing.expired() && GetTickCount64() - start < kWaitMs)
        {
            Sleep (1);
        }

        Assert::IsTrue (drawing.expired(), L"The first disk's drawing is over");

        host->Finish();
        AssertSame (single->Select (kOtherPath), host->fixture.preview);
        Assert::IsTrue (host->previewer.GetMaps().TakeArrived (host->fixture.preview) == PreviewMaps::Change::None);
    }


    //  A selection with no maps ends the drawing for the one before.
    TEST_METHOD (SelectingADiskWithNoMaps_DiscardsTheDrawing)
    {
        Host  host { true };



        host.fixture.Seed (kScenarioPath, MakeDisk ("SCENARIO.DATA", WizardryScenarioBuilder::MakeScenarioWithLevels (3)));
        host.fixture.Seed (kNotesPath,    MakeDisk ("NOTES.DATA",    WizardryScenarioBuilder::MakeScenario()));

        host.Select (kScenarioPath);
        Assert::IsTrue (host.previewer.GetMaps().IsPending());

        host.Select (kNotesPath);

        Assert::IsFalse (host.previewer.GetMaps().IsPending());
        Assert::IsTrue  (host.previewer.GetMaps().TakeArrived (host.fixture.preview) == PreviewMaps::Change::None);
        Assert::IsTrue  (host.fixture.preview.kind == PreviewContent::Kind::Catalog);
    }


    //  The same disk previewed again has the maps drawn before.
    TEST_METHOD (SameDiskAgain_HasItsMapsAtOnce)
    {
        Host  host { true };



        host.fixture.Seed (kScenarioPath, MakeDisk ("SCENARIO.DATA", WizardryScenarioBuilder::MakeScenarioWithLevels (3)));

        host.Select (kScenarioPath);
        host.Finish();

        Assert::AreEqual ((size_t) 3, CountPictures (host.Select (kScenarioPath)));
        Assert::IsFalse  (host.previewer.GetMaps().IsPending());
    }


    //  The rows are the same before and after the maps are drawn, so the text
    //  below a map doesn't move.
    TEST_METHOD (Rows_AreTheSameBeforeAndAfterTheMaps)
    {
        Host                            host { true };
        std::vector<DxuiTextView::Row>  before;
        std::vector<DxuiTextView::Row>  after;



        host.fixture.Seed (kScenarioPath, MakeDisk ("SCENARIO.DATA", WizardryScenarioBuilder::MakeScenarioWithLevels (2)));

        before = PreviewText::BuildDocumentRows (host.Select (kScenarioPath).paragraphs, SourceSyntax::Colors());
        host.Finish();
        after  = PreviewText::BuildDocumentRows (host.fixture.preview.paragraphs, SourceSyntax::Colors());

        Assert::AreEqual ((size_t) 2, CountPictures (host.fixture.preview));
        Assert::AreEqual (before.size(), after.size());

        for (size_t i = 0; i < before.size(); i++)
        {
            Assert::IsTrue (before[i].cells == after[i].cells);
            Assert::AreEqual (before[i].picture != nullptr, after[i].picture != nullptr);

            if (before[i].picture != nullptr)
            {
                Assert::AreEqual (before[i].picture->height, after[i].picture->height);
            }
        }
    }
};

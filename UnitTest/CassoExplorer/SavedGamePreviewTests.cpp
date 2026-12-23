#include "Pch.h"
#include "../EhmTestHelper.h"
#include "../EmuTests/FakeDiskFileIo.h"
#include "../EmuTests/InfocomSaveBuilder.h"
#include "../FileTypes/WizardryMessagesBuilder.h"
#include "../FileTypes/WizardrySaveSlotBuilder.h"
#include "../FileTypes/WizardryScenarioBuilder.h"
#include "BrowserPartsFixture.h"
#include "CassoExplorer/Browser/Preview/DiskImagePreviewer.h"
#include "Core/TextEncoding.h"
#include "FileTypes/WizardryRoster.h"
#include "Machines/Apple2/Common/PascalVolume.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  SavedGamePreviewTests
//
//  A Wizardry disk previews as the saved game in its SCENARIO.DATA or
//  PLAYER.DATA, without opening the disk.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (SavedGamePreviewTests)
{
public:

    static constexpr const char *  kScenarioPath = "C:\\Disks\\scenario.dsk";
    static constexpr size_t        kDiskBytes    = 143360;


    struct Host
    {
        BrowserPartsFixture  fixture;
        DiskImagePreviewer   previewer { fixture.parts, fixture.previewParts };

        void Seed (const std::vector<Byte> & bytes, const char * path)
        {
            fixture.Seed (path, bytes);
        }

        //  The preview of the image at the path, made afresh.
        const PreviewContent & Select (const char * path)
        {
            fixture.preview      = PreviewContent();
            fixture.preview.kind = PreviewContent::Kind::Text;

            previewer.PreviewImageCatalog (TextEncoding::NarrowToWide (path));

            return fixture.preview;
        }
    };


    //  A blank Pascal disk with one data file on it.
    static std::vector<Byte> MakeDisk (const char * name, const std::vector<Byte> & bytes)
    {
        std::vector<Byte>  disk (kDiskBytes, 0);



        PascalVolume::WriteBlank ("WIZ", PascalVolume::MakeDate (1981, 9, 1), disk);

        return AddFile (disk, name, bytes);
    }


    static std::vector<Byte> AddFile (std::vector<Byte> disk, const char * name, const std::vector<Byte> & bytes)
    {
        std::vector<Byte>  next;
        FilePayload        payload;



        payload.bytes = bytes;
        payload.type  = PascalVolume::kKindData;

        AssertSucceeded (PascalVolume (disk).Write (FilePath::Parse (name), payload, next));

        return next;
    }


    static bool HasText (const PreviewContent & preview, const std::wstring & text)
    {
        for (const Paragraph & paragraph : FlattenRecordTables (preview.paragraphs))
        {
            std::wstring  joined;

            for (const Run & run : paragraph.runs)
            {
                joined += run.text;
            }

            if (joined.find (text) != std::wstring::npos)
            {
                return true;
            }
        }

        return false;
    }


    TEST_METHOD (ScenarioDisk_PreviewsAsTheSavedGame)
    {
        Host  host;

        host.Seed (MakeDisk ("SCENARIO.DATA", WizardryScenarioBuilder::MakeScenario()), "C:\\Disks\\scenario.dsk");

        const PreviewContent &  preview = host.Select (kScenarioPath);

        Assert::IsTrue (preview.kind == PreviewContent::Kind::Document, L"The disk previews as its saved game");
        Assert::IsTrue (HasText (preview, L"GANDALF"), L"with the roster");
        Assert::IsTrue (preview.hasSavedGame && preview.savedGameShown);
    }


    TEST_METHOD (ScenarioDisk_ShowingTheDisk_PreviewsItsCatalog)
    {
        Host  host;

        host.Seed (MakeDisk ("SCENARIO.DATA", WizardryScenarioBuilder::MakeScenario()), "C:\\Disks\\scenario.dsk");
        host.Select (kScenarioPath);

        host.fixture.viewState.SetSavedGameShown (false);

        const PreviewContent &  preview = host.Select (kScenarioPath);

        Assert::IsTrue  (preview.kind == PreviewContent::Kind::Catalog, L"The disk previews as its catalog");
        Assert::IsTrue  (preview.hasSavedGame, L"with the saved game a choice");
        Assert::IsFalse (preview.savedGameShown);

        host.fixture.viewState.SetSavedGameShown (true);
        Assert::IsTrue  (host.Select (kScenarioPath).kind == PreviewContent::Kind::Document, L"and back");
    }


    //  A view chosen for the disk, or for the saved game's file before the
    //  disk was selected, would replace the saved game with the catalog.
    TEST_METHOD (ScenarioDisk_IsTheSavedGameWhateverViewIsChosen)
    {
        Host       host;
        FileEntry  entry;



        host.Seed (MakeDisk ("SCENARIO.DATA", WizardryScenarioBuilder::MakeScenario()), "C:\\Disks\\scenario.dsk");
        Assert::IsTrue (host.Select (kScenarioPath).viewChoices.empty(), L"The disk has no other views");

        host.fixture.viewState.SetViewAs  (ViewChoice::Hex);
        host.fixture.viewState.SetHexForm (PreviewDecoder::HexForm::Bytes);

        const PreviewContent &  preview = host.Select (kScenarioPath);

        Assert::IsTrue (preview.kind == PreviewContent::Kind::Document, L"The disk previews as its saved game");
        Assert::IsTrue (preview.hasSavedGame && preview.savedGameShown);

        //  The file on the disk has the other views, Hex among them.
        entry.name           = "SCENARIO.DATA";
        host.fixture.preview = PreviewContent();
        host.previewer.PreviewEntry (L"C:\\Disks\\scenario.dsk", "SCENARIO.DATA", entry, VolumeKind::Pascal);
        Assert::IsFalse (host.fixture.preview.viewChoices.empty(), L"The file has other views");

        host.fixture.viewState.SetViewAs (ViewChoice::Hex);
        host.fixture.preview = PreviewContent();
        host.previewer.PreviewEntry (L"C:\\Disks\\scenario.dsk", "SCENARIO.DATA", entry, VolumeKind::Pascal);
        Assert::IsTrue (host.fixture.preview.kind == PreviewContent::Kind::Hex, L"The file is in hex");
        Assert::IsTrue (host.Select (kScenarioPath).kind == PreviewContent::Kind::Document, L"and the disk is its saved game");
    }


    //  Wizardry V's roster is in PLAYER.DATA, and the disk has no SCENARIO.DATA.
    TEST_METHOD (WizardryVDisk_PreviewsAsTheSavedGame)
    {
        Host               host;
        std::vector<Byte>  roster (2 * WizardryRoster::kCharacterBytes, 0);



        memcpy (&roster[WizardryRoster::kNameAt], "\x06" "ALDRIC", 7);
        roster[WizardryRoster::kRaceAt] = 3;
        memcpy (&roster[WizardryRoster::kCharacterBytes + WizardryRoster::kNameAt], "\x05" "UNSET", 6);
        roster[WizardryRoster::kCharacterBytes + WizardryRoster::kStatusAt] = WizardryRoster::kStatusLost;

        host.Seed (MakeDisk ("PLAYER.DATA", roster), "C:\\Disks\\wizardry5.dsk");

        const PreviewContent &  preview = host.Select ("C:\\Disks\\wizardry5.dsk");

        Assert::IsTrue (preview.kind == PreviewContent::Kind::Document, L"The disk previews as its saved game");
        Assert::IsTrue (HasText (preview, L"ALDRIC   Unaligned Dwarf Fighter, level 0"));
        Assert::IsTrue (preview.hasSavedGame && preview.savedGameShown);
    }


    //  The names of a Wizardry IV saved game's items are in other files of the
    //  disk, for the disk's preview and for the file's.
    TEST_METHOD (WizardryIVDisk_PreviewsWithTheItemNames)
    {
        static constexpr const char  * kpszPath = "C:\\Disks\\wizardry4.dsk";
        Host                           host;
        std::vector<Byte>              slots    = WizardrySaveSlotBuilder::MakeFile();
        std::vector<Byte>              disk;
        FileEntry                      entry;



        WizardrySaveSlotBuilder::FillSlot (slots, 0);

        disk = MakeDisk ("WERDNA.DATA", slots);
        disk = AddFile  (disk, "ASCII.KRN",  WizardryMessagesBuilder::MakeStrings (WizardryMessagesBuilder::MakeText()));
        disk = AddFile  (disk, "ASCII.HUFF", WizardryMessagesBuilder::MakeTree());
        host.Seed (disk, kpszPath);

        const PreviewContent &  preview = host.Select (kpszPath);

        Assert::IsTrue (HasText (preview, L"Equipped\tPotion of Milk"));
        Assert::IsTrue (HasText (preview, L"Carried\tAcorn"));

        entry.name           = "WERDNA.DATA";
        host.fixture.preview = PreviewContent();
        host.previewer.PreviewEntry (L"C:\\Disks\\wizardry4.dsk", "WERDNA.DATA", entry, VolumeKind::Pascal);

        Assert::IsTrue (HasText (host.fixture.preview, L"Equipped\tPotion of Milk"));
        Assert::IsTrue (HasText (host.fixture.preview, L"Carried\tAcorn"));
    }


    //  An Infocom save disk has no file system: it previews as its saved
    //  positions, and the disk as its details.
    TEST_METHOD (InfocomSaveDisk_PreviewsAsTheSavedGame)
    {
        Host  host;

        host.Seed (InfocomSaveBuilder::MakeDisk (InfocomSaveBuilder::MakeMemory (0), 2), "C:\\Disks\\zork-save.dsk");

        const PreviewContent &  preview = host.Select ("C:\\Disks\\zork-save.dsk");

        Assert::IsTrue (preview.kind == PreviewContent::Kind::Document, L"The disk previews as its saved game");
        Assert::IsTrue (HasText (preview, L"Room\thall"));
        Assert::IsTrue (preview.hasSavedGame && preview.savedGameShown);

        host.fixture.viewState.SetSavedGameShown (false);

        const PreviewContent &  details = host.Select ("C:\\Disks\\zork-save.dsk");

        Assert::IsTrue  (details.kind == PreviewContent::Kind::Details, L"The disk previews as its details");
        Assert::IsTrue  (details.hasSavedGame);
        Assert::IsFalse (details.savedGameShown);
    }


    TEST_METHOD (OtherPascalDisk_PreviewsAsItsCatalog)
    {
        Host  host;

        host.Seed (MakeDisk ("NOTES.DATA", WizardryScenarioBuilder::MakeScenario()), "C:\\Disks\\notes.dsk");

        Assert::IsTrue  (host.Select ("C:\\Disks\\notes.dsk").kind == PreviewContent::Kind::Catalog);
        Assert::IsFalse (host.fixture.preview.hasSavedGame, L"with no saved game to choose");
    }


    TEST_METHOD (DamagedScenario_PreviewsAsTheCatalog)
    {
        Host  host;

        host.Seed (MakeDisk ("SCENARIO.DATA", std::vector<Byte> (1024, 0xFF)), "C:\\Disks\\damaged.dsk");

        Assert::IsTrue (host.Select ("C:\\Disks\\damaged.dsk").kind == PreviewContent::Kind::Catalog, L"A SCENARIO.DATA that doesn't decode is previewed as the catalog");
    }
};

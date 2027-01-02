#include "Pch.h"
#include "../EhmTestHelper.h"
#include "../EmuTests/InfocomSaveBuilder.h"
#include "FileTypes/DiskSaveTable.h"
#include "../EmuTests/DiskRunnerFixtures.h"
#include "../EmuTests/FakeDiskFileIo.h"
#include "Devices/Disk/DiskCommandRunner.h"
#include "Machines/Apple2/Common/VolumeImage.h"
#include "Machines/Apple2/Common/WozLoader.h"
#include "Ultima1981DiskBuilder.h"
#include "Ultima1DiskBuilder.h"
#include "Ultima2DiskBuilder.h"
#include "Ultima3DiskBuilder.h"
#include "Ultima4DiskBuilder.h"
#include "Ultima5DiskBuilder.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  DiskSaveTableTests
//
//  A disk with no file system found and decoded as a game's saved game:
//  InfocomSaveBuilder's save disk, and a blank disk that no entry accepts.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (DiskSaveTableTests)
{
public:

    static std::wstring GetText (const Paragraph & paragraph)
    {
        std::wstring  text;

        for (const Run & run : paragraph.runs)
        {
            text += run.text;
        }

        return text;
    }


    //  A known game's title and subtitle are the heading.
    TEST_METHOD (InfocomSaveDisk_HeadingIsTheGamesTitle)
    {
        std::vector<Byte>  memory = InfocomSaveBuilder::MakeMemory (0);
        DecodedFile        file;



        InfocomSaveBuilder::PutWord (memory, 0x02, 88);
        memcpy (&memory[0x12], "840726", 6);

        std::vector<Byte>  disk = InfocomSaveBuilder::MakeDisk (memory, 0);

        AssertSucceeded  (DiskSaveTable::Find (disk)->decode (disk, {}, file));
        Assert::AreEqual (std::wstring (L"Zork I: The Great Underground Empire, release 88, serial 840726"), GetText (file.paragraphs[0]));
        Assert::IsTrue   (file.paragraphs[0].runs[0].bold && !file.paragraphs[0].runs[1].bold, L"The title is bold");
    }


    TEST_METHOD (InfocomSaveDisk_IsFoundAndListsEachPosition)
    {
        std::vector<Byte>             disk  = InfocomSaveBuilder::MakeDisk (InfocomSaveBuilder::MakeMemory (0), 2);
        const DiskSaveTable::Entry  * entry = DiskSaveTable::Find (disk);
        DecodedFile                   file;



        Assert::IsNotNull (entry);
        AssertSucceeded   (entry->decode (disk, {}, file));

        Assert::IsTrue   (file.kind == DecodedFile::Kind::Document);
        Assert::AreEqual (std::wstring (L"Infocom, release 5, serial 123456"), GetText (file.paragraphs[0]));
        Assert::AreEqual (std::wstring (L"Save position\t2"), GetText (file.paragraphs[2]));
        Assert::AreEqual (std::wstring (L"Room\thall"), GetText (file.paragraphs[3]));
        Assert::IsTrue   (file.paragraphs[2].runs[1].bold, L"The position's number is bold");
        Assert::AreEqual (std::wstring (L"Score\t7"), GetText (file.paragraphs[4]));
        Assert::AreEqual (std::wstring (L"Moves\t12"), GetText (file.paragraphs[5]));
        Assert::AreEqual (std::wstring (L"Carrying\tNothing"), GetText (file.paragraphs[7]));
    }


    //  Planetfall's moves are its clock, and Suspended has no score.
    TEST_METHOD (InfocomSaveDisk_LabelsTheClockAndLeavesOutAMissingScore)
    {
        std::vector<Byte>  memory = InfocomSaveBuilder::MakeMemory (0);
        DecodedFile        file;



        InfocomSaveBuilder::PutWord (memory, 0x02, 1);
        memcpy (&memory[0x12], "830306", 6);

        std::vector<Byte>  planetfall = InfocomSaveBuilder::MakeDisk (memory, 0);

        AssertSucceeded  (DiskSaveTable::Find (planetfall)->decode (planetfall, {}, file));
        Assert::AreEqual (std::wstring (L"Time\t12"), GetText (file.paragraphs[5]));

        InfocomSaveBuilder::PutWord (memory, 0x02, 8);
        memcpy (&memory[0x12], "830521", 6);

        std::vector<Byte>  suspended = InfocomSaveBuilder::MakeDisk (memory, 0);

        AssertSucceeded  (DiskSaveTable::Find (suspended)->decode (suspended, {}, file));
        Assert::AreEqual (std::wstring (L"Moves\t12"), GetText (file.paragraphs[4]), L"No score row");
    }


    //  A line separates one saved position from the next.
    TEST_METHOD (InfocomSaveDisk_HasARuleBetweenPositions)
    {
        std::vector<Byte>  disk   = InfocomSaveBuilder::MakeDisk (InfocomSaveBuilder::MakeMemory (0), 0);
        std::vector<Byte>  second = InfocomSaveBuilder::MakeDisk (InfocomSaveBuilder::MakeMemory (0), 1);
        DecodedFile        file;
        size_t             rules  = 0;



        for (size_t i = 0; i < disk.size(); i++)
        {
            disk[i] |= second[i];
        }

        AssertSucceeded (DiskSaveTable::Find (disk)->decode (disk, {}, file));

        for (const Paragraph & paragraph : file.paragraphs)
        {
            rules += paragraph.hasRule ? 1 : 0;
        }

        Assert::AreEqual ((size_t) 1, rules, L"One line, between the two positions");
    }


    static void AssertUltima (const std::vector<Byte> & sectors, UltimaSavedGame::Game game, int characters)
    {
        DecodedFile  file;

        DiskSaveTable::SetUltimaGame (sectors, file);

        Assert::IsTrue   (file.ultimaGame.has_value());
        Assert::IsTrue   (*file.ultimaGame == game);
        Assert::AreEqual (characters, file.ultimaCharacters);
    }


    static void AssertNotUltima (const std::vector<Byte> & sectors)
    {
        DecodedFile  file;

        DiskSaveTable::SetUltimaGame (sectors, file);

        Assert::IsFalse  (file.ultimaGame.has_value());
        Assert::AreEqual (-1, file.ultimaCharacters);
    }


    TEST_METHOD (UltimaDisks_HaveTheirGameAndCharacters)
    {
        using Game = UltimaSavedGame::Game;

        AssertUltima (Ultima1981DiskBuilder::MakeDisk(),                              Game::Ultima1981, 1);
        AssertUltima (Ultima1DiskBuilder::MakeDisk (Ultima1DiskBuilder::MakeVars()),  Game::Ultima1,    1);
        AssertUltima (Ultima2DiskBuilder::MakeDisk(),                                 Game::Ultima2,    1);
        AssertUltima (Ultima3DiskBuilder::MakeDisk(),                                 Game::Ultima3,    3);
        AssertUltima (Ultima3DiskBuilder::MakeDiskWithNoParty(),                      Game::Ultima3,    3);
        AssertUltima (Ultima4DiskBuilder::MakeDisk(),                                 Game::Ultima4,    2);
        AssertUltima (Ultima5DiskBuilder::MakeDisk(),                                 Game::Ultima5,    2);
    }


    static DecodedFile DecodeUltima3Image (const std::vector<Byte> & bytes, const std::string & path)
    {
        DecodedFile  file;
        HRESULT      hr = DiskSaveTable::DecodeImage (bytes, path, nullptr, file);

        Assert::IsTrue (SUCCEEDED (hr));

        return file;
    }


    static void MakeWoz (const std::vector<Byte> & sectors, std::vector<Byte> & outWoz)
    {
        constexpr const char  * kImage = "player.woz";
        FakeDiskFileIo          io;
        DiskCommandRunner       runner (io);
        CommandLineOptions      options;
        std::string             reason;
        HRESULT                 hr     = S_OK;

        options.disk.command    = CommandLineOptions::DiskOptions::Command::Create;
        options.disk.imagePath  = kImage;
        options.disk.formatName = "dos";

        Assert::AreEqual (DiskCommandResult::kClean, runner.Run (options).exitStatus);

        hr = VolumeImage::Save (io.files[kImage], kImage, sectors, outWoz, reason);
        Assert::IsTrue (SUCCEEDED (hr));
    }


    TEST_METHOD (AnUltimaImage_CanBeWrittenUnlessItIsMarkedProtected)
    {
        std::vector<Byte>  sectors  = Ultima3DiskBuilder::MakeDisk();
        std::vector<Byte>  woz;
        DecodedFile        plain    = DecodeUltima3Image (sectors, "player.dsk");
        DecodedFile        nibbles;
        DecodedFile        locked;
        HRESULT            hr       = S_OK;

        Assert::IsTrue  (plain.ultimaCanWrite);
        Assert::IsFalse (plain.ultimaIsProtected);

        MakeWoz (sectors, woz);

        nibbles = DecodeUltima3Image (woz, "player.woz");
        Assert::IsTrue  (nibbles.ultimaCanWrite);
        Assert::IsFalse (nibbles.ultimaIsProtected);

        hr = WozLoader::SetWriteProtectFlag (woz, true);
        Assert::IsTrue  (SUCCEEDED (hr));

        locked = DecodeUltima3Image (woz, "player.woz");
        Assert::IsTrue  (locked.ultimaIsProtected);
    }


    TEST_METHOD (OtherDisks_HaveNoUltimaGame)
    {
        AssertNotUltima (std::vector<Byte> (InfocomSaveBuilder::kDiskBytes, 0));
    }


    TEST_METHOD (BlankDisk_IsNotASave)
    {
        std::vector<Byte>  blank (InfocomSaveBuilder::kDiskBytes, 0);
        DecodedFile        file;
        HRESULT            decoded = DiskSaveTable::DecodeInfocomSave (blank, {}, file);



        Assert::IsNull (DiskSaveTable::Find (blank));
        Assert::IsTrue (FAILED (decoded));
    }
};

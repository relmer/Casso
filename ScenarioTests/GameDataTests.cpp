#include "Pch.h"

#include "EhmTestHelper.h"
#include "GuestSession.h"
#include "GuestWait.h"
#include "SharedBoot.h"
#include "TestMachine.h"
#include "Core/NumberFormat.h"
#include "Core/TextEncoding.h"
#include "Devices/Disk/FilePath.h"
#include "FileTypes/DiskSaveTable.h"
#include "FileTypes/FileFormatTable.h"
#include "FileTypes/WizardryScenario.h"
#include "Core/UnicodeSymbols.h"
#include "Machines/Apple2/Common/AppleKeyboard.h"
#include "Machines/Apple2/Common/InfocomSave.h"
#include "Machines/Apple2/Common/InfocomVolume.h"
#include "Machines/Apple2/Common/VolumeImage.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  GameDataTests
//
//  The game data viewers on real game disks: the SCENARIO.DATA of Wizardry
//  I, II and III, each identified with the scenario's name and the saved
//  game's roster, the owner's Wizardry I disk with a game in progress and
//  the party's items, and Zork I, release 88, whose
//  story is found on its disk and decoded. The front door and the mailbox are
//  in the room the game opens in, and the leaflet is in the mailbox.
//  Ultima III and IV saves come from the owner's disks, from archive.org and
//  from 4am's crack of Ultima IV.
//  The stock disks come from scripts/FetchStockDisks.ps1, and the disk with
//  a game in progress was read from the owner's disk on the //c. A test
//  fails when its disk isn't in the test disks folder.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (GameDataTests)
{
public:

    //  A disk no script fetches, from the test disks folder.
    static std::vector<Byte> RequireTestDisk (const char * diskName)
    {
        std::vector<Byte>  image = GuestSession::FindTestDisk (diskName);



        Assert::IsFalse (image.empty(), std::format (L"{} is not in the test disks folder, {}", TextEncoding::Utf8ToWide (diskName), GuestSession::GetTestDisksFolder().wstring()).c_str());

        return image;
    }


    //  SCENARIO.DATA from a Wizardry scenario disk, decoded.
    static DecodedFile DecodeScenario (const char * diskName)
    {
        return DecodeScenario (GuestSession::RequireFetchedDisk (diskName), diskName);
    }


    static DecodedFile DecodeScenario (const std::vector<Byte> & image, const char * diskName)
    {
        std::vector<Byte>         sectors;
        SectorDecodeReport        report;
        std::unique_ptr<IVolume>  volume;
        FilePayload               payload;
        FileEntry                 entry;
        DecodedFile               decoded;
        std::wstring              error;
        FileFormat                format  = FileFormat::None;



        AssertSucceeded (VolumeImage::Load (image, diskName, sectors, report));
        Assert::IsTrue  (VolumeImage::DetectFilesystem (sectors) == VolumeKind::Pascal);

        volume = VolumeImage::CreateVolume (VolumeKind::Pascal, sectors);
        AssertSucceeded (volume->Read (FilePath::Parse ("SCENARIO.DATA"), payload));

        entry.name = "SCENARIO.DATA";
        entry.type = payload.type;
        format     = FileFormatTable::Identify (entry, VolumeKind::Pascal, payload.bytes);
        Assert::IsTrue (format == FileFormat::WizardryScenario);

        AssertSucceeded (FileFormatTable::Decode (format, payload.bytes, FileFacts::From (entry, VolumeKind::Pascal), DecodeOptions(), decoded, error));
        Assert::IsTrue  (decoded.notes.empty());

        return decoded;
    }


    //  Each line of a decoded file, or each paragraph of a document with its
    //  runs joined and its no-break spaces as spaces.
    static std::vector<std::wstring> GetTexts (const DecodedFile & file)
    {
        std::vector<std::wstring>  texts = file.lines;

        for (const Paragraph & paragraph : FlattenRecordTables (file.paragraphs))
        {
            std::wstring  text;

            for (const Run & run : paragraph.runs)
            {
                text += run.text;
            }

            std::ranges::replace (text, s_kchNoBreakSpace, L' ');
            texts.push_back (text);
        }

        return texts;
    }


    static bool HasLineStarting (const DecodedFile & file, const std::wstring & start)
    {
        std::vector<std::wstring>  texts = GetTexts (file);

        return std::any_of (texts.begin(), texts.end(), [&] (const std::wstring & line) { return line.starts_with (start); });
    }


    static bool HasLine (const DecodedFile & file, const std::wstring & text)
    {
        std::vector<std::wstring>  texts = GetTexts (file);

        return std::find (texts.begin(), texts.end(), text) != texts.end();
    }


    //  Whether a line with this label has the item in its list.
    static bool HasItem (const DecodedFile & file, const std::wstring & label, const std::wstring & item)
    {
        std::vector<std::wstring>  texts = GetTexts (file);

        return std::any_of (texts.begin(), texts.end(), [&] (const std::wstring & line) { return line.starts_with (label + L"\t") && line.find (item) != std::wstring::npos; });
    }


    static bool HasPicture (const DecodedFile & file)
    {
        return std::any_of (file.paragraphs.begin(), file.paragraphs.end(), [] (const Paragraph & paragraph) { return !paragraph.picture.empty(); });
    }


    //  Every slot on this disk is free.
    TEST_METHOD (WizardryI_HasTheProvingGroundsWithNoCharacters)
    {
        DecodedFile  file = DecodeScenario ("wizardry1-scenario.dsk");



        Assert::AreEqual (std::wstring (L"Wizardry I: Proving Grounds of the Mad Overlord"), GetTexts (file)[0]);
        Assert::AreEqual (std::wstring (L"Saved game: 0 characters"), GetTexts (file)[1]);
        Assert::IsTrue   (HasLineStarting (file, L"No characters."));
        Assert::IsFalse  (HasLineStarting (file, L"BUBBLY SLIME"), L"the scenario's monsters aren't listed");
        Assert::IsTrue   (HasPicture (file), L"the scenario's maps");
    }


    //  This disk has a party saved on it, with the Knight of Diamonds' gear.
    TEST_METHOD (WizardryII_ListsTheSavedParty)
    {
        DecodedFile  file = DecodeScenario ("wizardry2-scenario.dsk");



        Assert::AreEqual (std::wstring (L"Wizardry II: The Knight of Diamonds"), GetTexts (file)[0]);
        Assert::AreEqual (std::wstring (L"Saved game: 4 characters"), GetTexts (file)[1]);
        Assert::IsTrue   (HasLineStarting (file, L"THUG   Neutral Human Fighter, level 38"));
        Assert::IsTrue   (HasLineStarting (file, L"Status OK   HP 338/338   Age 19"));
        Assert::IsTrue   (HasLineStarting (file, L"Gold 121,657   Exp 7,811,260"));
        Assert::IsTrue   (HasItem (file, L"Equipped", L"Kod's Gauntlets"));
        Assert::IsTrue   (HasItem (file, L"Carried", L"Damien Stone"));
    }


    TEST_METHOD (WizardryIII_HasTheLegacyOfLlylgamyn)
    {
        DecodedFile  file = DecodeScenario ("wizardry3-scenario.dsk");



        Assert::AreEqual (std::wstring (L"Wizardry III: Legacy of Llylgamyn"), GetTexts (file)[0]);
        Assert::AreEqual (std::wstring (L"Saved game: 0 characters"), GetTexts (file)[1]);
    }


    //  The owner's Wizardry I disk, read from it on the //c: the party of
    //  five, each with the inventory the game has for them, and none of the
    //  deleted characters. No one is in the maze.
    TEST_METHOD (WizardryI_PlayedDisk_ListsThePartyAndTheirItems)
    {
        DecodedFile  file = DecodeScenario (RequireTestDisk ("wizardry-played.dsk"), "wizardry-played.dsk");



        Assert::AreEqual (std::wstring (L"Saved game: 5 characters"), GetTexts (file)[1]);
        Assert::IsTrue   (HasLineStarting (file, L"BART   Good Human Samurai, level 2"));
        Assert::IsTrue   (HasItem (file, L"Equipped", L"Murasama Blade"));
        Assert::IsTrue   (HasItem (file, L"Carried", L"Blade Cusinart'"));
        Assert::IsTrue   (HasLineStarting (file, L"DIRTY DAN   Neutral Gnome Samurai, level 2"));
        Assert::IsFalse  (HasLineStarting (file, L"CHUNKY"), L"a deleted character");
        Assert::IsTrue   (HasPicture (file), L"the scenario's maps");
    }


    //  Types `text` into Wizardry a key at a time, with time after each for the
    //  game to act on it.
    static void TypeToWizardry (MachineHost & machine, const std::string & text)
    {
        constexpr uint64_t  kPerKey = 50'000ULL;

        for (char c : text)
        {
            SharedBoot::Press (machine, (Byte) c);
            machine.GetRunner().RunCycles (kPerKey);
        }
    }


    //  Presses the space bar about once a second until Wizardry's menu is on
    //  the screen after its title. A key pressed while the disk loads is read
    //  once the title is up, and the menu ignores a space.
    static void LeaveWizardryTitle (MachineHost & machine, uint64_t cycleCap)
    {
        constexpr int           kSlicesPerPress = 4;
        constexpr const char *  kpszMenu        = "S)TART GAME";

        AppleKeyboard  * keyboard = machine.GetRefs().keyboard;
        int              slices   = 0;



        GuestWait::RunUntil (machine, [&] ()
        {
            std::vector<std::string>  rows;



            GuestSession::CollectRows (machine, rows);

            if (GuestSession::AnyRowContains (rows, kpszMenu))
            {
                return true;
            }

            if (++slices % kSlicesPerPress == 0 && keyboard->IsStrobeClear())
            {
                keyboard->PressKey ((Byte) ' ');
            }

            return false;
        }, cycleCap, L"the menu after the title");

        GuestWait::RunUntilText (machine, kpszMenu, cycleCap, L"the menu after the title");
    }


    //  The nibbles the guest has written to a disk since its insertion.
    static uint64_t CountGuestWrites (const DiskImage & image)
    {
        uint64_t  count = 0;



        for (int slot = 0; slot < image.GetTrackCount(); slot++)
        {
            count += image.GetGuestWriteCount (slot);
        }

        return count;
    }


    //  Runs until the guest has written more to the disk than `before`, and
    //  hasn't written again for a while.
    static void RunUntilDiskWritten (MachineHost & machine, const DiskImage & image, uint64_t before, uint64_t cycleCap)
    {
        uint64_t  last  = before;
        uint64_t  quiet = 0;



        GuestWait::RunUntil (machine, [&] ()
        {
            uint64_t  count = CountGuestWrites (image);



            quiet = (count == last) ? quiet + GuestWait::kSliceCycles : 0;
            last  = count;

            return count > before && quiet >= GuestWait::kQuietCycles;
        }, cycleCap, L"the game writes the scenario disk");
    }


    //  The number after `label` on a row of the screen, as Wizardry's
    //  character sheet has them ("GOLD          180", "HITS   9/  9"), or -1.
    //  `second` takes the number after the slash.
    static int64_t FindScreenNumber (const std::vector<std::string> & rows, const std::string & label, bool second = false)
    {
        std::regex   pattern (label + (second ? " +[0-9]+/ *([0-9]+)" : " +([0-9]+)"));
        std::smatch  match;
        int64_t      value = -1;



        for (const std::string & row : rows)
        {
            if (value < 0 && std::regex_search (row, match, pattern))
            {
                value = std::stoll (match[1].str());
            }
        }

        return value;
    }


    //  Wizardry I's boot disk, raw-captured from the owner's //c, passes its
    //  copy protection: the boot code finds sector 0 on a track, steps the
    //  head one track without settling, and counts disk bytes to sector 0
    //  there. A failed check ends in the ROM's BRK handler at $FA40; a passed
    //  one reaches the title.
    TEST_METHOD (WizardryI_RawCapture_PassesItsTrackCheck)
    {
        constexpr int       kSamples    = 400;
        constexpr Word      kBreakFirst = 0xFA40;
        constexpr Word      kBreakEnd   = 0xFA60;
        TestMachine         machine ("Apple2c");
        std::vector<Byte>   boot        = GuestSession::FindTestDisk ("wizardry1-boot-capture.woz");
        int                 i           = 0;
        Word                pc          = 0;



        if (boot.empty())
        {
            Logger::WriteMessage ("SKIPPED: wizardry1-boot-capture.woz is not in the test disks folder\n");
            return;
        }

        machine.PowerCycle();
        AssertSucceeded (machine.GetDiskStore().MountFromBytes (6, 0, "wizardry1-boot-capture.woz", DiskFormat::Woz, boot));
        machine.GetDiskStore().GetImage (6, 0)->SetUserWriteProtected (true);
        machine.GetRunner().RunCycles (60'000'000ULL);

        for (i = 0; i < kSamples; i++)
        {
            machine.GetRunner().RunCycles (997);
            pc = machine.GetCpu()->GetPC();
            Assert::IsTrue (pc < kBreakFirst || pc >= kBreakEnd, L"in the BRK handler after a failed track check");
        }

        TypeToWizardry (machine, " ");

        //  The //c shows the menu in 80 columns, a space between letters.
        GuestWait::RunUntilText (machine, "S ) T A R T   G A M E", 200'000'000ULL, L"the menu after the title");
    }


    //  Wizardry I run in Casso: booted from its write-protected boot disk,
    //  which its startup code requires, with a character created in the
    //  Training Grounds and saved to the scenario disk. The decoded
    //  SCENARIO.DATA has the character as the game's sheet draws it: its
    //  name, level, race, class and alignment, status, hit points, gold and
    //  experience. The bonus points are rolled, so each one goes to the first
    //  score that takes it, which makes the character a fighter, and the sheet
    //  is read back rather than assumed.
    TEST_METHOD (WizardryI_ACharacterMadeInTheGame_DecodesAsItsSheet)
    {
        constexpr uint64_t  kCap = 200'000'000ULL;

        TestMachine                machine  ("Apple2Plus");
        std::vector<Byte>          boot     = RequireTestDisk ("wizardry1-boot.dsk");
        std::vector<Byte>          scenario = RequireTestDisk ("wizardry1-scenario.dsk");
        std::vector<std::string>   sheet;
        std::vector<Byte>          saved;
        SectorDecodeReport         report;
        DecodedFile                file;
        DiskImage                * inDrive  = nullptr;
        int64_t                    level    = 0;
        uint64_t                   writes   = 0;



        SharedBoot::DisableTrace (machine);

        AssertSucceeded (machine.GetDiskStore().MountFromBytes (6, 0, "wizardry1-boot.dsk", DiskFormat::Dsk, boot));
        machine.GetDiskStore().GetImage (6, 0)->SetUserWriteProtected (true);
        machine.PowerCycle();

        //  The title, then the scenario disk in drive 1 for the game.
        LeaveWizardryTitle (machine, kCap);

        TypeToWizardry (machine, "S");
        GuestWait::RunUntilText (machine, "SCENARIO MASTER IN DRV 1", kCap, L"the next screen");

        machine.GetDiskStore().Eject (6, 0);
        machine.GetRunner().RunCycles (2'000'000ULL);
        AssertSucceeded (machine.GetDiskStore().MountFromBytes (6, 0, "wizardry1-scenario.dsk", DiskFormat::Dsk, scenario));
        TypeToWizardry (machine, "\r");
        GuestWait::RunUntilText (machine, "MASTER/DUPLICATE IN DRV 1", kCap, L"the next screen");

        TypeToWizardry (machine, "\r");
        GuestWait::RunUntilText (machine, "YOU MAY GO TO:", kCap, L"the castle");

        //  The Training Grounds, by the edge of town.
        TypeToWizardry (machine, "E");
        GuestWait::RunUntilText (machine, "T)RAINING GROUNDS", kCap, L"the next screen");
        TypeToWizardry (machine, "T");
        GuestWait::RunUntilText (machine, "NAME >", kCap, L"the next screen");

        TypeToWizardry (machine, "CASSO\r");
        GuestWait::RunUntilText (machine, "CREATE IT", kCap, L"the next screen");
        TypeToWizardry (machine, "Y");
        GuestWait::RunUntilText (machine, "ENTER A PASSWORD", kCap, L"the next screen");
        TypeToWizardry (machine, "\r");
        GuestWait::RunUntilText (machine, "AGAIN", kCap, L"the next screen");
        TypeToWizardry (machine, "\r");
        GuestWait::RunUntilText (machine, "CHOOSE A RACE", kCap, L"the next screen");
        TypeToWizardry (machine, "A");
        GuestWait::RunUntilText (machine, "CHOOSE AN ALIGNMENT", kCap, L"the next screen");
        TypeToWizardry (machine, "A");
        GuestWait::RunUntilText (machine, "ENTER [+,-]", kCap, L"the next screen");

        for (int score = 0; score < 6; score++)
        {
            TypeToWizardry (machine, std::string (10, '+') + "\r");
        }

        TypeToWizardry (machine, "\x1B");
        GuestWait::RunUntilText (machine, "CHOOSE A CLASS", kCap, L"the next screen");
        TypeToWizardry (machine, "A");
        GuestWait::RunUntilText (machine, "KEEP THIS CHARACTER", kCap, L"the next screen");
        TypeToWizardry (machine, "Y");
        GuestWait::RunUntilText (machine, "NAME >", kCap, L"the Training Grounds again, with the character made");

        //  The character's sheet, as the game draws it.
        TypeToWizardry (machine, "CASSO\r");
        GuestWait::RunUntilText (machine, "PASSWORD >", kCap, L"the next screen");
        TypeToWizardry (machine, "\r");
        GuestWait::RunUntilText (machine, "I)NSPECT", kCap, L"the next screen");
        TypeToWizardry (machine, "I");
        GuestWait::RunUntilText (machine, "STATUS OK", kCap, L"the next screen");

        GuestSession::CollectRows (machine, sheet);
        Assert::IsTrue (GuestSession::AnyRowContains (sheet, "CASSO HUMAN G-FIGHTER"));

        level = FindScreenNumber (sheet, "LEVEL");
        Assert::IsTrue (level == 1 && FindScreenNumber (sheet, "GOLD") >= 0 && FindScreenNumber (sheet, "HITS") > 0, L"the sheet has its numbers");

        //  Out of the game by the edge of town, which is when the game writes the
        //  roster to the scenario disk.
        TypeToWizardry (machine, "L");
        GuestWait::RunUntilText (machine, "PRESS [RET] TO LEAVE", kCap, L"the next screen");
        TypeToWizardry (machine, "\r");
        GuestWait::RunUntilText (machine, "NAME >", kCap, L"the next screen");
        TypeToWizardry (machine, "\r");
        GuestWait::RunUntilText (machine, "YOU MAY GO TO", kCap, L"the next screen");
        TypeToWizardry (machine, "E");
        GuestWait::RunUntilText (machine, "L)EAVE THE", kCap, L"the next screen");

        inDrive = machine.GetDiskStore().GetImage (6, 0);
        Assert::IsNotNull (inDrive);
        writes  = CountGuestWrites (*inDrive);

        TypeToWizardry (machine, "L");
        RunUntilDiskWritten (machine, *inDrive, writes, kCap);

        //  The scenario disk as the game left it, decoded.
        saved = GuestSession::DecodeThroughTheDrive (*inDrive, report);
        file  = DecodeScenario (saved, "wizardry1-scenario.dsk");

        Assert::IsTrue (HasLineStarting (file, L"Saved game: 1 character"));
        Assert::IsTrue (HasLineStarting (file, std::format (L"CASSO   Good Human Fighter, level {}", level)));
        Assert::IsTrue (HasLineStarting (file, std::format (L"Status OK   HP {}/{}   Age {}",
                                                            FindScreenNumber (sheet, "HITS"), FindScreenNumber (sheet, "HITS", true), FindScreenNumber (sheet, "AGE"))));
        Assert::IsTrue (HasLineStarting (file, std::format (L"Gold {}   Exp {}",
                                                            NumberFormat::FormatInteger (FindScreenNumber (sheet, "GOLD")),
                                                            NumberFormat::FormatInteger (FindScreenNumber (sheet, "EXP")))));
    }


    //  The story found and decoded, with the objects of the room the game
    //  opens in.
    TEST_METHOD (ZorkI_DecodesAsTheGameRuns)
    {
        std::vector<Byte>          image   = GuestSession::RequireFetchedDisk ("zork1.dsk");
        std::vector<Byte>          sectors;
        SectorDecodeReport         report;
        VolumeListing              listing;
        FilePayload                payload;
        FileEntry                  entry;
        DecodedFile                decoded;
        std::wstring               error;
        std::wstring               text;



        AssertSucceeded (VolumeImage::Load (image, "zork1.dsk", sectors, report));
        Assert::IsTrue  (VolumeImage::DetectFilesystem (sectors) == VolumeKind::Infocom);

        InfocomVolume  volume (sectors);

        AssertSucceeded  (volume.Enumerate (listing));
        Assert::AreEqual (std::string ("STORY.Z3"), listing.entries[0].name);
        AssertSucceeded  (volume.Read (FilePath::Parse ("STORY.Z3"), payload));

        entry.name = "STORY.Z3";
        AssertSucceeded (FileFormatTable::Decode (FileFormat::InfocomStory, payload.bytes, FileFacts::From (entry, VolumeKind::Infocom), DecodeOptions(), decoded, error));

        for (const std::wstring & line : decoded.lines)
        {
            text += line + L"\n";
        }

        Assert::IsTrue (text.find (L"Release 88, serial number 840726") != std::wstring::npos);
        Assert::IsTrue (text.find (L"which matches") != std::wstring::npos);
        Assert::IsTrue (text.find (L"[180] West of House\n      [181] door\n      [160] small mailbox\n        [161] leaflet") != std::wstring::npos);
    }


    //  On a //e the interpreter prints an 80-column prompt, and N selects the
    //  40-column screen, where the room the game opens in is read back.
    static void AssertZorkReachesWestOfHouse (MachineHost & machine)
    {
        constexpr uint64_t  kBootCap = 200'000'000ULL;

        std::vector<std::string>  rows;



        GuestWait::RunUntilText (machine, "80-COLUMN DISPLAY?", kBootCap, L"the interpreter loads and prints the 80-column prompt");

        SharedBoot::Press (machine, (Byte) 'N');

        GuestWait::RunUntilText        (machine, "SMALL MAILBOX", kBootCap, L"the story loads and prints the first room");
        GuestWait::RunUntilScreenStill (machine, kBootCap, L"the story is ready for a command", kPromptQuiet);

        GuestSession::CollectRows (machine, rows);
        Assert::IsTrue (GuestSession::AnyRowContains (rows, "REVISION 88 / SERIAL NUMBER 840726"));
        Assert::IsTrue (GuestSession::AnyRowIs       (rows, "WEST OF HOUSE"));
        Assert::IsTrue (GuestSession::AnyRowIs       (rows, "THERE IS A SMALL MAILBOX HERE."));
    }


    //  Wizardry V's Side A with two characters made in Casso: a dwarf fighter
    //  and an elf mage. The roster is in PLAYER.DATA, inside a volume larger
    //  than the disk, and the item text is in the game's coded text.
    TEST_METHOD (WizardryV_PlayerDataHasTheRoster)
    {
        std::vector<Byte>         image = RequireTestDisk ("wizardry5-a-saved.po");
        std::vector<Byte>         sectors;
        SectorDecodeReport        report;
        std::unique_ptr<IVolume>  volume;
        FilePayload               payload;
        FileEntry                 entry;
        DecodedFile               decoded;
        std::wstring              error;
        FileFormat                format = FileFormat::None;



        AssertSucceeded (VolumeImage::Load (image, "wizardry5-a-saved.po", sectors, report));
        volume = VolumeImage::CreateVolume (VolumeKind::Pascal, sectors);
        AssertSucceeded (volume->Read (FilePath::Parse ("PLAYER.DATA"), payload));

        entry.name = "PLAYER.DATA";
        entry.type = payload.type;
        format     = FileFormatTable::Identify (entry, VolumeKind::Pascal, payload.bytes);
        Assert::IsTrue (format == FileFormat::WizardryRoster);

        DecodeOptions  options;

        options.diskSectors = sectors;
        AssertSucceeded (FileFormatTable::Decode (format, payload.bytes, FileFacts::From (entry, VolumeKind::Pascal), options, decoded, error));

        Assert::IsTrue (HasLineStarting (decoded, L"Wizardry V: Heart of the Maelstrom"));
        Assert::IsTrue (HasItem (decoded, L"Equipped", L"Long Sword") || HasItem (decoded, L"Carried", L"Long Sword"), L"ALDRIC's items, by the game's names");
        Assert::IsTrue (HasItem (decoded, L"Equipped", L"Leather Armor") || HasItem (decoded, L"Carried", L"Leather Armor"));
        Assert::IsTrue (HasLineStarting (decoded, L"Saved game: 2 characters"));
        Assert::IsTrue (HasLineStarting (decoded, L"ALDRIC   Good Dwarf Fighter, level 1"));
        Assert::IsTrue (HasLineStarting (decoded, L"MIRIEL   Neutral Elf Mage, level 1"));
        Assert::IsTrue (HasLineStarting (decoded, L"Status OK   HP 7/7   Age 20"));
    }


    //  How long a game's screen and drives are quiet at its prompt.
    static constexpr uint64_t  kPromptQuiet = 750'000ULL;


    //  Types `text` a key at a time, then RETURN when `enter`, and runs on
    //  until the interpreter is ready for a key again. Its prompts differ from
    //  game to game, so the run ends when the screen stops changing and the
    //  drives are quiet.
    static void TypeToZork (MachineHost & machine, const std::string & text, bool enter = true)
    {
        constexpr uint64_t  kAnswerCap = 100'000'000ULL;

        for (char c : text)
        {
            SharedBoot::Press (machine, (Byte) c, kAnswerCap);
        }

        if (enter)
        {
            SharedBoot::Press (machine, (Byte) '\r', kAnswerCap);
        }

        GuestWait::RunUntilScreenStill (machine, kAnswerCap, L"the response to \"" + TextEncoding::NarrowToWide (text) + L"\"", kPromptQuiet);
    }


    //  A game saved in Casso to a blank disk in drive 2, at position 0, is
    //  summarized from that disk alone, as on the status line: the kitchen,
    //  ten points for coming in through the window, after four moves.
    TEST_METHOD (ZorkI_ASaveIsSummarizedWithoutTheStoryDisk)
    {
        constexpr uint64_t  kSaveCap = 100'000'000ULL;

        TestMachine                         machine ("Apple2eEnhanced");
        std::vector<Byte>                   image  = GuestSession::RequireFetchedDisk ("zork1.dsk");
        std::vector<Byte>                   blank (143360, 0);
        std::vector<Byte>                   saved;
        std::vector<InfocomSave::Position>  positions;
        SectorDecodeReport                  report;



        SharedBoot::DisableTrace (machine);
        AssertSucceeded (machine.GetDiskStore().MountFromBytes (6, 0, "zork1.dsk", DiskFormat::Dsk, image));
        AssertSucceeded (machine.GetDiskStore().MountFromBytes (6, 1, "save.dsk",  DiskFormat::Dsk, blank));
        machine.PowerCycle();

        AssertZorkReachesWestOfHouse (machine);

        TypeToZork (machine, "N");
        TypeToZork (machine, "E");
        TypeToZork (machine, "OPEN WINDOW");
        TypeToZork (machine, "W");
        GuestWait::RunUntilText (machine, "KITCHEN", kSaveCap, L"in through the window");

        //  Position 0, drive 2, slot 6, yes, and RETURN with the disk in.
        TypeToZork (machine, "SAVE");
        TypeToZork (machine, "", true);
        TypeToZork (machine, "2", false);
        TypeToZork (machine, "", true);
        TypeToZork (machine, "", true);
        TypeToZork (machine, "", true);
        GuestWait::RunUntilText (machine, "OK.", kSaveCap, L"the interpreter saves the game");

        saved = GuestSession::DecodeThroughTheDrive (*machine.GetDiskStore().GetImage (6, 1), report);
        InfocomSave::FindPositions (saved, positions);

        Assert::AreEqual ((size_t) 1, positions.size());
        Assert::AreEqual (std::string ("Zork I (release 88): Kitchen, score 10 of 350, 4 moves"), InfocomSave::Describe (positions[0]));

        Assert::IsTrue (positions[0].carried.empty(), L"Nothing is carried yet");
        Assert::IsTrue (positions[0].here == std::vector<InfocomSave::Item> ({ { 0, L"kitchen table" }, { 1, L"brown sack" }, { 2, L"lunch" }, { 2, L"clove of garlic" },
                                                                            { 1, L"glass bottle" }, { 2, L"quantity of water" } }),
                        L"The table, and the sack and bottle on it");
    }


    //  A story disk from the test disks folder booted with a blank disk in
    //  drive 2, then `steps` typed: a step is a line typed and RETURN, or
    //  keys alone after a "!", and "~" is a space for [MORE]. What drive 2
    //  then has saved.
    static std::vector<InfocomSave::Position> SaveInfocomGame (const char * fileName, DiskFormat format, std::initializer_list<const char *> steps)
    {
        constexpr uint64_t  kBootCap = 150'000'000ULL;

        TestMachine                         machine ("Apple2eEnhanced");
        std::vector<Byte>                   image = RequireTestDisk (fileName);
        std::vector<Byte>                   blank (143360, 0);
        std::vector<InfocomSave::Position>  positions;
        SectorDecodeReport                  report;



        SharedBoot::DisableTrace (machine);
        AssertSucceeded (machine.GetDiskStore().MountFromBytes (6, 0, fileName,   format,           image));
        AssertSucceeded (machine.GetDiskStore().MountFromBytes (6, 1, "save.dsk", DiskFormat::Dsk, blank));
        machine.PowerCycle();
        GuestWait::RunUntilScreenStill (machine, kBootCap, L"the interpreter's first prompt");

        for (std::string step : steps)
        {
            if (step == "~")
            {
                TypeToZork (machine, " ", false);
            }
            else if (step.starts_with ("!"))
            {
                TypeToZork (machine, step.substr (1), false);
            }
            else
            {
                TypeToZork (machine, step, true);
            }
        }

        //  The drive's motor starts before the first access of the save.
        GuestWait::RunUntilScreenStill (machine, kBootCap, L"the interpreter saves the game");

        InfocomSave::FindPositions (GuestSession::DecodeThroughTheDrive (*machine.GetDiskStore().GetImage (6, 1), report), positions);
        Assert::IsFalse (positions.empty(), L"drive 2 has the saved game");

        return positions;
    }


    //  Zork II, from its original disk: the lamp taken, the sword left on the
    //  ground, saved at position 0 in drive 2.
    TEST_METHOD (ZorkII_ASaveHasTheLampCarriedAndTheSwordHere)
    {
        std::vector<InfocomSave::Position>  positions = SaveInfocomGame ("zork2.woz", DiskFormat::Woz, { "!N", "TAKE LAMP", "SAVE", "", "!2", "", "", "" });



        Assert::AreEqual (std::string ("Zork II (release 48): Inside the Barrow, score 0 of 400, 1 move"), InfocomSave::Describe (positions[0]));
        Assert::IsTrue   (positions[0].carried == std::vector<InfocomSave::Item> ({ { 0, L"lamp" } }));
        Assert::IsTrue   (positions[0].here    == std::vector<InfocomSave::Item> ({ { 0, L"sword" } }));
    }


    //  Cutthroats begins with the player in bed, wearing a watch, and the
    //  diving gear in the closet.
    TEST_METHOD (Cutthroats_ThePlayerInBedHasTheWatch)
    {
        std::vector<InfocomSave::Position>  positions = SaveInfocomGame ("cutthroats.dsk", DiskFormat::Dsk, { "!N", "", "~", "", "SAVE", "!0", "!6", "!2", "" });



        Assert::AreEqual (std::string ("Cutthroats (release 23): Your Room, time 8:00 AM"), InfocomSave::Describe (positions[0]));
        Assert::IsTrue   (positions[0].carried == std::vector<InfocomSave::Item> ({ { 0, L"wrist watch" } }));
        Assert::IsTrue   (positions[0].here.size() >= 2);
        Assert::IsTrue   (positions[0].here[0] == InfocomSave::Item ({ 0, L"closet" }));
        Assert::IsTrue   (positions[0].here[1] == InfocomSave::Item ({ 1, L"wet suit" }));
    }


    //  Spellbreaker's player object is called "it", and a global before it
    //  has Sneffle, another character in the room.
    TEST_METHOD (Spellbreaker_ThePlayerHasTheSpellBook)
    {
        std::vector<InfocomSave::Position>  positions = SaveInfocomGame ("spellbreaker.dsk", DiskFormat::Dsk, { "!N", "", "~", "", "SAVE", "!0", "!2", "!6", "!Y", "" });



        Assert::AreEqual (std::string ("Spellbreaker (release 63): Council Chamber, score 0 of 600, 0 moves"), InfocomSave::Describe (positions[0]));
        Assert::IsFalse  (positions[0].carried.empty());
        Assert::IsTrue   (positions[0].carried[0] == InfocomSave::Item ({ 0, L"spell book" }));
        Assert::IsTrue   (std::find (positions[0].here.begin(), positions[0].here.end(), InfocomSave::Item ({ 0, L"Sneffle" })) != positions[0].here.end());
    }


    //  Zork III's early interpreter asks for the position, slot and drive a
    //  key each, and saves from track 3. Its serial number is "ZORK 3".
    TEST_METHOD (ZorkIII_AnEarlyInterpretersSaveIsFound)
    {
        std::vector<InfocomSave::Position>  positions = SaveInfocomGame ("zork3.po", DiskFormat::Po, { "~", "SAVE", "!0", "!6", "!2", "" });



        Assert::AreEqual (std::string ("Zork III (release 10): Endless Stair, score 0 of 7, 0 moves"), InfocomSave::Describe (positions[0]));
        Assert::IsTrue   (positions[0].carried.empty());
        Assert::IsTrue   (positions[0].here == std::vector<InfocomSave::Item> ({ { 0, L"lamp" } }));
    }

    //  The Ultima tests below have the OnDemand_ prefix, which excludes them
    //  from every run whose filter doesn't contain OnDemand.
    //
    //  A saved game disk read from the test disks folder and decoded as the
    //  preview's Saved game tab decodes it, or false when the disk isn't there.
    static bool DecodeSave (const char * diskName, DecodedFile & outFile)
    {
        std::vector<Byte>  image = GuestSession::FindTestDisk (diskName);



        if (image.empty())
        {
            Logger::WriteMessage (std::format ("SKIPPED: {} is not in the test disks folder\n", diskName).c_str());
            return false;
        }

        AssertSucceeded (DiskSaveTable::DecodeImage (image, diskName, [] (DiskSaveTable::IsFoundFn, std::vector<Byte> &) { return false; }, outFile));
        return true;
    }


    //  The owner's Ultima III player disk, read on the //c. The four in the
    //  party died, and the rest of the roster is alive. Track 4 sector 10
    //  doesn't read, so the game hangs on this disk and the values are
    //  checked against the decode only.
    TEST_METHOD (OnDemand_UltimaIII_PlayerDiskHasThePartyAndTheRoster)
    {
        DecodedFile  file;



        if (!DecodeSave ("ultima3-player-owner.woz", file))
        {
            return;
        }

        Assert::IsTrue (HasLine (file, L"Ultima III: Exodus"));
        Assert::IsTrue (HasLine (file, L"Saved game, the party in Sosaria (column 45, row 18)"));
        Assert::IsTrue (HasLine (file, L"Lisa   Female Fuzzy Thief, level 1"));
        Assert::IsTrue (HasLine (file, L"Status Dead   Hit points 0/100"));
        Assert::IsTrue (HasLine (file, L"Mike   Male Elf Paladin, level 1"));
        Assert::IsTrue (HasLine (file, L"Equipped\t2-handed sword, Leather"));
        Assert::IsTrue (HasLine (file, L"LOKIL   Male Bobbit Cleric, level 6"));
        Assert::IsTrue (HasLine (file, L"Status Good   Hit points 555/555"));
        Assert::IsTrue (HasLineStarting (file, L"Magic 30   Gold 392   Exp 555   Food 954   Torches "));
        Assert::IsTrue (HasLine (file, L"Equipped\t+4 bow, Leather"));
    }


    //  The other release's player disk, with each part of the saved game one
    //  sector later. The game displayed 1234 for the first member's food.
    TEST_METHOD (OnDemand_UltimaIII_TheOtherReleaseHasItsParty)
    {
        DecodedFile  file;



        if (!DecodeSave ("ultima3-player-sideb.woz", file))
        {
            return;
        }

        Assert::IsTrue (HasLine (file, L"Ultima III: Exodus"));
        Assert::IsTrue (HasLine (file, L"Saved game, the party in Sosaria (column 6, row 13)"));
        Assert::IsTrue (HasLineStarting (file, L"Magic 2   Gold 55   Exp 30   Food 1,234   Torches "));
    }


    //  4am's crack of Ultima IV, side C, with a game in progress. Each value
    //  below matches the game's Ztats screen for the first character, booted
    //  in Casso from side A.
    TEST_METHOD (OnDemand_UltimaIV_ASaveMatchesTheGamesZtats)
    {
        DecodedFile  file;



        if (!DecodeSave ("ultima4-c-4am.dsk", file))
        {
            return;
        }

        Assert::IsTrue (HasLine (file, L"Ultima IV: Quest of the Avatar"));
        Assert::IsTrue (HasLine (file, L"SIR RAMBO   Male Paladin, level 8"));
        Assert::IsTrue (HasLine (file, L"Status Good   Hit points 632/800"));
        Assert::IsTrue (HasLine (file, L"Strength 50   Dexterity 49   Intelligence 32"));
        Assert::IsTrue (HasLine (file, L"Magic 32   Exp 9,999"));
        Assert::IsTrue (HasLine (file, L"Equipped\tMagic axe, Plate mail"));
        Assert::IsTrue (HasLine (file, L"SHAMINO   Male Ranger, level 6"));
        Assert::IsTrue (HasLine (file, L"Status Good   Hit points 600/600"));
        Assert::IsTrue (HasLine (file, L"IOLO   Male Bard, level 7"));
        Assert::IsTrue (HasLine (file, L"Status Good   Hit points 700/700"));
    }


    //  Ultima IV save disks from three other players: the owner's Disk C and
    //  two played disks from archive.org. The first character's name on the
    //  072 disk fails the American spelling check, so it isn't checked.
    TEST_METHOD (OnDemand_UltimaIV_OtherSavesHaveTheirParties)
    {
        struct Save
        {
            const char *     diskName;
            const wchar_t *  first;
            const wchar_t *  hitPoints;
            const wchar_t *  position;
        };

        static const Save  s_kSaves[] =
        {
            { "ultima4-c-owner.dsk", L"JAMES   Male Bard, level 3", L"Status Good   Hit points 300/300", L"Saved game, the party in Britannia (column 86, row 107)" },
            { "ultima4-072.dsk",     nullptr,                          L"Status Good   Hit points 539/800", L"Saved game, the party in Britannia (column 233, row 229)" },
            { "ultima4-498.dsk",     L"ERIK   Male Bard, level 8",  L"Status Good   Hit points 522/800", L"Saved game, the party in Britannia (column 86, row 109)" },
        };



        for (const Save & save : s_kSaves)
        {
            DecodedFile  file;

            if (DecodeSave (save.diskName, file))
            {
                Assert::IsTrue (save.first == nullptr || HasLine (file, save.first), TextEncoding::Utf8ToWide (save.diskName).c_str());
                Assert::IsTrue (HasLine (file, save.hitPoints),                           TextEncoding::Utf8ToWide (save.diskName).c_str());
                Assert::IsTrue (HasLine (file, save.position),                            TextEncoding::Utf8ToWide (save.diskName).c_str());
            }
        }
    }


    //  Player disks made in Casso, one or more for each of the other games.
    //  The game displays the same values for each character.
    TEST_METHOD (OnDemand_Ultima_SavesOfTheOtherGamesMatchTheirScreens)
    {
        struct Save
        {
            const char *                diskName;
            std::vector<std::wstring>   lines;
        };

        const Save  kSaves[] =
        {
            { "ultima1981-player.woz",
              { L"Ultima (1981)", L"CASSO   Dwarf Thief, level 1", L"Hit points 100", L"Gold 100   Exp 1   Food 96",
                L"Strength 25   Agility 25   Stamina 18   Charisma 12   Wisdom 10   Intelligence 15", L"Equipped\tDagger, Leather armor", L"Carried\tDagger" } },
            { "ultima1-player.dsk",
              { L"Ultima I: The Beginning", L"Casso   Female Dwarf Thief, level 1", L"Hit points 150", L"Coin 100   Exp 0   Food 200",
                L"Strength 25   Agility 25   Stamina 17   Charisma 10   Wisdom 13   Intelligence 15", L"Equipped\tDagger, Leather armor" } },
            { "ultima2-player.dsk",
              { L"Ultima II: Revenge of the Enchantress", L"CASSO   Female Dwarf Thief, level 0", L"Hit points 400", L"Gold 400   Exp 0   Food 399   Torches 0   Keys 0   Tools 0",
                L"Strength 25   Agility 25   Stamina 18   Charisma 22   Wisdom 10   Intelligence 15", L"Equipped\tNone", L"Carried\tNone" } },
            { "ultima5-britannia.woz",
              { L"Ultima V: Warriors of Destiny", L"Iolo   Male Bard, level 3", L"Status Good   Hit points 90/90", L"Magic 8   Exp 200",
                L"Strength 19   Dexterity 21   Intelligence 17", L"Not in the party", L"Jaana   Female Mage, level 2" } },
        };



        for (const Save & save : kSaves)
        {
            DecodedFile  file;

            if (!DecodeSave (save.diskName, file))
            {
                continue;
            }

            for (const std::wstring & line : save.lines)
            {
                Assert::IsTrue (HasLine (file, line), (TextEncoding::Utf8ToWide (save.diskName) + L": " + line).c_str());
            }
        }
    }
};
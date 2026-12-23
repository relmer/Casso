#include "Pch.h"

#include "../EhmTestHelper.h"
#include "Devices/Disk/FilePath.h"
#include "Machines/Apple2/Common/ProDosVolume.h"
#include "ProDosVolumeFixtures.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  ProDosVolumePlacementTests
//
//  Edits to a ProDOS volume in use, with the kernel, system programs, a
//  directory and a deleted entry between two files: a new file, a deleted
//  one and the startup program.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (ProDosVolumePlacementTests)
{
public:

    static constexpr Byte          kStorageSapling = 0x20;
    static constexpr Word          kLoadAddress    = 0x2000;
    static constexpr const char *  kDeletedName    = "OLD.NOTES";
    static constexpr int           kDeletedSlot    = 3;           // after PRODOS and BASIC.SYSTEM; slot 0 is the header



    static FilePayload MakeSystemPayload (size_t length)
    {
        FilePayload  payload = ProDosVolumeFixtures::MakeBinaryPayload (length, kLoadAddress);



        payload.type = ProDosVolume::kTypeSystem;

        return payload;
    }



    static void Write (vector<Byte> & ioVolume, const char * path, const FilePayload & payload)
    {
        vector<Byte>  next;



        AssertSucceeded (ProDosVolume (ioVolume).Write (FilePath::Parse (path), payload, next));

        ioVolume = std::move (next);
    }



    //  A volume with a deleted entry between two others.
    static vector<Byte> MakeUsedVolume()
    {
        vector<Byte>   volume  = ProDosVolumeFixtures::MakeVolume();
        vector<Byte>   next;
        DeleteOutcome  outcome;



        Write (volume, "PRODOS",       MakeSystemPayload (15'000));
        Write (volume, "BASIC.SYSTEM", MakeSystemPayload (10'000));
        Write (volume, kDeletedName,   ProDosVolumeFixtures::MakeBinaryPayload (700, kLoadAddress));
        Write (volume, "PARMS",        ProDosVolumeFixtures::MakeBinaryPayload (44, kLoadAddress));

        AssertSucceeded (ProDosVolume (volume).CreateDirectory (FilePath::Parse ("SOURCE"), next));
        volume = std::move (next);

        AssertSucceeded (ProDosVolume (volume).Delete (FilePath::Parse (kDeletedName), next, outcome));

        return next;
    }



    static VolumeListing List (const vector<Byte> & volume)
    {
        VolumeListing  listing;



        AssertSucceeded (ProDosVolume (volume).Enumerate (listing));

        return listing;
    }



    static size_t FindEntry (const VolumeListing & listing, const std::string & name)
    {
        auto  found = std::ranges::find (listing.entries, name, &FileEntry::name);



        Assert::IsTrue (found != listing.entries.end(), L"the listing has the entry");

        return (size_t) (found - listing.entries.begin());
    }



    //  ProDOS starts the first system program in the directory. The kernel is
    //  found by name, so it stays in its slot.
    TEST_METHOD (Volume_SetStartupProgram_PutsTheProgramAheadOfTheOneThatStarted)
    {
        vector<Byte>   volume = MakeUsedVolume();
        vector<Byte>   after;
        VolumeListing  before = List (volume);
        VolumeListing  listed;



        Write (volume, "CASSO.SYSTEM", MakeSystemPayload (60));

        //  In the deleted entry's slot, the program is after BASIC.SYSTEM.
        listed = List (volume);
        Assert::IsTrue (FindEntry (listed, "BASIC.SYSTEM") < FindEntry (listed, "CASSO.SYSTEM"));

        AssertSucceeded (ProDosVolume (volume).SetStartupProgram (FilePath::Parse ("CASSO.SYSTEM"), after));

        listed = List (after);

        Assert::IsTrue   (FindEntry (listed, "CASSO.SYSTEM") < FindEntry (listed, "BASIC.SYSTEM"));
        Assert::AreEqual (FindEntry (before, "PRODOS"), FindEntry (listed, "PRODOS"));
        Assert::AreEqual (before.entries.size() + 1, listed.entries.size());
    }



    TEST_METHOD (Volume_Delete_FreesTheBlocksItReports)
    {
        vector<Byte>   volume  = MakeUsedVolume();
        vector<Byte>   result;
        DeleteOutcome  outcome;
        VolumeListing  before  = List (volume);
        VolumeListing  after;
        size_t         chosen  = FindEntry (before, "BASIC.SYSTEM");



        AssertSucceeded (ProDosVolume (volume).Delete (FilePath::Parse ("BASIC.SYSTEM"), result, outcome));

        after = List (result);

        Assert::AreEqual (before.entries.size() - 1, after.entries.size());
        Assert::AreEqual (before.freeUnits + (uint32_t) outcome.freedUnits.size(), after.freeUnits);
        Assert::AreEqual ((size_t) before.entries[chosen].sizeUnits, outcome.freedUnits.size(), L"every block the entry counts, the index block too");
        Assert::AreEqual ((size_t) 0, outcome.leakedUnits.size());
        Assert::IsTrue   (outcome.catalogFullyParsed);
    }



    //  ProDOS wrote a file of this length in 60 blocks, WHATSIT.A.Q on
    //  Merlin Pro's /APPLESOFT disk of 1985.
    TEST_METHOD (Volume_Write_ASapling_TakesTheBlocksProDosDid)
    {
        constexpr size_t    kProDosBytes  = 29'798;
        constexpr uint32_t  kProDosBlocks = 60;

        vector<Byte>  volume = ProDosVolumeFixtures::MakeVolume();



        Write (volume, "SAME.SIZE", ProDosVolumeFixtures::MakeBinaryPayload (kProDosBytes, kLoadAddress));

        Assert::AreEqual (kProDosBlocks, List (volume).entries[0].sizeUnits);
        Assert::AreEqual (kStorageSapling, (Byte) (ProDosVolumeFixtures::At (volume, ProDosVolumeFixtures::kDirKeyBlock, ProDosVolumeFixtures::EntryOffset (1)) & 0xF0));
    }



    //  The new file goes in the deleted entry's slot, and the other entries
    //  stay in theirs.
    TEST_METHOD (Volume_Write_GoesInTheDeletedSlotAndMovesNoOtherEntry)
    {
        constexpr uint32_t  kFileBlocks = 3;                      // two of data and an index block

        vector<Byte>   volume  = MakeUsedVolume();
        FilePayload    payload = ProDosVolumeFixtures::MakeBinaryPayload (600, 0x0300);
        FilePayload    back;
        VolumeListing  before  = List (volume);
        VolumeListing  after;
        size_t         at      = 0;



        Write (volume, "CASSOTEST", payload);

        after = List (volume);

        Assert::AreEqual (before.entries.size() + 1, after.entries.size());
        Assert::AreEqual (before.freeUnits - kFileBlocks, after.freeUnits);
        Assert::AreEqual ((size_t) kDeletedSlot - 1, FindEntry (after, "CASSOTEST"));
        Assert::AreEqual ((Byte) 'C', ProDosVolumeFixtures::At (volume, ProDosVolumeFixtures::kDirKeyBlock, ProDosVolumeFixtures::EntryOffset (kDeletedSlot) + ProDosVolumeFixtures::kEntOffName));

        after.entries.erase (after.entries.begin() + kDeletedSlot - 1);

        for (at = 0; at < before.entries.size(); at++)
        {
            Assert::AreEqual (before.entries[at].name,      after.entries[at].name);
            Assert::AreEqual (before.entries[at].sizeUnits, after.entries[at].sizeUnits);
        }

        AssertSucceeded (ProDosVolume (volume).Read (FilePath::Parse ("CASSOTEST"), back));
        Assert::IsTrue  (payload.bytes == back.bytes);
    }
};

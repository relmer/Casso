#include "Pch.h"
#include "../EhmTestHelper.h"
#include "Devices/Disk/Archives/AppleLinkArchive.h"
#include "Devices/Disk/Archives/ArchiveVolume.h"
#include "Devices/Disk/Archives/NuLzw.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  AppleLinkArchiveTests
//
//  ACU archives built in memory: a file header, then each record's header,
//  name, resource fork and data fork, with CRC-16/XMODEM checksums.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (AppleLinkArchiveTests)
{
public:

    struct Record
    {
        std::string        name;
        std::vector<Byte>  data;
        std::vector<Byte>  stored;
        Byte               method      = 0;
        std::vector<Byte>  resourceFork;
        Word               fileType    = 0x04;
        Word               storageType = 1;
        bool               badHeader   = false;
        bool               badDataCrc  = false;
        bool               zeroDataCrc = false;
    };

    static void PutWord (std::vector<Byte> & bytes, size_t at, uint32_t value)
    {
        bytes[at]     = (Byte) (value & 0xFF);
        bytes[at + 1] = (Byte) ((value >> 8) & 0xFF);
    }

    static void PutLong (std::vector<Byte> & bytes, size_t at, uint32_t value)
    {
        PutWord (bytes, at,     value & 0xFFFF);
        PutWord (bytes, at + 2, value >> 16);
    }

    static std::vector<Byte> Build (const std::vector<Record> & records)
    {
        std::vector<Byte>  out (AppleLinkArchive::kFileHeaderSize, 0);



        PutWord (out, 0, (uint32_t) records.size());
        PutWord (out, 2, 1);
        std::copy_n ("fZink", 5, out.begin() + AppleLinkArchive::kOffSignature);
        out[9] = 1;
        PutWord (out, 10, AppleLinkArchive::kRecordHeaderSize);

        for (const Record & record : records)
        {
            std::vector<Byte>  header (AppleLinkArchive::kRecordHeaderSize, 0);
            std::vector<Byte>  stored  = record.method == 0 ? record.data : record.stored;
            Word               dataCrc = NuLzw::ComputeCrc (record.data, 0);
            Word               crc     = 0;

            if (record.badDataCrc)
            {
                dataCrc ^= 0x5555;
            }

            if (record.zeroDataCrc)
            {
                dataCrc = 0;
            }

            header[1] = record.method;
            PutWord (header, 0x02, NuLzw::ComputeCrc (record.resourceFork, 0));
            PutWord (header, 0x04, dataCrc);
            PutLong (header, 0x0E, (uint32_t) record.resourceFork.size());
            PutLong (header, 0x12, (uint32_t) stored.size());
            PutWord (header, 0x16, 0xE3);
            PutWord (header, 0x18, record.fileType);
            PutLong (header, 0x1A, 0x2000);
            PutWord (header, 0x20, record.storageType);
            PutLong (header, 0x22, (uint32_t) record.resourceFork.size());
            PutLong (header, 0x26, (uint32_t) record.data.size());
            PutWord (header, 0x2E, 0x5A21);
            PutWord (header, 0x32, (uint32_t) record.name.size());

            crc = NuLzw::ComputeCrc (std::span<const Byte> (header).first (0x34), 0);
            crc = NuLzw::ComputeCrc (std::span<const Byte> ((const Byte *) record.name.data(), record.name.size()), crc);
            PutWord (header, 0x34, record.badHeader ? (Word) ~crc : crc);

            out.insert (out.end(), header.begin(), header.end());
            out.insert (out.end(), record.name.begin(), record.name.end());
            out.insert (out.end(), record.resourceFork.begin(), record.resourceFork.end());
            out.insert (out.end(), stored.begin(), stored.end());
        }

        return out;
    }

    //  "HI" squeezed headerless: H is code 0, I is 10 and the end code 11.
    static std::vector<Byte> SqueezedHi()
    {
        return { 0x02, 0x00, 0xB7, 0xFF, 0x01, 0x00, 0xB6, 0xFF, 0xFF, 0xFE, 0x1A };
    }

    static Record MakeRecord (const std::string & name, const std::vector<Byte> & data)
    {
        Record  record;



        record.name = name;
        record.data = data;

        return record;
    }

    static void Parse (const std::vector<Byte> & bytes, std::vector<AppleLinkEntry> & outEntries, std::vector<std::string> & outDamage)
    {
        std::string  error;



        AssertSucceeded (AppleLinkArchive::Parse (bytes, outEntries, outDamage, error));
    }


    TEST_METHOD (IsAppleLink_DetectsTheSignature)
    {
        std::vector<Byte>  bytes = Build ({ MakeRecord ("A", { 1 }) });



        Assert::IsTrue (AppleLinkArchive::IsAppleLink (bytes));
        Assert::IsTrue (ArchiveVolume::IsArchive (bytes));

        bytes[AppleLinkArchive::kOffSignature] = 'g';
        Assert::IsFalse (AppleLinkArchive::IsAppleLink (bytes));
    }


    TEST_METHOD (Parse_ReadsAStoredDataFork)
    {
        std::vector<AppleLinkEntry>  entries;
        std::vector<std::string>     damage;



        Parse (Build ({ MakeRecord ("HELLO", { 'A', 'B', 'C' }) }), entries, damage);

        Assert::AreEqual ((size_t) 1, entries.size());
        Assert::AreEqual ((size_t) 0, damage.size());
        Assert::AreEqual (std::string ("HELLO"), entries[0].name);
        Assert::IsTrue (entries[0].data == std::vector<Byte> { 'A', 'B', 'C' });
        Assert::AreEqual ((Word) 0x04, entries[0].fileType);
        Assert::AreEqual ((uint32_t) 0x2000, entries[0].auxType);
        Assert::AreEqual ((Word) 0x5A21, entries[0].modDate);
        Assert::IsFalse (entries[0].hasResourceFork);
    }


    TEST_METHOD (Parse_ExpandsASqueezedDataFork)
    {
        Record                       record = MakeRecord ("HI", { 'H', 'I' });
        std::vector<AppleLinkEntry>  entries;
        std::vector<std::string>     damage;



        record.method = AppleLinkArchive::kMethodSqueeze;
        record.stored = SqueezedHi();

        Parse (Build ({ record }), entries, damage);

        Assert::AreEqual ((size_t) 0, damage.size());
        Assert::IsTrue (entries[0].data == std::vector<Byte> { 'H', 'I' });
    }


    TEST_METHOD (Parse_ReportsASqueezeErrorByName)
    {
        Record                       record = MakeRecord ("HI", { 'H', 'I' });
        std::vector<AppleLinkEntry>  entries;
        std::vector<std::string>     damage;



        record.method = AppleLinkArchive::kMethodSqueeze;
        record.stored = SqueezedHi();
        record.stored.pop_back();

        Parse (Build ({ record }), entries, damage);

        Assert::AreEqual ((size_t) 1, damage.size());
        Assert::AreEqual ((size_t) 0, damage[0].find ("HI: "));
    }


    TEST_METHOD (Parse_ReadsAResourceFork)
    {
        Record                       record = MakeRecord ("TOOL", { 1, 2 });
        std::vector<AppleLinkEntry>  entries;
        std::vector<std::string>     damage;



        record.resourceFork = { 9, 8, 7 };

        Parse (Build ({ record }), entries, damage);

        Assert::AreEqual ((size_t) 0, damage.size());
        Assert::IsTrue (entries[0].hasResourceFork);
        Assert::IsTrue (entries[0].resourceFork == std::vector<Byte> { 9, 8, 7 });
        Assert::IsTrue (entries[0].data == std::vector<Byte> { 1, 2 });
    }


    TEST_METHOD (Volume_ListsAFolderRecordAndAPathInIt)
    {
        Record              folder = MakeRecord ("DOCS", {});
        std::vector<Byte>   bytes;
        VolumeListing       listing;
        VolumeListing       inner;
        FilePayload         payload;
        std::string         error;



        folder.storageType = AppleLinkEntry::kStorageDirectory;
        folder.fileType    = 0x0F;
        bytes              = Build ({ folder, MakeRecord ("DOCS/READ.ME", { 'X' }) });

        ArchiveVolume  volume (bytes);

        AssertSucceeded (volume.GetParseResult (error));
        AssertSucceeded (volume.Enumerate (listing));
        Assert::AreEqual ((size_t) 1, listing.entries.size());
        Assert::AreEqual (std::string ("DOCS"), listing.entries[0].name);
        Assert::IsTrue (listing.entries[0].isDirectory);

        AssertSucceeded (volume.EnumerateDirectory (FilePath::Parse ("DOCS"), inner));
        Assert::AreEqual ((size_t) 1, inner.entries.size());
        Assert::AreEqual (std::string ("READ.ME"), inner.entries[0].name);

        AssertSucceeded (volume.Read (FilePath::Parse ("DOCS/READ.ME"), payload));
        Assert::IsTrue (payload.bytes == std::vector<Byte> { 'X' });
    }


    TEST_METHOD (Volume_ReadsAResourceFork)
    {
        Record              record = MakeRecord ("TOOL", { 1 });
        std::vector<Byte>   bytes;
        VolumeListing       listing;
        FilePayload         payload;



        record.resourceFork = { 5, 6 };
        bytes               = Build ({ record });

        ArchiveVolume  volume (bytes);

        AssertSucceeded (volume.Enumerate (listing));
        Assert::IsTrue (listing.entries[0].hasResourceFork);
        Assert::AreEqual ((uint32_t) 2, listing.entries[0].resourceForkBytes);
        AssertSucceeded (volume.Read (FilePath::Parse ("TOOL"), payload));
        Assert::IsTrue (payload.hasResourceFork);
        Assert::IsTrue (payload.resourceFork == std::vector<Byte> { 5, 6 });
    }


    TEST_METHOD (Volume_IsReadOnly)
    {
        std::vector<Byte>  bytes = Build ({ MakeRecord ("A", { 1 }) });
        ArchiveVolume      volume (bytes);
        FilePayload        payload;
        std::vector<Byte>  rebuilt;



        payload.bytes = { 2 };

        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_WRITE_PROTECT), volume.Write  (FilePath::Parse ("B"), payload, rebuilt));
        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_WRITE_PROTECT), volume.Rename (FilePath::Parse ("A"), "C", rebuilt));
        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_WRITE_PROTECT), volume.Delete (FilePath::Parse ("A"), rebuilt));
    }


    TEST_METHOD (Parse_ReportsABadHeaderCrcByName)
    {
        Record                       record = MakeRecord ("BROKEN", { 1 });
        std::vector<AppleLinkEntry>  entries;
        std::vector<std::string>     damage;



        record.badHeader = true;

        Parse (Build ({ record }), entries, damage);

        Assert::AreEqual ((size_t) 1, entries.size());
        Assert::AreEqual ((size_t) 1, damage.size());
        Assert::AreEqual (std::string ("BROKEN: the record header doesn't match its CRC."), damage[0]);
    }


    TEST_METHOD (Parse_ReportsABadCrcOnAShortFork)
    {
        Record                       record = MakeRecord ("SHORT", std::vector<Byte> (256, 0x41));
        std::vector<AppleLinkEntry>  entries;
        std::vector<std::string>     damage;



        record.badDataCrc = true;

        Parse (Build ({ record }), entries, damage);

        Assert::AreEqual ((size_t) 1, damage.size());
        Assert::AreEqual (std::string ("SHORT: The data doesn't match its CRC."), damage[0]);
    }


    TEST_METHOD (Parse_SkipsTheCrcOfALongFork)
    {
        Record                       record = MakeRecord ("LONG", std::vector<Byte> (257, 0x41));
        std::vector<AppleLinkEntry>  entries;
        std::vector<std::string>     damage;



        record.zeroDataCrc = true;

        Parse (Build ({ record }), entries, damage);

        Assert::AreEqual ((size_t) 0, damage.size());
        Assert::AreEqual ((size_t) 257, entries[0].data.size());
    }


    //  ACU computes a data CRC correctly only for forks of up to 256 bytes, so
    //  a longer fork with the wrong CRC isn't damage.
    TEST_METHOD (Volume_CollectsTheShortForksThatFailTheirCrc)
    {
        std::vector<Record>       records;
        std::vector<Byte>         bytes;
        std::vector<std::string>  damage;
        VolumeListing             listing;
        std::string               error;



        for (size_t length : { 255, 256, 257 })
        {
            records.push_back (MakeRecord (std::format ("PAT{}.OK", length),  std::vector<Byte> (length, 0x41)));
            records.push_back (MakeRecord (std::format ("PAT{}.BAD", length), std::vector<Byte> (length, 0x41)));
            records.back().badDataCrc = true;
        }

        bytes = Build (records);

        ArchiveVolume  volume (bytes);

        AssertSucceeded (volume.GetParseResult (error));
        AssertSucceeded (volume.Enumerate (listing));
        Assert::AreEqual (records.size(), listing.entries.size());

        volume.CollectDamage (damage);

        Assert::AreEqual ((size_t) 2, damage.size());
        Assert::AreEqual ((size_t) 0, damage[0].find ("PAT255.BAD: "));
        Assert::AreEqual ((size_t) 0, damage[1].find ("PAT256.BAD: "));
    }


    TEST_METHOD (Parse_IgnoresBytesAfterTheLastRecord)
    {
        std::vector<Byte>            bytes = Build ({ MakeRecord ("A", { 1 }), MakeRecord ("B", { 2 }) });
        std::vector<AppleLinkEntry>  entries;
        std::vector<std::string>     damage;



        bytes.insert (bytes.end(), 1030, 0xEE);

        Parse (bytes, entries, damage);

        Assert::AreEqual ((size_t) 2, entries.size());
        Assert::AreEqual ((size_t) 0, damage.size());
    }


    TEST_METHOD (Parse_ReportsATruncatedRecordByName)
    {
        std::vector<Byte>            bytes = Build ({ MakeRecord ("A", { 1 }), MakeRecord ("CUT", { 1, 2, 3, 4 }) });
        std::vector<AppleLinkEntry>  entries;
        std::vector<std::string>     damage;



        bytes.resize (bytes.size() - 2);

        Parse (bytes, entries, damage);

        Assert::AreEqual ((size_t) 1, entries.size());
        Assert::AreEqual ((size_t) 1, damage.size());
        Assert::AreEqual (std::string ("CUT: the record runs past the end of the archive."), damage[0]);

        ArchiveVolume  volume (bytes);

        volume.CollectDamage (damage);
        Assert::AreEqual ((size_t) 1, damage.size());
    }
};

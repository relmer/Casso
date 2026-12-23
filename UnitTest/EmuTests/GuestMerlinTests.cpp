#include "Pch.h"

#include "GuestProgramRig.h"
#include "FileTypes/FileFormatTable.h"
#include "Machines/Apple2/Common/IVolume.h"
#include "Machines/Apple2/Common/SectorDecodeReport.h"
#include "Machines/Apple2/Common/VolumeImage.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  GuestMerlinTests
//
//  A Merlin source copied out of Merlin Pro's disk as text and put back under
//  another name, loaded by Merlin itself on an enhanced //e. Merlin's Load
//  source takes the file and opens its editor, and the editor lists the file
//  from its first line to its last.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (GuestMerlinTests)
{
public:

    TEST_METHOD (MerlinLoadsASourcePutBackOntoItsProDosDisk)
    {
        PutBack        putBack = MakeDiskWithPutBackSource();
        GuestHardDisk  disk (putBack.disk);



        LoadAndList (disk.GetMachine(), "SOURCE/CASSO\r", putBack);
    }


private:

    //  The disk, the first word of the source's first line, the last word of
    //  its last line, and that line's number.
    struct PutBack
    {
        std::vector<Byte>  disk;
        std::string        firstWord;
        std::string        lastWord;
        size_t             lineCount = 0;
    };


    static void  LoadAndList (TestMachine & machine, const char * name, const PutBack & putBack)
    {
        const std::string  number       = std::format (" {} ", putBack.lineCount);
        const auto         isLastListed = [&machine, &putBack, &number] ()
        {
            return std::ranges::any_of (GuestProgramRig::GetRows (machine), [&putBack, &number] (const std::string & row)
            {
                return (" " + row).contains (number) && row.ends_with (putBack.lastWord);
            });
        };



        GuestRun::RunUntilText (machine, "Load source",     GuestProgramRig::kBootCap, L"Merlin's menu");
        GuestProgramRig::Type  (machine, "L");
        GuestRun::RunUntilText (machine, "Load:",           GuestProgramRig::kBootCap, L"Merlin's prompt for the source's name");
        GuestProgramRig::Type  (machine, name);
        GuestRun::RunUntilText (machine, "Editor",          GuestProgramRig::kBootCap, L"Merlin loads the source and opens its editor");
        GuestProgramRig::Type  (machine, "L\r");
        GuestRun::RunUntilText (machine, putBack.firstWord, GuestProgramRig::kBootCap, L"the editor lists the first line");
        GuestRun::RunUntil     (machine, isLastListed,      GuestProgramRig::kBootCap, L"and the last, with its line number");
    }


    //  Merlin's disk with a source from its SOURCE folder copied out as text
    //  and put back in the folder as CASSO.S, as the bytes of a .dsk.
    static PutBack  MakeDiskWithPutBackSource()
    {
        constexpr const char *  kFileName      = "merlin.dsk";
        constexpr const char *  kFolder        = "SOURCE";
        constexpr const char *  kSource        = "PI.NAMES.S";
        constexpr const char *  kByteOrderMark = "\xEF\xBB\xBF";
        constexpr const char *  kBlanks        = " \r\n";

        std::vector<Byte>         bytes   = GuestProgramRig::OpenFixture ("Disks/Merlin-proProdos2.33-a.dsk");
        std::vector<Byte>         sectors;
        std::vector<Byte>         written;
        std::vector<Byte>         text;
        SectorDecodeReport        report;
        VolumeListing             listing;
        FilePayload               payload;
        FilePayload               imported;
        DecodedFile               decoded;
        FileFormat                format  = FileFormat::None;
        std::wstring              error;
        std::string               reason;
        std::string               exported;
        std::unique_ptr<IVolume>  volume;
        PutBack                   putBack;



        AssertSucceeded (VolumeImage::Load (bytes, kFileName, sectors, report));

        volume = VolumeImage::CreateVolume (VolumeKind::ProDos, sectors);
        Assert::IsNotNull (volume.get());
        AssertSucceeded   (volume->EnumerateDirectory (FilePath::Parse (kFolder), listing));

        auto  entry = std::ranges::find (listing.entries, kSource, &FileEntry::name);

        Assert::IsTrue  (entry != listing.entries.end(), L"the disk has the source");
        AssertSucceeded (volume->Read (FilePath::Parse ("SOURCE/PI.NAMES.S"), payload));

        format = FileFormatTable::Identify (*entry, VolumeKind::ProDos, payload.bytes);
        Assert::IsTrue (format == FileFormat::Merlin, L"the file is a Merlin source");

        AssertSucceeded (FileFormatTable::Decode (format, payload.bytes, FileFacts::From (*entry, VolumeKind::ProDos), DecodeOptions(), decoded, error));
        AssertSucceeded (FileFormatTable::Export (decoded, text));
        AssertSucceeded (FileFormatTable::Import (format, VolumeKind::ProDos, text, imported, error));
        AssertSucceeded (volume->Write (FilePath::Parse ("SOURCE/CASSO.S"), imported, written));
        AssertSucceeded (VolumeImage::Save (bytes, kFileName, written, putBack.disk, reason));

        exported.assign (text.begin(), text.end());

        if (exported.starts_with (kByteOrderMark))
        {
            exported.erase (0, std::strlen (kByteOrderMark));
        }

        exported.erase (exported.find_last_not_of (kBlanks) + 1);

        putBack.firstWord = exported.substr (0, exported.find_first_of (kBlanks));
        putBack.lastWord  = exported.substr (exported.find_last_of (kBlanks) + 1);
        putBack.lineCount = std::ranges::count (exported, '\n') + 1;

        return putBack;
    }
};

#include "Pch.h"

#include "../EhmTestHelper.h"
#include "CassoLink/CassoLinkCodec.h"
#include "CassoLink/FullSend/FullSendDisk.h"
#include "CassoLink/FullSend/FullSendManifest.h"
#include "CassoLink/FullSend/FullSendStatus.h"
#include "VirtualTimeRig.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkSessionFullSendTests
//
//  A Full Send of the disk in each drive of an emulated Apple II, on one
//  virtual clock (VirtualTimeRig), with the keys pressed on the PC. Each
//  5.25-inch disk with files is sent whole. A 3.5-inch disk with files has only
//  its blocks in use sent. The disks in each arrangement of 3.5-inch drives are
//  blank, which a Full Send finds from a few blocks and ejects. A disk put in
//  an empty drive is read with no key. A Full Send checks the 5.25-inch drives
//  each time too. That is quickest with a disk whose image is in the folder,
//  which is found from one track, so each one has that disk.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (CassoLinkSessionFullSendTests)
{
public:

    static constexpr size_t    k800KBlocks   = 1600;
    static constexpr size_t    k400KBlocks   = 800;
    static constexpr size_t    kFloppyBlocks = 280;
    static constexpr uint64_t  kSendMs       = 10 * 60 * 1000;
    static constexpr uint64_t  kSwapMs       = 1000;                // from a disk's eject to the next disk put in
    static constexpr uint64_t  kPromptMs     = 60 * 1000;

    static constexpr const char *  kSavedFloppy = "0001.dsk";

    using Options = VirtualTimeRig::Options;

    //  Drive 1's disk: the fixture with another file, so its catalog differs
    //  from drive 2's. A disk with no DOS loader is captured raw.
    static std::vector<Byte>  MakeFirstDisk()
    {
        std::vector<Byte>  written;
        FilePayload        payload;



        payload.bytes.assign (300, 0x5A);
        payload.type           = Dos33Volume::kTypeBinary;
        payload.loadAddress    = 0x2000;
        payload.hasLoadAddress = true;

        AssertSucceeded (Dos33Volume (VirtualTimeRig::ReadDos33Fixture()).Write (FilePath::Parse ("FIRST"), payload, written));

        return written;
    }

    //  A disk with one short file. Most of its tracks are zeros, which are sent
    //  faster than data.
    static std::vector<Byte>  MakeSmallDisk (const char * name, int seed)
    {
        static constexpr size_t  kFileBytes = 6000;
        static constexpr size_t  kPageBytes = 256;

        std::vector<Byte>  written;
        FilePayload        payload;



        payload.type           = Dos33Volume::kTypeBinary;
        payload.loadAddress    = 0x2000;
        payload.hasLoadAddress = true;

        for (size_t i = 0; i < kFileBytes; i++)
        {
            payload.bytes.push_back ((Byte) (seed + i * 13 + i / kPageBytes));
        }

        AssertSucceeded (Dos33Volume (VirtualTimeRig::MakeBlankDos33()).Write (FilePath::Parse (name), payload, written));

        return written;
    }

    static Options  MakeOptions (const char * machineId, const std::vector<Byte> & disk, const std::vector<Byte> & disk2, const std::vector<std::vector<Byte>> & volumes = {}, const char * device35 = kpszUniDisk35Device)
    {
        Options  options;



        options.machineId = machineId;
        options.disk      = disk;
        options.disk2     = disk2;
        options.volumes   = volumes;
        options.device35  = device35;

        return options;
    }

    static void  AssertThat (VirtualTimeRig & rig, bool condition, const std::string & what)
    {
        Assert::IsTrue (condition, TextEncoding::NarrowToWide (condition ? what : rig.options.machineId + ": " + what + rig.GetScreen() + rig.Describe (rig.sink.lines.size())).c_str());
    }

    static size_t  CountSent (VirtualTimeRig & rig) { return rig.session->GetFullSendStatus().GetSnapshot().disks.size(); }

    //  Runs until `count` disks are sent, or the Full Send ends.
    static void  AwaitSent (VirtualTimeRig & rig, const std::shared_ptr<LinkOperation> & send, size_t count)
    {
        rig.WaitFor ([&rig, &send, count] () { return CountSent (rig) >= count || rig.IsDone (send); }, kSendMs);
        AssertThat (rig, CountSent (rig) == count && !rig.IsDone (send), std::format ("{} disks are sent, not {}: {:08X} {}", count, CountSent (rig), (uint32_t) send->result, send->message));
    }

    //  A Full Send started, with the overlay area filled, and Space pressed at
    //  its first screen.
    static std::shared_ptr<LinkOperation>  Begin (VirtualTimeRig & rig)
    {
        std::shared_ptr<LinkOperation>  send;



        AssertThat (rig, rig.isReady, "the link is ready");
        rig.FillOverlay();

        send = rig.session->FullSend (VirtualTimeRig::kFolder, "", "");
        AssertThat (rig, rig.WaitForLine (0, "> Wait for", kPromptMs), "the first screen");
        rig.session->PressFullSendKey (CassoLinkCodec::kKeySpace);

        return send;
    }

    //  Q at the pause ends the Full Send, which has sent each of `disks`.
    static void  End (VirtualTimeRig & rig, const std::shared_ptr<LinkOperation> & send, const std::vector<std::vector<Byte>> & disks)
    {
        rig.session->PressFullSendKey (CassoLinkCodec::kKeyQuit);
        rig.Await (send);

        AssertThat (rig, send->state == LinkOperationState::Canceled, "Q ends the Full Send: " + send->message);
        AssertThat (rig, send->message.find (std::format ("{} sent", disks.size())) != std::string::npos, send->message);

        for (size_t i = 0; i < disks.size(); i++)
        {
            bool  isSaved = std::ranges::any_of (rig.fileIo.files, [&disks, i] (const auto & entry) { return IsImageOf (entry.second, disks[i]); });

            AssertThat (rig, isSaved, std::format ("an image of disk {} is in:{}", i + 1, GetFiles (rig)));
        }

        AssertThat (rig, rig.fileIo.files.contains (GetPath (FullSendManifest::kFileName)) == (!disks.empty() || rig.fileIo.files.contains (GetPath (kSavedFloppy))), "a manifest once a disk is sent");
        AssertThat (rig, rig.IsOverlayFilled(), "nothing is written to the overlay area");
    }

    static std::string  GetPath (const char * file) { return std::string (VirtualTimeRig::kFolder) + "\\" + file; }

    static std::string  GetFiles (const VirtualTimeRig & rig)
    {
        std::string  text;



        for (const auto & [path, bytes] : rig.fileIo.files)
        {
            text += std::format (" {} ({} bytes)", path, bytes.size());
        }

        return text;
    }

    //  The Full Send's log, for a failed wait's message.
    static std::string  GetActivity (VirtualTimeRig & rig)
    {
        std::string  text;



        for (const FullSendLine & line : rig.session->GetFullSendStatus().GetSnapshot().lines)
        {
            text += std::format (" [{}] {}", line.drive, line.text);
        }

        return text;
    }

    //  An image's bytes are `disk`'s, or `disk`'s after a 2MG header.
    static bool  IsImageOf (const std::vector<Byte> & image, const std::vector<Byte> & disk)
    {
        static constexpr size_t  kHeaderBytes = 64;



        return image == disk || (image.size() == disk.size() + kHeaderBytes && std::equal (disk.begin(), disk.end(), image.begin() + kHeaderBytes));
    }

    //  Whether the screen of a drive's read is drawn: a row for each drive
    //  from row 7, and rows 15 to 22, which have the first screen's text,
    //  cleared.
    static bool  IsSendDrawn (VirtualTimeRig & rig)
    {
        static constexpr size_t  kFirstDriveRow = 7;
        static constexpr size_t  kFirstTextRow  = 15;
        static constexpr size_t  kLastTextRow   = 22;

        std::vector<std::string>  rows    = rig.GetRows();
        bool                      isDrawn = true;



        for (size_t i = 0; i < 2; i++)
        {
            std::string  start = rows[kFirstDriveRow + i].substr (0, 4);

            std::ranges::transform (start, start.begin(), [] (char c) { return (char) toupper ((unsigned char) c); });
            isDrawn = isDrawn && start == std::format ("D{}: ", i + 1);
        }

        for (size_t row = kFirstTextRow; row <= kLastTextRow; row++)
        {
            isDrawn = isDrawn && rows[row].find_first_not_of (' ') == std::string::npos;
        }

        return isDrawn;
    }

    //  Drive 1's disk is sent, and `disk2` is too unless it is blank. The volume
    //  in a disk's address fields is measured only with a blank one, as two
    //  disks take twice as long to send.
    static void  RunFloppies (const char * machineId, const std::vector<Byte> & disk, const std::vector<Byte> & disk2, bool isBlank)
    {
        VirtualTimeRig                  rig     (MakeOptions (machineId, disk, disk2));
        std::vector<std::vector<Byte>>  sent    = { disk };
        bool                            isDrawn = false;
        std::shared_ptr<LinkOperation>  send;



        rig.sink.protection.volumeWoz = isBlank;

        send = Begin (rig);
        rig.WaitFor ([&] () { isDrawn = IsSendDrawn (rig); return isDrawn || CountSent (rig) != 0 || rig.IsDone (send); }, kSendMs);
        AssertThat (rig, isDrawn, "the send's screen has a row for each drive, and none of the first screen's text");

        if (!isBlank)
        {
            sent.push_back (disk2);
        }

        AwaitSent (rig, send, sent.size());
        rig.WaitFor ([&] () { return CountBlanks (rig) == (isBlank ? 1 : 0) || rig.IsDone (send); }, kSendMs);
        AssertThat (rig, CountBlanks (rig) == (isBlank ? 1 : 0), "a blank disk is found");

        End (rig, send, sent);
    }

    static void  RunFloppiesWithABlank (const char * machineId) { RunFloppies (machineId, MakeFirstDisk(), VirtualTimeRig::MakeBlankDos33(), true); }

    //  A ProDOS disk that is only formatted. A 5.25-inch one has its directory
    //  on track 0, so a Full Send reads one track fewer than on a blank DOS 3.3
    //  disk.
    static std::vector<Byte>  MakeBlank (const char * name, size_t blocks = k800KBlocks) { return VirtualTimeRig::MakeVolume (name, blocks, true); }

    static std::vector<Byte>  MakeFloppy() { return MakeBlank ("FLOPPY", kFloppyBlocks); }

    //  The folder with MakeFloppy's image and its manifest row, as from an
    //  earlier Full Send.
    static void  SaveFloppy (VirtualTimeRig & rig)
    {
        std::vector<Byte>  floppy = MakeFloppy();
        FullSendManifest   manifest;
        FullSendRow        row;



        row.sequence = manifest.GetNextSequence();
        row.file     = kSavedFloppy;
        row.status   = FullSendManifest::kStatusSent;

        AssertSucceeded (FullSendDisk::ComputeFingerprint (floppy, row.fingerprint));
        AssertSucceeded (FullSendDisk::ComputeHash (floppy, row.hash));
        manifest.Add (row);

        AddFile (rig, kSavedFloppy, floppy);
        AddFile (rig, FullSendManifest::kFileName, manifest.Format());
    }

    static void  AddFile (VirtualTimeRig & rig, const char * file, const std::vector<Byte> & bytes)
    {
        rig.fileIo.files[GetPath (file)]  = bytes;
        rig.fileIo.stamps[GetPath (file)] = FileStamp { bytes.size(), 1 };
    }

    //  The checks that found kSavedFloppy's disk in a drive.
    static int  CountDuplicates (VirtualTimeRig & rig)
    {
        std::vector<FullSendLine>  lines = rig.session->GetFullSendStatus().GetSnapshot().lines;



        return (int) std::ranges::count_if (lines, [] (const FullSendLine & line) { return line.text.find (std::string ("matches ") + kSavedFloppy) != std::string::npos; });
    }

    static int  CountBlanks (VirtualTimeRig & rig) { return rig.session->GetFullSendStatus().GetSnapshot().totals.blanks; }

    //  Whether `blanks` disks are found blank, none is sent, and each 3.5-inch
    //  drive is empty.
    static bool  IsEjected (VirtualTimeRig & rig, int blanks)
    {
        bool  isEach = CountSent (rig) == 0 && CountBlanks (rig) == blanks;



        for (size_t i = 0; i < rig.options.volumes.size(); i++)
        {
            isEach = isEach && !rig.GetDrive35 (i).HasDisk();
        }

        return isEach;
    }

    //  A blank disk in each 3.5-inch drive, and then `later`, if any, put in the
    //  first one once every one is empty. Each 3.5-inch disk is ejected. A
    //  5.25-inch drive's disk is MakeFloppy's, which is a duplicate.
    static void  RunVolumes (Options options, const std::vector<Byte> & later)
    {
        VirtualTimeRig                  rig      (std::move (options));
        int                             blanks   = (int) rig.options.volumes.size();
        int                             floppies = (rig.options.disk.empty() ? 0 : 1) + (rig.options.disk2.empty() ? 0 : 1);
        std::shared_ptr<LinkOperation>  send;



        if (floppies != 0)
        {
            SaveFloppy (rig);
        }

        send = Begin (rig);
        rig.WaitFor ([&] () { return IsEjected (rig, blanks) || rig.IsDone (send); }, kSendMs);
        AssertThat (rig, IsEjected (rig, blanks), std::format ("each disk is ejected: {} blank, {} sent;{}", CountBlanks (rig), CountSent (rig), GetActivity (rig)));
        AssertThat (rig, CountDuplicates (rig) == floppies, std::format ("{} disks are duplicates, not {}", CountDuplicates (rig), floppies));

        //  A disk put in within a few milliseconds of the eject is there before
        //  the drive ends the command, and the firmware ejects it too.
        if (!later.empty())
        {
            rig.RunFor (kSwapMs);
            rig.InsertVolume (0, later);
            blanks++;
            rig.WaitFor ([&] () { return IsEjected (rig, blanks) || rig.IsDone (send); }, kSendMs);
            AssertThat (rig, IsEjected (rig, blanks), std::format ("the disk put in is ejected: {} blank, {} sent;{}", CountBlanks (rig), CountSent (rig), GetActivity (rig)));
        }

        End (rig, send, {});
    }



    //  An 800K ProDOS disk with a few small files.
    static std::vector<Byte>  MakeSmallVolume()
    {
        std::vector<Byte>  volume = MakeBlank ("SMALLFILES");
        std::vector<Byte>  written;
        FilePayload        payload;



        payload.type           = ProDosVolume::kTypeBinary;
        payload.loadAddress    = 0x2000;
        payload.hasLoadAddress = true;

        for (const char * name : { "FIRST", "SECOND", "THIRD" })
        {
            payload.bytes.resize (payload.bytes.size() + 700, (Byte) name[0]);

            AssertSucceeded (ProDosVolume (volume).Write (FilePath::Parse (name), payload, written));
            volume = written;
        }

        return volume;
    }

    //  The disk in the drive has a deleted file's data in its last blocks,
    //  which are free, so they are zeros in the image.
    static void  RunSmallVolume (Options options)
    {
        static constexpr size_t  kDeletedBytes = 16 * 512;

        std::vector<Byte>               sent = MakeSmallVolume();
        std::vector<Byte>               disk = sent;
        std::shared_ptr<LinkOperation>  send;



        std::fill (disk.end() - kDeletedBytes, disk.end(), (Byte) 0xEE);
        options.volumes = { disk };

        VirtualTimeRig  rig (std::move (options));

        send = Begin (rig);
        AwaitSent (rig, send, 1);
        End (rig, send, { sent });
    }

    TEST_METHOD (AFullSend_SendsTheUsedBlocksOfA35InchDisk_FromAnApple35Card_OnAnApple2eEnhanced) { RunSmallVolume (MakeOptions ("Apple2eEnhanced", MakeFloppy(), MakeFloppy(), {}, kpszApple35DriveDevice)); }



    TEST_METHOD (AFullSend_SendsBothDrives_OnAnApple2eEnhanced) { RunFloppies ("Apple2eEnhanced", MakeSmallDisk ("FIRST", 5), MakeSmallDisk ("SECOND", 77), false); }

    TEST_METHOD (AFullSend_SendsADisk_AndNotABlankOne_OnAnApple2)     { RunFloppiesWithABlank ("Apple2"); }
    TEST_METHOD (AFullSend_SendsADisk_AndNotABlankOne_OnAnApple2Plus) { RunFloppiesWithABlank ("Apple2Plus"); }
    TEST_METHOD (AFullSend_SendsADisk_AndNotABlankOne_OnAnApple2e)    { RunFloppiesWithABlank ("Apple2e"); }
    TEST_METHOD (AFullSend_SendsADisk_AndNotABlankOne_OnAnApple2c)    { RunFloppiesWithABlank ("Apple2c"); }

    TEST_METHOD (AFullSend_EjectsBlankDisks_OnAnApple2cPlus)                        { RunVolumes (MakeOptions ("Apple2cPlus", {}, {}, { MakeBlank ("DRIVEONE"), MakeBlank ("DRIVETWO") }, kpszApple35DriveDevice), MakeBlank ("LATER")); }
    TEST_METHOD (AFullSend_EjectsABlankDisk_FromAUniDisk_OnAnApple2eEnhanced)       { RunVolumes (MakeOptions ("Apple2eEnhanced", MakeFloppy(), MakeFloppy(), { MakeBlank ("DRIVETHREE") }), MakeBlank ("LATER")); }
    TEST_METHOD (AFullSend_EjectsBlankDisks_FromAnApple35Card_OnAnApple2eEnhanced)  { RunVolumes (MakeOptions ("Apple2eEnhanced", MakeFloppy(), MakeFloppy(), { MakeBlank ("CARDONE"), MakeBlank ("CARDTWO") }, kpszApple35DriveDevice), MakeBlank ("LATER", k400KBlocks)); }
    TEST_METHOD (AFullSend_EjectsABlankDisk_FromAUniDisk_OnAnApple2c)               { RunVolumes (MakeOptions ("Apple2c", MakeFloppy(), {}, { MakeBlank ("UNIDISK") }), MakeBlank ("LATER")); }
    TEST_METHOD (AFullSend_EjectsABlankDisk_BesideADiskIic_OnAnApple2cPlus)         { RunVolumes (MakeOptions ("Apple2cPlus", MakeFloppy(), {}, { MakeBlank ("DRIVEONE") }), MakeBlank ("LATER")); }
    TEST_METHOD (AFullSend_EjectsBlankDisks_FromA35AndAUniDisk_OnAnApple2cPlus)     { RunVolumes (MakeOptions ("Apple2cPlus", {}, {}, { MakeBlank ("DRIVEONE"), MakeBlank ("UNIDISK") }), MakeBlank ("LATER")); }
    TEST_METHOD (AFullSend_EjectsABlankDisk_FromAUniDisk_OnAnApple2Plus)            { RunVolumes (MakeOptions ("Apple2Plus", MakeFloppy(), {}, { MakeBlank ("DRIVETHREE") }), {}); }
    TEST_METHOD (AFullSend_EjectsABlankDisk_FromAUniDisk_OnAnApple2e)               { RunVolumes (MakeOptions ("Apple2e", MakeFloppy(), {}, { MakeBlank ("DRIVETHREE") }), {}); }
};

#include "Pch.h"

#include "../EhmTestHelper.h"
#include "CassoLink/CassoLinkCodec.h"
#include "CassoLink/FullSend/FullSendStatus.h"
#include "VirtualTimeRig.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkSessionFullSendTests
//
//  A Full Send of the disk in each drive of an emulated Apple II, on one
//  virtual clock (VirtualTimeRig), with the keys pressed on the PC. Each
//  5.25-inch disk with files is sent whole. The disks in each arrangement of
//  3.5-inch drives are blank, which a Full Send finds from a few blocks and
//  ejects. A disk put in an empty drive is read with no key.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (CassoLinkSessionFullSendTests)
{
public:

    static constexpr size_t    k800KBlocks = 1600;
    static constexpr size_t    k400KBlocks = 800;
    static constexpr uint64_t  kSendMs     = 10 * 60 * 1000;
    static constexpr uint64_t  kPromptMs   = 60 * 1000;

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

        AssertThat (rig, rig.fileIo.files.contains (std::string (VirtualTimeRig::kFolder) + "\\manifest.fullsend") == !disks.empty(), "a manifest once a disk is sent");
        AssertThat (rig, rig.IsOverlayFilled(), "nothing is written to the overlay area");
    }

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

    //  Drive 1's disk is sent, and `disk2` is too unless it is blank.
    static void  RunFloppies (const char * machineId, const std::vector<Byte> & disk2, bool isBlank)
    {
    VirtualTimeRig                  rig     (MakeOptions (machineId, MakeFirstDisk(), disk2));
        std::shared_ptr<LinkOperation>  send    = Begin (rig);
        std::vector<std::vector<Byte>>  sent    = { rig.options.disk };
        bool                            isDrawn = false;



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

    static void  RunFloppiesWithABlank (const char * machineId) { RunFloppies (machineId, VirtualTimeRig::MakeBlankDos33(), true); }
    static std::vector<Byte>  MakeBlank (const char * name, size_t blocks = k800KBlocks) { return VirtualTimeRig::MakeVolume (name, blocks, true); }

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

    //  A blank disk in each drive, and then `later`, if any, put in the first
    //  3.5-inch drive once every one is empty. Each 3.5-inch disk is ejected.
    static void  RunVolumes (Options options, const std::vector<Byte> & later)
    {
        VirtualTimeRig                  rig    (std::move (options));
        int                             blanks = (int) rig.options.volumes.size() + (rig.options.disk.empty() ? 0 : 1);
        std::shared_ptr<LinkOperation>  send;



        send = Begin (rig);
        rig.WaitFor ([&] () { return IsEjected (rig, blanks) || rig.IsDone (send); }, kSendMs);
        AssertThat (rig, IsEjected (rig, blanks), std::format ("each disk is ejected: {} blank, {} sent;{}", CountBlanks (rig), CountSent (rig), GetActivity (rig)));

        if (!later.empty())
        {
            rig.InsertVolume (0, later);
            blanks++;
            rig.WaitFor ([&] () { return IsEjected (rig, blanks) || rig.IsDone (send); }, kSendMs);
            AssertThat (rig, IsEjected (rig, blanks), std::format ("the disk put in is ejected: {} blank, {} sent;{}", CountBlanks (rig), CountSent (rig), GetActivity (rig)));
        }

        End (rig, send, {});
    }



    TEST_METHOD (AFullSend_SendsBothDrives_OnAnApple2eEnhanced) { RunFloppies ("Apple2eEnhanced", VirtualTimeRig::ReadDos33Fixture(), false); }

    TEST_METHOD (AFullSend_SendsADisk_AndNotABlankOne_OnAnApple2)     { RunFloppiesWithABlank ("Apple2"); }
    TEST_METHOD (AFullSend_SendsADisk_AndNotABlankOne_OnAnApple2Plus) { RunFloppiesWithABlank ("Apple2Plus"); }
    TEST_METHOD (AFullSend_SendsADisk_AndNotABlankOne_OnAnApple2e)    { RunFloppiesWithABlank ("Apple2e"); }
    TEST_METHOD (AFullSend_SendsADisk_AndNotABlankOne_OnAnApple2c)    { RunFloppiesWithABlank ("Apple2c"); }

    TEST_METHOD (AFullSend_EjectsBlankDisks_OnAnApple2cPlus)                        { RunVolumes (MakeOptions ("Apple2cPlus", {}, {}, { MakeBlank ("DRIVEONE"), MakeBlank ("DRIVETWO") }, kpszApple35DriveDevice), MakeBlank ("LATER")); }
    TEST_METHOD (AFullSend_EjectsABlankDisk_FromAUniDisk_OnAnApple2eEnhanced)       { RunVolumes (MakeOptions ("Apple2eEnhanced", VirtualTimeRig::MakeBlankDos33(), {}, { MakeBlank ("DRIVETHREE") }), MakeBlank ("LATER")); }
    TEST_METHOD (AFullSend_EjectsBlankDisks_FromAnApple35Card_OnAnApple2eEnhanced)  { RunVolumes (MakeOptions ("Apple2eEnhanced", VirtualTimeRig::MakeBlankDos33(), {}, { MakeBlank ("CARDONE"), MakeBlank ("CARDTWO") }, kpszApple35DriveDevice), MakeBlank ("LATER", k400KBlocks)); }
    TEST_METHOD (AFullSend_EjectsABlankDisk_FromAUniDisk_OnAnApple2c)               { RunVolumes (MakeOptions ("Apple2c", VirtualTimeRig::MakeBlankDos33(), {}, { MakeBlank ("UNIDISK") }), MakeBlank ("LATER")); }
    TEST_METHOD (AFullSend_EjectsABlankDisk_BesideADiskIic_OnAnApple2cPlus)         { RunVolumes (MakeOptions ("Apple2cPlus", VirtualTimeRig::MakeBlankDos33(), {}, { MakeBlank ("DRIVEONE") }), MakeBlank ("LATER")); }
    TEST_METHOD (AFullSend_EjectsBlankDisks_FromA35AndAUniDisk_OnAnApple2cPlus)     { RunVolumes (MakeOptions ("Apple2cPlus", {}, {}, { MakeBlank ("DRIVEONE"), MakeBlank ("UNIDISK") }), MakeBlank ("LATER")); }
    TEST_METHOD (AFullSend_EjectsABlankDisk_FromAUniDisk_OnAnApple2Plus)            { RunVolumes (MakeOptions ("Apple2Plus", VirtualTimeRig::MakeBlankDos33(), {}, { MakeBlank ("DRIVETHREE") }), {}); }
    TEST_METHOD (AFullSend_EjectsABlankDisk_FromAUniDisk_OnAnApple2e)               { RunVolumes (MakeOptions ("Apple2e", VirtualTimeRig::MakeBlankDos33(), {}, { MakeBlank ("DRIVETHREE") }), {}); }
};

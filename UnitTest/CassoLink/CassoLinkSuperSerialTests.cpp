#include "Pch.h"

#include "SscLinkRig.h"
#include "CassoLink/LinkProgram.h"
#include "Machines/Apple2/Apple2e/Apple2eMmu.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkSuperSerialTests
//
//  The link on a //e with a Super Serial Card in slot 5, over the in-process
//  bridge to the card's 6551: the link disk, the universal disk with Apple's
//  card, a clone and a card with no 6551, the typed bootstrap through Apple's
//  firmware, and the screen holes after Escape. One test boots the universal
//  disk; the others start its loader from memory.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (CassoLinkSuperSerialTests)
{
public:

    static constexpr Byte  kTrack        = 17;
    static constexpr Byte  kSector       = 0;
    static constexpr int   kFirmwareSlot = 4;

    //  The shim's header at $3A00: the speed's text, the card's firmware flag
    //  and the IIgs's speed flag.
    static constexpr Word  kSpeedText    = 0x3A06;
    static constexpr Word  kFirmwareFlag = 0x3A39;
    static constexpr Word  kIIgsSpeed    = 0x3A43;

    //  The program's slot * 16 for its 6551.
    static constexpr Word  kProgramSlot  = 0x0006;
    static constexpr Byte  kSlot5        = 0x50;


    //  A slot 4 card with the Pascal 1.1 signature, the ID byte given and no
    //  6551: its entries drive slot 5's 6551, at $C0D8 to $C0DB. Its read
    //  sets bit 7 of each byte, as Apple's does.
    static std::vector<Byte>  MakeFirmwareCardRom (Byte id)
    {
        std::vector<Byte>  rom (0x100, 0xFF);
        size_t             at  = 0x20;
        auto               put = [&rom, &at] (std::initializer_list<Byte> code)
        {
            Byte  start = (Byte) at;



            for (Byte b : code)
            {
                rom[at++] = b;
            }

            return start;
        };



        rom[0x05] = 0x38;
        rom[0x07] = 0x18;
        rom[0x0B] = 0x01;
        rom[0x0C] = id;

        //  init: 9,600 baud, 8 data bits, DTR on; a byte waiting is dropped.
        rom[0x0D] = put ({ 0xA9, 0x1E, 0x8D, 0xDB, 0xC0, 0xA9, 0x0B, 0x8D, 0xDA, 0xC0, 0xAD, 0xD8, 0xC0, 0xA2, 0x00, 0x18, 0x60 });

        //  read: until a byte arrives; bit 7 set.
        rom[0x0E] = put ({ 0xAD, 0xD9, 0xC0, 0x29, 0x08, 0xF0, 0xF9, 0xAD, 0xD8, 0xC0, 0x09, 0x80, 0xA2, 0x00, 0x60 });

        //  write: once the transmitter is empty.
        rom[0x0F] = put ({ 0x48, 0xAD, 0xD9, 0xC0, 0x29, 0x10, 0xF0, 0xF9, 0x68, 0x8D, 0xD8, 0xC0, 0xA2, 0x00, 0x60 });

        //  status: A of 0 for output ready, 1 for input ready; C set when
        //  it is.
        rom[0x10] = put ({ 0xC9, 0x00, 0xD0, 0x09, 0xAD, 0xD9, 0xC0, 0x29, 0x10, 0xF0, 0x0D, 0xD0, 0x07,
                           0xAD, 0xD9, 0xC0, 0x29, 0x08, 0xF0, 0x04, 0xA2, 0x00, 0x38, 0x60, 0xA2, 0x00, 0x18, 0x60 });

        return rom;
    }


    //  The universal disk's loader at its waiting screen, for `baud`.
    static void  StartUniversalLoader (SscLinkRig & rig, DWORD baud = SscLinkRig::kLinkBaud)
    {
        LinkShimOptions  options;



        options.baud = baud;
        rig.StartUniversalLoader (options);
    }


    static void  AssertIsListed (SscLinkRig & rig, const char * text)
    {
        Assert::IsTrue (rig.Row (4).starts_with (text), rig.Widen (rig.Screen()).c_str());
    }


    //  Every slot's screen holes in main memory, slot by slot: slot n's are
    //  $478 + n, $4F8 + n, and so on to $7F8 + n.
    static std::vector<Byte>  ReadScreenHoles (TestMachine & machine)
    {
        std::vector<Byte>  holes;



        for (Word slot = 0; slot < 8; slot++)
        {
            for (Word at = 0x0478 + slot; at < 0x0800; at += 0x80)
            {
                holes.push_back (machine.GetMemoryBus().ReadByte (at));
            }
        }

        return holes;
    }


    //  The link disk for the card in slot 5, with no firmware: the shim
    //  waits on the card, and the program reads and writes drive 2 over it.
    TEST_METHOD (TheLinkDisk_OverACardInSlot5_ReadsAndWritesTheDisk)
    {
        static constexpr Byte  kNextSector = 1;

        SscLinkRig         rig ({});
        std::vector<Byte>  boot;
        LinkShimOptions    options;
        const Byte         written[] = { kSector };
        const Byte         read[]    = { kSector, kNextSector };
        std::vector<Byte>  pattern (256, 0x5A);
        std::vector<Byte>  expected  = pattern;
        std::vector<Byte>  image     = rig.GetImageSector (kTrack, kNextSector);
        std::vector<Byte>  data;
        CassoLinkStatus    status;



        options.slot = 5;
        AssertSucceeded (LinkProgram::BuildBootDisk (options, boot));

        rig.BootToWaiting (boot);
        AssertIsListed (rig, "SSC, SLOT 5, 115200");

        rig.StartProgram();
        AssertSucceeded (rig.host->WriteSectors (2, kTrack, written, pattern, status));
        Assert::AreEqual<int> (CassoLinkHost::kErrorNone, status.error);
        AssertSucceeded (rig.host->ReadSectors (2, kTrack, read, data, status));
        Assert::AreEqual<int> (CassoLinkHost::kErrorNone, status.error);

        expected.insert (expected.end(), image.begin(), image.end());
        Assert::IsTrue (data == expected, L"the sector written over the card, and the disk's next one");

        Assert::IsTrue (rig.Row (1).find ("SSC, slot 5, 115200") != std::string::npos, rig.Widen (rig.Screen()).c_str());
        Assert::AreEqual<Byte> (kSlot5, rig.machine.GetCpu()->ReadByte (kProgramSlot), L"the program's 6551 is slot 5's");
    }


    //  The universal disk finds the card in slot 5 by its firmware's
    //  identification bytes and links over it.
    TEST_METHOD (TheUniversalDisk_FindsACardInSlot5_AndReadsADisk)
    {
        SscLinkRig         rig ({ .firmware = SscFirmware::MakeSignatureOnly() });
        std::vector<Byte>  boot;



        AssertSucceeded (LinkProgram::BuildUniversalBootDisk (LinkShimOptions(), boot));
        rig.BootToWaiting (boot);
        AssertIsListed (rig, "SSC, SLOT 5, 115200");

        AssertSucceeded (rig.host->PromptReady());
        rig.StartProgram();
        rig.AssertReads (kTrack, kSector, L"drive 2's catalog over the card");
        Assert::AreEqual<Byte> (kSlot5, rig.machine.GetCpu()->ReadByte (kProgramSlot), L"the program's 6551 is slot 5's");
    }


    //  A CassoLink disk saved by a released Casso connects to this version,
    //  and a disk is read. The whole program is loaded over the link.
    TEST_METHOD (TheUniversalDiskOfCasso1342_Links_AndReadsADisk)
    {
        SscLinkRig  rig ({ .firmware = SscFirmware::MakeSignatureOnly() });



        rig.BootToWaiting (SscLinkRig::ReadLinkDisk ("universal-1.34.2.dsk"));
        AssertIsListed (rig, "SSC, SLOT 5, 115200");

        AssertSucceeded (rig.host->PromptReady());
        rig.AssertReadsWithTheCurrentProgram (kTrack, kSector);
    }


    //  230,400 baud is a IIgs's port's alone: a Super Serial Card sends a NAK
    //  for it, its speed doesn't change, and a disk is read at that speed.
    TEST_METHOD (ASuperSerialCard_SendsANakForIIgsSpeed_AndReadsADisk)
    {
        SscLinkRig  rig ({ .firmware = SscFirmware::MakeSignatureOnly() });
        Byte        control = 0;



        StartUniversalLoader (rig);

        AssertSucceeded (rig.host->PromptReady());
        rig.StartProgram();
        Assert::IsTrue (LinkProgram::GetSpeedControl (LinkProgram::kIIgsBaud, control));
        Assert::AreEqual (S_FALSE, rig.host->SetSpeed (control), L"a NAK for 230,400 baud");
        rig.AssertReads (kTrack, kSector, L"drive 2's catalog at the card's speed");
    }


    //  A universal disk built for 230,400 baud sets a Super Serial Card to
    //  115,200, and 115200 is drawn on the waiting screen.
    TEST_METHOD (ASuperSerialCard_AtIIgsSpeed_IsListedAt115200)
    {
        SscLinkRig  rig ({ .firmware = SscFirmware::MakeSignatureOnly() });



        StartUniversalLoader (rig, LinkProgram::kIIgsBaud);
        AssertIsListed (rig, "SSC, SLOT 5, 115200");

        AssertSucceeded (rig.host->PromptReady());
        rig.StartProgram();
        rig.AssertReads (kTrack, kSector, L"drive 2's catalog at 115,200 baud");

        for (int i = 0; i < 6; i++)
        {
            Assert::AreEqual<Byte> ((Byte) "115200"[i], rig.machine.GetCpu()->ReadByte ((Word) (kSpeedText + i)), L"the shim's speed text");
        }
    }


    //  An SSC clone in slot 5, with the Pascal 1.1 signature, another ID byte
    //  and a 6551: the universal disk lists it as an SSC, and the shim drives
    //  its 6551 directly.
    TEST_METHOD (TheUniversalDisk_DrivesAnSscClonesChip)
    {
        SscLinkRig  rig ({ .firmware = SscFirmware::MakeSignatureOnly (SscFirmware::kCloneId) });



        StartUniversalLoader (rig);
        AssertIsListed (rig, "SSC, SLOT 5, 115200");

        AssertSucceeded (rig.host->PromptReady());
        rig.StartProgram();
        rig.AssertReads (kTrack, kSector, L"drive 2's catalog over the clone's 6551");
        Assert::AreEqual<Byte> (0x00, rig.machine.GetCpu()->ReadByte (kFirmwareFlag), L"the shim drives the 6551");
    }


    //  A card in slot 4 with the Pascal 1.1 signature and no 6551: the
    //  universal disk lists it, the shim runs it through its firmware, and
    //  the program reads a disk over it. The firmware's read sets bit 7 of
    //  each byte, so the link's bytes go as characters.
    TEST_METHOD (TheUniversalDisk_RunsAPascalFirmwareCard_ThroughItsFirmware)
    {
        SscLinkRig  rig ({});



        rig.machine.GetMmu()->AttachSlotRom (kFirmwareSlot, MakeFirmwareCardRom (SscFirmware::kCloneId));
        StartUniversalLoader (rig);

        Assert::IsTrue (rig.Screen().find ("PASCAL FIRMWARE CARD, SLOT 4") != std::string::npos, rig.Widen (rig.Screen()).c_str());

        AssertSucceeded (rig.host->PromptReady());
        rig.StartProgram();
        rig.AssertReads (kTrack, kSector, L"drive 2's catalog through the card's firmware");
        Assert::AreEqual<Byte> (0x80, rig.machine.GetCpu()->ReadByte (kFirmwareFlag), L"the shim runs the card through its firmware");
    }


    //  A card in slot 4 with the Pascal 1.1 signature, the Super Serial
    //  Card's ID byte and no 6551, as a IIgs's port has: on a //e, which has
    //  no 8530, the universal disk lists it as a Pascal firmware card and the
    //  shim runs it through its firmware.
    TEST_METHOD (TheUniversalDisk_RunsACardWithTheSscsIdAndNo6551_ThroughItsFirmware)
    {
        SscLinkRig  rig ({});



        rig.machine.GetMmu()->AttachSlotRom (kFirmwareSlot, MakeFirmwareCardRom (SscFirmware::kAppleId));
        StartUniversalLoader (rig);

        Assert::IsTrue (rig.Screen().find ("PASCAL FIRMWARE CARD, SLOT 4") != std::string::npos, rig.Widen (rig.Screen()).c_str());

        AssertSucceeded (rig.host->PromptReady());
        rig.StartProgram();
        AssertSucceeded (rig.host->SetSpeed (0x1E));
        rig.AssertReads (kTrack, kSector, L"drive 2's catalog through the card's firmware");
        Assert::AreEqual<Byte> (0x80, rig.machine.GetCpu()->ReadByte (kFirmwareFlag), L"the shim runs the card through its firmware");
        Assert::AreEqual<Byte> (0x00, rig.machine.GetCpu()->ReadByte (kIIgsSpeed), L"no IIgs speed on a //e");
    }


    //  The card's firmware in slot 5 has the //c's IN# and Ctrl-A 14B, except
    //  that it executes the command at the Return after it. The loader is
    //  typed in through the card, the slot finder takes slot 5 from the input
    //  hook IN#5 set, and the program reads a disk.
    //
    //  The screen holes, the 8 bytes after each 120 of the text page, have
    //  each card's settings for its slot: the Super Serial Card's in slot 5,
    //  as IN#5 and Ctrl-A 14B set them, and known values in slot 6's. After
    //  the bootstrap, a link in 80 columns and Escape, every slot's holes
    //  match their values before the bootstrap.
    TEST_METHOD (ABareIIe_IsBootstrappedThroughTheCardsFirmware_AndEscapeRestoresTheScreenHoles)
    {
        SscLinkRig         rig ({ .firmware = SscFirmware::Require() });
        std::vector<Byte>  before;
        std::vector<Byte>  after;



        rig.StartAtPrompt();
        rig.Type ("IN#5\r");
        rig.RunUntilPrompt (L"the prompt after IN#5");
        rig.Type ("\x01" "14B\r");

        //  Slot 6's holes, each a different value.
        for (Word at = 0x047E; at < 0x0800; at += 0x80)
        {
            rig.machine.GetMemoryBus().WriteByte (at, (Byte) (0x11 + (at >> 7)));
        }

        before = ReadScreenHoles (rig.machine);
        Assert::IsTrue (std::any_of (before.begin() + 5 * 8, before.begin() + 6 * 8, [] (Byte b) { return b != 0xA0; }), L"IN#5 set the card's holes");

        rig.Bootstrap();
        rig.StartProgram();
        rig.AssertReads (kTrack, kSector, L"drive 2's catalog over the bootstrapped link");
        Assert::IsTrue (rig.Row (0).starts_with ("CassoLink"), rig.Widen (rig.Screen()).c_str());

        AssertSucceeded (rig.host->SetColumns (true));

        rig.machine.GetRefs().keyboard->PressKey (0x1B);
        rig.RunUntil ([&rig] () { return rig.IsAtPrompt (']'); }, SscLinkRig::kMostCycles, L"Applesoft's prompt after Escape");

        after = ReadScreenHoles (rig.machine);

        for (size_t i = 0; i < before.size(); i++)
        {
            Assert::AreEqual<int> (before[i], after[i], std::format (L"slot {}'s screen hole at ${:03X}", i / 8, 0x478 + (i / 8) + (i % 8) * 0x80).c_str());
        }
    }
};

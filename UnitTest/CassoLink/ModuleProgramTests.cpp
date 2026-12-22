#include "Pch.h"

#include "../EhmTestHelper.h"
#include "CassoLink/CassoLinkCodec.h"
#include "CassoLink/CassoLinkHost.h"
#include "CassoLink/LinkProgram.h"
#include "CassoLink/Session/CaptureStream.h"
#include "CassoLink/Session/CaptureTurn.h"
#include "Core/TextEncoding.h"
#include "Machines/Apple2/Common/NibbleFormat.h"
#include "ProgramRig.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  ModuleProgramTests
//
//  A module loaded into the program on an emulated //c: its request runs,
//  a disk operation overwrites it and EnsureModule loads it again, and a
//  module with a byte changed fails its check.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (ModuleProgramTests)
{
public:

    static constexpr Byte  kEcho    = 0xF0;
    static constexpr Byte  kId      = 7;
    static constexpr Byte  kVersion = 3;

    //  One request, which acknowledges the first two bytes of its payload.
    static std::vector<Byte>  BuildEcho()
    {
        static constexpr const char *  kSource =
            "        .org $5000\n"
            "        .byte 'C', 'M', 7, 3\n"
            "        .word PROGVER\n"
            "        .word modend - $5000\n"
            "        .word 0\n"
            "        .byte 1\n"
            "        .byte $F0\n"
            "        .word echo\n"
            "echo:   lda #p_ACK\n"
            "        ldx p_PKTBUF\n"
            "        ldy p_PKTBUF+1\n"
            "        jsr p_sendack\n"
            "        jmp p_main\n"
            "modend:\n";

        std::vector<Byte>  module;
        std::string        errors;
        HRESULT            hr = LinkProgram::AssembleModule (kSource, module, errors);



        Assert::IsTrue (SUCCEEDED (hr), TextEncoding::NarrowToWide (errors).c_str());

        return module;
    }

    static void  AssertEchoes (ProgramRig & rig)
    {
        const Byte       payload[] = { 0x12, 0x34 };
        CassoLinkPacket  reply;



        AssertSucceeded (rig.host->RequestModule (kEcho, payload, reply));

        Assert::AreEqual (CassoLinkCodec::kAcknowledge, reply.command);
        Assert::AreEqual ((size_t) 3, reply.payload.size());
        Assert::AreEqual ((Byte) 0x12, reply.payload[1]);
        Assert::AreEqual ((Byte) 0x34, reply.payload[2]);
    }


    TEST_METHOD (LoadedModule_RunsItsRequest)
    {
        ProgramRig         rig (std::vector<Byte> (NibbleFormat::kImageByteSize, 0));
        std::vector<Byte>  module  = BuildEcho();
        Byte               id      = 0xFF;
        Byte               version = 0xFF;



        AssertSucceeded (rig.host->QueryModule (id, version));
        Assert::AreEqual ((Byte) 0, id, L"No module at first");

        AssertSucceeded (rig.host->LoadModule (module));
        AssertSucceeded (rig.host->QueryModule (id, version));
        Assert::AreEqual (kId,      id);
        Assert::AreEqual (kVersion, version);

        AssertEchoes (rig);
    }


    TEST_METHOD (DiskOperation_OverwritesTheModule_AndEnsureLoadsItAgain)
    {
        ProgramRig            rig (std::vector<Byte> (NibbleFormat::kImageByteSize, 0));
        std::vector<Byte>  module    = BuildEcho();
        std::vector<Byte>  data;
        const Byte         sectors[] = { 0 };
        CassoLinkStatus    status;
        Byte               id        = 0xFF;
        Byte               version   = 0xFF;
        HRESULT            hrRead    = S_OK;



        AssertSucceeded (rig.host->EnsureModule (module));

        //  A read of a blank disk fails to find a sector, and uses the buffers.
        hrRead = rig.host->ReadSectors (1, 0, sectors, data, status);
        IGNORE_RETURN_VALUE (hrRead, S_OK);

        AssertSucceeded (rig.host->QueryModule (id, version));
        Assert::AreEqual ((Byte) 0, id, L"The read overwrote it");

        AssertSucceeded (rig.host->EnsureModule (module));
        AssertEchoes (rig);
    }


    TEST_METHOD (ChangedModule_FailsItsCheck)
    {
        ProgramRig         rig (std::vector<Byte> (NibbleFormat::kImageByteSize, 0));
        std::vector<Byte>  module = BuildEcho();
        HRESULT            hr     = S_OK;



        module.back() ^= 0x01;

        hr = rig.host->LoadModule (module);

        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_CRC), hr);
    }

    TEST_METHOD (CaptureModule_Assembles)
    {
        std::vector<Byte>  module;
        std::string        errors;
        HRESULT            hr = LinkProgram::AssembleModule (LinkProgram::GetCaptureModuleSource(), module, errors);



        Assert::IsTrue (SUCCEEDED (hr), TextEncoding::NarrowToWide (errors).c_str());
        Assert::AreEqual ((Byte) 1, module[2], L"The capture module's id");

        Logger::WriteMessage (std::format ("capture module: {} bytes\n", module.size()).c_str());
        Assert::IsTrue (module.size() <= kCaptureCodeOffset, L"and it ends before CAPCODE, where capbuild writes the loop's copies");
    }

    //  Capture.s's CAPCODE less the module's .
    static constexpr size_t  kCaptureCodeOffset = 0x590;


    //  The program on the //c reports its language card free, and the host
    //  builds the capture module for a card; with ProDOS's global page in
    //  memory the card isn't free, and the host builds version 15.
    TEST_METHOD (TheCaptureModule_IsTheCardsBuild_WhenTheCardIsFree)
    {
        static constexpr Word  kGlobal = 0xBF00;
        static constexpr Byte  kJmp    = 0x4C;

        for (bool proDos : { false, true })
        {
            ProgramRig         rig (std::vector<Byte> (NibbleFormat::kImageByteSize, 0));
            std::vector<Byte>  module;
            Byte               id      = 0;
            Byte               version = 0;

            if (proDos)
            {
                rig.machine.GetCpu()->WriteByte (kGlobal,     kJmp);
                rig.machine.GetCpu()->WriteByte (kGlobal + 3, kJmp);
            }

            AssertSucceeded (rig.host->QueryModule (id, version));
            AssertSucceeded (rig.host->BuildCaptureModule (module));

            Assert::AreEqual (!proDos, rig.host->GetClient().hasFreeCard, proDos ? L"ProDOS in the card" : L"a free card");
            Assert::AreEqual (proDos ? LinkProgram::kCaptureModuleVersion : LinkProgram::kCaptureCardVersion, module[3]);
        }
    }


    //  A disk of pseudo-random sectors, so no two places in a track's turn
    //  are alike.
    static std::vector<Byte>  MakeVariedDisk()
    {
        std::vector<Byte>  disk (NibbleFormat::kImageByteSize);
        uint32_t           seed = 5;



        for (Byte & value : disk)
        {
            seed  = seed * 1103515245u + 12345u;
            value = (Byte) (seed >> 16);
        }

        return disk;
    }


    //  The card's build on the //c: a track's first read is stored in the
    //  card, and the second is found in it and sent in a few packets; both
    //  decode to a read of the track.
    TEST_METHOD (TheCardsCaptureModule_OnTheIIc_SendsASecondReadFromTheStoredTurn)
    {
        ProgramRig         rig (MakeVariedDisk());
        std::vector<Byte>  module;
        std::vector<Byte>  bytes;
        CassoLinkStatus    status;
        CaptureTiming      first;
        CaptureTiming      second;
        CaptureTurn        turn;
        size_t             length = 0;



        AssertSucceeded (LinkProgram::BuildCaptureModule (module, LinkChip::Acia, false, true));
        AssertSucceeded (rig.host->EnsureModule (module));

        AssertSucceeded (rig.host->CaptureQuarterTrack (1, 0, CassoLinkHost::kRecalibrate, 0, 100, CassoLinkHost::kNoSync, {}, bytes, status, first, &turn));
        Assert::AreEqual (CassoLinkCodec::kCaptureCardPages * CassoLinkCodec::kPageSize, bytes.size());
        Assert::IsTrue   (CaptureStream::FindRevolution (bytes, length), L"the first read has a revolution");
        Assert::IsFalse  (turn.GetStored().empty(), L"and is stored");

        AssertSucceeded (rig.host->CaptureQuarterTrack (1, 0, 0, 0, 100, CassoLinkHost::kNoSync, {}, bytes, status, second, &turn));
        Assert::IsTrue   (CaptureStream::FindRevolution (bytes, length), L"the second read has a revolution");

        Logger::WriteMessage (std::format ("first read: {} bytes sent, second: {}\n", first.sentBytes, second.sentBytes).c_str());
        Assert::IsTrue (second.sentBytes * 3 < first.sentBytes, L"the second read in a few packets");
    }

    //  The block module, built for each chip, ends before BLKBUF, where a
    //  block is read.
    TEST_METHOD (BlockModule_EndsBeforeItsBlockBuffer)
    {
        for (LinkChip chip : { LinkChip::Acia, LinkChip::W5100, LinkChip::Cassette, LinkChip::Network })
        {
            std::vector<Byte>  module;

            AssertSucceeded (LinkProgram::BuildBlockModule (module, chip));
            Logger::WriteMessage (std::format ("block module, chip {}: {} bytes\n", (int) chip, module.size()).c_str());
            Assert::IsTrue (module.size() <= kBlockBufferOffset, std::format (L"chip {}: {} bytes", (int) chip, module.size()).c_str());
        }
    }

    //  The block module's run of blocks, RUNBUF to RUNMAX blocks on, ends
    //  below the program's MODLIMIT, so it fits a 48K Apple.
    TEST_METHOD (BlockModule_RunBuffer_EndsBelowTheModuleLimit)
    {
        static constexpr size_t  kModuleLimit = 0x9000;

        std::unordered_map<std::string, Word>  symbols;

        AssertSucceeded (LinkProgram::GetBlockModuleSymbols (LinkChip::Acia, symbols));

        Assert::IsTrue (symbols.contains ("RUNBUF") && symbols.contains ("RUNMAX"));
        Assert::IsTrue ((size_t) symbols["RUNBUF"] >= LinkProgram::kModuleAddress + kBlockBufferOffset);
        Assert::IsTrue ((size_t) symbols["RUNBUF"] + (size_t) symbols["RUNMAX"] * 512 <= kModuleLimit);
    }

    //  The Sider module, built for each chip the block module is, has id 5
    //  and version 1 in its header and ends below ZPBUF, where the zero page
    //  is saved. The Apple /// build has no Sider module.
    TEST_METHOD (SiderModule_AssemblesAndEndsBelowItsZeroPageBuffer)
    {
        static constexpr size_t  kZeroPageBuffer = 0x5400;

        std::vector<Byte>  sos;
        HRESULT            sosResult = S_OK;



        for (LinkChip chip : { LinkChip::Acia, LinkChip::W5100, LinkChip::Cassette, LinkChip::Network })
        {
            std::vector<Byte>  module;

            AssertSucceeded (LinkProgram::BuildSiderModule (module, chip));
            Logger::WriteMessage (std::format ("Sider module, chip {}: {} bytes\n", (int) chip, module.size()).c_str());
            Assert::AreEqual<int> (LinkProgram::kSiderModuleId,      module.at (2), std::format (L"chip {}: the id", (int) chip).c_str());
            Assert::AreEqual<int> (LinkProgram::kSiderModuleVersion, module.at (3), std::format (L"chip {}: the version", (int) chip).c_str());
            Assert::IsTrue        (LinkProgram::kModuleAddress + module.size() <= kZeroPageBuffer, std::format (L"chip {}: {} bytes", (int) chip, module.size()).c_str());
        }

        sosResult = LinkProgram::BuildSiderModule (sos, LinkChip::Sos);
        Assert::IsTrue (FAILED (sosResult), L"the Apple /// build");
    }

    //  Block.s's BLKBUF less the module's address.
    static constexpr size_t  kBlockBufferOffset = 0xE00;
};

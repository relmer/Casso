#include "Pch.h"

#include "../EhmTestHelper.h"
#include "../EmuTests/Rw18TestEncoder.h"

#include "CassoLink/CassoLinkCodec.h"
#include "CassoLink/CassoLinkHost.h"
#include "CassoLink/LinkProgram.h"
#include "CassoLink/Session/CaptureMarks.h"
#include "CassoLink/Session/CaptureStream.h"
#include "CassoLink/Session/CassoLinkCapture.h"
#include "CassoLink/Session/CassoLinkThirteenSector.h"
#include "Machines/Apple2/Common/NibbleFormat.h"
#include "Machines/Apple2/Common/SectorDecodeReport.h"
#include "Machines/Apple2/Common/ThirteenSectorCodec.h"
#include "Machines/Apple2/Common/WozLoader.h"
#include "Core/TextEncoding.h"
#include "Version.h"
#include "Devices/Disk/DiskFieldFormat.h"
#include "Devices/Disk/DiskImage.h"
#include "Devices/Disk/Stamp/FormatStamp.h"
#include "Devices/Disk/Stamp/FormatStampChunk.h"
#include "CaptureModuleCpu.h"
#include "CaptureModuleModel.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  CaptureProgramTests
//
//  The capture's encoding and the analysis of its reads, on reads built in
//  memory. The capture module on an emulated //c is tested in
//  CaptureModuleTests, and in CaptureProgramScenarioTests where a test takes
//  more than one track's reads.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (CaptureProgramTests)
{
public:

    //  A 16-sector data field's nibbles, its checksum nibble last.
    static void EncodeDataField (const std::vector<Byte> & data, std::vector<Byte> & outNibbles)
    {
        Byte  checksum = 0;



        DiskFieldFormat::EncodeData (DiskFieldKind::Sixteen, data, outNibbles, checksum);
        outNibbles.push_back (checksum);
    }



    static bool DoesDataFieldDecode (const Byte * nibbles)
    {
        DataFieldDecode  decode;



        DiskFieldFormat::DecodeData (DiskFieldKind::Sixteen, std::span<const Byte> (nibbles, DiskFieldFormat::kBodyLength62), nibbles[DiskFieldFormat::kBodyLength62], decode);

        return decode.isChecksumGood && decode.invalidNibbles.empty();
    }


    //  A WOZ's track 0 as its bytes, each with the zero bits after it.
    static std::vector<std::pair<Byte, size_t>>  FrameTrack (const std::vector<Byte> & woz)
    {
        DiskImage                             image;
        std::vector<std::pair<Byte, size_t>>  framed;
        int                                   slot  = 0;
        size_t                                count = 0;
        size_t                                at    = 0;



        AssertSucceeded (WozLoader::Load (woz, image));

        slot  = image.ResolveQuarterTrack (0);
        count = image.GetTrackBitCount (slot);

        while (at < count && image.ReadBit (slot, at) == 0)
        {
            at++;
        }

        while (at + 8 <= count)
        {
            Byte    value = 0;
            size_t  zeros = 0;

            for (int bit = 0; bit < 8; bit++)
            {
                value = (Byte) ((value << 1) | image.ReadBit (slot, at++));
            }

            while (at < count && image.ReadBit (slot, at) == 0)
            {
                zeros++;
                at++;
            }

            framed.push_back ({ value, zeros });
        }

        return framed;
    }


    //  Each token: values as they are, a repeat, and a copy of a revolution
    //  before, then the marks, with the padding after the last ignored. The
    //  copy's values are the same, and its marks aren't.
    TEST_METHOD (Decode_TokensGiveTheValues_AndTheMarksTheTopBits)
    {
        const Byte         encoded[]  = { 3, 0, 0xD5, 0xAA, 0x96, 0x00, 0x81, 0xFF, 0x00, 0x02, 0xEF, 0x60, 0x00, 0x00 };
        const Byte         expected[] = { 0xD5, 0xAA, 0x96, 0x7F, 0xFF, 0xFF, 0xFF, 0xFF, 0x7F, 0xFF, 0xFF };
        std::vector<Byte>  bytes;



        Assert::IsTrue  (CaptureStream::Decode (encoded, std::size (expected), kBitsVersion, bytes));
        Assert::IsTrue  (bytes == std::vector<Byte> (std::begin (expected), std::end (expected)));
        Assert::IsFalse (CaptureStream::Decode (encoded, std::size (expected) + 3, kBitsVersion, bytes), L"Too few values");

        const Byte         early[] = { 3, 0, 0x00, 0x01 };

        Assert::IsFalse (CaptureStream::Decode (early, 3, kBitsVersion, bytes), L"A copy from before the first value");

        const Byte         noMarks[] = { 3, 0, 0xD5, 0xAA };

        Assert::IsFalse (CaptureStream::Decode (noMarks, 2, kBitsVersion, bytes), L"No marks");

        const Byte         runs[] = { 3, 0, 0xD5, 0xAA, 0x96, 0x00, 0x81, 0xFF, 0x00, 0x02, CaptureMarks::kRuns, 3, 1, 4, 1, 2, 0x00 };

        Assert::IsTrue  (CaptureStream::Decode (runs, std::size (expected), CaptureMarks::kRunsVersion, bytes), L"The marks as runs");
        Assert::IsTrue  (bytes == std::vector<Byte> (std::begin (expected), std::end (expected)));
        Assert::IsFalse (CaptureStream::Decode (encoded, std::size (expected), CaptureMarks::kRunsVersion, bytes), L"No byte ahead of the bits");
    }

    //  The last capture module to send its marks only as bits.
    static constexpr Byte  kBitsVersion = CaptureMarks::kRunsVersion - 1;


    //  A read's marks through each encoding come back as they went in: runs
    //  of each kind, ones longer than 255 and of exactly 255, and a first
    //  byte marked.
    TEST_METHOD (AReadsMarks_RoundTripThroughBothEncodings)
    {
        static constexpr size_t  kBytes = 3000;

        std::vector<Byte>  stored;
        uint32_t           seed   = 7;



        for (size_t at = 0; at < kBytes; at++)
        {
            bool  marked = false;

            seed   = seed * 1103515245u + 12345u;
            marked = at == 0 || (at >= 400 && at < 655) || (at >= 1000 && at < 1600) || (at >= 2000 && (seed >> 16) % 5 == 0);

            stored.push_back (marked ? (Byte) 0x55 : (Byte) 0xD5);
        }

        for (Byte encoding : { CaptureMarks::kBits, CaptureMarks::kRuns })
        {
            std::vector<Byte>  encoded { encoding };
            std::vector<Byte>  bytes (kBytes, 0xD5);
            size_t             at = 0;

            if (encoding == CaptureMarks::kBits)
            {
                CaptureMarks::EncodeBits (stored, encoded);
            }
            else
            {
                CaptureMarks::EncodeRuns (stored, encoded);
            }

            Assert::IsTrue (CaptureMarks::Apply (encoded, CaptureMarks::kRunsVersion, at, bytes), std::format (L"encoding {}", encoding).c_str());
            Assert::IsTrue (bytes == stored, std::format (L"encoding {}", encoding).c_str());
            Assert::AreEqual (encoded.size(), at, L"every byte of the marks read");

            encoded.pop_back();
            at = 0;

            Assert::IsFalse (CaptureMarks::Apply (encoded, CaptureMarks::kRunsVersion, at, bytes), std::format (L"encoding {}, short", encoding).c_str());
        }
    }


    //  The module fits below the loop's copies, which capbuild writes from
    //  CAPCODE.
    TEST_METHOD (TheCaptureModule_FitsBelowItsLoopsCopies)
    {
        static constexpr size_t  kRoom = 0x5590 - 0x5000;

        std::vector<Byte>  module;
        std::string        errors;
        HRESULT            hr     = S_OK;



        for (LinkChip chip : { LinkChip::Acia, LinkChip::W5100, LinkChip::Cassette, LinkChip::Network })
        {
            for (bool faults : { false, true })
            {
                hr = LinkProgram::AssembleModule (LinkProgram::GetCaptureModuleSource(), module, errors, chip, faults);
                Assert::IsTrue (SUCCEEDED (hr), TextEncoding::NarrowToWide (errors).c_str());

                Logger::WriteMessage (std::format ("chip {}, faults {}: {} bytes\n", (int) chip, faults, module.size()).c_str());
                Assert::IsTrue (module.size() <= kRoom, std::format (L"chip {}, faults {}: {} bytes", (int) chip, faults, module.size()).c_str());
            }
        }
    }


    //  The timed loops of msfind, msstep, and the player stay in one page in
    //  every build, so none of their branches costs a cycle more. Their spans
    //  are MSSPAN and STEPSPAN in Measure.s, and PLAYSPAN in Program.s. The
    //  capture's cpstep is the same, to cpphase's end, with no span in
    //  Capture.s: there is no room there to align it.
    //  Each build has its tests, so that no one test assembles them all.
    static void  AssertPlayerAndMeasureInOnePage (LinkChip chip)
    {
        std::unordered_map<std::string, Word>  symbols;
        std::unordered_map<std::string, Word>  measure;
        std::vector<Byte>                      module;
        std::string                            errors;
        HRESULT                                hr      = S_OK;



        hr = LinkProgram::GetProgramSymbols (chip, symbols);
        Assert::IsTrue (SUCCEEDED (hr));

        hr = LinkProgram::AssembleModule (LinkProgram::GetMeasureModuleSource(), module, errors, chip, false, &measure);
        Assert::IsTrue (SUCCEEDED (hr), TextEncoding::NarrowToWide (errors).c_str());

        Assert::AreEqual (measure["msover"] - measure["msfind"], (int) measure["MSSPAN"], L"MSSPAN is msfind's bytes to msover");
        Assert::AreEqual (measure["msstend"] - measure["msstep"], (int) measure["STEPSPAN"], L"STEPSPAN is the bytes from msstep to msdelay's end");
        Assert::AreEqual (measure["msstep"] >> 8, (measure["msstend"] - 1) >> 8, std::format (L"chip {}: msstep is in one page", (int) chip).c_str());
        Assert::AreEqual (symbols["dly12"] + 1 - symbols["play"], (int) symbols["PLAYSPAN"], L"PLAYSPAN is the player's bytes to dly12's end");
        Assert::AreEqual (measure["msfind"] >> 8, (measure["msover"] - 1) >> 8, std::format (L"chip {}: msfind is in one page", (int) chip).c_str());
        Assert::AreEqual (symbols["play"] >> 8, symbols["dly12"] >> 8, std::format (L"chip {}: the player is in one page", (int) chip).c_str());
    }


    //  The raw write's search for a marker, rfind to its end, and its waits
    //  between arcs, rgap to the last wait's end. RFSPAN and RGSPAN in
    //  RawWrite.s are their spans.
    static void  AssertRawWriteLoopsInOnePage (LinkChip chip)
    {
        std::unordered_map<std::string, Word>  raw;
        std::vector<Byte>                      module;
        std::string                            errors;
        HRESULT                                hr     = S_OK;



        hr = LinkProgram::AssembleModule (LinkProgram::GetRawWriteModuleSource(), module, errors, chip, false, &raw);
        Assert::IsTrue (SUCCEEDED (hr), TextEncoding::NarrowToWide (errors).c_str());

        Assert::IsTrue   (raw["rplay"]   > raw["rfind"], L"the marker's search");
        Assert::IsTrue   (raw["rgwrite"] > raw["rgap"],  L"the waits");
        Assert::AreEqual (raw["rfind"] >> 8, (raw["rplay"] - 1) >> 8, std::format (L"chip {}: rfind, at ${:04X} to ${:04X}, is in one page", (int) chip, raw["rfind"], raw["rplay"]).c_str());
        Assert::AreEqual (raw["rgap"] >> 8, raw["rgwrite"] >> 8, std::format (L"chip {}: rgap, at ${:04X} to ${:04X}, is in one page", (int) chip, raw["rgap"], raw["rgwrite"]).c_str());
        Assert::AreEqual (raw["rplay"] - raw["rfind"], (int) raw["RFSPAN"], L"RFSPAN is rfind's bytes to rplay");
        Assert::AreEqual (raw["rgwrite"] + 1 - raw["rgap"], (int) raw["RGSPAN"], L"RGSPAN is rgap's bytes to rgwrite's first");
        Assert::IsTrue   (LinkProgram::kModuleAddress + module.size() <= raw["NBUF"], std::format (L"chip {}: {} bytes end below the stream", (int) chip, module.size()).c_str());
    }


    static void  AssertCaptureStepInOnePage (LinkChip chip)
    {
        std::vector<Byte>  module;
        std::string        errors;
        HRESULT            hr     = S_OK;



        for (const std::string & source : { LinkProgram::GetCaptureModuleSource(), LinkProgram::GetCaptureCardModuleSource() })
        {
            std::unordered_map<std::string, Word>  capture;

            hr = LinkProgram::AssembleModule (source, module, errors, chip, false, &capture);
            Assert::IsTrue (SUCCEEDED (hr), TextEncoding::NarrowToWide (errors).c_str());

            Assert::IsTrue   (capture["cphasend"] > capture["cpstep"], L"the capture's step");
            Assert::AreEqual (capture["cpstep"] >> 8, (capture["cphasend"] - 1) >> 8, std::format (L"chip {}: cpstep, at ${:04X} to ${:04X}, is in one page", (int) chip, capture["cpstep"], capture["cphasend"]).c_str());
        }
    }


    TEST_METHOD (TheTimedLoops_StayInOnePage_Acia)              { AssertPlayerAndMeasureInOnePage (LinkChip::Acia); }
    TEST_METHOD (TheTimedLoops_StayInOnePage_W5100)             { AssertPlayerAndMeasureInOnePage (LinkChip::W5100); }
    TEST_METHOD (TheTimedLoops_StayInOnePage_Cassette)          { AssertPlayerAndMeasureInOnePage (LinkChip::Cassette); }
    TEST_METHOD (TheTimedLoops_StayInOnePage_Network)           { AssertPlayerAndMeasureInOnePage (LinkChip::Network); }
    TEST_METHOD (TheCapturesTimedStep_StaysInOnePage_Acia)      { AssertCaptureStepInOnePage (LinkChip::Acia); }
    TEST_METHOD (TheCapturesTimedStep_StaysInOnePage_W5100)     { AssertCaptureStepInOnePage (LinkChip::W5100); }
    TEST_METHOD (TheCapturesTimedStep_StaysInOnePage_Cassette)  { AssertCaptureStepInOnePage (LinkChip::Cassette); }
    TEST_METHOD (TheCapturesTimedStep_StaysInOnePage_Network)   { AssertCaptureStepInOnePage (LinkChip::Network); }
    TEST_METHOD (ARawWritesTimedLoops_StayInOnePage_Acia)      { AssertRawWriteLoopsInOnePage (LinkChip::Acia); }
    TEST_METHOD (ARawWritesTimedLoops_StayInOnePage_W5100)     { AssertRawWriteLoopsInOnePage (LinkChip::W5100); }
    TEST_METHOD (ARawWritesTimedLoops_StayInOnePage_Cassette)  { AssertRawWriteLoopsInOnePage (LinkChip::Cassette); }
    TEST_METHOD (ARawWritesTimedLoops_StayInOnePage_Network)   { AssertRawWriteLoopsInOnePage (LinkChip::Network); }


    //  Every build of the program ends below PAGEBUF, the page sendpage sends
    //  a module's data from.
    TEST_METHOD (TheProgram_EndsBelowItsPageBuffer)
    {
        static constexpr size_t  kPageBuffer = 0x3800;

        std::vector<Byte>  program;
        std::string        errors;
        HRESULT            hr     = S_OK;



        for (LinkChip chip : { LinkChip::Acia, LinkChip::W5100, LinkChip::Cassette, LinkChip::Network })
        {
            for (bool faults : { false, true })
            {
                hr = LinkProgram::AssembleProgram (program, errors, chip, faults);
                Assert::IsTrue (SUCCEEDED (hr), TextEncoding::NarrowToWide (errors).c_str());

                Logger::WriteMessage (std::format ("chip {}, faults {}: ends at ${:04X}\n", (int) chip, faults, LinkProgram::kProgramAddress + program.size()).c_str());
                Assert::IsTrue (LinkProgram::kProgramAddress + program.size() <= kPageBuffer, std::format (L"chip {}, faults {}", (int) chip, faults).c_str());
            }
        }
    }


    //  A track of disk bytes with a C0 in it, as a read at a write splice
    //  has, built into a WOZ: no run of zero bits is longer than the three
    //  a controller reads reliably.
    TEST_METHOD (ASpliceByte_IsWrittenWithNoLongRunOfZeros)
    {
        static constexpr size_t  kRevolution = 6000;
        static constexpr size_t  kReadBytes  = 14000;
        static constexpr size_t  kMaxZeros   = 3;

        std::vector<Byte>                        revolution;
        std::vector<CassoLinkCapture::Position>  positions (1);
        CassoLinkCapture::Result                 result;
        DiskImage                                image;
        uint32_t                                 seed    = 12345;
        size_t                                   run     = 0;
        size_t                                   longest = 0;



        for (size_t at = 0; at < kRevolution; at++)
        {
            seed = seed * 1103515245u + 12345u;
            revolution.push_back (s_kDiskBytes[(seed >> 16) % std::size (s_kDiskBytes)]);
        }

        revolution[kRevolution / 2] = 0xC0;

        for (Byte delay : CassoLinkCapture::kWholeDelays)
        {
            std::vector<Byte>  read;

            for (size_t at = 0; at < kReadBytes; at++)
            {
                read.push_back (revolution[at % kRevolution]);
            }

            positions[0].reads.push_back (read);
            positions[0].delays.push_back (delay);
        }

        AssertSucceeded (CassoLinkCapture::BuildWoz (positions, 0, "2026-11-12T00:00:00Z", 1, result));
        AssertSucceeded (WozLoader::Load (result.woz, image));

        int  slot = image.ResolveQuarterTrack (0);

        Assert::IsTrue (image.GetTrackBitCount (slot) > 0, L"Track 0 has a stream");

        for (size_t at = 0; at < image.GetTrackBitCount (slot); at++)
        {
            run     = image.ReadBit (slot, at) != 0 ? 0 : run + 1;
            longest = std::max (longest, run);
        }

        Assert::IsTrue (longest <= kMaxZeros);
    }


    //  A track whose address fields end in a checksum of $FF, read with
    //  its sync bytes marked as two zero bits follow them: the sync bytes
    //  are written with two zero bits, and the checksum's FF FF with none,
    //  so a read of the field doesn't read an FF twice.
    TEST_METHOD (AnAddressFieldsFFs_AreWrittenWithNoZeroBits)
    {
        static constexpr size_t  kSectors   = 16;
        static constexpr size_t  kSyncs     = 6;
        static constexpr size_t  kDataBytes = 343;
        static constexpr size_t  kReadBytes = 14000;
        static constexpr Byte    kMarked    = 0x7F;

        std::vector<Byte>                        revolution;
        std::vector<bool>                        sync;
        std::vector<CassoLinkCapture::Position>  positions (1);
        CassoLinkCapture::Result                 result;
        DiskImage                                image;
        std::vector<std::pair<Byte, size_t>>     framed;
        uint32_t                                 seed    = 12345;
        size_t                                   checked = 0;



        auto  add = [&revolution, &sync] (std::initializer_list<Byte> values, bool isSync)
        {
            for (Byte value : values)
            {
                revolution.push_back (value);
                sync.push_back (isSync);
            }
        };

        for (size_t sector = 0; sector < kSectors; sector++)
        {
            for (size_t each = 0; each < kSyncs; each++)
            {
                add ({ 0xFF }, true);
            }

            add ({ 0xD5, 0xAA, 0x96, 0xFF, 0xFE, 0xAA, 0xAA, (Byte) (0xAA | (sector >> 1)), (Byte) (0xAA | sector), 0xFF, 0xFF, 0xDE, 0xAA, 0xEB }, false);

            for (size_t each = 0; each < kSyncs; each++)
            {
                add ({ 0xFF }, true);
            }

            add ({ 0xD5, 0xAA, 0xAD }, false);

            for (size_t each = 0; each < kDataBytes; each++)
            {
                seed = seed * 1103515245u + 12345u;
                add ({ s_kDiskBytes[(seed >> 16) % (std::size (s_kDiskBytes) - 1)] }, false);
            }

            add ({ 0xDE, 0xAA, 0xEB }, false);
        }

        for (Byte delay : CassoLinkCapture::kWholeDelays)
        {
            std::vector<Byte>  read;

            for (size_t at = 0; at < kReadBytes; at++)
            {
                size_t  in = at % revolution.size();

                read.push_back ((delay == 1 && sync[in]) ? kMarked : revolution[in]);
            }

            positions[0].reads.push_back (read);
            positions[0].delays.push_back (delay);
        }

        AssertSucceeded (CassoLinkCapture::BuildWoz (positions, 0, "2026-11-12T00:00:00Z", 1, result));
        AssertSucceeded (WozLoader::Load (result.woz, image));

        int     slot  = image.ResolveQuarterTrack (0);
        size_t  count = image.GetTrackBitCount (slot);
        size_t  at    = 0;

        while (at < count && image.ReadBit (slot, at) == 0)
        {
            at++;
        }

        while (at + 8 <= count)
        {
            Byte    value = 0;
            size_t  zeros = 0;

            for (int bit = 0; bit < 8; bit++)
            {
                value = (Byte) ((value << 1) | image.ReadBit (slot, at++));
            }

            while (at < count && image.ReadBit (slot, at) == 0)
            {
                zeros++;
                at++;
            }

            framed.push_back ({ value, zeros });
        }

        for (size_t each = 1; each + 11 < framed.size(); each++)
        {
            if (framed[each].first == 0xD5 && framed[each + 1].first == 0xAA && framed[each + 2].first == 0x96)
            {
                Assert::IsTrue (framed[each - 1].second >= 2, L"The sync byte before the field");
                Assert::AreEqual ((size_t) 0, framed[each + 9].second,  L"The checksum's first FF");
                Assert::AreEqual ((size_t) 0, framed[each + 10].second, L"The checksum's second FF");
                checked++;
            }
        }

        Assert::IsTrue (checked > 0, L"The track has address fields");
    }


    //  A track with Ultima IV's D7 AA 96 address fields, each after a data
    //  field whose last nibbles are DD, a checksum, DE AA EB and sync bytes,
    //  which pass for an address field ending at the D7. Every read at 8
    //  cycles marks the D7, as a //c can by chance: the field is written with
    //  no zero bits inside it, so a read of the field doesn't read a byte twice.
    TEST_METHOD (AnAddressFieldsMarkedBytes_AreWrittenWithNoZeroBits)
    {
        static constexpr size_t  kSectors   = 16;
        static constexpr size_t  kSyncs     = 6;
        static constexpr size_t  kDataBytes = 343;
        static constexpr size_t  kReadBytes = 14000;
        static constexpr size_t  kFieldSize = 11;

        std::vector<Byte>                        revolution;
        std::vector<bool>                        marked;
        std::vector<CassoLinkCapture::Position>  positions (1);
        CassoLinkCapture::Result                 result;
        DiskImage                                image;
        std::vector<std::pair<Byte, size_t>>     framed;
        uint32_t                                 seed    = 12345;
        size_t                                   checked = 0;



        auto  add = [&revolution, &marked] (std::initializer_list<Byte> values, bool isMarked)
        {
            for (Byte value : values)
            {
                revolution.push_back (value);
                marked.push_back (isMarked);
            }
        };

        for (size_t sector = 0; sector < kSectors; sector++)
        {
            for (size_t each = 0; each < kSyncs; each++)
            {
                add ({ 0xFF }, false);
            }

            add ({ 0xD7 }, true);
            add ({ 0xAA, 0x96, 0xAA, 0xAA, 0xAB, 0xBA, (Byte) (0xAA | (sector >> 1)), (Byte) (0xAA | sector) }, false);
            add ({ (Byte) (0xAA | ((0x12 ^ sector) >> 1)), (Byte) (0xAA | (0x12 ^ sector)) }, false);
            add ({ 0xDE, 0xAA, 0xEB }, false);

            for (size_t each = 0; each < kSyncs; each++)
            {
                add ({ 0xFF }, false);
            }

            add ({ 0xD5, 0xAA, 0xAD }, false);

            for (size_t each = 0; each + 2 < kDataBytes; each++)
            {
                seed = seed * 1103515245u + 12345u;
                add ({ s_kDiskBytes[(seed >> 16) % (std::size (s_kDiskBytes) - 1)] }, false);
            }

            add ({ 0xDD, 0xAB, 0xDE, 0xAA, 0xEB }, false);
        }

        for (Byte delay : CassoLinkCapture::kWholeDelays)
        {
            std::vector<Byte>  read;

            for (size_t at = 0; at < kReadBytes; at++)
            {
                size_t  in = at % revolution.size();

                read.push_back ((delay == 0 && marked[in]) ? (Byte) (revolution[in] & 0x7F) : revolution[in]);
            }

            positions[0].reads.push_back (read);
            positions[0].delays.push_back (delay);
        }

        AssertSucceeded (CassoLinkCapture::BuildWoz (positions, 0, "2026-11-23T00:00:00Z", 1, result));
        AssertSucceeded (WozLoader::Load (result.woz, image));

        int     slot  = image.ResolveQuarterTrack (0);
        size_t  count = image.GetTrackBitCount (slot);
        size_t  at    = 0;

        while (at < count && image.ReadBit (slot, at) == 0)
        {
            at++;
        }

        while (at + 8 <= count)
        {
            Byte    value = 0;
            size_t  zeros = 0;

            for (int bit = 0; bit < 8; bit++)
            {
                value = (Byte) ((value << 1) | image.ReadBit (slot, at++));
            }

            while (at < count && image.ReadBit (slot, at) == 0)
            {
                zeros++;
                at++;
            }

            framed.push_back ({ value, zeros });
        }

        for (size_t each = 0; each + kFieldSize < framed.size(); each++)
        {
            if (framed[each].first == 0xD7 && framed[each + 1].first == 0xAA && framed[each + 2].first == 0x96)
            {
                for (size_t k = 0; k < kFieldSize; k++)
                {
                    Assert::AreEqual ((size_t) 0, framed[each + k].second, L"Zero bits inside the address field");
                }

                checked++;
            }
        }

        Assert::IsTrue (checked > 0, L"The track has address fields");
    }


    //  A track as Karateka's track 27 is: sync bytes, then one long field of
    //  pages that each end in a B7 followed by one zero bit, read as a //c's
    //  IWM marks bytes. At 8 cycles it marks a byte with no zero bits after
    //  it one time in ten, the B7 four times in five, and the sync bytes
    //  nearly always. At 10 cycles it marks the B7 three times in eight and
    //  a byte with no zero bits never, but for one catch of every 500th
    //  byte here. Every B7 is written with a zero bit after it, and no other
    //  byte of the field is.
    TEST_METHOD (AZeroBitTracksMarkedBytes_AreWrittenWithAZeroBit)
    {
        static constexpr size_t  kSyncs     = 40;
        static constexpr size_t  kPages     = 11;
        static constexpr size_t  kPageBytes = 512;
        static constexpr size_t  kReadBytes = 12000;
        static constexpr int     kReads     = CassoLinkCapture::kWholeReads + 2 * CassoLinkCapture::kZeroBitReads;
        static constexpr size_t  kStrayStep = 500;

        std::vector<Byte>                        revolution;
        std::vector<int>                         share8;
        std::vector<int>                         share12;
        std::vector<int>                         share10;
        std::vector<CassoLinkCapture::Position>  positions (1);
        CassoLinkCapture::Result                 result;
        DiskImage                                image;
        std::vector<std::pair<Byte, size_t>>     framed;
        uint32_t                                 seed    = 4321;
        size_t                                   ends    = 0;
        int                                      stray   = 0;



        auto  next = [&seed] () { seed = seed * 1103515245u + 12345u; return (int) ((seed >> 16) % 100); };

        auto  add = [&revolution, &share8, &share12, &share10] (Byte value, int at8, int at12, int at10)
        {
            revolution.push_back (value);
            share8.push_back (at8);
            share12.push_back (at12);
            share10.push_back (at10);
        };

        for (size_t each = 0; each < kSyncs; each++)
        {
            add (0xFF, 98, 56, 94);
        }

        add (0xAF, 10, 0, 0);
        add (0xB5, 10, 0, 0);
        add (0xB6, 10, 0, 0);

        for (size_t page = 0; page < kPages; page++)
        {
            for (size_t each = 0; each < kPageBytes; each++)
            {
                seed = seed * 1103515245u + 12345u;
                add (s_kDiskBytes[(seed >> 16) % (std::size (s_kDiskBytes) - 1)], 10, 0, 0);
            }

            add (0xB7, 80, 10, 38);
        }

        for (int each = 0; each < kReads; each++)
        {
            bool               zeroBits = each >= CassoLinkCapture::kWholeReads;
            Byte               delay    = (each < CassoLinkCapture::kWholeReads) ? CassoLinkCapture::kWholeDelays[each] : CassoLinkCapture::kZeroBitDelay;
            std::vector<Byte>  read;

            for (size_t at = 0; at < kReadBytes; at++)
            {
                size_t  in     = at % revolution.size();
                bool    stray  = each == CassoLinkCapture::kWholeReads && at < revolution.size() && in % kStrayStep == kStrayStep / 2;
                bool    marked = stray || next() < (zeroBits ? share10[in] : (delay == 0 ? share8[in] : share12[in]));

                read.push_back (marked ? (Byte) (revolution[in] & 0x7F) : revolution[in]);
            }

            positions[0].reads.push_back (read);
            positions[0].delays.push_back (delay);
        }

        AssertSucceeded (CassoLinkCapture::BuildWoz (positions, 0, "2026-11-27T00:00:00Z", 1, result));
        AssertSucceeded (WozLoader::Load (result.woz, image));

        int     slot  = image.ResolveQuarterTrack (0);
        size_t  count = image.GetTrackBitCount (slot);
        size_t  at    = 0;

        while (at < count && image.ReadBit (slot, at) == 0)
        {
            at++;
        }

        while (at + 8 <= count)
        {
            Byte    value = 0;
            size_t  zeros = 0;

            for (int bit = 0; bit < 8; bit++)
            {
                value = (Byte) ((value << 1) | image.ReadBit (slot, at++));
            }

            while (at < count && image.ReadBit (slot, at) == 0)
            {
                zeros++;
                at++;
            }

            framed.push_back ({ value, zeros });
        }

        for (const auto & [value, zeros] : framed)
        {
            ends  += (value == 0xB7 && zeros > 0) ? 1 : 0;
            stray += (value != 0xB7 && value != 0xFF && zeros > 0) ? 1 : 0;
        }

        Assert::AreEqual (kPages, ends, L"Every B7 is written with a zero bit after it");
        Assert::AreEqual (0, stray, L"No other byte of the field is");
    }


    //  A track with reads at 10 cycles has its bytes counted from them, inside
    //  an address field and after one too. Each page here ends in a field
    //  that passes for an address field. Every read at 8 cycles marks the
    //  first byte of its ending, as a //c can by chance, and no read at 10
    //  does: the byte is written with no zero bits. The field's AE is
    //  followed by one zero bit and marked as the B7 of Karateka's track 27
    //  is: it is written with one.
    TEST_METHOD (AZeroBitTracksAddressFields_AreCountedFromTheReadsAt10Cycles)
    {
        static constexpr size_t  kSyncs     = 40;
        static constexpr size_t  kPages     = 11;
        static constexpr size_t  kPageBytes = 500;
        static constexpr size_t  kReadBytes = 12000;
        static constexpr int     kReads     = CassoLinkCapture::kWholeReads + 2 * CassoLinkCapture::kZeroBitReads;
        static constexpr size_t  kZeroAt    = 5;
        static constexpr size_t  kEndingAt  = 11;

        std::vector<Byte>                        revolution;
        std::vector<int>                         share8;
        std::vector<int>                         share12;
        std::vector<int>                         share10;
        std::vector<CassoLinkCapture::Position>  positions (1);
        CassoLinkCapture::Result                 result;
        std::vector<std::pair<Byte, size_t>>     framed;
        uint32_t                                 seed    = 9876;
        size_t                                   fields  = 0;



        auto  next = [&seed] () { seed = seed * 1103515245u + 12345u; return (int) ((seed >> 16) % 100); };

        auto  add = [&revolution, &share8, &share12, &share10] (Byte value, int at8, int at12, int at10)
        {
            revolution.push_back (value);
            share8.push_back (at8);
            share12.push_back (at12);
            share10.push_back (at10);
        };

        for (size_t each = 0; each < kSyncs; each++)
        {
            add (0xFF, 98, 56, 94);
        }

        for (size_t page = 0; page < kPages; page++)
        {
            for (size_t each = 0; each < kPageBytes; each++)
            {
                seed = seed * 1103515245u + 12345u;
                add (s_kDiskBytes[(seed >> 16) % (std::size (s_kDiskBytes) - 1)], 10, 0, 0);
            }

            for (Byte value : { 0xD5, 0xAA, 0xBE, 0xAA, 0xAB })
            {
                add (value, 10, 0, 0);
            }

            add (0xAE, 80, 10, 38);

            for (Byte value : { 0xAF, 0xBA, 0xBB, 0xBE, 0xEA })
            {
                add (value, 10, 0, 0);
            }

            add (0xED, 100, 0, 0);
            add (0xEC, 10, 0, 0);
        }

        for (int each = 0; each < kReads; each++)
        {
            bool               zeroBits = each >= CassoLinkCapture::kWholeReads;
            Byte               delay    = (each < CassoLinkCapture::kWholeReads) ? CassoLinkCapture::kWholeDelays[each] : CassoLinkCapture::kZeroBitDelay;
            std::vector<Byte>  read;

            for (size_t at = 0; at < kReadBytes; at++)
            {
                size_t  in     = at % revolution.size();
                bool    marked = next() < (zeroBits ? share10[in] : (delay == 0 ? share8[in] : share12[in]));

                read.push_back (marked ? (Byte) (revolution[in] & 0x7F) : revolution[in]);
            }

            positions[0].reads.push_back (read);
            positions[0].delays.push_back (delay);
        }

        AssertSucceeded (CassoLinkCapture::BuildWoz (positions, 0, "2026-11-27T00:00:00Z", 1, result));

        framed = FrameTrack (result.woz);

        for (size_t each = 0; each + kEndingAt < framed.size(); each++)
        {
            if (framed[each].first == 0xD5 && framed[each + 1].first == 0xAA && framed[each + 2].first == 0xBE && framed[each + kEndingAt].first == 0xED)
            {
                Assert::AreEqual ((size_t) 1, framed[each + kZeroAt].second, L"The AE is written with its zero bit");
                Assert::AreEqual ((size_t) 0, framed[each + kEndingAt].second, L"The ending's byte is written with no zero bits");

                fields++;
            }
        }

        Assert::AreEqual (kPages, fields, L"Every field is checked");
    }


    //  A track of pages that each end in a run of kSyncRun FF, read as a //c's
    //  IWM marks bytes, with `zeroBitReads` reads at 10 cycles. The run's last
    //  byte and the byte at kPlainInRun are plain FF, which the reads mark as
    //  they mark a byte with no zero bits after it; the others are sync bytes.
    static constexpr size_t  kSyncRun    = 8;
    static constexpr size_t  kPlainInRun = 3;

    static CassoLinkCapture::Position  MakeSyncRunPosition (int zeroBitReads)
    {
        static constexpr size_t  kSyncs     = 40;
        static constexpr size_t  kPages     = 11;
        static constexpr size_t  kPageBytes = 500;
        static constexpr size_t  kReadBytes = 12000;

        std::vector<Byte>           revolution;
        std::vector<int>            share8;
        std::vector<int>            share12;
        std::vector<int>            share10;
        CassoLinkCapture::Position  position;
        uint32_t                    seed     = 2468;



        auto  next = [&seed] () { seed = seed * 1103515245u + 12345u; return (int) ((seed >> 16) % 100); };

        auto  add = [&revolution, &share8, &share12, &share10] (Byte value, int at8, int at12, int at10)
        {
            revolution.push_back (value);
            share8.push_back (at8);
            share12.push_back (at12);
            share10.push_back (at10);
        };

        for (size_t each = 0; each < kSyncs; each++)
        {
            add (0xFF, 98, 56, 94);
        }

        for (size_t page = 0; page < kPages; page++)
        {
            for (size_t each = 0; each < kPageBytes; each++)
            {
                seed = seed * 1103515245u + 12345u;
                add (s_kDiskBytes[(seed >> 16) % (std::size (s_kDiskBytes) - 1)], 10, 0, 0);
            }

            for (size_t each = 0; each < kSyncRun; each++)
            {
                bool  plain = each == kPlainInRun || each == kSyncRun - 1;

                add (0xFF, plain ? 10 : 98, plain ? 0 : 56, plain ? 0 : 94);
            }
        }

        for (int each = 0; each < CassoLinkCapture::kWholeReads + zeroBitReads; each++)
        {
            bool               zeroBits = each >= CassoLinkCapture::kWholeReads;
            Byte               delay    = (each < CassoLinkCapture::kWholeReads) ? CassoLinkCapture::kWholeDelays[each] : CassoLinkCapture::kZeroBitDelay;
            std::vector<Byte>  read;

            for (size_t at = 0; at < kReadBytes; at++)
            {
                size_t  in     = at % revolution.size();
                bool    marked = next() < (zeroBits ? share10[in] : (delay == 0 ? share8[in] : share12[in]));

                read.push_back (marked ? (Byte) (revolution[in] & 0x7F) : revolution[in]);
            }

            position.reads.push_back (read);
            position.delays.push_back (delay);
        }

        return position;
    }


    //  The zero bits after each byte of each run of kSyncRun FF in a WOZ's
    //  track 0.
    static std::vector<std::vector<size_t>>  GetSyncRunZeros (const std::vector<Byte> & woz)
    {
        std::vector<std::pair<Byte, size_t>>  framed = FrameTrack (woz);
        std::vector<std::vector<size_t>>      runs;
        size_t                                at     = 0;



        while (at < framed.size())
        {
            size_t  end = at;

            while (end < framed.size() && framed[end].first == 0xFF)
            {
                end++;
            }

            if (end - at == kSyncRun && end < framed.size())
            {
                runs.emplace_back();

                for (size_t each = at; each < end; each++)
                {
                    runs.back().push_back (framed[each].second);
                }
            }

            at = std::max (end, at + 1);
        }

        return runs;
    }


    //  A plain FF in a run of sync bytes, as the last byte before a field
    //  often is, is written with no zero bits after it when its reads at 10
    //  cycles mark it as a byte with none, wherever it is in the run. The
    //  run's sync bytes are written with two.
    TEST_METHOD (ASyncRunsPlainFFs_AreWrittenWithNoZeroBits)
    {
        static constexpr size_t  kPages = 11;

        CassoLinkCapture::Result          result;
        std::vector<std::vector<size_t>>  runs;



        AssertSucceeded (CassoLinkCapture::BuildWoz ({ MakeSyncRunPosition (2 * CassoLinkCapture::kZeroBitReads) }, 0, "2026-12-12T00:00:00Z", 1, result));

        runs = GetSyncRunZeros (result.woz);

        //  The track's start can split one run.
        Assert::IsTrue (runs.size() + 1 >= kPages, L"Every page's run is in the track");

        for (const std::vector<size_t> & run : runs)
        {
            for (size_t each = 0; each < kSyncRun; each++)
            {
                bool  plain = each == kPlainInRun || each == kSyncRun - 1;

                Assert::AreEqual (plain ? (size_t) 0 : (size_t) 2, run[each], std::format (L"Byte {} of the run", each).c_str());
            }
        }
    }


    //  With fewer than kZeroBitReads catches at 10 cycles, a plain FF in a run
    //  of sync bytes is counted with the run, and written with its two zero bits.
    TEST_METHOD (ASyncRunsPlainFF_WithFewReadsAt10Cycles_IsCountedWithTheRun)
    {
        static constexpr int  kFewReads = 2;

        CassoLinkCapture::Result          result;
        std::vector<std::vector<size_t>>  runs;



        AssertSucceeded (CassoLinkCapture::BuildWoz ({ MakeSyncRunPosition (kFewReads) }, 0, "2026-12-12T00:00:00Z", 1, result));

        runs = GetSyncRunZeros (result.woz);

        Assert::IsFalse (runs.empty(), L"The track has the runs");

        for (const std::vector<size_t> & run : runs)
        {
            Assert::AreEqual ((size_t) 2, run[kSyncRun - 1], L"The run's last byte has two zero bits");
        }
    }


    //  The cutoff between one zero bit and two is where a share is as likely
    //  from either, for the sync bytes' share, clamped from 0.6 to 0.85. A
    //  sync share under 0.8 is not a two-zero-bit share, and the cutoff is 0.7.
    TEST_METHOD (TheTwoZeroBitCutoff_FollowsTheSyncBytesShare)
    {
        static constexpr double  kCatches   = 1000.0;
        static constexpr double  kTolerance = 0.005;

        auto  cutoff = [] (double share) { return CassoLinkCapture::GetTwoZeroBitCutoff (share * kCatches, kCatches); };



        Assert::AreEqual (0.819, cutoff (0.99), kTolerance, L"An emulated //c's share");
        Assert::AreEqual (0.708, cutoff (0.92), kTolerance, L"A real //c's share");
        Assert::AreEqual (0.648, cutoff (0.85), kTolerance, L"An emulated //e's share");
        Assert::AreEqual (cutoff (0.99), cutoff (1.0), kTolerance, L"A share over 0.99 counts as 0.99");
        Assert::AreEqual (0.613, cutoff (0.8), kTolerance, L"A share of 0.8");
        Assert::AreEqual (0.7, cutoff (0.79), kTolerance, L"A share under 0.8");
        Assert::AreEqual (0.7, cutoff (0.3), kTolerance, L"A share under a one-zero-bit byte's");
    }


    //  With too few catches of the sync bytes, the cutoff is 0.7.
    TEST_METHOD (TheTwoZeroBitCutoff_WithFewSyncCatches_Is07)
    {
        static constexpr double  kFewCatches = 100.0;
        static constexpr double  kTolerance  = 1e-9;



        Assert::AreEqual (0.7, CassoLinkCapture::GetTwoZeroBitCutoff (kFewCatches, kFewCatches),     kTolerance, L"Every catch marked");
        Assert::AreEqual (0.7, CassoLinkCapture::GetTwoZeroBitCutoff (0.0, 0.0),                     kTolerance, L"No catches");
    }


    //  A share within 0.05 of the cutoff is unsure, and one farther off isn't.
    TEST_METHOD (AShareNearTheCutoff_IsUnsure)
    {
        static constexpr double  kCutoff = 0.7;
        static constexpr int     kReads  = 20;



        Assert::IsTrue  (CassoLinkCapture::IsShareNearCutoff (14, kReads, kCutoff), L"At the cutoff");
        Assert::IsTrue  (CassoLinkCapture::IsShareNearCutoff (13, kReads, kCutoff), L"0.05 under it");
        Assert::IsTrue  (CassoLinkCapture::IsShareNearCutoff (15, kReads, kCutoff), L"0.05 over it");
        Assert::IsFalse (CassoLinkCapture::IsShareNearCutoff (12, kReads, kCutoff), L"0.1 under it");
        Assert::IsFalse (CassoLinkCapture::IsShareNearCutoff (16, kReads, kCutoff), L"0.1 over it");
        Assert::IsFalse (CassoLinkCapture::IsShareNearCutoff (8,  kReads, kCutoff), L"A one-zero-bit byte's share");
        Assert::IsFalse (CassoLinkCapture::IsShareNearCutoff (19, kReads, kCutoff), L"A two-zero-bit byte's share");
    }


    //  A run of 8-bit FF in a sector, as Lode Runner's track 31.5 has, is
    //  data, so FitGap doesn't stretch it to fit the track, even where it is
    //  the longest run because an erase's sync bytes come in runs of 15. A
    //  gap whose last byte has no zero bits is sync bytes, and so is any run
    //  of a stream whose zero bits aren't counted or are all none.
    TEST_METHOD (ARunOfFFInASector_IsData_NotAGap)
    {
        static constexpr size_t  kLength  = 400;
        static constexpr size_t  kDataAt  = 100;
        static constexpr size_t  kDataRun = 32;
        static constexpr size_t  kGapAt   = 380;
        static constexpr size_t  kGapRun  = 15;

        std::vector<Byte>     bytes (kLength, 0xD5);
        std::vector<uint8_t>  zeros (kLength, 0);



        std::fill (bytes.begin() + kDataAt, bytes.begin() + kDataAt + kDataRun, (Byte) 0xFF);

        for (size_t each = 0; each < kGapRun; each++)
        {
            size_t  at = (kGapAt + each) % kLength;

            bytes[at] = 0xFF;
            zeros[at] = each + 1 < kGapRun ? 2 : 0;
        }

        Assert::IsTrue  (CassoLinkCapture::IsDataRun (bytes, zeros, kDataAt, kDataRun), L"A sector's run of 8-bit FF");
        Assert::IsFalse (CassoLinkCapture::IsDataRun (bytes, zeros, kGapAt, kGapRun),   L"An erase's sync run, across the stream's end");
        Assert::IsFalse (CassoLinkCapture::IsDataRun (bytes, {},    kDataAt, kDataRun), L"A stream with no counted zero bits");
        Assert::IsFalse (CassoLinkCapture::IsDataRun (bytes, std::vector<uint8_t> (kLength, 0), kDataAt, kDataRun), L"A stream with no zero bits after any byte");
    }



    //  A noisy track's weak stretches are fitted to the timed revolution
    //  evenly, a bit from each weak byte in turn, as Lode Runner's track 30
    //  needed: its estimate made the track a fifth of a turn too long. The
    //  bits that can't be taken from the weak bytes are left for the gaps.
    TEST_METHOD (WeakStretches_AreFittedToTheRevolution)
    {
        static constexpr size_t  kLength = 400;
        static constexpr size_t  kFirst  = 100;
        static constexpr size_t  kWeak   = 100;

        std::vector<bool>     weak (kLength, false);
        std::vector<uint8_t>  zeros (kLength, 30);
        ptrdiff_t             missing = -2000;



        std::fill (weak.begin() + kFirst, weak.begin() + kFirst + kWeak, true);

        CassoLinkCapture::FitWeakZeros (weak, zeros, missing);

        Assert::AreEqual ((ptrdiff_t) 0, missing);

        for (size_t at = 0; at < kLength; at++)
        {
            Assert::AreEqual ((uint8_t) (weak[at] ? 10 : 30), zeros[at], L"Each weak byte gives up the same bits; no other byte changes");
        }

        missing = -2000;

        CassoLinkCapture::FitWeakZeros (weak, zeros, missing);

        Assert::AreEqual ((ptrdiff_t) -1000, missing, L"The bits the weak bytes can't give up are left");
        Assert::AreEqual ((uint8_t) 0, zeros[kFirst]);

        missing = 500;

        CassoLinkCapture::FitWeakZeros (weak, zeros, missing);

        Assert::AreEqual ((ptrdiff_t) 0, missing);
        Assert::AreEqual ((uint8_t) 5, zeros[kFirst + kWeak - 1], L"A short track's weak bytes are lengthened evenly");
    }



    //  A half track of a ring reads a sector of the whole track below at the
    //  same angle, so bytes the two share line them up: Lode Runner's 9F was
    //  at 46.0% of track 13 and 31.7% of track 13.5. Filler, which is
    //  everywhere, and bytes that are in the other read twice, aren't used.
    TEST_METHOD (APositionsSharedBytes_LineItUpWithItsWholeTrack)
    {
        static constexpr size_t  kLength  = 6000;
        static constexpr size_t  kSector  = 1024;
        static constexpr size_t  kOtherAt = kLength - 20;

        std::vector<Byte>  whole (kLength, 0xFF);
        std::vector<Byte>  other (kLength, 0xFF);
        std::vector<Byte>  sector (64);
        size_t             inWhole = 0;
        size_t             inOther = 0;



        for (size_t at = 0; at < sector.size(); at++)
        {
            sector[at] = (Byte) (0x96 + at * 3 % 0x60);
        }

        std::copy (sector.begin(), sector.end(), whole.begin() + kSector);

        //  The other read has the sector across its end, and its high bits
        //  clear, as marked bytes have them.
        for (size_t at = 0; at < sector.size(); at++)
        {
            other[(kOtherAt + at) % kLength] = (Byte) (sector[at] & 0x7F);
        }

        Assert::IsTrue (CassoLinkCapture::FindSharedBytes (whole, other, inWhole, inOther));
        Assert::AreEqual ((kOtherAt + inWhole + kLength - kSector) % kLength, inOther, L"The bytes found are the same place in the sector in both");

        std::copy (sector.begin(), sector.end(), other.begin() + 3000);

        Assert::IsFalse (CassoLinkCapture::FindSharedBytes (whole, other, inWhole, inOther), L"Bytes the other read has twice don't line it up");
        Assert::IsFalse (CassoLinkCapture::FindSharedBytes (std::vector<Byte> (kLength, 0xFF), other, inWhole, inOther), L"Filler doesn't");
    }



    //  A captured image's META identifies the Casso build, and the link
    //  program and capture module when the capture ran over the link.
    TEST_METHOD (TheBuildAndLinkVersions_AreFormattedForMeta)
    {
        std::string  build    = CassoLinkCapture::FormatBuild();
        std::string  expected = std::format ("program {}, capture module {}", LinkProgram::kProgramVersion, LinkProgram::kCaptureCardVersion);



        Assert::IsTrue   (build.starts_with (std::string ("Casso ") + VERSION_STRING + " ("), L"The version comes first");
        Assert::IsTrue   (build.ends_with (")") && build.size() > std::string ("Casso " VERSION_STRING " ()").size(), L"Then the commit, in parentheses");
        Assert::AreEqual (expected, CassoLinkCapture::FormatLinkVersions (LinkProgram::kCaptureCardVersion));
        Assert::IsTrue   (CassoLinkCapture::FormatLinkVersions (0).empty(), L"No link versions for an image built from saved reads");
    }


    //  A track as AZeroBitTracksMarkedBytes_AreWrittenWithAZeroBit has, its
    //  sync bytes marked at 10 cycles in `sync10` catches of a hundred and
    //  each of kTargetPages pages' B7 in `target10`.
    static constexpr size_t  kTargetPages = 11;

    static CassoLinkCapture::Position  MakeTargetPosition (int sync10, int target10)
    {
        static constexpr size_t  kSyncs     = 40;
        static constexpr size_t  kPageBytes = 512;
        static constexpr size_t  kReadBytes = 288000;
        static constexpr int     kReads     = CassoLinkCapture::kWholeReads + 2 * CassoLinkCapture::kZeroBitReads;

        std::vector<Byte>                        revolution;
        std::vector<int>                         share8;
        std::vector<int>                         share12;
        std::vector<int>                         share10;
        CassoLinkCapture::Position               position;
        uint32_t                                 seed    = 1357;



        auto  next = [&seed] () { seed = seed * 1103515245u + 12345u; return (int) ((seed >> 16) % 100); };

        auto  add = [&revolution, &share8, &share12, &share10] (Byte value, int at8, int at12, int at10)
        {
            revolution.push_back (value);
            share8.push_back (at8);
            share12.push_back (at12);
            share10.push_back (at10);
        };

        for (size_t each = 0; each < kSyncs; each++)
        {
            add (0xFF, 98, 56, sync10);
        }

        for (size_t page = 0; page < kTargetPages; page++)
        {
            for (size_t each = 0; each < kPageBytes; each++)
            {
                Byte  value = 0;

                seed  = seed * 1103515245u + 12345u;
                value = s_kDiskBytes[(seed >> 16) % (std::size (s_kDiskBytes) - 1)];

                //  The only B7 is the page's last byte.
                add (value == 0xB7 ? (Byte) 0xB6 : value, 10, 0, 0);
            }

            add (0xB7, 80, 10, target10);
        }

        for (int each = 0; each < kReads; each++)
        {
            bool               zeroBits = each >= CassoLinkCapture::kWholeReads;
            Byte               delay    = (each < CassoLinkCapture::kWholeReads) ? CassoLinkCapture::kWholeDelays[each] : CassoLinkCapture::kZeroBitDelay;
            std::vector<Byte>  read;

            for (size_t at = 0; at < kReadBytes; at++)
            {
                size_t  in     = at % revolution.size();
                bool    marked = next() < (zeroBits ? share10[in] : (delay == 0 ? share8[in] : share12[in]));

                read.push_back (marked ? (Byte) (revolution[in] & 0x7F) : revolution[in]);
            }

            position.reads.push_back (read);
            position.delays.push_back (delay);
        }

        return position;
    }


    //  The zero bits after each B7 of MakeTargetPosition's track.
    static std::vector<size_t>  CountTargetZeros (int sync10, int target10)
    {
        CassoLinkCapture::Result  result;
        std::vector<size_t>       zeros;



        AssertSucceeded (CassoLinkCapture::BuildWoz ({ MakeTargetPosition (sync10, target10) }, 0, "2026-12-12T00:00:00Z", 1, result));

        for (const auto & [value, count] : FrameTrack (result.woz))
        {
            if (value == 0xB7)
            {
                zeros.push_back (count);
            }
        }

        Assert::AreEqual (kTargetPages, zeros.size(), L"Every B7 is in the track");
        return zeros;
    }


    //  On a track whose sync bytes are marked at 10 cycles nearly always, as
    //  an emulated //c marks them, a byte marked in 0.72 of its catches there
    //  is followed by one zero bit.
    TEST_METHOD (AByteUnderTheCutoffOfATrackMarkedNearlyAlways_HasOneZeroBit)
    {
        static constexpr int  kSync10   = 99;
        static constexpr int  kTarget10 = 72;



        for (size_t zeros : CountTargetZeros (kSync10, kTarget10))
        {
            Assert::AreEqual ((size_t) 1, zeros, L"The B7 has one zero bit");
        }
    }


    //  On a track whose sync bytes are marked at 10 cycles nearly always, the
    //  cutoff is about 0.82. A B7 marked in 0.82 of its catches there is
    //  within 0.05 of it, and each one adds to the stream's unsure bytes; one
    //  marked in 0.74 of them is 0.08 away, and none does.
    TEST_METHOD (AByteNearTheCutoff_IsUnsure)
    {
        static constexpr int  kSync10 = 99;
        static constexpr int  kNear10 = 82;
        static constexpr int  kFar10  = 74;



        Assert::AreEqual (kTargetPages, CassoLinkCapture::CountUnsure (MakeTargetPosition (kSync10, kNear10)), L"Every B7 near the cutoff is unsure");
        Assert::AreEqual ((size_t) 0,   CassoLinkCapture::CountUnsure (MakeTargetPosition (kSync10, kFar10)),  L"No B7 0.08 from it is");
    }


    //  On a track whose sync bytes are marked at 10 cycles in 0.82 of their
    //  catches, a byte marked in 0.67 of its catches there is followed by two
    //  zero bits.
    TEST_METHOD (AByteOverTheCutoffOfATrackMarkedLessOften_HasTwoZeroBits)
    {
        static constexpr int  kSync10   = 82;
        static constexpr int  kTarget10 = 67;



        for (size_t zeros : CountTargetZeros (kSync10, kTarget10))
        {
            Assert::AreEqual ((size_t) 2, zeros, L"The B7 has two zero bits");
        }
    }


    //  A read has about two turns and a fifth, and only its whole turns are
    //  aligned. A B7 followed by one zero bit, which the reads at 10 cycles
    //  mark only in their last, part turn, is written with its zero bit: a
    //  part turn's marks count too.
    TEST_METHOD (AZeroBitTracksPartTurns_AreCountedToo)
    {
        static constexpr size_t  kSyncs     = 40;
        static constexpr size_t  kPages     = 11;
        static constexpr size_t  kPageBytes = 512;
        static constexpr size_t  kReadBytes = 12000;
        static constexpr int     kReads     = CassoLinkCapture::kWholeReads + 2 * CassoLinkCapture::kZeroBitReads;

        std::vector<Byte>                        revolution;
        std::vector<CassoLinkCapture::Position>  positions (1);
        CassoLinkCapture::Result                 result;
        std::vector<std::pair<Byte, size_t>>     framed;
        uint32_t                                 seed    = 2468;
        size_t                                   target  = 0;
        size_t                                   ends    = 0;



        auto  next = [&seed] () { seed = seed * 1103515245u + 12345u; return (int) ((seed >> 16) % 100); };

        revolution.assign (kSyncs, 0xFF);
        revolution.insert (revolution.end(), { 0xAF, 0xB5, 0xB6 });

        for (size_t page = 0; page < kPages; page++)
        {
            for (size_t each = 0; each < kPageBytes; each++)
            {
                seed = seed * 1103515245u + 12345u;
                revolution.push_back (s_kDiskBytes[(seed >> 16) % (std::size (s_kDiskBytes) - 1)]);
            }

            target = (page == 0) ? revolution.size() : target;
            revolution.push_back (page == 0 ? 0xB7 : 0xB6);
        }

        for (int each = 0; each < kReads; each++)
        {
            bool               zeroBits = each >= CassoLinkCapture::kWholeReads;
            Byte               delay    = (each < CassoLinkCapture::kWholeReads) ? CassoLinkCapture::kWholeDelays[each] : CassoLinkCapture::kZeroBitDelay;
            std::vector<Byte>  read;

            for (size_t at = 0; at < kReadBytes; at++)
            {
                size_t  in     = at % revolution.size();
                bool    sync   = in < kSyncs;
                int     share  = sync ? (zeroBits ? 94 : (delay == 0 ? 98 : 56)) : ((zeroBits || delay != 0) ? 0 : 10);
                bool    marked = next() < share || (zeroBits && in == target && at >= 2 * revolution.size());

                read.push_back (marked ? (Byte) (revolution[in] & 0x7F) : revolution[in]);
            }

            positions[0].reads.push_back (read);
            positions[0].delays.push_back (delay);
        }

        AssertSucceeded (CassoLinkCapture::BuildWoz (positions, 0, "2026-11-27T00:00:00Z", 1, result));

        framed = FrameTrack (result.woz);

        for (const auto & [value, zeros] : framed)
        {
            ends += (value == 0xB7 && zeros == 1) ? 1 : 0;
        }

        Assert::IsTrue (ends >= 1, L"The B7 is written with its zero bit");
    }


    //  A track whose address fields end in AF, as Ultima IV's track 0 does,
    //  with the bytes after it read otherwise on one of three reads, as a
    //  drive that reads a weak stretch steadily does: the bytes after the
    //  ending's first are written weak, so they differ between reads, as a
    //  protection's check requires.
    TEST_METHOD (AProtectedEndingsBytes_ReadOtherwiseOnce_AreWeak)
    {
        static constexpr size_t  kSectors       = 16;
        static constexpr size_t  kSyncs         = 6;
        static constexpr size_t  kDataBytes     = 343;
        static constexpr size_t  kReadBytes     = 14000;
        static constexpr size_t  kTail          = 4;
        static constexpr Byte    kSteady[kTail] = { 0xA4, 0xBF, 0xC8, 0xD3 };
        static constexpr Byte    kOther[kTail]  = { 0xA4, 0x9F, 0xE4, 0xB3 };

        std::vector<Byte>                        revolution;
        std::vector<Byte>                        other;
        std::vector<CassoLinkCapture::Position>  positions (1);
        CassoLinkCapture::Result                 result;
        DiskImage                                image;
        std::vector<Byte>                        framed;
        uint32_t                                 seed    = 12345;
        size_t                                   checked = 0;
        size_t                                   read    = 0;



        auto  add = [&revolution, &other] (std::initializer_list<Byte> values)
        {
            for (Byte value : values)
            {
                revolution.push_back (value);
                other.push_back (value);
            }
        };

        for (size_t sector = 0; sector < kSectors; sector++)
        {
            for (size_t each = 0; each < kSyncs; each++)
            {
                add ({ 0xFF });
            }

            add ({ 0xD5, 0xAA, 0x96, 0xAA, 0xAA, 0xAA, 0xAA, (Byte) (0xAA | (sector >> 1)), (Byte) (0xAA | sector), (Byte) (0xAA | (sector >> 1)), (Byte) (0xAA | sector), 0xAF });

            for (size_t each = 0; each < kTail; each++)
            {
                revolution.push_back (kSteady[each]);
                other.push_back (kOther[each]);
            }

            for (size_t each = 0; each < kSyncs; each++)
            {
                add ({ 0xFF });
            }

            add ({ 0xD5, 0xAA, 0xAD });

            for (size_t each = 0; each < kDataBytes; each++)
            {
                seed = seed * 1103515245u + 12345u;
                add ({ s_kDiskBytes[(seed >> 16) % (std::size (s_kDiskBytes) - 1)] });
            }

            add ({ 0xDE, 0xAA, 0xEB });
        }

        for (Byte delay : CassoLinkCapture::kWholeDelays)
        {
            const std::vector<Byte>  & source = (read == 1) ? other : revolution;
            std::vector<Byte>          bytes;

            for (size_t at = 0; at < kReadBytes; at++)
            {
                bytes.push_back (source[at % source.size()]);
            }

            positions[0].reads.push_back (bytes);
            positions[0].delays.push_back (delay);
            read++;
        }

        AssertSucceeded (CassoLinkCapture::BuildWoz (positions, 0, "2026-11-24T00:00:00Z", 1, result));
        AssertSucceeded (WozLoader::Load (result.woz, image));

        int     slot  = image.ResolveQuarterTrack (0);
        size_t  count = image.GetTrackBitCount (slot);
        size_t  at    = 0;
        Byte    value = 0;

        while (at < count)
        {
            value = (Byte) ((value << 1) | image.ReadBit (slot, at++));

            if ((value & 0x80) != 0)
            {
                framed.push_back (value);
                value = 0;
            }
        }

        for (size_t each = 0; each + 14 < framed.size(); each++)
        {
            if (framed[each] == 0xD5 && framed[each + 1] == 0xAA && framed[each + 2] == 0x96 && framed[each + 11] == 0xAF)
            {
                Assert::AreEqual ((int) 0xA4, (int) framed[each + 12], L"The byte after the ending, the same on every read");
                Assert::AreNotEqual ((int) 0xBF, (int) framed[each + 13], L"The next byte, read otherwise once, is weak");
                checked++;
            }
        }

        Assert::IsTrue (checked > 0, L"The track has address fields");
    }


    //  A track's reads from a //c: the whole reads, then
    //  kZeroBitReads at 10 cycles, each two turns and part of a third. Each
    //  address field is followed by `ending` and then sync bytes. The
    //  ending's byte at `lone` is replaced by the value `passes` has for the
    //  read and the turn.
    static constexpr size_t  kLoneReads = CassoLinkCapture::kWholeReads + CassoLinkCapture::kZeroBitReads;
    static constexpr size_t  kLoneTurns = 2;

    static CassoLinkCapture::Position  MakeLoneBytePosition (std::span<const Byte> ending, size_t lone, const Byte passes[kLoneReads][kLoneTurns])
    {
        static constexpr size_t  kSectors   = 16;
        static constexpr size_t  kSyncs     = 6;
        static constexpr size_t  kDataBytes = 343;
        static constexpr size_t  kReadBytes = 14000;

        std::vector<Byte>           revolution;
        std::set<size_t>            lones;
        CassoLinkCapture::Position  position;
        uint32_t                    seed = 12345;



        auto  add = [&revolution] (std::initializer_list<Byte> values) { revolution.insert (revolution.end(), values); };

        for (size_t sector = 0; sector < kSectors; sector++)
        {
            revolution.insert (revolution.end(), kSyncs, (Byte) 0xFF);
            add ({ 0xD5, 0xAA, 0x96, 0xAA, 0xAA, 0xAA, 0xAA, (Byte) (0xAA | (sector >> 1)), (Byte) (0xAA | sector), (Byte) (0xAA | (sector >> 1)), (Byte) (0xAA | sector) });
            lones.insert (revolution.size() + lone);
            revolution.insert (revolution.end(), ending.begin(), ending.end());
            revolution.insert (revolution.end(), kSyncs, (Byte) 0xFF);
            add ({ 0xD5, 0xAA, 0xAD });

            for (size_t each = 0; each < kDataBytes; each++)
            {
                seed = seed * 1103515245u + 12345u;
                revolution.push_back (s_kDiskBytes[(seed >> 16) % (std::size (s_kDiskBytes) - 1)]);
            }

            add ({ 0xDE, 0xAA, 0xEB });
        }

        for (size_t read = 0; read < kLoneReads; read++)
        {
            std::vector<Byte>  bytes;

            for (size_t at = 0; at < kReadBytes; at++)
            {
                size_t  in   = at % revolution.size();
                size_t  turn = (at / revolution.size()) % kLoneTurns;

                bytes.push_back (lones.contains (in) ? passes[read][turn] : revolution[in]);
            }

            position.reads.push_back (bytes);
            position.delays.push_back (read < (size_t) CassoLinkCapture::kWholeReads ? CassoLinkCapture::kWholeDelays[read] : CassoLinkCapture::kZeroBitDelay);
        }

        return position;
    }


    //  The bytes of a WOZ's track 0, framed from its bits.
    static std::vector<Byte>  FrameTrackZero (const std::vector<Byte> & woz)
    {
        DiskImage          image;
        std::vector<Byte>  framed;
        Byte               value = 0;



        AssertSucceeded (WozLoader::Load (woz, image));

        int     slot  = image.ResolveQuarterTrack (0);
        size_t  count = image.GetTrackBitCount (slot);

        for (size_t at = 0; at < count; at++)
        {
            value = (Byte) ((value << 1) | image.ReadBit (slot, at));

            if ((value & 0x80) != 0)
            {
                framed.push_back (value);
                value = 0;
            }
        }

        return framed;
    }


    //  A track whose address fields end in E2 AA, as Apventure to Atlantis's
    //  track 0 does, read as a //c read it: E2 on about half the passes and
    //  another E_ byte on each of the rest. The byte is written as E2, since
    //  the disk's loader checks for it. Without the reads at 10 cycles, E2
    //  isn't read often enough to be chosen.
    TEST_METHOD (ALoneWeakByte_ReadMostlyOneWay_IsWrittenAsThatValue)
    {
        static constexpr Byte  kEnding[] = { 0xE2, 0xAA, 0xEB };
        static constexpr Byte  kPasses[kLoneReads][kLoneTurns] =
        {
            { 0xE2, 0xEA }, { 0xED, 0xE2 }, { 0xEE, 0xE8 },
            { 0xE2, 0xE8 }, { 0xEC, 0xE2 }, { 0xE2, 0xED }, { 0xEE, 0xE2 },
            { 0xE2, 0xEA }, { 0xEC, 0xE2 }, { 0xE2, 0xED }, { 0xE8, 0xE2 },
        };

        CassoLinkCapture::Result  result;
        std::vector<Byte>         framed;
        size_t                    checked = 0;



        AssertSucceeded (CassoLinkCapture::BuildWoz ({ MakeLoneBytePosition (kEnding, 0, kPasses) }, 0, "2026-12-21T00:00:00Z", 1, result));

        framed = FrameTrackZero (result.woz);

        for (size_t each = 0; each + 13 < framed.size(); each++)
        {
            if (framed[each] == 0xD5 && framed[each + 1] == 0xAA && framed[each + 2] == 0x96)
            {
                Assert::AreEqual ((int) 0xE2, (int) framed[each + 11], L"The ending's first byte is the value most reads give");
                checked++;
            }
        }

        Assert::IsTrue (checked > 0, L"The track has address fields");
    }


    //  A track whose address fields end in AF, as Ultima IV's do, with the
    //  one byte after it read as A3 on most passes and as another value on
    //  the rest: the byte is written weak, so it differs between reads, as a
    //  protection's check requires.
    TEST_METHOD (AProtectedEndingsLoneByte_ReadMostlyOneWay_IsWeak)
    {
        static constexpr Byte  kEnding[] = { 0xAF, 0xA3 };
        static constexpr Byte  kPasses[kLoneReads][kLoneTurns] =
        {
            { 0xA3, 0xA3 }, { 0xA1, 0xA3 }, { 0xA3, 0xA7 },
            { 0xA3, 0xA3 }, { 0xA3, 0xA1 }, { 0xA3, 0xA3 }, { 0xA7, 0xA3 },
            { 0xA3, 0xA3 }, { 0xA3, 0xA3 }, { 0xA1, 0xA3 }, { 0xA3, 0xA3 },
        };

        CassoLinkCapture::Result  result;
        std::vector<Byte>         framed;
        size_t                    checked = 0;



        AssertSucceeded (CassoLinkCapture::BuildWoz ({ MakeLoneBytePosition (kEnding, 1, kPasses) }, 0, "2026-12-21T00:00:00Z", 1, result));

        framed = FrameTrackZero (result.woz);

        for (size_t each = 0; each + 13 < framed.size(); each++)
        {
            if (framed[each] == 0xD5 && framed[each + 1] == 0xAA && framed[each + 2] == 0x96 && framed[each + 11] == 0xAF)
            {
                Assert::AreNotEqual ((int) 0xA3, (int) framed[each + 12], L"The byte after the ending's first is weak");
                checked++;
            }
        }

        Assert::IsTrue (checked > 0, L"The track has address fields");
    }


    //  A track whose address fields end in AF, a byte that differs between
    //  passes, and an 80 that doesn't, as a written copy of Ultima IV reads.
    //  A drive reads the zero bits of an 80 as random bits, so no ones are
    //  written in place of them: a protection there fails when its byte is
    //  the same on every pass.
    TEST_METHOD (AProtectedEndingsSteady80_BesideAWeakByte_IsWeak)
    {
        static constexpr Byte  kEnding[] = { 0xAF, 0x88, 0x80 };
        static constexpr Byte  kPasses[kLoneReads][kLoneTurns] =
        {
            { 0x80, 0x88 }, { 0xB5, 0xBC }, { 0xB5, 0x8A },
            { 0xA4, 0x80 }, { 0xB5, 0xBC }, { 0xA2, 0xBA }, { 0x80, 0xAC },
            { 0x8C, 0xB5 }, { 0xBC, 0xB5 }, { 0xA4, 0x8C }, { 0xA0, 0xBA },
        };

        CassoLinkCapture::Result  result;
        std::vector<Byte>         framed;
        size_t                    checked = 0;



        AssertSucceeded (CassoLinkCapture::BuildWoz ({ MakeLoneBytePosition (kEnding, 1, kPasses) }, 0, "2026-12-22T00:00:00Z", 1, result));

        framed = FrameTrackZero (result.woz);

        for (size_t each = 0; each + 13 < framed.size(); each++)
        {
            if (framed[each] == 0xD5 && framed[each + 1] == 0xAA && framed[each + 2] == 0x96 && framed[each + 11] == 0xAF)
            {
                Assert::AreEqual ((int) 0x80, (int) framed[each + 12], L"The weak bits start with a one");
                Assert::AreEqual ((int) 0xFF, (int) framed[each + 13], L"And are zeros up to the sync bytes");
                checked++;
            }
        }

        Assert::IsTrue (checked > 0, L"The track has address fields");
    }


    //  A track whose address fields end in AF and a C0 that every pass reads,
    //  as one read at a write splice: it isn't weak, and a one is written
    //  after its three zeros in a row.
    TEST_METHOD (AnEndingsC0_WithNoWeakByteBeside_IsNotWeak)
    {
        static constexpr Byte  kEnding[]                       = { 0xAF, 0xC0 };
        static constexpr Byte  kPasses[kLoneReads][kLoneTurns] =
        {
            { 0xC0, 0xC0 }, { 0xC0, 0xC0 }, { 0xC0, 0xC0 },
            { 0xC0, 0xC0 }, { 0xC0, 0xC0 }, { 0xC0, 0xC0 }, { 0xC0, 0xC0 },
            { 0xC0, 0xC0 }, { 0xC0, 0xC0 }, { 0xC0, 0xC0 }, { 0xC0, 0xC0 },
        };

        CassoLinkCapture::Result  result;
        std::vector<Byte>         framed;
        size_t                    checked = 0;



        AssertSucceeded (CassoLinkCapture::BuildWoz ({ MakeLoneBytePosition (kEnding, 1, kPasses) }, 0, "2026-12-22T00:00:00Z", 1, result));

        framed = FrameTrackZero (result.woz);

        for (size_t each = 0; each + 13 < framed.size(); each++)
        {
            if (framed[each] == 0xD5 && framed[each + 1] == 0xAA && framed[each + 2] == 0x96 && framed[each + 11] == 0xAF)
            {
                Assert::AreEqual ((int) 0xC4, (int) framed[each + 12], L"The C0 has a one after three zeros");
                checked++;
            }
        }

        Assert::IsTrue (checked > 0, L"The track has address fields");
    }


    //  A track whose data fields, with the D5 AA BC prolog Infocom's disks
    //  have, end in FF FF before the epilog, read with its sync bytes marked:
    //  the data's FFs are written with no zero bits, so a read of the field
    //  doesn't read the checksum's FF again where the epilog's DE is.
    TEST_METHOD (ADataFieldsFFs_AreWrittenWithNoZeroBits)
    {
        static constexpr size_t  kSectors    = 16;
        static constexpr size_t  kSyncs      = 6;
        static constexpr size_t  kDataBytes  = 341;
        static constexpr size_t  kReadBytes  = 14000;
        static constexpr Byte    kMarked     = 0x7F;
        static constexpr size_t  kNoiseEvery = 4;

        std::vector<Byte>                        revolution;
        std::vector<bool>                        sync;
        std::vector<CassoLinkCapture::Position>  positions (1);
        CassoLinkCapture::Result                 result;
        DiskImage                                image;
        std::vector<std::pair<Byte, size_t>>     framed;
        uint32_t                                 seed    = 12345;
        size_t                                   checked = 0;



        auto  add = [&revolution, &sync] (std::initializer_list<Byte> values, bool isSync)
        {
            for (Byte value : values)
            {
                revolution.push_back (value);
                sync.push_back (isSync);
            }
        };

        for (size_t sector = 0; sector < kSectors; sector++)
        {
            for (size_t each = 0; each < kSyncs; each++)
            {
                add ({ 0xFF }, true);
            }

            add ({ 0xD5, 0xAA, 0x96, 0xAA, 0xAA, 0xAA, 0xAB, (Byte) (0xAA | (sector >> 1)), (Byte) (0xAA | sector), 0xAA, 0xAA, 0xDE, 0xAA, 0xEB }, false);

            for (size_t each = 0; each < kSyncs; each++)
            {
                add ({ 0xFF }, true);
            }

            add ({ 0xD5, 0xAA, 0xBC }, false);

            for (size_t each = 0; each < kDataBytes; each++)
            {
                seed = seed * 1103515245u + 12345u;
                add ({ s_kDiskBytes[(seed >> 16) % (std::size (s_kDiskBytes) - 1)] }, false);
            }

            add ({ 0xFF, 0xFF, 0xDE, 0xAA, 0xEB }, false);
        }

        for (Byte delay : CassoLinkCapture::kWholeDelays)
        {
            std::vector<Byte>  read;

            for (size_t at = 0; at < kReadBytes; at++)
            {
                size_t  in = at % revolution.size();

                bool    noise = delay == 0 && !sync[in] && at % kNoiseEvery == 0;

                read.push_back (((delay == 1 && sync[in]) || noise) ? (Byte) (revolution[in] & kMarked) : revolution[in]);
            }

            positions[0].reads.push_back (read);
            positions[0].delays.push_back (delay);
        }

        AssertSucceeded (CassoLinkCapture::BuildWoz (positions, 0, "2026-11-12T00:00:00Z", 1, result));
        AssertSucceeded (WozLoader::Load (result.woz, image));

        int     slot  = image.ResolveQuarterTrack (0);
        size_t  count = image.GetTrackBitCount (slot);
        size_t  at    = 0;

        while (at < count && image.ReadBit (slot, at) == 0)
        {
            at++;
        }

        while (at + 8 <= count)
        {
            Byte    value = 0;
            size_t  zeros = 0;

            for (int bit = 0; bit < 8; bit++)
            {
                value = (Byte) ((value << 1) | image.ReadBit (slot, at++));
            }

            while (at < count && image.ReadBit (slot, at) == 0)
            {
                zeros++;
                at++;
            }

            framed.push_back ({ value, zeros });
        }

        for (size_t each = 2; each + 2 < framed.size(); each++)
        {
            if (framed[each].first == 0xDE && framed[each + 1].first == 0xAA && framed[each + 2].first == 0xEB && framed[each - 1].first == 0xFF)
            {
                Assert::AreEqual ((size_t) 0, framed[each - 2].second, L"The data's first FF");
                Assert::AreEqual ((size_t) 0, framed[each - 1].second, L"The data's second FF");
                checked++;
            }
        }

        Assert::IsTrue (checked > 0, L"The track has data fields");
    }


    //  A track of 16 sectors read three times, with a nibble of sector 5
    //  misread the same way in the first two reads, so most of the passes
    //  have it wrong: the sector is taken from the read that decodes it. A
    //  byte read at the data field's write splice there is a D5, which
    //  isn't taken as the data field's prolog.
    TEST_METHOD (ASectorMisreadInMostReads_IsTakenFromTheReadThatDecodesIt)
    {
        static constexpr int     kSectors    = 16;
        static constexpr int     kBad        = 5;
        static constexpr size_t  kSyncs      = 8;
        static constexpr size_t  kMisread    = 100;
        static constexpr size_t  kAcrossEnd  = 70;      // past the misread, still in the field
        static constexpr size_t  kReadBytes  = 14000;
        static constexpr Byte    kVolume     = 254;

        std::vector<Byte>                        revolution;
        std::vector<Byte>                        misread;
        std::vector<CassoLinkCapture::Position>  positions (1);
        CassoLinkCapture::Result                 result;
        DiskImage                                image;
        std::vector<Byte>                        framed;
        uint32_t                                 seed    = 4321;
        size_t                                   badAt   = 0;
        bool                                     decoded = false;



        auto  oddEven = [&revolution] (Byte value)
        {
            revolution.push_back ((Byte) ((value >> 1) | 0xAA));
            revolution.push_back ((Byte) (value | 0xAA));
        };

        for (int number = 0; number < kSectors; number++)
        {
            std::vector<Byte>  data (NibbleFormat::kSectorByteSize);
            std::vector<Byte>  nibbles;

            revolution.insert (revolution.end(), kSyncs, 0xFF);
            revolution.insert (revolution.end(), { 0xD5, 0xAA, 0x96 });
            oddEven (kVolume);
            oddEven (0);
            oddEven ((Byte) number);
            oddEven ((Byte) (kVolume ^ number));
            revolution.insert (revolution.end(), { 0xDE, 0xAA, 0xEB });

            if (number == kBad)
            {
                revolution.insert (revolution.end(), { 0xD5, 0xFE, 0x9F });
            }

            revolution.insert (revolution.end(), kSyncs, 0xFF);
            revolution.insert (revolution.end(), { 0xD5, 0xAA, 0xAD });

            for (Byte & value : data)
            {
                seed  = seed * 1103515245u + 12345u;
                value = (Byte) (seed >> 16);
            }

            EncodeDataField (data, nibbles);
            badAt = number == kBad ? revolution.size() + kMisread : badAt;
            revolution.insert (revolution.end(), nibbles.begin(), nibbles.end());
            revolution.insert (revolution.end(), { 0xDE, 0xAA, 0xEB });
        }

        misread        = revolution;
        misread[badAt] = misread[badAt] == 0x96 ? 0x97 : 0x96;

        //  The reads start at the track's first sync byte, and then in the
        //  middle of sector 5's data field, so the field crosses the end of
        //  the revolution the stream has.
        for (size_t first : { (size_t) 0, badAt + kAcrossEnd })
        {
            positions.assign (1, CassoLinkCapture::Position());
            decoded = false;

            for (size_t read = 0; read < CassoLinkCapture::kWholeReads; read++)
            {
                const std::vector<Byte>  & source = read < 2 ? misread : revolution;
                std::vector<Byte>          bytes;

                for (size_t at = 0; at < kReadBytes; at++)
                {
                    bytes.push_back (source[(first + at) % source.size()]);
                }

                positions[0].reads.push_back (bytes);
                positions[0].delays.push_back (CassoLinkCapture::kWholeDelays[read]);
            }

            AssertSucceeded (CassoLinkCapture::BuildWoz (positions, 0, "2026-11-12T00:00:00Z", 1, result));
            AssertSucceeded (WozLoader::Load (result.woz, image));

            FrameTrack (image, image.ResolveQuarterTrack (0), framed);

            for (size_t at = 0; !decoded && at + 20 + NibbleFormat::kDataNibbleCount < framed.size(); at++)
            {
                bool  address = framed[at] == 0xD5 && framed[at + 1] == 0xAA && framed[at + 2] == 0x96;
                int   number  = address ? (((framed[at + 7] << 1) | 1) & framed[at + 8]) : -1;

                for (size_t data = at + 14; number == kBad && data < at + 40; data++)
                {
                    bool  prolog = framed[data] == 0xD5 && framed[data + 1] == 0xAA && framed[data + 2] == 0xAD;

                    decoded = decoded || (prolog && DoesDataFieldDecode (&framed[data + 3]));
                }
            }

            Assert::IsTrue (decoded, std::format (L"Sector 5 decodes, the reads starting at byte {}", first).c_str());
        }
    }


    //  A track whose second read waited on the track's sector 15 address field, so
    //  the revolution is timed from bits that are all data: the track is made
    //  that long by its gap's sync bytes, and the sectors' bytes are those
    //  the reads have.
    TEST_METHOD (ATrack_IsMadeARevolutionLong_ByItsGap)
    {
        static constexpr int     kSectors   = 16;
        static constexpr size_t  kSyncs     = 8;
        static constexpr size_t  kGapSyncs  = 120;
        static constexpr size_t  kAfter     = 790;     // the bytes from the marker's end to the second read's start
        static constexpr size_t  kReadBytes = 14000;
        static constexpr Byte    kVolume    = 254;

        std::vector<Byte>                        revolution;
        std::vector<CassoLinkCapture::Position>  positions (1);
        CassoLinkCapture::Result                 result;
        DiskImage                                image;
        std::vector<Byte>                        marker;
        uint32_t                                 seed    = 777;
        size_t                                   markAt  = 0;



        auto  oddEven = [&revolution] (Byte value)
        {
            revolution.push_back ((Byte) ((value >> 1) | 0xAA));
            revolution.push_back ((Byte) (value | 0xAA));
        };

        for (int number = 0; number < kSectors; number++)
        {
            std::vector<Byte>  data (NibbleFormat::kSectorByteSize);
            std::vector<Byte>  nibbles;

            revolution.insert (revolution.end(), number == 0 ? kGapSyncs : kSyncs, 0xFF);
            markAt = number == kSectors - 1 ? revolution.size() : markAt;
            revolution.insert (revolution.end(), { 0xD5, 0xAA, 0x96 });
            oddEven (kVolume);
            oddEven (0);
            oddEven ((Byte) number);
            oddEven ((Byte) (kVolume ^ number));
            revolution.insert (revolution.end(), { 0xDE, 0xAA, 0xEB });
            revolution.insert (revolution.end(), kSyncs, 0xFF);
            revolution.insert (revolution.end(), { 0xD5, 0xAA, 0xAD });

            for (Byte & value : data)
            {
                seed  = seed * 1103515245u + 12345u;
                value = (Byte) (seed >> 16);
            }

            EncodeDataField (data, nibbles);
            revolution.insert (revolution.end(), nibbles.begin(), nibbles.end());
            revolution.insert (revolution.end(), { 0xDE, 0xAA, 0xEB });
        }

        marker.assign (revolution.begin() + (ptrdiff_t) markAt, revolution.begin() + (ptrdiff_t) markAt + 11);

        positions[0].syncFrom   = 0;
        positions[0].syncMarker = marker;

        for (size_t read = 0; read < CassoLinkCapture::kWholeReads; read++)
        {
            size_t             first = read == 1 ? (markAt + marker.size() + kAfter) % revolution.size() : 0;
            std::vector<Byte>  bytes;

            for (size_t at = 0; at < kReadBytes; at++)
            {
                bytes.push_back (revolution[(first + at) % revolution.size()]);
            }

            positions[0].reads.push_back (bytes);
            positions[0].delays.push_back (CassoLinkCapture::kWholeDelays[read]);
        }

        AssertSucceeded (CassoLinkCapture::BuildWoz (positions, 0, "2026-11-12T00:00:00Z", 1, result));
        AssertSucceeded (WozLoader::Load (result.woz, image));

        size_t  bits = image.GetTrackBitCount (image.ResolveQuarterTrack (0));

        Assert::IsTrue (result.revolutionCycles > 0.0, L"The revolution is timed");
        Assert::AreEqual ((size_t) std::llround (result.revolutionCycles / 4.0), bits, L"The track is a revolution long");
        Assert::AreNotEqual (revolution.size() * 8, bits, L"The gap's sync bytes changed");
    }


    //  A track whose first read starts just after the D5 of sector 4's
    //  address field, and latches the AA after it from the middle of the
    //  byte, as 82: the WOZ has every address field as the disk does.
    TEST_METHOD (AReadsFirstByte_LatchedFromTheMiddleOfAByte_IsNotInTheWoz)
    {
        static constexpr int     kSectors    = 16;
        static constexpr int     kStartIn    = 4;
        static constexpr size_t  kSyncs      = 8;
        static constexpr size_t  kReadBytes  = 14000;
        static constexpr Byte    kVolume     = 254;
        static constexpr Byte    kMisframed  = 0x82;

        std::vector<Byte>                        revolution;
        std::vector<CassoLinkCapture::Position>  positions (1);
        CassoLinkCapture::Result                 result;
        DiskImage                                image;
        std::vector<Byte>                        framed;
        std::set<int>                            addressed;
        uint32_t                                 seed    = 2468;
        size_t                                   startAt = 0;



        auto  oddEven = [&revolution] (Byte value)
        {
            revolution.push_back ((Byte) ((value >> 1) | 0xAA));
            revolution.push_back ((Byte) (value | 0xAA));
        };

        for (int number = 0; number < kSectors; number++)
        {
            std::vector<Byte>  data (NibbleFormat::kSectorByteSize);
            std::vector<Byte>  nibbles;

            revolution.insert (revolution.end(), kSyncs, 0xFF);
            startAt = number == kStartIn ? revolution.size() + 1 : startAt;
            revolution.insert (revolution.end(), { 0xD5, 0xAA, 0x96 });
            oddEven (kVolume);
            oddEven (0);
            oddEven ((Byte) number);
            oddEven ((Byte) (kVolume ^ number));
            revolution.insert (revolution.end(), { 0xDE, 0xAA, 0xEB });
            revolution.insert (revolution.end(), kSyncs, 0xFF);
            revolution.insert (revolution.end(), { 0xD5, 0xAA, 0xAD });

            for (Byte & value : data)
            {
                seed  = seed * 1103515245u + 12345u;
                value = (Byte) (seed >> 16);
            }

            EncodeDataField (data, nibbles);
            revolution.insert (revolution.end(), nibbles.begin(), nibbles.end());
            revolution.insert (revolution.end(), { 0xDE, 0xAA, 0xEB });
        }

        for (size_t read = 0; read < CassoLinkCapture::kWholeReads; read++)
        {
            size_t             first = read == 0 ? startAt : 0;
            std::vector<Byte>  bytes;

            for (size_t at = 0; at < kReadBytes; at++)
            {
                bytes.push_back (revolution[(first + at) % revolution.size()]);
            }

            bytes[0] = read == 0 ? kMisframed : bytes[0];

            positions[0].reads.push_back (bytes);
            positions[0].delays.push_back (CassoLinkCapture::kWholeDelays[read]);
        }

        AssertSucceeded (CassoLinkCapture::BuildWoz (positions, 0, "2026-11-12T00:00:00Z", 1, result));
        AssertSucceeded (WozLoader::Load (result.woz, image));

        FrameTrack (image, image.ResolveQuarterTrack (0), framed);

        for (size_t at = 0; at + 11 < framed.size(); at++)
        {
            bool  address  = framed[at + 1] == 0xAA && framed[at + 2] == 0x96;
            int   volume   = ((framed[at + 3] << 1) | 1) & framed[at + 4];
            int   track    = ((framed[at + 5] << 1) | 1) & framed[at + 6];
            int   number   = ((framed[at + 7] << 1) | 1) & framed[at + 8];
            int   checksum = ((framed[at + 9] << 1) | 1) & framed[at + 10];

            if (framed[at] == 0xD5 && address && (volume ^ track ^ number) == checksum)
            {
                addressed.insert (number);
            }
        }

        Assert::AreEqual ((size_t) kSectors, addressed.size(), L"Every sector's address field");
    }


    //  A track with all 16 address fields is a standard track whether or not
    //  its data fields decode, so the positions between two of them aren't
    //  read; one with an address field whose checksum is wrong isn't.
    TEST_METHOD (ATrackWithEveryAddressField_IsStandard)
    {
        static constexpr int     kSectors   = 16;
        static constexpr int     kTrack     = 3;
        static constexpr size_t  kSyncs     = 8;
        static constexpr size_t  kReadBytes = 14000;
        static constexpr Byte    kVolume    = 254;

        for (int variant = 0; variant < 3; variant++)
        {
            bool                        decodes   = variant != 1;
            bool                        addressed = variant != 2;
            std::vector<Byte>           revolution;
            CassoLinkCapture::Position  position;
            uint32_t                    seed      = 1357;



            auto  oddEven = [&revolution] (Byte value)
            {
                revolution.push_back ((Byte) ((value >> 1) | 0xAA));
                revolution.push_back ((Byte) (value | 0xAA));
            };

            for (int number = 0; number < kSectors; number++)
            {
                std::vector<Byte>  data (NibbleFormat::kSectorByteSize);
                std::vector<Byte>  nibbles;

                revolution.insert (revolution.end(), kSyncs, 0xFF);
                revolution.insert (revolution.end(), { 0xD5, 0xAA, 0x96 });
                oddEven (kVolume);
                oddEven (kTrack);
                oddEven ((Byte) number);
                oddEven ((Byte) (kVolume ^ kTrack ^ number ^ ((!addressed && number == 5) ? 1 : 0)));
                revolution.insert (revolution.end(), { 0xDE, 0xAA, 0xEB });
                revolution.insert (revolution.end(), kSyncs, 0xFF);
                revolution.insert (revolution.end(), { 0xD5, 0xBB, 0xCF });

                for (Byte & value : data)
                {
                    seed  = seed * 1103515245u + 12345u;
                    value = (Byte) (seed >> 16);
                }

                EncodeDataField (data, nibbles);
                nibbles.back() = decodes ? nibbles.back() : (Byte) (nibbles.back() == 0x96 ? 0x97 : 0x96);
                revolution.insert (revolution.end(), nibbles.begin(), nibbles.end());
                revolution.insert (revolution.end(), { 0xDE, 0xAA, 0xEB });
            }

            position.position = kTrack * 4;

            for (size_t read = 0; read < CassoLinkCapture::kWholeReads; read++)
            {
                std::vector<Byte>  bytes;

                for (size_t at = 0; at < kReadBytes; at++)
                {
                    bytes.push_back (revolution[at % revolution.size()]);
                }

                position.reads.push_back (bytes);
                position.delays.push_back (CassoLinkCapture::kWholeDelays[read]);
            }

            Assert::AreEqual (addressed, CassoLinkCapture::IsStandardTrack (position),
                              variant == 0 ? L"Data fields that decode" : variant == 1 ? L"Data fields that don't decode" : L"An address field with a wrong checksum");
        }
    }


    //  A sector whose data prolog one read has as D5 BB BF, on a track whose
    //  other data fields begin D5 AA AD, is taken from a read with D5 AA AD.
    //  The stream is the first read's, and the other two reads differ in the
    //  gap before the prolog, as reads of a write splice do, so no two reads
    //  outvote the first. The sector is in the result and in the notes.
    TEST_METHOD (ASectorWithAnotherProlog_IsTakenFromAnotherRead)
    {
        static constexpr int     kSectors   = 16;
        static constexpr int     kTrack     = 1;
        static constexpr int     kOdd       = 3;
        static constexpr size_t  kSyncs     = 8;
        static constexpr size_t  kReadBytes = 14000;
        static constexpr Byte    kVolume    = 254;

        std::vector<CassoLinkCapture::Position>  positions (1);
        CassoLinkCapture::Result                 result;
        DiskImage                                image;
        std::vector<Byte>                        framed;
        std::string                              notes = "Track 1 sector 3 taken from another read.";
        int                                      usual = 0;



        positions[0].position = kTrack * 4;

        for (size_t read = 0; read < CassoLinkCapture::kWholeReads; read++)
        {
            std::vector<Byte>  revolution;
            std::vector<Byte>  bytes;
            uint32_t           seed = 2468;

            auto  oddEven = [&revolution] (Byte value)
            {
                revolution.push_back ((Byte) ((value >> 1) | 0xAA));
                revolution.push_back ((Byte) (value | 0xAA));
            };

            for (int number = 0; number < kSectors; number++)
            {
                std::vector<Byte>  data (NibbleFormat::kSectorByteSize);
                std::vector<Byte>  nibbles;
                bool               odd = number == kOdd;

                revolution.insert (revolution.end(), kSyncs, 0xFF);
                revolution.insert (revolution.end(), { 0xD5, 0xAA, 0x96 });
                oddEven (kVolume);
                oddEven (kTrack);
                oddEven ((Byte) number);
                oddEven ((Byte) (kVolume ^ kTrack ^ number));
                revolution.insert (revolution.end(), { 0xDE, 0xAA, 0xEB });

                //  The first read has a shorter gap and the other prolog; each
                //  of the other two has a different byte in the gap.
                if (odd && read == 0)
                {
                    revolution.insert (revolution.end(), kSyncs - 3, 0xFF);
                    revolution.insert (revolution.end(), { 0xD5, 0xBB, 0xBF });
                }
                else
                {
                    revolution.insert (revolution.end(), kSyncs, 0xFF);
                    revolution[revolution.size() - 4] = odd ? (Byte) (read == 1 ? 0xD4 : 0xDD) : (Byte) 0xFF;
                    revolution.insert (revolution.end(), { 0xD5, 0xAA, 0xAD });
                }

                for (Byte & value : data)
                {
                    seed  = seed * 1103515245u + 12345u;
                    value = (Byte) (seed >> 16);
                }

                EncodeDataField (data, nibbles);
                revolution.insert (revolution.end(), nibbles.begin(), nibbles.end());
                revolution.insert (revolution.end(), { 0xDE, 0xAA, 0xEB });
            }

            for (size_t at = 0; at < kReadBytes; at++)
            {
                bytes.push_back (revolution[at % revolution.size()]);
            }

            positions[0].reads.push_back (bytes);
            positions[0].delays.push_back (CassoLinkCapture::kWholeDelays[read]);
        }

        AssertSucceeded (CassoLinkCapture::BuildWoz (positions, kTrack * 4, "2026-11-12T00:00:00Z", 1, result));
        AssertSucceeded (WozLoader::Load (result.woz, image));

        Assert::AreEqual ((size_t) 1, result.replaced.size(), L"One sector taken from another read");
        Assert::AreEqual (kTrack * 4, result.replaced[0].first);
        Assert::AreEqual (kOdd, result.replaced[0].second);
        Assert::IsTrue (result.weak.empty(), L"No weak bytes");
        Assert::IsTrue (std::search (result.woz.begin(), result.woz.end(), notes.begin(), notes.end()) != result.woz.end(), L"The notes have the sector");

        FrameTrack (image, image.ResolveQuarterTrack (kTrack * 4), framed);

        for (size_t at = 0; at + 2 < framed.size(); at++)
        {
            usual += (framed[at] == 0xD5 && framed[at + 1] == 0xAA && framed[at + 2] == 0xAD) ? 1 : 0;
        }

        Assert::IsTrue (usual >= kSectors, L"Every data field begins D5 AA AD");
    }


    //  A revolution that starts at an address field, the first after the first
    //  read's start, followed by a gap that the other reads have a byte longer,
    //  as reads of a write splice can:
    //  each read is aligned from its copy of that address field, not a byte
    //  past it, so every address field is in the result and no byte is weak.
    TEST_METHOD (AReadWithALongerGapAfterTheFirstField_IsAlignedFromIt)
    {
        static constexpr int     kSectors   = 16;
        static constexpr int     kTrack     = 1;
        static constexpr size_t  kSyncs     = 8;
        static constexpr size_t  kReadBytes = 14000;
        static constexpr Byte    kVolume    = 254;
        static constexpr size_t  kBefore    = 100;
        static constexpr size_t  kStarts[]  = { 0, 1000, 3000 };

        std::vector<CassoLinkCapture::Position>  positions (1);
        CassoLinkCapture::Result                 result;
        DiskImage                                image;
        std::vector<Byte>                        framed;
        std::set<int>                            addressed;



        positions[0].position = kTrack * 4;

        for (size_t read = 0; read < CassoLinkCapture::kWholeReads; read++)
        {
            std::vector<Byte>  revolution;
            std::vector<Byte>  bytes;
            uint32_t           seed = 1357;

            auto  oddEven = [&revolution] (Byte value)
            {
                revolution.push_back ((Byte) ((value >> 1) | 0xAA));
                revolution.push_back ((Byte) (value | 0xAA));
            };

            for (int number = 0; number < kSectors; number++)
            {
                std::vector<Byte>  data (NibbleFormat::kSectorByteSize);
                std::vector<Byte>  nibbles;

                revolution.insert (revolution.end(), { 0xD5, 0xAA, 0x96 });
                oddEven (kVolume);
                oddEven (kTrack);
                oddEven ((Byte) number);
                oddEven ((Byte) (kVolume ^ kTrack ^ number));
                revolution.insert (revolution.end(), { 0xDE, 0xAA, 0xEB });

                //  Sector 0's gap begins with two bytes in the first read, and
                //  in each of the others with six, each set different, in
                //  place of those two and three sync bytes.
                if (number == 0)
                {
                    revolution.insert (revolution.end(), read == 0 ? std::initializer_list<Byte> { 0xD7, 0xF3 } :
                                                         read == 1 ? std::initializer_list<Byte> { 0x9B, 0xC9, 0xBF, 0xCF, 0xF3, 0xFC } :
                                                                     std::initializer_list<Byte> { 0xAB, 0xF9, 0xBF, 0xCF, 0xF3, 0xFC });
                }

                revolution.insert (revolution.end(), number == 0 && read > 0 ? kSyncs - 3 : kSyncs, 0xFF);
                revolution.insert (revolution.end(), { 0xD5, 0xAA, 0xAD });

                for (Byte & value : data)
                {
                    seed  = seed * 1103515245u + 12345u;
                    value = (Byte) (seed >> 16);
                }

                EncodeDataField (data, nibbles);
                revolution.insert (revolution.end(), nibbles.begin(), nibbles.end());
                revolution.insert (revolution.end(), { 0xDE, 0xAA, 0xEB });
                revolution.insert (revolution.end(), kSyncs, 0xFF);
            }

            for (size_t at = 0; at < kReadBytes; at++)
            {
                bytes.push_back (revolution[(kStarts[read] + revolution.size() - kBefore + at) % revolution.size()]);
            }

            positions[0].reads.push_back (bytes);
            positions[0].delays.push_back (CassoLinkCapture::kWholeDelays[read]);
        }

        AssertSucceeded (CassoLinkCapture::BuildWoz (positions, kTrack * 4, "2026-11-18T00:00:00Z", 1, result));
        AssertSucceeded (WozLoader::Load (result.woz, image));

        FrameTrack (image, image.ResolveQuarterTrack (kTrack * 4), framed);

        for (size_t at = 0; at + 9 < framed.size(); at++)
        {
            if (framed[at] == 0xD5 && framed[at + 1] == 0xAA && framed[at + 2] == 0x96)
            {
                addressed.insert (((framed[at + 7] << 1) | 1) & framed[at + 8]);
            }
        }

        Assert::AreEqual ((size_t) kSectors, addressed.size(), L"Every sector's address field");
        Assert::IsTrue (result.weak.empty(), L"No weak bytes");
    }


    //  A track's bytes as a controller frames them from its bits.
    static void  FrameTrack (DiskImage & image, int slot, std::vector<Byte> & outBytes)
    {
        size_t  count = image.GetTrackBitCount (slot);
        size_t  at    = 0;
        Byte    value = 0;



        outBytes.clear();

        for (size_t bit = 0; bit < 2 * count; bit++)
        {
            value = (Byte) ((value << 1) | image.ReadBit (slot, at));
            at    = (at + 1) % count;

            if (value & 0x80)
            {
                outBytes.push_back (value);
                value = 0;
            }
        }
    }


    static constexpr size_t  kWindowBits     = 200;


    //  The disk bytes a 16-sector track's data fields use.
    static constexpr Byte  s_kDiskBytes[] =
    {
        0x96, 0x97, 0x9A, 0x9B, 0x9D, 0x9E, 0x9F, 0xA6, 0xA7, 0xAB, 0xAC, 0xAD, 0xAE, 0xAF, 0xB2, 0xB3,
        0xB4, 0xB5, 0xB6, 0xB7, 0xB9, 0xBA, 0xBB, 0xBC, 0xBD, 0xBE, 0xBF, 0xCB, 0xCD, 0xCE, 0xCF, 0xD3,
        0xD6, 0xD7, 0xD9, 0xDA, 0xDB, 0xDC, 0xDD, 0xDE, 0xDF, 0xE5, 0xE6, 0xE7, 0xE9, 0xEA, 0xEB, 0xEC,
        0xED, 0xEE, 0xEF, 0xF2, 0xF3, 0xF4, 0xF5, 0xF6, 0xF7, 0xF9, 0xFA, 0xFB, 0xFC, 0xFD, 0xFE, 0xFF,
    };


    //  An earlier capture's reads go after the reads a position has, and a
    //  position only the earlier capture read is added.
    TEST_METHOD (AnEarlierCapturesReads_AreAddedAfterAPositionsReads)
    {
        std::vector<CassoLinkCapture::Position>  positions (1);
        std::vector<CassoLinkCapture::Position>  earlier (2);

        positions[0].position = 4;
        positions[0].reads    = { { 1 }, { 2 } };
        positions[0].delays   = { 0, 1 };
        earlier[0].position   = 4;
        earlier[0].reads      = { { 3 } };
        earlier[0].delays     = { 0 };
        earlier[1].position   = 0;
        earlier[1].reads      = { { 9 } };
        earlier[1].delays     = { 1 };

        CassoLinkCapture::MergeReads (positions, earlier);

        Assert::AreEqual ((size_t) 2, positions.size());
        Assert::AreEqual (0, positions[0].position, L"In order of position");
        Assert::AreEqual ((size_t) 3, positions[1].reads.size());
        Assert::IsTrue (positions[1].reads[0] == std::vector<Byte> { 1 } && positions[1].reads[2] == std::vector<Byte> { 3 }, L"The reads it had first");
        Assert::IsTrue (positions[1].delays == std::vector<Byte> { 0, 1, 0 });
    }


    //  A standard 16-sector track's revolution, with `syncs` sync bytes
    //  before each field and its sectors' data from `seed`, 0 for the
    //  track's. A sector's data field begins at GetDataAt.
    static std::vector<Byte>  MakeStandardRevolution (int track, size_t syncs = 8, uint32_t seed = 0)
    {
        static constexpr int   kSectors = 16;
        static constexpr Byte  kVolume  = 254;

        std::vector<Byte>  revolution;



        seed = (seed == 0) ? (uint32_t) (track * 7919 + 1) : seed;

        auto  oddEven = [&revolution] (Byte value)
        {
            revolution.push_back ((Byte) ((value >> 1) | 0xAA));
            revolution.push_back ((Byte) (value | 0xAA));
        };

        for (int number = 0; number < kSectors; number++)
        {
            std::vector<Byte>  data (NibbleFormat::kSectorByteSize);
            std::vector<Byte>  nibbles;

            revolution.insert (revolution.end(), syncs, 0xFF);
            revolution.insert (revolution.end(), { 0xD5, 0xAA, 0x96 });
            oddEven (kVolume);
            oddEven ((Byte) track);
            oddEven ((Byte) number);
            oddEven ((Byte) (kVolume ^ track ^ number));
            revolution.insert (revolution.end(), { 0xDE, 0xAA, 0xEB });
            revolution.insert (revolution.end(), syncs, 0xFF);
            revolution.insert (revolution.end(), { 0xD5, 0xAA, 0xAD });

            for (Byte & value : data)
            {
                seed  = seed * 1103515245u + 12345u;
                value = (Byte) (seed >> 16);
            }

            EncodeDataField (data, nibbles);
            revolution.insert (revolution.end(), nibbles.begin(), nibbles.end());
            revolution.insert (revolution.end(), { 0xDE, 0xAA, 0xEB });
        }

        return revolution;
    }


    //  The first nibble of a sector's data field in MakeStandardRevolution's
    //  revolution.
    static size_t  GetDataAt (int sector, size_t syncs = 8)
    {
        static constexpr size_t  kAddress = 3 + 8 + 3;
        static constexpr size_t  kProlog  = 3;

        size_t  sectorBytes = 2 * syncs + kAddress + kProlog + NibbleFormat::kDataNibbleCount + 3;



        return (size_t) sector * sectorBytes + syncs + kAddress + syncs + kProlog;
    }


    //  A whole track's reads of a standard 16-sector track, each read
    //  `tenths` tenths of a revolution, starting at another byte.
    static CassoLinkCapture::Position  MakeStandardPosition (int track, size_t tenths = 15)
    {
        return MakeReadsOf (track, { MakeStandardRevolution (track) }, tenths);
    }


    //  A whole track's reads of revolutions: each read of the last one when
    //  there are fewer than kWholeReads.
    static CassoLinkCapture::Position  MakeReadsOf (int track, const std::vector<std::vector<Byte>> & revolutions, size_t tenths = 15)
    {
        CassoLinkCapture::Position  position;



        position.position = track * 4;

        for (size_t read = 0; read < CassoLinkCapture::kWholeReads; read++)
        {
            const std::vector<Byte>  & revolution = revolutions[std::min (read, revolutions.size() - 1)];
            std::vector<Byte>          bytes;
            size_t                     first      = read * 997;

            for (size_t at = 0; at < revolution.size() * tenths / 10; at++)
            {
                bytes.push_back (revolution[(first + at) % revolution.size()]);
            }

            position.reads.push_back (bytes);
            position.delays.push_back (CassoLinkCapture::kWholeDelays[read]);
        }

        return position;
    }


    //  A position's data fields with a prologue DOS 3.3 doesn't read, as a
    //  protected track's are, so the checksums can't vouch for the stream.
    static void  HideDataFields (CassoLinkCapture::Position & ioPosition)
    {
        for (std::vector<Byte> & read : ioPosition.reads)
        {
            for (size_t at = 2; at < read.size(); at++)
            {
                if (read[at - 2] == 0xD5 && read[at - 1] == 0xAA && read[at] == 0xAD)
                {
                    read[at] = 0xAE;
                }
            }
        }
    }


    //  Whether a WOZ's track 0 has the bits of another's, turned by any
    //  amount.
    static bool  IsTurnedTrack (const DiskImage & woz, const DiskImage & other)
    {
        int          track      = woz.ResolveQuarterTrack (0);
        int          otherTrack = other.ResolveQuarterTrack (0);
        size_t       bits       = woz.GetTrackBitCount (track);
        std::string  mine;
        std::string  theirs;



        for (size_t at = 0; at < bits; at++)
        {
            mine.push_back (woz.ReadBit (track, at) ? '1' : '0');
        }

        for (size_t at = 0; at < other.GetTrackBitCount (otherTrack); at++)
        {
            theirs.push_back (other.ReadBit (otherTrack, at) ? '1' : '0');
        }

        return mine.size() == theirs.size() && (mine + mine).find (theirs) != std::string::npos;
    }


    //  The WOZ of a standard track 0 whose data fields are hidden
    //  (HideDataFields), with the reads at `bad` replaced by reads of other
    //  tracks, as reads that skipped bytes align with no other.
    static void  BuildWithBadReads (std::initializer_list<size_t> bad, CassoLinkCapture::Result & outResult, DiskImage & outWoz)
    {
        std::vector<CassoLinkCapture::Position>  positions { MakeStandardPosition (0, 22) };
        int                                      other     = 17;



        HideDataFields (positions[0]);

        for (size_t read : bad)
        {
            positions[0].reads[read] = MakeStandardPosition (other++, 22).reads[read];
        }

        AssertSucceeded (CassoLinkCapture::BuildWoz (positions, 0, "2026-12-16T00:00:00Z", 1, outResult));

        if (!outResult.woz.empty())
        {
            AssertSucceeded (WozLoader::Load (outResult.woz, outWoz));
        }
    }


    //  A capture's WOZ has a format stamp, with each track's marks and the
    //  capture's facts.
    TEST_METHOD (ACapturesWoz_HasAFormatStamp)
    {
        static constexpr int  kTracks  = 3;
        static constexpr int  kSectors = 16;

        std::vector<CassoLinkCapture::Position>  positions;
        CassoLinkCapture::Result                 result;
        std::string                              text;
        StampState                               state = StampState::Absent;
        FormatStamp                              stamp;



        for (int track = 0; track < kTracks; track++)
        {
            positions.push_back (MakeStandardPosition (track));
        }

        AssertSucceeded (CassoLinkCapture::BuildWoz (positions, (kTracks - 1) * 4, "2026-11-12T00:00:00Z", 1, result));
        AssertSucceeded (FormatStampChunk::GetStampFromFile (result.woz, text, state, stamp));

        Assert::IsTrue   (state == StampState::Readable);
        Assert::IsTrue   (stamp.source == StampSource::Capture);
        Assert::IsTrue   (stamp.hasCapture);
        Assert::AreEqual (kTracks * (int) CassoLinkCapture::kWholeReads, stamp.capture.reads);
        Assert::AreEqual (std::string ("2026-11-12T00:00:00Z"), stamp.written);
        Assert::IsTrue   (stamp.tracks.size() >= (size_t) kTracks);
        Assert::IsTrue   (stamp.tracks[1].addressPrologs == std::vector<std::vector<Byte>> { { 0xD5, 0xAA, 0x96 } });
        Assert::AreEqual (kSectors, stamp.tracks[1].sectorsGood);
        Assert::IsTrue   (stamp.tracks[1].hasCapture);
    }

    //  A capture whose reads found the disk write-protected is a
    //  write-protected WOZ, and the reads file has it; one whose reads didn't
    //  isn't.
    TEST_METHOD (AWriteProtectedDisksReads_AreAWriteProtectedWoz)
    {
        static constexpr size_t  kInfoProtected = 22;

        for (bool protect : { true, false })
        {
            std::vector<CassoLinkCapture::Position>  positions { MakeStandardPosition (0) };
            std::vector<CassoLinkCapture::Position>  parsed;
            std::vector<Byte>                        file;
            CassoLinkCapture::Result                 result;



            positions[0].writeProtected = protect;

            AssertSucceeded (CassoLinkCapture::BuildWoz (positions, 0, "2026-11-12T00:00:00Z", 1, result));

            Assert::AreEqual (protect, result.writeProtected, L"The result has the protection");
            Assert::AreEqual ((Byte) (protect ? 1 : 0), result.woz[kInfoProtected], L"The WOZ's INFO has it");

            CassoLinkCapture::SerializeReads (positions, file);
            AssertSucceeded (CassoLinkCapture::ParseReads (file, parsed));
            Assert::AreEqual (protect, parsed[0].writeProtected, L"The reads file has it");
        }
    }


    //  Two standard whole tracks' reads build a WOZ with a stream for each,
    //  nothing weak or unstable. The quarter tracks next to each whole track
    //  are its stream, and the half track between them doesn't have a stream.
    TEST_METHOD (TwoStandardTracksReads_AreAWozOfTwoStreams)
    {
        std::vector<CassoLinkCapture::Position>  positions { MakeStandardPosition (0, 22), MakeStandardPosition (1, 22) };
        CassoLinkCapture::Result                 result;
        DiskImage                                woz;



        AssertSucceeded (CassoLinkCapture::BuildWoz (positions, 4, "2026-11-12T00:00:00Z", 1, result));
        AssertSucceeded (WozLoader::Load (result.woz, woz));

        Assert::AreEqual ((size_t) 2, result.streams.size(), L"The two whole tracks");
        Assert::IsTrue   (result.unstable.empty());
        Assert::IsTrue   (result.weak.empty());
        Assert::AreEqual (woz.ResolveQuarterTrack (0), woz.ResolveQuarterTrack (1), L"Quarter track 1 is track 0's stream");
        Assert::AreEqual (woz.ResolveQuarterTrack (4), woz.ResolveQuarterTrack (3), L"Quarter track 3 is track 1's stream");
        Assert::AreNotEqual (woz.ResolveQuarterTrack (0), woz.ResolveQuarterTrack (4));
        Assert::AreEqual (-1, woz.ResolveQuarterTrack (2), L"The half track");
    }


    //  A damaged track whose every data field reads otherwise on the next turn
    //  has a stream, with each field taken from a turn that reads it.
    TEST_METHOD (ATrackWhoseDataFieldsDontRepeat_HasEverySector)
    {
        static constexpr size_t  kSectors = 16;
        static constexpr size_t  kTenths  = 22;

        std::vector<CassoLinkCapture::Position>  positions { MakeStandardPosition (0, kTenths), MakeStandardPosition (1, kTenths) };
        size_t                                   length    = MakeStandardRevolution (1).size();
        uint32_t                                 seed      = 2468;
        CassoLinkCapture::Result                 result;
        DiskImage                                woz;



        //  Every other data field of each turn is noise, and the rest of
        //  them on the turn after.
        for (size_t read = 0; read < positions[1].reads.size(); read++)
        {
            for (size_t at = 0; at < positions[1].reads[read].size(); at++)
            {
                size_t  place  = (at + read * 997) % length;
                size_t  turn   = (at + read * 997) / length;
                size_t  sector = place * kSectors / length;
                size_t  data   = GetDataAt ((int) sector);
                bool    isData = place >= data && place < data + NibbleFormat::kDataNibbleCount;

                if (isData && (sector + turn + read) % 2 == 0)
                {
                    seed                          = seed * 1103515245u + 12345u;
                    positions[1].reads[read][at] = (Byte) (0xB6 | ((seed >> 16) & 0x49));
                }
            }
        }

        AssertSucceeded (CassoLinkCapture::BuildWoz (positions, 4, "2026-12-23T00:00:00Z", 1, result));
        AssertSucceeded (WozLoader::Load (result.woz, woz));

        Assert::AreEqual ((size_t) 2, result.streams.size(), L"Both tracks have a stream");
        Assert::IsTrue   (woz.ResolveQuarterTrack (4) >= 0, L"The damaged track is in the image");
        Assert::IsTrue   (result.unstable.empty(), L"Every sector of it decodes");
    }


    //  A position's reads of a damaged track, each turn unlike the others: the
    //  sync bytes are at the same places, and the address fields and data
    //  differ. With `isOwn`, the first turn of each read has the track's
    //  address fields, and the other turns have none.
    static CassoLinkCapture::Position  MakeDamagedPosition (int position, size_t syncs, bool isOwn)
    {
        static constexpr int     kTurns = 3;
        static constexpr size_t  kBytes = 13312;

        CassoLinkCapture::Position  made;
        int                         other = 40;



        made.position = position;

        for (size_t read = 0; read < CassoLinkCapture::kWholeReads; read++)
        {
            std::vector<Byte>  bytes;

            for (int turn = 0; turn < kTurns; turn++, other++)
            {
                std::vector<Byte>  revolution = MakeStandardRevolution (isOwn ? position / 4 : other, syncs, (uint32_t) other * 7919);

                for (size_t at = 0; isOwn && turn > 0 && at + 2 < revolution.size(); at++)
                {
                    if (revolution[at] == 0xD5 && revolution[at + 2] == 0x96)
                    {
                        revolution[at] = 0xD7;
                    }
                }

                bytes.insert (bytes.end(), revolution.begin(), revolution.end());
            }

            bytes.resize (std::min (bytes.size(), kBytes));
            made.reads.push_back (std::move (bytes));
            made.delays.push_back (CassoLinkCapture::kWholeDelays[read]);
        }

        return made;
    }


    static bool  HasText (const std::vector<Byte> & file, std::string_view text)
    {
        return std::search (file.begin(), file.end(), text.begin(), text.end()) != file.end();
    }


    //  A damaged track that reads differently on every turn isn't in the
    //  image. The capture's marks and the WOZ's notes list it.
    TEST_METHOD (ATrackThatNeverReadsTheSameTwice_IsListedAsLeftOut)
    {
        static constexpr size_t  kSyncs = 8;

        std::vector<CassoLinkCapture::Position>  positions { MakeStandardPosition (0), MakeDamagedPosition (4, kSyncs, false) };
        CassoLinkCapture::Result                 result;



        AssertSucceeded (CassoLinkCapture::BuildWoz (positions, 4, "2026-12-23T00:00:00Z", 1, result));

        Assert::IsTrue   (result.streams == std::vector<int> { 0 }, L"The image has track 0 alone");
        Assert::IsTrue   (result.leftOut == std::vector<int> { 4 }, L"Track 1 is left out");
        Assert::AreEqual (std::string ("left out 1"), CassoLinkCapture::FormatMarks (result));
        Assert::IsTrue   (HasText (result.woz, " Track 1 could not be read consistently and was not added to the image."), L"The notes have the track");
    }


    //  So is one with no runs of sync bytes whose address fields read right
    //  only once, and one whose reads are too short to repeat. The two are one
    //  sentence of the notes.
    TEST_METHOD (TracksWhoseAddressFieldsReadOnce_AreListedAsLeftOut)
    {
        static constexpr size_t  kFewSyncs = 2;
        static constexpr size_t  kSyncs    = 8;
        static constexpr size_t  kShort    = 3000;

        std::vector<CassoLinkCapture::Position>  positions { MakeStandardPosition (0), MakeDamagedPosition (4, kFewSyncs, true), MakeDamagedPosition (8, kSyncs, false) };
        CassoLinkCapture::Result                 result;



        for (std::vector<Byte> & read : positions[2].reads)
        {
            read.resize (kShort);
        }

        AssertSucceeded (CassoLinkCapture::BuildWoz (positions, 8, "2026-12-23T00:00:00Z", 1, result));

        Assert::IsTrue   (result.leftOut == std::vector<int> { 4, 8 }, L"Tracks 1 and 2 are left out");
        Assert::AreEqual (std::string ("left out 1, 2"), CassoLinkCapture::FormatMarks (result));
        Assert::IsTrue   (HasText (result.woz, " Tracks 1, 2 could not be read consistently and were not added to the image."), L"The notes have both");

        //  The next image built into the same result has a new list.
        AssertSucceeded (CassoLinkCapture::BuildWoz ({ positions[0] }, 0, "2026-12-23T00:00:00Z", 1, result));
        Assert::IsTrue (result.leftOut.empty(), L"The next image has no such track");
    }


    //  An unformatted track, which reads as noise, isn't listed, and neither
    //  is one that reads as a single value.
    TEST_METHOD (AnUnformattedTrack_IsNotListedAsLeftOut)
    {
        static constexpr size_t  kBytes = 13312;

        std::vector<CassoLinkCapture::Position>  positions { MakeStandardPosition (0), {}, {}, {} };
        uint32_t                                 seed      = 97;
        CassoLinkCapture::Result                 result;



        for (int track = 1; track < (int) positions.size(); track++)
        {
            positions[(size_t) track].position = track * 4;

            for (size_t read = 0; read < CassoLinkCapture::kWholeReads; read++)
            {
                std::vector<Byte>  bytes (kBytes, track == 2 ? (Byte) 0xFF : (Byte) 0x80);

                for (Byte & value : bytes)
                {
                    seed  = seed * 1103515245u + 12345u;
                    value = track == 1 ? (Byte) (0x80 | (seed >> 16)) : value;
                }

                positions[(size_t) track].reads.push_back (std::move (bytes));
                positions[(size_t) track].delays.push_back (CassoLinkCapture::kWholeDelays[read]);
            }
        }

        AssertSucceeded (CassoLinkCapture::BuildWoz (positions, 12, "2026-12-23T00:00:00Z", 1, result));

        Assert::IsTrue  (result.streams == std::vector<int> { 0 }, L"The image has track 0 alone");
        Assert::IsTrue  (result.leftOut.empty(), L"No track is left out");
        Assert::IsTrue  (CassoLinkCapture::FormatMarks (result).empty());
        Assert::IsFalse (HasText (result.woz, "could not be read"));
    }


    //  A position between tracks isn't listed, whether nothing in it repeats
    //  or it is dropped as a read of both tracks beside it.
    TEST_METHOD (APositionBetweenTracks_IsNotListedAsLeftOut)
    {
        static constexpr size_t  kSyncs = 8;

        std::vector<CassoLinkCapture::Position>  positions { MakeStandardPosition (0, 22), MakeStandardPosition (1, 22), MakeDamagedPosition (1, kSyncs, false), MakeStandardPosition (0, 22) };
        CassoLinkCapture::Result                 result;



        //  Track 0's address fields, with no data field that decodes.
        positions[3].position = 2;
        HideDataFields (positions[3]);

        AssertSucceeded (CassoLinkCapture::BuildWoz (positions, 4, "2026-12-23T00:00:00Z", 1, result));

        Assert::IsTrue (result.streams == std::vector<int> { 0, 4 }, L"The image has the whole tracks alone");
        Assert::IsTrue (result.leftOut.empty(), L"No track is left out");
    }


    //  A position's reads of a revolution whose data fields DOS 3.3 doesn't
    //  read. Its address fields have a track number of `track`, not the
    //  position's, as some protected disks' do. One nibble in `every` of each
    //  data field, from `from` on, is wrong; 0 for none.
    static CassoLinkCapture::Position  MakeProtectedPosition (int position, int track, size_t every = 0, size_t from = 0, uint32_t seed = 0)
    {
        static constexpr int  kSectors = 16;

        std::vector<Byte>           revolution = MakeStandardRevolution (track, 8, seed);
        CassoLinkCapture::Position  made;



        for (int sector = 0; sector < kSectors && every > 0; sector++)
        {
            for (size_t at = from; at < NibbleFormat::kDataNibbleCount; at += every)
            {
                Byte  & nibble = revolution[GetDataAt (sector) + at];

                nibble = nibble == 0xAB ? (Byte) 0xAD : (Byte) 0xAB;
            }
        }

        made          = MakeReadsOf (0, { revolution }, 22);
        made.position = position;

        HideDataFields (made);

        return made;
    }


    static constexpr int     kProtectedLower = 20;     // the track numbers in the address fields of MakeProtectedPosition's tracks
    static constexpr int     kProtectedUpper = 21;
    static constexpr size_t  kErrorEvery     = 22;     // more wrong nibbles than two reads with the same stream have


    //  A half track and a quarter track read as noisy copies of the track
    //  beside each are that track's stream. The quarter track's weak bits
    //  aren't noted, since the image doesn't have its stream.
    TEST_METHOD (NoisyReadsBetweenTracks_AreTheTracksBesideThem)
    {
        static constexpr int     kNoiseSector = 6;
        static constexpr size_t  kNoiseBytes  = 40;
        static constexpr size_t  kNoiseAfter  = 80;     // from the address field
        static constexpr size_t  kAddressAt   = 8;      // the first address field, after the sync bytes
        static constexpr size_t  kFieldBytes  = 11;     // its prolog and values

        std::vector<CassoLinkCapture::Position>  positions  { MakeProtectedPosition (0, kProtectedLower), MakeProtectedPosition (4, kProtectedUpper), MakeProtectedPosition (2, kProtectedLower, kErrorEvery), MakeProtectedPosition (3, kProtectedUpper, kErrorEvery) };
        std::vector<Byte>                        revolution = MakeStandardRevolution (kProtectedUpper);
        auto                                     field      = revolution.begin() + (ptrdiff_t) (GetDataAt (kNoiseSector) - GetDataAt (0) + kAddressAt);
        uint32_t                                 seed       = 97;
        CassoLinkCapture::Result                 result;
        DiskImage                                woz;



        //  Other bytes on each pass over part of a data field.
        for (std::vector<Byte> & read : positions[3].reads)
        {
            for (size_t at = 0; at + kNoiseAfter + kNoiseBytes <= read.size(); at++)
            {
                if (!std::equal (field, field + (ptrdiff_t) kFieldBytes, read.begin() + (ptrdiff_t) at))
                {
                    continue;
                }

                for (size_t each = 0; each < kNoiseBytes; each++)
                {
                    seed                          = seed * 1103515245u + 12345u;
                    read[at + kNoiseAfter + each] = (Byte) (0x80 | (seed >> 16));
                }
            }
        }

        AssertSucceeded (CassoLinkCapture::BuildWoz (positions, 4, "2026-12-22T00:00:00Z", 1, result));
        AssertSucceeded (WozLoader::Load (result.woz, woz));

        Assert::AreEqual ((size_t) 2, result.streams.size(), L"The two whole tracks");
        Assert::AreEqual (woz.ResolveQuarterTrack (0), woz.ResolveQuarterTrack (2), L"The half track is the lower track's");
        Assert::AreEqual (woz.ResolveQuarterTrack (4), woz.ResolveQuarterTrack (3), L"The quarter track is the upper track's");
        Assert::IsTrue   (result.weak.empty(), L"No weak bits noted");
    }


    //  A half track that is a noisy read of both tracks beside it, as on a
    //  disk with one ring of data on both, is the stream of the one with more
    //  of its bits.
    TEST_METHOD (ANoisyReadOfBothTracks_IsTheNearerOne)
    {
        static constexpr size_t  kFrom = 11;

        for (bool isLower : { true, false })
        {
            std::vector<CassoLinkCapture::Position>  positions { MakeProtectedPosition (0, kProtectedLower, isLower ? 0 : kErrorEvery, kFrom), MakeProtectedPosition (4, kProtectedLower, isLower ? kErrorEvery : 0, kFrom), MakeProtectedPosition (2, kProtectedLower, kErrorEvery) };
            CassoLinkCapture::Result                 result;
            DiskImage                                woz;



            AssertSucceeded (CassoLinkCapture::BuildWoz (positions, 4, "2026-12-22T00:00:00Z", 1, result));
            AssertSucceeded (WozLoader::Load (result.woz, woz));

            Assert::AreNotEqual (woz.ResolveQuarterTrack (0), woz.ResolveQuarterTrack (4));
            Assert::AreEqual    (woz.ResolveQuarterTrack (isLower ? 0 : 4), woz.ResolveQuarterTrack (2), isLower ? L"The lower track" : L"The upper track");
        }
    }


    //  A quarter track with another track's sectors, and a half track with a
    //  track's address fields and other data, have separate streams.
    TEST_METHOD (OtherDataBetweenTracks_HasASeparateStream)
    {
        static constexpr int       kOther = 33;
        static constexpr uint32_t  kSeed  = 5;

        std::vector<CassoLinkCapture::Position>  positions { MakeProtectedPosition (0, kProtectedLower), MakeProtectedPosition (4, kProtectedUpper), MakeProtectedPosition (2, kProtectedLower, 0, 0, kSeed), MakeProtectedPosition (3, kOther) };
        CassoLinkCapture::Result                 result;
        DiskImage                                woz;



        AssertSucceeded (CassoLinkCapture::BuildWoz (positions, 4, "2026-12-22T00:00:00Z", 1, result));
        AssertSucceeded (WozLoader::Load (result.woz, woz));

        Assert::IsTrue (result.streams == std::vector<int> { 0, 2, 3, 4 }, L"Each position has a stream");
        Assert::AreEqual (positions.size(), (std::set<int> { woz.ResolveQuarterTrack (0), woz.ResolveQuarterTrack (2), woz.ResolveQuarterTrack (3), woz.ResolveQuarterTrack (4) }).size(), L"None is another's");
    }


    //  A stream with no address fields, like neither track beside it, is
    //  separate.
    TEST_METHOD (AStreamWithNoAddressFields_IsSeparate)
    {
        static constexpr size_t  kBytes = 6300;

        std::vector<CassoLinkCapture::Position>  positions  { MakeProtectedPosition (0, kProtectedLower), MakeProtectedPosition (4, kProtectedUpper) };
        std::vector<Byte>                        revolution;
        uint32_t                                 seed       = 4321;
        CassoLinkCapture::Result                 result;
        DiskImage                                woz;



        while (revolution.size() < kBytes)
        {
            seed = seed * 1103515245u + 12345u;
            revolution.push_back ((Byte) (0xB6 | ((seed >> 16) & 0x49)));
        }

        positions.push_back (MakeReadsOf (0, { revolution }, 22));
        positions.back().position = 2;

        AssertSucceeded (CassoLinkCapture::BuildWoz (positions, 4, "2026-12-22T00:00:00Z", 1, result));
        AssertSucceeded (WozLoader::Load (result.woz, woz));

        Assert::IsTrue (result.streams == std::vector<int> { 0, 2, 4 }, L"Each position has a stream");
        Assert::AreEqual (kBytes * CHAR_BIT, woz.GetTrackBitCount (woz.ResolveQuarterTrack (2)), L"The half track's length");
    }


    //  A noisy read of a track whose reads don't align is separate: the
    //  track's stream is a single read's.
    TEST_METHOD (ANoisyReadOfAnUnstableTrack_IsSeparate)
    {
        std::vector<CassoLinkCapture::Position>  positions   { MakeProtectedPosition (0, kProtectedLower), {}, MakeProtectedPosition (3, kProtectedUpper, kErrorEvery) };
        std::vector<std::vector<Byte>>           revolutions { MakeStandardRevolution (kProtectedUpper) };
        CassoLinkCapture::Result                 result;
        DiskImage                                woz;
        int                                      other       = 40;



        while (revolutions.size() < CassoLinkCapture::kWholeReads)
        {
            revolutions.push_back (MakeStandardRevolution (other++));
        }

        positions[1] = MakeReadsOf (1, revolutions);
        HideDataFields (positions[1]);

        AssertSucceeded (CassoLinkCapture::BuildWoz (positions, 4, "2026-12-22T00:00:00Z", 1, result));
        AssertSucceeded (WozLoader::Load (result.woz, woz));

        Assert::IsTrue (result.unstable == std::vector<int> { 4 }, L"The upper track is unstable");
        Assert::IsTrue (result.streams == std::vector<int> { 0, 3, 4 }, L"The quarter track has a stream");
    }


    //  A read at kZeroBitDelay that doesn't align, as some of a //c's do on a
    //  copy-protected disk, is left out: the track has the bits of the
    //  reads that align and nothing weak or unstable. Here the read is of
    //  another track.
    TEST_METHOD (AZeroBitReadThatDoesNotAlign_LeavesTheTrackAsItIs)
    {
        std::vector<CassoLinkCapture::Position>  plain    { MakeStandardPosition (0, 22) };
        std::vector<CassoLinkCapture::Position>  zeroBits { MakeStandardPosition (0, 22) };
        CassoLinkCapture::Result                 plainResult;
        CassoLinkCapture::Result                 zeroBitsResult;
        DiskImage                                plainWoz;
        DiskImage                                zeroBitsWoz;
        std::vector<Byte>                        other    = MakeStandardPosition (17, 22).reads[0];



        //  Data fields with a prologue DOS 3.3 doesn't read, as a protected
        //  track's are, so the checksums can't vouch for the stream.
        for (CassoLinkCapture::Position * position : { &plain[0], &zeroBits[0] })
        {
            for (std::vector<Byte> & read : position->reads)
            {
                for (size_t at = 2; at < read.size(); at++)
                {
                    if (read[at - 2] == 0xD5 && read[at - 1] == 0xAA && read[at] == 0xAD)
                    {
                        read[at] = 0xAE;
                    }
                }
            }
        }

        zeroBits[0].reads.push_back (std::move (other));
        zeroBits[0].delays.resize (zeroBits[0].reads.size() - 1, 0);
        zeroBits[0].delays.push_back (CassoLinkCapture::kZeroBitDelay);

        AssertSucceeded (CassoLinkCapture::BuildWoz (plain, 0, "2026-12-03T00:00:00Z", 1, plainResult));
        AssertSucceeded (CassoLinkCapture::BuildWoz (zeroBits,  0, "2026-12-03T00:00:00Z", 1, zeroBitsResult));

        Assert::IsTrue   (zeroBitsResult.unstable.empty(), L"The zero-bit read doesn't make the track unstable");
        Assert::IsTrue   (zeroBitsResult.weak.empty(),     L"Nor weak");
        AssertSucceeded (WozLoader::Load (plainResult.woz, plainWoz));
        AssertSucceeded (WozLoader::Load (zeroBitsResult.woz,  zeroBitsWoz));

        int     plainTrack     = plainWoz.ResolveQuarterTrack (0);
        int     zeroBitsTrack  = zeroBitsWoz.ResolveQuarterTrack (0);
        size_t  bits           = plainWoz.GetTrackBitCount (plainTrack);

        Assert::AreEqual (bits, zeroBitsWoz.GetTrackBitCount (zeroBitsTrack), L"The track is as long as the one without the read");

        for (size_t at = 0; at < bits; at++)
        {
            Assert::AreEqual (plainWoz.ReadBit (plainTrack, at), zeroBitsWoz.ReadBit (zeroBitsTrack, at), std::format (L"And has the same bits: bit {} of {}", at, bits).c_str());
        }
    }


    //  A first read that aligns with no other, as a read that skipped bytes
    //  does, is passed over: the track is made from the reads that align, and
    //  has their bits.
    TEST_METHOD (ABadFirstRead_IsPassedOver)
    {
        CassoLinkCapture::Result  goodResult;
        CassoLinkCapture::Result  badResult;
        DiskImage                 goodWoz;
        DiskImage                 badWoz;



        BuildWithBadReads ({}, goodResult, goodWoz);
        BuildWithBadReads ({ 0 }, badResult, badWoz);

        Assert::IsTrue (goodResult.unstable.empty(), L"The track of good reads is stable");
        Assert::IsTrue (badResult.unstable.empty(),  L"So is the one with a bad first read");
        Assert::IsTrue (IsTurnedTrack (badWoz, goodWoz), L"And has the good reads' bits");
    }


    //  So is a bad read after the first.
    TEST_METHOD (ABadMiddleRead_IsPassedOver)
    {
        CassoLinkCapture::Result  goodResult;
        CassoLinkCapture::Result  badResult;
        DiskImage                 goodWoz;
        DiskImage                 badWoz;



        BuildWithBadReads ({}, goodResult, goodWoz);
        BuildWithBadReads ({ 1 }, badResult, badWoz);

        Assert::IsTrue (badResult.unstable.empty(), L"The track with a bad middle read is stable");
        Assert::IsTrue (IsTurnedTrack (badWoz, goodWoz), L"And has the good reads' bits");
    }


    //  With two bad reads of three, no read has most of the others aligned to
    //  it, so the track is reported unstable.
    TEST_METHOD (TwoBadReadsOfThree_LeaveTheTrackUnstable)
    {
        CassoLinkCapture::Result  result;
        DiskImage                 woz;



        BuildWithBadReads ({ 0, 1 }, result, woz);

        Assert::AreEqual ((size_t) 1, result.unstable.size(), L"The track is unstable");
    }


    //  An RW18 track's revolution, one nibble per byte.
    static std::vector<Byte>  MakeRw18Revolution (const Rw18TrackPlan & plan)
    {
        InspectorTrackBuilder  builder;



        Rw18TestEncoder::AppendTrack (builder, plan);

        return builder.GetNibbles();
    }


    //  The RW18 sectors counted in a track with a fault in one sector.
    static int  CountFaultedRw18Sectors (Rw18Fault fault)
    {
        static constexpr int  kFaultSector = 2;

        Rw18TrackPlan  plan;



        plan.fault       = fault;
        plan.faultSector = kFaultSector;

        return CassoLinkCapture::CountRw18Sectors (MakeRw18Revolution (plan));
    }


    //  The WOZ of an RW18 track 0 whose reads after the first are of other
    //  tracks, so no two reads align and the stream is the first read's.
    static void  BuildRw18WithBadReads (const Rw18TrackPlan & plan, CassoLinkCapture::Result & outResult)
    {
        static constexpr size_t  kTenths = 22;

        std::vector<CassoLinkCapture::Position>  positions { MakeReadsOf (0, { MakeRw18Revolution (plan) }, kTenths) };
        int                                      other     = 17;



        for (size_t read = 1; read < positions[0].reads.size(); read++)
        {
            positions[0].reads[read] = MakeStandardPosition (other++, kTenths).reads[read];
        }

        AssertSucceeded (CassoLinkCapture::BuildWoz (positions, 0, "2026-12-21T00:00:00Z", 1, outResult));
    }


    TEST_METHOD (AGoodRw18Revolution_HasEverySectorCounted)
    {
        Assert::AreEqual (Rw18TestEncoder::kSectors, CassoLinkCapture::CountRw18Sectors (MakeRw18Revolution (Rw18TrackPlan())));
    }


    //  The revolution starts inside the first sector's data field, so the
    //  field crosses the revolution's end.
    TEST_METHOD (AnRw18DataFieldAcrossTheRevolutionsEnd_IsCounted)
    {
        static constexpr int  kInsideDataField = 500;

        Rw18TrackPlan  plan;



        plan.rotateBy = kInsideDataField;

        Assert::AreEqual (Rw18TestEncoder::kSectors, CassoLinkCapture::CountRw18Sectors (MakeRw18Revolution (plan)));
    }


    TEST_METHOD (AnRw18SectorThatDoesNotDecode_IsNotCounted)
    {
        Assert::AreEqual (Rw18TestEncoder::kSectors - 1, CountFaultedRw18Sectors (Rw18Fault::BadDataNibble),   L"A bad data nibble");
        Assert::AreEqual (Rw18TestEncoder::kSectors - 1, CountFaultedRw18Sectors (Rw18Fault::MissingSector),   L"A missing sector");
        Assert::AreEqual (Rw18TestEncoder::kSectors - 1, CountFaultedRw18Sectors (Rw18Fault::BadAddressCheck), L"A bad address check value");
    }


    TEST_METHOD (ARepeatedRw18Sector_IsCountedOnce)
    {
        Assert::AreEqual (Rw18TestEncoder::kSectors, CountFaultedRw18Sectors (Rw18Fault::RepeatedSector));
    }


    TEST_METHOD (AnRw18SectorWithAnotherTracksNumber_IsCounted)
    {
        Assert::AreEqual (Rw18TestEncoder::kSectors, CountFaultedRw18Sectors (Rw18Fault::WrongTrackNumber));
    }


    TEST_METHOD (AStandardRevolution_HasNoRw18Sectors)
    {
        InspectorTrackBuilder  builder;



        builder.AppendStandardTrack (DiskFieldKind::Sixteen, Rw18TestEncoder::kVolume, 0, InspectorTrackBuilder::FillPattern);

        Assert::AreEqual (0, CassoLinkCapture::CountRw18Sectors (builder.GetNibbles()));
    }


    //  The checksums of an RW18 track's sectors vouch for its stream when its
    //  reads don't align, as a standard track's do.
    TEST_METHOD (AnRw18TrackWithEverySectorGood_IsNotUnstable)
    {
        CassoLinkCapture::Result  result;



        BuildRw18WithBadReads (Rw18TrackPlan(), result);

        Assert::AreEqual ((size_t) 1, result.streams.size(), L"The track has a stream");
        Assert::IsTrue   (result.unstable.empty(), L"And isn't unstable");
    }


    //  The same reads with one data nibble of the RW18 track bad.
    TEST_METHOD (AnRw18TrackWithABadSector_IsUnstable)
    {
        CassoLinkCapture::Result  result;
        Rw18TrackPlan             plan;



        plan.fault = Rw18Fault::BadDataNibble;

        BuildRw18WithBadReads (plan, result);

        Assert::AreEqual ((size_t) 1, result.unstable.size(), L"The track is unstable");
    }


    //  Reads at kZeroBitDelay that read a stretch otherwise than the whole
    //  reads do, as a //c's do on a protected track, don't make it weak:
    //  weak bytes are found from the whole reads only.
    TEST_METHOD (ZeroBitReadsThatDiffer_DoNotMakeAStretchWeak)
    {
        std::vector<CassoLinkCapture::Position>  positions { MakeStandardPosition (0, 22) };
        CassoLinkCapture::Result                 result;
        std::vector<Byte>                        zeroBits;



        for (std::vector<Byte> & read : positions[0].reads)
        {
            for (size_t at = 2; at < read.size(); at++)
            {
                if (read[at - 2] == 0xD5 && read[at - 1] == 0xAA && read[at] == 0xAD)
                {
                    read[at] = 0xAE;
                }
            }
        }

        zeroBits = positions[0].reads[0];
        for (size_t turn = 0; turn + 1040 < zeroBits.size(); turn += zeroBits.size() * 10 / 22)
        {
            for (size_t at = turn + 1000; at < turn + 1040; at++)
            {
                zeroBits[at] = (Byte) (zeroBits[at] ^ 0x15);
            }
        }

        for (int each = 0; each < CassoLinkCapture::kZeroBitReads; each++)
        {
            positions[0].reads.push_back (zeroBits);
            positions[0].delays.push_back (CassoLinkCapture::kZeroBitDelay);
        }

        AssertSucceeded (CassoLinkCapture::BuildWoz (positions, 0, "2026-12-03T00:00:00Z", 1, result));

        Assert::IsTrue (result.weak.empty(),     L"The stretch isn't weak");
        Assert::IsTrue (result.unstable.empty(), L"Nor unstable");
    }


    //  Reads at kZeroBitDelay with the same bytes on a stretch the whole reads
    //  read otherwise outnumber them, but the track has the whole reads'
    //  bytes there: the stretch is voted on by the whole reads only.
    //  The stretch is in a gap, where no field is repaired.
    TEST_METHOD (ZeroBitReadsThatAgree_DoNotOutvoteTheWholeReads)
    {
        std::vector<CassoLinkCapture::Position>  positions { MakeStandardPosition (0, 22) };
        CassoLinkCapture::Result                 result;
        std::vector<Byte>                        zeroBits;
        std::vector<Byte>                        altered;
        std::vector<Byte>                        nibbles;
        size_t                                   gap       = 1000;



        for (std::vector<Byte> & read : positions[0].reads)
        {
            for (size_t at = 2; at < read.size(); at++)
            {
                if (read[at - 2] == 0xD5 && read[at - 1] == 0xAA && read[at] == 0xAD)
                {
                    read[at] = 0xAE;
                }
            }
        }

        zeroBits = positions[0].reads[0];

        while (gap + 8 < zeroBits.size() && std::any_of (zeroBits.begin() + (ptrdiff_t) gap, zeroBits.begin() + (ptrdiff_t) gap + 8, [] (Byte b) { return b != 0xFF; }))
        {
            gap++;
        }

        //  The same gap in each turn of the read: where the bytes before it
        //  are again.
        for (auto at = zeroBits.begin() + (ptrdiff_t) gap; at != zeroBits.end(); at = std::search (at + 1, zeroBits.end(), zeroBits.begin() + (ptrdiff_t) gap - 16, zeroBits.begin() + (ptrdiff_t) gap))
        {
            size_t  first = (size_t) (at - zeroBits.begin()) + (at == zeroBits.begin() + (ptrdiff_t) gap ? 0 : 16);

            for (size_t each = first + 2; each < first + 6 && each < zeroBits.size(); each++)
            {
                zeroBits[each] = 0xEA;
            }
        }

        altered.assign (zeroBits.begin() + (ptrdiff_t) gap - 8, zeroBits.begin() + (ptrdiff_t) gap + 8);

        for (int each = 0; each < 2 * CassoLinkCapture::kZeroBitReads; each++)
        {
            positions[0].reads.push_back (zeroBits);
            positions[0].delays.push_back (CassoLinkCapture::kZeroBitDelay);
        }

        AssertSucceeded (CassoLinkCapture::BuildWoz (positions, 0, "2026-12-03T00:00:00Z", 1, result));

        for (const auto & [value, zeros] : FrameTrack (result.woz))
        {
            nibbles.push_back (value);
        }

        Assert::IsTrue  (result.weak.empty(),     L"The gap isn't weak");
        Assert::IsTrue  (result.unstable.empty(), L"Nor unstable");
        Assert::IsFalse (std::search (nibbles.begin(), nibbles.end(), altered.begin(), altered.end()) != nibbles.end(), L"And the track doesn't have the zero-bit reads' bytes");
    }

    //  A track whose whole reads don't all align is aligned as noisy only
    //  when it was read more than kWholeReads times. Reads at kZeroBitDelay
    //  don't count toward that, so with them the track is built and
    //  reported as it is without them.
    TEST_METHOD (ZeroBitReads_DoNotMakeATrackNoisy)
    {
        std::vector<CassoLinkCapture::Position>  plain { MakeStandardPosition (0, 22) };
        CassoLinkCapture::Result                 plainResult;
        CassoLinkCapture::Result                 zeroBitsResult;
        DiskImage                                plainWoz;
        DiskImage                                zeroBitsWoz;



        for (std::vector<Byte> & read : plain[0].reads)
        {
            for (size_t at = 2; at < read.size(); at++)
            {
                if (read[at - 2] == 0xD5 && read[at - 1] == 0xAA && read[at] == 0xAD)
                {
                    read[at] = 0xAE;
                }
            }
        }

        plain[0].reads[1] = MakeStandardPosition (17, 22).reads[0];

        std::vector<CassoLinkCapture::Position>  zeroBits = plain;

        for (int each = 0; each < 2 * CassoLinkCapture::kZeroBitReads; each++)
        {
            zeroBits[0].reads.push_back (plain[0].reads[0]);
            zeroBits[0].delays.push_back (CassoLinkCapture::kZeroBitDelay);
        }

        AssertSucceeded (CassoLinkCapture::BuildWoz (plain, 0, "2026-12-03T00:00:00Z", 1, plainResult));
        AssertSucceeded (CassoLinkCapture::BuildWoz (zeroBits,  0, "2026-12-03T00:00:00Z", 1, zeroBitsResult));
        AssertSucceeded (WozLoader::Load (plainResult.woz, plainWoz));
        AssertSucceeded (WozLoader::Load (zeroBitsResult.woz,  zeroBitsWoz));

        Assert::IsTrue   (plainResult.unstable == zeroBitsResult.unstable, L"The track is reported as it is without the zero-bit reads");
        Assert::AreEqual (plainWoz.GetTrackBitCount (plainWoz.ResolveQuarterTrack (0)), zeroBitsWoz.GetTrackBitCount (zeroBitsWoz.ResolveQuarterTrack (0)), L"And is as long");
    }


    //  A track whose sector kSame has the data of the sector two before it,
    //  read once with two other sectors' data misread so that read doesn't
    //  align, is aligned as noisy. Its first read starts at sector kSame's
    //  data field, whose bytes repeat two sectors short of a revolution, at
    //  the earlier sector's copy. The WOZ has every sector, and a revolution
    //  of bits or more.
    TEST_METHOD (ATrackWithASectorLikeOneTwoBefore_KeepsEverySector)
    {
        static constexpr int     kSectors   = 16;
        static constexpr int     kSame      = 5;
        static constexpr int     kApart     = 2;
        static constexpr int     kMisread   = 10;
        static constexpr size_t  kSyncs     = 8;
        static constexpr size_t  kProlog    = 3;
        static constexpr size_t  kTenths    = 22;
        static constexpr size_t  kOtherRead = 997;
        static constexpr Byte    kFlip      = 0x15;

        std::vector<Byte>                        revolution = MakeStandardRevolution (0);
        std::vector<Byte>                        misread;
        std::vector<CassoLinkCapture::Position>  positions (1);
        CassoLinkCapture::Result                 result;
        std::vector<Byte>                        nibbles;
        std::set<int>                            sectors;
        DiskImage                                woz;
        size_t                                   length     = 0;



        std::copy_n (revolution.begin() + (ptrdiff_t) GetDataAt (kSame - kApart), NibbleFormat::kDataNibbleCount, revolution.begin() + (ptrdiff_t) GetDataAt (kSame));

        misread = revolution;

        for (int sector : { kMisread, kMisread + 1 })
        {
            for (size_t at = GetDataAt (sector); at < GetDataAt (sector) + NibbleFormat::kDataNibbleCount; at++)
            {
                misread[at] = (Byte) (misread[at] ^ kFlip);
            }
        }

        length                = revolution.size();
        positions[0].position = 0;

        for (size_t read = 0; read < CassoLinkCapture::kWholeReads; read++)
        {
            const std::vector<Byte>  & source = (read == 1) ? misread : revolution;
            size_t                     first  = (read == 0) ? GetDataAt (kSame) - kProlog - kSyncs : read * kOtherRead;
            std::vector<Byte>          bytes;

            for (size_t at = 0; at < length * kTenths / 10; at++)
            {
                bytes.push_back (source[(first + at) % length]);
            }

            positions[0].reads.push_back (std::move (bytes));
            positions[0].delays.push_back (CassoLinkCapture::kWholeDelays[read]);
        }

        AssertSucceeded (CassoLinkCapture::BuildWoz (positions, 0, "2026-12-14T00:00:00Z", 1, result));
        AssertSucceeded (WozLoader::Load (result.woz, woz));

        for (const auto & [value, zeros] : FrameTrack (result.woz))
        {
            nibbles.push_back (value);
        }

        for (size_t at = 0; at + 11 < nibbles.size(); at++)
        {
            if (nibbles[at] == 0xD5 && nibbles[at + 1] == 0xAA && nibbles[at + 2] == 0x96)
            {
                sectors.insert (((nibbles[at + 7] << 1) | 1) & nibbles[at + 8]);
            }
        }

        Assert::AreEqual ((size_t) kSectors, sectors.size(), L"The WOZ has every sector");
        Assert::IsTrue   (woz.GetTrackBitCount (woz.ResolveQuarterTrack (0)) >= length * 8, L"And a revolution of bits or more");
    }


    //  A window found once in the revolution can be at a second place in a
    //  read, far from where the windows around it are. Such a run of windows
    //  is removed. After a stretch with no flux changes its length, every
    //  later window is at the new distance, and those are all left in.
    TEST_METHOD (WindowsFarFromTheirNeighbors_AreDropped_AndADriftIsNot)
    {
        static constexpr size_t  kLength = 6000;
        static constexpr size_t  kLap    = 6400;      // where the read's second revolution starts
        static constexpr size_t  kFalse  = 2600;      // how far the second place is from the first
        static constexpr size_t  kDrift  = 2000;      // how much longer the stretch with no flux is

        using Hits = std::vector<std::pair<size_t, size_t>>;

        Hits  lone   = { { kLap + 100, 100 }, { kLap + 101, 101 }, { kLap + 300 + kFalse, 300 }, { kLap + 301 + kFalse, 301 }, { kLap + 500, 500 }, { kLap + 501, 501 } };
        Hits  left   = { { kLap + 100, 100 }, { kLap + 101, 101 }, { kLap + 500, 500 }, { kLap + 501, 501 } };
        Hits  drift  = { { kLap + 100, 100 }, { kLap + 101, 101 }, { kLap + 300 + kDrift, 300 }, { kLap + 301 + kDrift, 301 }, { kLap + 500 + kDrift, 500 } };
        Hits  after  = drift;
        Hits  start  = { { kLap + 300 + kFalse, 300 }, { kLap + 500, 500 }, { kLap + 501, 501 } };
        Hits  first  = start;
        Hits  end    = { { kLap + 500, 500 }, { kLap + 501, 501 }, { kLap + 700 + kFalse, 700 } };
        Hits  last   = end;
        Hits  twice  = { { kLap + 100, 100 }, { kLap + 300 + kFalse, 300 }, { kLap + 500, 500 }, { kLap + 501, 501 }, { kLap + 700 + kFalse, 700 }, { kLap + 900, 900 } };
        Hits  among  = { { kLap + 100, 100 }, { kLap + 500, 500 }, { kLap + 501, 501 }, { kLap + 900, 900 } };



        CassoLinkCapture::DropLoneHits (kLength, lone);
        CassoLinkCapture::DropLoneHits (kLength, after);
        CassoLinkCapture::DropLoneHits (kLength, first);
        CassoLinkCapture::DropLoneHits (kLength, last);
        CassoLinkCapture::DropLoneHits (kLength, twice);

        Assert::IsTrue (lone  == left,  L"The run at the second place is removed");
        Assert::IsTrue (after == drift, L"Windows after a drift are left in");
        Assert::IsTrue (first == start, L"A read's first window is left in");
        Assert::IsTrue (last  == end,   L"A read's last window is left in");
        Assert::IsTrue (twice == among, L"The windows between two runs at second places are left in");
    }


    //  A window at a second place in a read, nearer than a quarter of a
    //  revolution, is out of order among the windows around it, or has a gap
    //  beside it with far fewer bytes in the read than in the revolution, and
    //  is removed. Windows on the two sides of a stretch with no flux,
    //  which each pass reads in more or fewer bytes, are left in.
    TEST_METHOD (WindowsThatCannotBeAtTheirPlace_AreDropped)
    {
        using Hits = std::vector<std::pair<size_t, size_t>>;

        Hits  early  = { { 100, 100 }, { 101, 101 }, { 300, 900 }, { 500, 500 }, { 501, 501 }, { 700, 700 } };
        Hits  late   = { { 100, 100 }, { 101, 101 }, { 500, 500 }, { 501, 501 }, { 600, 200 }, { 601, 201 }, { 700, 700 } };
        Hits  sector = { { 100, 100 }, { 101, 101 }, { 102, 492 }, { 500, 500 }, { 501, 501 }, { 700, 700 } };
        Hits  left   = { { 100, 100 }, { 101, 101 }, { 500, 500 }, { 501, 501 }, { 700, 700 } };
        Hits  drift  = { { 100, 100 }, { 1100, 1000 }, { 1101, 1001 }, { 1500, 1300 }, { 1800, 1700 } };
        Hits  noise  = drift;
        Hits  none;



        CassoLinkCapture::DropMisplacedHits (early);
        CassoLinkCapture::DropMisplacedHits (late);
        CassoLinkCapture::DropMisplacedHits (sector);
        CassoLinkCapture::DropMisplacedHits (noise);
        CassoLinkCapture::DropMisplacedHits (none);

        Assert::IsTrue (early  == left,  L"A window too far into the revolution is removed");
        Assert::IsTrue (late   == left,  L"Windows too near its start are removed");
        Assert::IsTrue (sector == left,  L"A window a sector on, right after the last, is removed");
        Assert::IsTrue (noise  == drift, L"Windows around a stretch with no flux are left in");
        Assert::IsTrue (none.empty(),    L"No windows are none");
    }


    //  The bytes a drive's latch frames from a track's bits, each from the
    //  first one bit after the byte before.
    static std::vector<Byte>  LatchBits (const std::vector<uint8_t> & bits)
    {
        std::vector<Byte>  framed;
        Byte               value = 0;



        for (uint8_t bit : bits)
        {
            value = (Byte) ((value << 1) | bit);

            if ((value & 0x80) != 0)
            {
                framed.push_back (value);
                value = 0;
            }
        }

        return framed;
    }


    //  The bits at each place where the passes of MakeNoisyPosition differ:
    //  those of the first read's first pass, and those of every other pass.
    //  With isSwapped, each has the other's at the second place.
    struct NoisyMarks
    {
        std::vector<uint8_t>  first;
        std::vector<uint8_t>  others;
        bool                  isSwapped = false;
    };


    static constexpr size_t  kNoisyBlock    = 2600;    // the bytes of data on each side of the noise
    static constexpr size_t  kNoisyApart    = 40;      // the bytes between two places the passes differ
    static constexpr size_t  kNoisyDiffers  = 1500;    // the first of those places in the second block
    static constexpr size_t  kNoisySyncs    = 12;      // the sync bytes before each block
    static constexpr int     kNoisyPasses   = 3;       // the revolutions of each read
    static constexpr size_t  kNoisyReadSize = 13312;


    //  A block of a noisy track's data, no two parts of it alike, or of one
    //  value from kNoisyDiffers on.
    static std::vector<Byte>  MakeNoisyBlock (uint32_t seed, Byte filler)
    {
        std::vector<Byte>  block;



        for (size_t at = 0; at < kNoisyBlock; at++)
        {
            bool  isFiller = filler != 0 && at >= kNoisyDiffers && at < kNoisyDiffers + 4 * kNoisyApart;

            seed = seed * 1103515245u + 12345u;
            block.push_back (isFiller ? filler : s_kDiskBytes[(seed >> 16) % (std::size (s_kDiskBytes) - 1)]);
        }

        return block;
    }


    //  Three reads of a track of two blocks of data with a stretch with no
    //  flux between them, read as other bits on each pass and as more or
    //  fewer bytes. In the second block each pass has the bits of `marks` at
    //  kNoisyDiffers and again `apart` bytes later.
    static CassoLinkCapture::Position  MakeNoisyPosition (const std::vector<Byte> & before, const std::vector<Byte> & after, const NoisyMarks & marks, size_t apart)
    {
        static constexpr size_t  kNoiseBits = 2400;
        static constexpr size_t  kNoiseMore = 330;      // the bits each pass reads more of the noise than the one before

        CassoLinkCapture::Position  position;
        uint32_t                    seed     = 777;
        int                         pass     = 0;



        for (size_t read = 0; read < CassoLinkCapture::kWholeReads; read++)
        {
            std::vector<uint8_t>  bits;
            std::vector<Byte>     bytes;
            auto                  add = [&bits] (Byte value, int zeros)
            {
                for (int bit = 7; bit >= -zeros; bit--)
                {
                    bits.push_back (bit >= 0 ? (uint8_t) ((value >> bit) & 1) : (uint8_t) 0);
                }
            };

            for (int turn = 0; turn < kNoisyPasses; turn++, pass++)
            {
                const std::vector<uint8_t>  & here  = pass == 0 ? marks.first : marks.others;
                const std::vector<uint8_t>  & again = (pass == 0) != marks.isSwapped ? marks.first : marks.others;

                for (size_t sync = 0; sync < kNoisySyncs; sync++)
                {
                    add (0xFF, 2);
                }

                for (Byte value : before)
                {
                    add (value, 0);
                }

                for (size_t bit = 0; bit < kNoiseBits + kNoiseMore * (size_t) (pass % 4); bit++)
                {
                    seed = seed * 1103515245u + 12345u;
                    bits.push_back ((uint8_t) ((seed >> 16) % 10 < 4 ? 1 : 0));
                }

                for (size_t sync = 0; sync < kNoisySyncs; sync++)
                {
                    add (0xFF, 2);
                }

                for (size_t at = 0; at < after.size(); at++)
                {
                    if (at == kNoisyDiffers || at == kNoisyDiffers + apart)
                    {
                        const std::vector<uint8_t>  & mark = at == kNoisyDiffers ? here : again;

                        bits.insert (bits.end(), mark.begin(), mark.end());
                    }

                    add (after[at], 0);
                }
            }

            bytes = LatchBits (bits);
            bytes.resize (std::min (bytes.size(), kNoisyReadSize));

            position.reads.push_back (std::move (bytes));
            position.delays.push_back (CassoLinkCapture::kWholeDelays[read]);
        }

        return position;
    }


    //  Whether a WOZ's track 0 has a run of bytes, and that it has a stretch
    //  of zero bits, which MakeNoisyPosition's noise is written as.
    static bool  HasNoisyTrackBytes (const std::vector<Byte> & woz, std::span<const Byte> run)
    {
        static constexpr size_t  kLeastZeros = 1600;

        std::vector<std::pair<Byte, size_t>>  framed = FrameTrack (woz);
        std::vector<Byte>                     bytes;
        size_t                                most   = 0;



        for (const auto & [value, zeros] : framed)
        {
            bytes.push_back (value);
            most = std::max (most, zeros);
        }

        Assert::IsTrue (most >= kLeastZeros, L"The noise is written as zero bits");

        bytes.insert (bytes.end(), bytes.begin(), bytes.begin() + (ptrdiff_t) std::min (bytes.size(), run.size()));

        return std::search (bytes.begin(), bytes.end(), run.begin(), run.end()) != bytes.end();
    }


    //  On a track with a stretch with no flux, two bytes read otherwise on
    //  each pass with less than a window of good bytes between them, as on
    //  Ultima III's track 4: the good bytes are written, not zero bits.
    TEST_METHOD (BytesBetweenTwoThatDiffer_OnANoisyTrack_AreWritten)
    {
        static const NoisyMarks  kByte   = { { 1, 0, 1, 0, 1, 0, 1, 1 }, { 1, 1, 0, 1, 0, 1, 1, 0 } };
        std::vector<Byte>        before  = MakeNoisyBlock (11, 0);
        std::vector<Byte>        after   = MakeNoisyBlock (12, 0);
        std::span<const Byte>    between = std::span<const Byte> (after).subspan (kNoisyDiffers, kNoisyApart);
        CassoLinkCapture::Result result;



        AssertSucceeded (CassoLinkCapture::BuildWoz ({ MakeNoisyPosition (before, after, kByte, kNoisyApart) }, 0, "2026-12-22T00:00:00Z", 1, result));

        Assert::IsTrue (HasNoisyTrackBytes (result.woz, between));
    }


    //  The same with a byte more on every pass but the first at each place,
    //  so the read has more bytes there than the revolution.
    TEST_METHOD (BytesBetweenTwoPlacesOfAnotherLength_OnANoisyTrack_AreWritten)
    {
        static const NoisyMarks  kLonger = { { 1, 0, 1, 0, 1, 0, 1, 1 }, { 1, 1, 0, 1, 0, 1, 1, 0, 1, 1, 0, 1, 0, 1, 1, 0 } };
        std::vector<Byte>        before  = MakeNoisyBlock (11, 0);
        std::vector<Byte>        after   = MakeNoisyBlock (12, 0);
        std::span<const Byte>    between = std::span<const Byte> (after).subspan (kNoisyDiffers, kNoisyApart);
        CassoLinkCapture::Result result;



        AssertSucceeded (CassoLinkCapture::BuildWoz ({ MakeNoisyPosition (before, after, kLonger, kNoisyApart) }, 0, "2026-12-22T00:00:00Z", 1, result));

        Assert::IsTrue (HasNoisyTrackBytes (result.woz, between));
    }


    //  A run of sectors alike, with a byte the first pass reads one way in the
    //  second sector and every other pass reads that way in the third. The
    //  windows with that byte are in the read a sector from their place in the
    //  revolution, and the bytes between the two are written.
    TEST_METHOD (BytesBetweenTwoSectorsAlike_OnANoisyTrack_AreWritten)
    {
        static constexpr size_t  kSector  = 200;
        static constexpr size_t  kSectors = 4;
        static constexpr size_t  kStart   = kNoisyDiffers - kSector * 3 / 2;

        static const NoisyMarks  kSwapped = { { 1, 0, 1, 0, 1, 0, 1, 1 }, { 1, 1, 0, 1, 0, 1, 1, 0 }, true };
        std::vector<Byte>        before   = MakeNoisyBlock (11, 0);
        std::vector<Byte>        after    = MakeNoisyBlock (12, 0);
        std::vector<Byte>        between  = { 0xAB };
        CassoLinkCapture::Result result;



        for (size_t at = kSector; at < kSectors * kSector; at++)
        {
            after[kStart + at] = after[kStart + at - kSector];
        }

        between.insert (between.end(), after.begin() + (ptrdiff_t) kNoisyDiffers, after.begin() + (ptrdiff_t) (kNoisyDiffers + kSector));
        between.push_back (0xD6);

        AssertSucceeded (CassoLinkCapture::BuildWoz ({ MakeNoisyPosition (before, after, kSwapped, kSector) }, 0, "2026-12-22T00:00:00Z", 1, result));

        Assert::IsTrue (HasNoisyTrackBytes (result.woz, between));
    }


    //  A run of 96 between two places where every pass but the first reads
    //  another count of bits, as on Ultima IV's quarter track 2.75: those
    //  passes frame it as another value, and the bits are the same. It is
    //  written as the first read has it.
    TEST_METHOD (BytesFramedOtherwise_OnANoisyTrack_AreWritten)
    {
        static const NoisyMarks  kSlip  = { { 1, 0, 1, 0, 1, 0, 1, 1 }, { 1, 1, 0, 1, 1, 1, 0, 1, 1, 1, 0 } };
        std::vector<Byte>        before = MakeNoisyBlock (11, 0);
        std::vector<Byte>        after  = MakeNoisyBlock (12, 0x96);
        std::vector<Byte>        filler (3 * kNoisyApart, 0x96);
        CassoLinkCapture::Result result;



        AssertSucceeded (CassoLinkCapture::BuildWoz ({ MakeNoisyPosition (before, after, kSlip, 3 * kNoisyApart) }, 0, "2026-12-22T00:00:00Z", 1, result));

        Assert::IsTrue (HasNoisyTrackBytes (result.woz, filler));
    }


    //  A stretch of the revolution with the bits of a shorter one in the read
    //  and more zero bits than it, and then bytes like those at the read's
    //  start. No pass but the first has those bytes at that place, so they are
    //  not written there.
    TEST_METHOD (BytesLikeTheReadsStart_WhereMostPassesHaveNone_OnANoisyTrack_AreNotWritten)
    {
        static constexpr size_t  kReadBytes  = 240;     // the bytes most passes have there
        static constexpr size_t  kFirstPairs = 130;     // the pairs of bytes the first pass has there, with a zero bit in each pair
        static constexpr size_t  kCopied     = 48;      // fewer than a window, so the revolution's windows are each in it once
        static constexpr size_t  kCopiedFrom = 100;
        static constexpr size_t  kNext       = 8;

        std::vector<Byte>        before = MakeNoisyBlock (11, 0);
        std::vector<Byte>        after  = MakeNoisyBlock (12, 0);
        std::vector<Byte>        copied (before.begin() + (ptrdiff_t) kCopiedFrom, before.begin() + (ptrdiff_t) (kCopiedFrom + kCopied));
        NoisyMarks               marks;
        CassoLinkCapture::Result result;



        for (size_t pair = 0; pair < kFirstPairs; pair++)
        {
            for (Byte value : { (Byte) 0xFE, (Byte) 0xFF })
            {
                for (int bit = 7; bit >= 0; bit--)
                {
                    marks.first.push_back ((uint8_t) ((value >> bit) & 1));
                }
            }
        }

        for (Byte value : copied)
        {
            for (int bit = 7; bit >= 0; bit--)
            {
                marks.first.push_back ((uint8_t) ((value >> bit) & 1));
            }
        }

        marks.others.assign (kReadBytes * 8, 1);

        AssertSucceeded (CassoLinkCapture::BuildWoz ({ MakeNoisyPosition (before, after, marks, kNoisyBlock) }, 0, "2026-12-22T00:00:00Z", 1, result));

        copied.insert (copied.end(), after.begin() + (ptrdiff_t) kNoisyDiffers, after.begin() + (ptrdiff_t) (kNoisyDiffers + kNext));

        Assert::IsTrue  (HasNoisyTrackBytes (result.woz, std::span<const Byte> (after).subspan (kNoisyDiffers + CassoLinkCapture::kAlignBytes, kNoisyApart)), L"The bytes after the stretch are written");
        Assert::IsFalse (HasNoisyTrackBytes (result.woz, copied), L"The first pass's bytes are not");
    }


    //  A stretch the first pass reads with the same bits at both ends and
    //  other bytes between them, where every other pass has those bits once.
    //  The bytes between them are not written, and the other passes' bytes
    //  count for the later end, not for both.
    TEST_METHOD (BitsMostPassesHaveOnce_OnANoisyTrack_AreNotWrittenTwice)
    {
        static constexpr size_t  kReadBytes = 240;     // the bytes most passes have there
        static constexpr size_t  kEndPairs  = 100;     // the pairs of bytes at each end, with a zero bit in each pair
        static constexpr size_t  kMiddle    = 60;
        static constexpr size_t  kNext      = 8;

        std::vector<Byte>        before = MakeNoisyBlock (11, 0);
        std::vector<Byte>        after  = MakeNoisyBlock (12, 0);
        std::vector<Byte>        other  = MakeNoisyBlock (13, 0);
        std::vector<Byte>        first;
        std::vector<Byte>        end;
        std::vector<Byte>        start (after.begin() + (ptrdiff_t) (kNoisyDiffers - kNext), after.begin() + (ptrdiff_t) kNoisyDiffers);
        NoisyMarks               marks;
        CassoLinkCapture::Result result;



        for (size_t pair = 0; pair < 2 * kEndPairs; pair++)
        {
            if (pair == kEndPairs)
            {
                first.insert (first.end(), other.begin(), other.begin() + (ptrdiff_t) kMiddle);
            }

            first.push_back (0xFE);
            first.push_back (0xFF);
        }

        for (Byte value : first)
        {
            for (int bit = 7; bit >= 0; bit--)
            {
                marks.first.push_back ((uint8_t) ((value >> bit) & 1));
            }
        }

        marks.others.assign (kReadBytes * 8, 1);

        AssertSucceeded (CassoLinkCapture::BuildWoz ({ MakeNoisyPosition (before, after, marks, kNoisyBlock) }, 0, "2026-12-22T00:00:00Z", 1, result));

        start.insert (start.end(), first.begin(), first.begin() + (ptrdiff_t) (2 * kEndPairs));
        end.assign   (first.end() - (ptrdiff_t) (2 * kEndPairs - kNext), first.end());
        end.insert   (end.end(), after.begin() + (ptrdiff_t) kNoisyDiffers, after.begin() + (ptrdiff_t) (kNoisyDiffers + kNext));

        Assert::IsFalse (HasNoisyTrackBytes (result.woz, std::span<const Byte> (other).first (kNoisyApart)), L"The bytes between the two ends are not written");
        Assert::IsTrue  (HasNoisyTrackBytes (result.woz, end), L"The later end's bytes are written");
        Assert::IsFalse (HasNoisyTrackBytes (result.woz, start), L"The earlier end's bytes are not");
    }


    //  A whole track's stream two sectors short has lost sectors; its first
    //  read's revolution, and a stream with every sector, haven't.
    TEST_METHOD (AStreamTwoSectorsShort_HasLostSectors)
    {
        static constexpr int  kCut = 6;

        CassoLinkCapture::Position  position   = MakeStandardPosition (0);
        std::vector<Byte>           revolution = MakeStandardRevolution (0);
        std::vector<Byte>           shorter    = revolution;



        shorter.erase (shorter.begin() + (ptrdiff_t) GetDataAt (kCut), shorter.begin() + (ptrdiff_t) GetDataAt (kCut + 2));

        Assert::IsTrue  (CassoLinkCapture::HasLostSectors (position, shorter),    L"Two sectors short");
        Assert::IsFalse (CassoLinkCapture::HasLostSectors (position, revolution), L"Every sector");
    }

    //  Whole reads at 8 cycles marked as a //c's IWM marks them: a byte with
    //  no zero bits after it one time in ten, and a sync byte nearly always.
    static void  MarkAsIwm (CassoLinkCapture::Position & ioPosition)
    {
        static constexpr int  kOtherShare = 10;
        static constexpr int  kSyncShare  = 98;
        static constexpr int  kPercent    = 100;

        uint32_t  seed = 1357;



        for (size_t read = 0; read < ioPosition.reads.size(); read++)
        {
            if (ioPosition.delays[read] != 0)
            {
                continue;
            }

            for (Byte & value : ioPosition.reads[read])
            {
                int  share = (value == 0xFF) ? kSyncShare : kOtherShare;

                seed  = seed * 1103515245u + 12345u;
                value = ((int) ((seed >> 16) % kPercent) < share) ? (Byte) (value & 0x7F) : value;
            }
        }
    }


    //  A //c's standard tracks are plain, so each is read kWholeReads times
    //  and no more.
    TEST_METHOD (AnIwmsStandardTracks_ArePlain)
    {
        static constexpr int  kTracks = 3;



        for (int track = 0; track < kTracks; track++)
        {
            CassoLinkCapture::Position  position = MakeStandardPosition (track);

            MarkAsIwm (position);

            Assert::IsTrue (CassoLinkCapture::IsPlainTrack (position), std::format (L"Track {}", track).c_str());
        }
    }


    //  A track one of whose whole reads has a data field with a bad checksum
    //  isn't plain, so it is given the reads at kZeroBitDelay.
    TEST_METHOD (ATrackWithABadChecksumInOneRead_IsNotPlain)
    {
        static constexpr int     kSector = 5;
        static constexpr size_t  kInto   = 10;

        std::vector<Byte>           bad = MakeStandardRevolution (0);
        size_t                      at  = GetDataAt (kSector) + kInto;
        CassoLinkCapture::Position  position;



        bad[at]  = (bad[at] == 0x96) ? 0x97 : 0x96;
        position = MakeReadsOf (0, { MakeStandardRevolution (0), bad, MakeStandardRevolution (0) });

        MarkAsIwm (position);

        Assert::IsFalse (CassoLinkCapture::IsPlainTrack (position));
    }


    //  A track whose whole reads each decode, but read one sector's data
    //  otherwise, isn't plain.
    TEST_METHOD (ATrackWhoseReadsDifferInASector_IsNotPlain)
    {
        static constexpr int       kSector   = 5;
        static constexpr uint32_t  kSeed     = 4242;

        std::vector<Byte>           good    = MakeStandardRevolution (0);
        std::vector<Byte>           other   = MakeStandardRevolution (0, 8, kSeed);
        std::vector<Byte>           differs = good;
        size_t                      first   = GetDataAt (kSector);
        CassoLinkCapture::Position  position;



        std::copy (other.begin() + (ptrdiff_t) first, other.begin() + (ptrdiff_t) (first + NibbleFormat::kDataNibbleCount), differs.begin() + (ptrdiff_t) first);

        Assert::IsFalse (differs == good, L"The sector's data differs");

        position = MakeReadsOf (0, { good, good, differs });

        MarkAsIwm (position);

        Assert::IsFalse (CassoLinkCapture::IsPlainTrack (position));
    }


    //  A track with bytes in its gaps after each data field's DE AA is plain
    //  with s_kPlainJunk of them, an EB and 15 more, and isn't with one more.
    TEST_METHOD (ATrackWithDataInItsGaps_IsNotPlain)
    {
        static constexpr size_t  kSyncs   = 30;
        static constexpr int     kSectors = 16;
        static constexpr size_t  kEpilog  = 2;

        for (size_t junk : { (size_t) 15, (size_t) 16 })
        {
            std::vector<Byte>           revolution = MakeStandardRevolution (0, kSyncs);
            CassoLinkCapture::Position  position;



            for (int sector = 0; sector < kSectors; sector++)
            {
                size_t  after = GetDataAt (sector, kSyncs) + NibbleFormat::kDataNibbleCount + kEpilog + 1;
                size_t  end   = (std::min) (after + junk, revolution.size());

                std::fill (revolution.begin() + (ptrdiff_t) after, revolution.begin() + (ptrdiff_t) end, (Byte) 0xE7);
            }

            position = MakeReadsOf (0, { revolution });

            MarkAsIwm (position);

            Assert::AreEqual (junk == 15, CassoLinkCapture::IsPlainTrack (position), std::format (L"With {} bytes after the EB", junk).c_str());
        }
    }


    //  A format that ends in the gap it began with has there its last
    //  sector's gap, the bytes where the write ended, and the rest of the
    //  first gap. A track with such a gap, here before sector kSector so the
    //  image's track doesn't end in it, is plain with
    //  s_kPlainJunk bytes outside the two runs of sync bytes, the EB and 15
    //  where the write ended, and isn't with one more. Each run's sync
    //  bytes have zero bits in the image, and the bytes between the runs
    //  don't.
    TEST_METHOD (ATrackWhoseFormatEndsInAGap_IsPlain)
    {
        static constexpr size_t  kSyncs   = 30;
        static constexpr size_t  kEarlier = 10;
        static constexpr int     kSector  = 8;

        for (size_t junk : { (size_t) 15, (size_t) 16 })
        {
            std::vector<Byte>                     revolution = MakeStandardRevolution (0, kSyncs);
            CassoLinkCapture::Position            position;
            CassoLinkCapture::Result              result;
            std::vector<std::pair<Byte, size_t>>  framed;
            size_t                                gap        = GetDataAt (kSector, kSyncs) - GetDataAt (0, kSyncs);
            size_t                                first      = 0;



            std::fill (revolution.begin() + (ptrdiff_t) (gap + kEarlier), revolution.begin() + (ptrdiff_t) (gap + kEarlier + junk), (Byte) 0xE7);

            position = MakeReadsOf (0, { revolution });

            MarkAsIwm (position);

            Assert::AreEqual (junk == 15, CassoLinkCapture::IsPlainTrack (position), std::format (L"With {} bytes where the write ended", junk).c_str());

            if (junk != 15)
            {
                continue;
            }

            AssertSucceeded (CassoLinkCapture::BuildWoz ({ position }, 0, "2026-12-21T00:00:00Z", 1, result));

            framed = FrameTrack (result.woz);

            while (first + junk + kEarlier < framed.size() && (framed[first].first != 0xE7 || framed[first + junk - 1].first != 0xE7))
            {
                first++;
            }

            Assert::IsTrue (first >= kEarlier && first + junk + kEarlier < framed.size(), L"The bytes where the write ended are in the track");

            for (size_t each = 0; each < kEarlier; each++)
            {
                Assert::AreEqual ((Byte) 0xFF, framed[first - 1 - each].first,  L"A sync byte of the earlier run");
                Assert::AreEqual ((size_t) 2,  framed[first - 1 - each].second, L"Has its zero bits");
            }

            for (size_t each = 0; each < kSyncs - kEarlier - junk; each++)
            {
                Assert::AreEqual ((Byte) 0xFF, framed[first + junk + each].first,  L"A sync byte of the last run");
                Assert::AreEqual ((size_t) 2,  framed[first + junk + each].second, L"Has its zero bits");
            }

            for (size_t each = 0; each < junk; each++)
            {
                Assert::AreEqual ((size_t) 0, framed[first + each].second, L"A byte where the write ended has none");
            }
        }
    }


    //  The same gap whose earlier run the reads don't mark, as FF bytes with
    //  no zero bits after them aren't, isn't plain.
    TEST_METHOD (ATrackWhoseGapHasUnmarkedFFs_IsNotPlain)
    {
        static constexpr size_t  kSyncs   = 30;
        static constexpr size_t  kEarlier = 10;
        static constexpr size_t  kJunk    = 15;
        static constexpr int     kSector  = 8;

        std::vector<Byte>           revolution = MakeStandardRevolution (0, kSyncs);
        size_t                      gap        = GetDataAt (kSector, kSyncs) - GetDataAt (0, kSyncs);
        CassoLinkCapture::Position  position;



        std::fill (revolution.begin() + (ptrdiff_t) (gap + kEarlier), revolution.begin() + (ptrdiff_t) (gap + kEarlier + kJunk), (Byte) 0xE7);

        position = MakeReadsOf (0, { revolution });

        MarkAsIwm (position);

        for (std::vector<Byte> & read : position.reads)
        {
            for (size_t at = kEarlier; at + kJunk <= read.size(); at++)
            {
                if ((read[at] | 0x80) != 0xE7 || (read[at + kJunk - 1] | 0x80) != 0xE7 || (read[at - 1] | 0x80) != 0xFF)
                {
                    continue;
                }

                for (size_t each = 1; each <= kEarlier; each++)
                {
                    read[at - each] |= 0x80;
                }
            }
        }

        Assert::IsFalse (CassoLinkCapture::IsPlainTrack (position));
    }


    //  A 13-sector track, and a track a Disk II read, aren't plain.
    TEST_METHOD (AThirteenSectorTrack_AndADiskIIsTrack_AreNotPlain)
    {
        std::vector<Byte>           revolution = MakeStandardRevolution (0);
        CassoLinkCapture::Position  thirteen;
        CassoLinkCapture::Position  diskII     = MakeStandardPosition (0);



        for (size_t at = 2; at < revolution.size(); at++)
        {
            if (revolution[at - 2] == 0xD5 && revolution[at - 1] == 0xAA && revolution[at] == 0x96)
            {
                revolution[at] = 0xB5;
            }
        }

        thirteen = MakeReadsOf (0, { revolution });

        MarkAsIwm (thirteen);

        Assert::IsFalse (CassoLinkCapture::IsPlainTrack (thirteen), L"The 13-sector track");
        Assert::IsFalse (CassoLinkCapture::IsPlainTrack (diskII),   L"The Disk II's");
    }


    //  A plain 13-sector track's revolution: its sectors in order of number,
    //  each data field from the track's seed or `seed`, with kThirteenSyncs
    //  sync bytes before each field. A sector's address field begins at
    //  GetThirteenAt.
    static constexpr int     kThirteenSectors = 13;
    static constexpr size_t  kThirteenSyncs   = 8;
    static constexpr size_t  kFieldMarks      = 3;
    static constexpr size_t  kThirteenAddress = kFieldMarks + DiskFieldFormat::kAddressNibbles + kFieldMarks;
    static constexpr size_t  kThirteenBody    = DiskFieldFormat::kBodyLength53 + 1;
    static constexpr size_t  kThirteenBytes   = 2 * kThirteenSyncs + kThirteenAddress + kFieldMarks + kThirteenBody + kFieldMarks;

    static std::vector<Byte>  MakeThirteenRevolution (int track, uint32_t seed = 1)
    {
        static constexpr Byte  kVolume = 254;

        std::vector<Byte>  revolution;



        for (int number = 0; number < kThirteenSectors; number++)
        {
            std::vector<Byte>  data (DiskFieldFormat::kSectorBytes);
            std::vector<Byte>  body;
            Byte               checksum = 0;

            revolution.insert (revolution.end(), kThirteenSyncs, 0xFF);
            revolution.insert (revolution.end(), { 0xD5, 0xAA, 0xB5 });

            for (Byte value : { kVolume, (Byte) track, (Byte) number, DiskFieldFormat::ComputeAddressChecksum (kVolume, (Byte) track, (Byte) number) })
            {
                Byte  odd  = 0;
                Byte  even = 0;

                DiskFieldFormat::Encode44 (value, odd, even);
                revolution.insert (revolution.end(), { odd, even });
            }

            revolution.insert (revolution.end(), { 0xDE, 0xAA, 0xEB });
            revolution.insert (revolution.end(), kThirteenSyncs, 0xFF);
            revolution.insert (revolution.end(), { 0xD5, 0xAA, 0xAD });

            for (Byte & value : data)
            {
                seed  = seed * 1103515245u + 12345u;
                value = (Byte) (seed >> 16);
            }

            DiskFieldFormat::EncodeData (DiskFieldKind::Thirteen, data, body, checksum);
            revolution.insert (revolution.end(), body.begin(), body.end());
            revolution.insert (revolution.end(), { checksum, 0xDE, 0xAA, 0xEB });
        }

        return revolution;
    }


    static size_t  GetThirteenAt (int sector)
    {
        return (size_t) sector * kThirteenBytes + kThirteenSyncs;
    }


    //  The first nibble of a sector's data field in MakeThirteenRevolution's
    //  revolution.
    static size_t  GetThirteenDataAt (int sector)
    {
        return GetThirteenAt (sector) + kThirteenAddress + kThirteenSyncs + kFieldMarks;
    }


    //  A //c's whole reads of a 13-sector track: the reads at 8 cycles marked
    //  as MarkAsIwm marks them, and each FF of the read at 12 cycles marked
    //  `share` times in a hundred.
    static CassoLinkCapture::Position  MakeThirteenPosition (const std::vector<std::vector<Byte>> & revolutions, int share)
    {
        static constexpr int  kPercent = 100;

        CassoLinkCapture::Position  position = MakeReadsOf (0, revolutions, 22);
        uint32_t                    seed     = 8642;



        MarkAsIwm (position);

        for (size_t read = 0; read < position.reads.size(); read++)
        {
            for (Byte & value : position.reads[read])
            {
                if (position.delays[read] == 0 || value != 0xFF)
                {
                    continue;
                }

                seed  = seed * 1103515245u + 12345u;
                value = ((int) ((seed >> 16) % kPercent) < share) ? (Byte) 0x7F : value;
            }
        }

        return position;
    }


    //  The shares of sync bytes the read at 12 cycles marks on real disks:
    //  with two zero bits after each, and with one.
    static constexpr int  kTwoZeroShare = 57;
    static constexpr int  kOneZeroShare = 6;


    //  A 13-sector track marked as a plain one's reads are isn't plain, so
    //  it is given the reads at kZeroBitDelay.
    static void  AssertThirteenIsNotPlain (const std::vector<Byte> & revolution, const wchar_t * what)
    {
        CassoLinkCapture::Position  position = MakeThirteenPosition ({ revolution }, kTwoZeroShare);



        Assert::IsFalse (CassoLinkCapture::IsPlainTrack (position), what);
    }


    //  A plain 13-sector track's stream has the zero bits after each sync
    //  byte that the read at 12 cycles measures, one or two, and none after
    //  any other byte.
    TEST_METHOD (APlainThirteenSectorTrack_HasItsSyncBytesZeroBits)
    {
        for (size_t zeros : { (size_t) 1, (size_t) 2 })
        {
            CassoLinkCapture::Position            position = MakeThirteenPosition ({ MakeThirteenRevolution (0) }, zeros == 1 ? kOneZeroShare : kTwoZeroShare);
            CassoLinkCapture::Result              result;
            std::vector<std::pair<Byte, size_t>>  framed;
            size_t                                fields   = 0;
            size_t                                others   = 0;
            size_t                                syncs    = 0;



            Assert::IsTrue (CassoLinkCapture::IsPlainTrack (position), std::format (L"Plain with {} zero bits", zeros).c_str());
            AssertSucceeded (CassoLinkCapture::BuildWoz ({ position }, 0, "2026-12-21T00:00:00Z", 1, result));

            framed = FrameTrack (result.woz);

            for (size_t at = kThirteenSyncs; at + 1 < framed.size(); at++)
            {
                if (framed[at].first == 0xD5 && framed[at + 1].first == 0xAA)
                {
                    fields++;

                    for (size_t each = 1; each <= kThirteenSyncs; each++)
                    {
                        Assert::AreEqual ((Byte) 0xFF, framed[at - each].first, L"A sync byte is before the field");
                        Assert::AreEqual (zeros, framed[at - each].second, L"And has the zero bits measured");
                    }
                }
            }

            for (const auto & [value, count] : framed)
            {
                syncs  += count == zeros ? 1 : 0;
                others += count != 0 && count != zeros ? 1 : 0;
            }

            Assert::IsTrue   (fields >= 2 * (size_t) kThirteenSectors - 1, L"Every field but one across the track's end is checked");
            Assert::IsTrue   (syncs <= 2 * kThirteenSectors * kThirteenSyncs, L"Only sync bytes have zero bits");
            Assert::AreEqual ((size_t) 0, others, L"And none has another count");
            Assert::IsTrue   (result.weak.empty(), L"Nothing is weak");
        }
    }


    //  A share of marks between one zero bit's and two's doesn't settle the
    //  count, so the track isn't plain.
    TEST_METHOD (AThirteenSectorTrackWithUnsureSyncBytes_IsNotPlain)
    {
        static constexpr int  kUnsureShare = 30;

        CassoLinkCapture::Position  position = MakeThirteenPosition ({ MakeThirteenRevolution (0) }, kUnsureShare);



        Assert::IsFalse (CassoLinkCapture::IsPlainTrack (position));
    }


    //  A 13-sector track with any field missing, repeated, damaged or of
    //  another format isn't plain.
    TEST_METHOD (AThirteenSectorTrackWithABadField_IsNotPlain)
    {
        static constexpr int     kSector  = 5;
        static constexpr size_t  kInto    = 10;
        static constexpr size_t  kNumber  = kFieldMarks + 4;
        static constexpr size_t  kCheck   = kFieldMarks + 6;

        const std::vector<Byte>  good    = MakeThirteenRevolution (0);
        ptrdiff_t                address = (ptrdiff_t) GetThirteenAt (kSector);
        ptrdiff_t                data    = (ptrdiff_t) GetThirteenDataAt (kSector);
        std::vector<Byte>        bad;



        Assert::IsTrue (CassoLinkCapture::IsPlainTrack (MakeThirteenPosition ({ good }, kTwoZeroShare)), L"The track is plain before it is changed");

        bad = good;
        bad.erase (bad.begin() + address, bad.begin() + address + (ptrdiff_t) kThirteenBytes);
        AssertThirteenIsNotPlain (bad, L"A missing sector");

        bad = good;
        std::copy_n (good.begin() + (ptrdiff_t) GetThirteenAt (kSector + 1), kThirteenAddress, bad.begin() + address);
        AssertThirteenIsNotPlain (bad, L"A repeated sector");

        bad = good;
        DiskFieldFormat::Encode44 (kThirteenSectors, bad[(size_t) address + kNumber], bad[(size_t) address + kNumber + 1]);
        DiskFieldFormat::Encode44 (DiskFieldFormat::ComputeAddressChecksum (254, 0, kThirteenSectors), bad[(size_t) address + kCheck], bad[(size_t) address + kCheck + 1]);
        AssertThirteenIsNotPlain (bad, L"A sector number past 12");

        bad = good;
        bad[(size_t) address + kCheck] ^= 0x01;
        AssertThirteenIsNotPlain (bad, L"A bad address checksum");

        bad = good;
        bad[(size_t) data + kInto] = (bad[(size_t) data + kInto] == 0xAB) ? 0xAE : 0xAB;
        AssertThirteenIsNotPlain (bad, L"A bad data checksum");

        bad = good;
        bad[(size_t) data + kInto] = 0x96;
        AssertThirteenIsNotPlain (bad, L"An invalid nibble");

        bad = good;
        bad[(size_t) data - 1] = 0xAE;
        AssertThirteenIsNotPlain (bad, L"A missing data field");

        bad = good;
        bad[(size_t) address + 2] = 0x96;
        AssertThirteenIsNotPlain (bad, L"A 16-sector address field");

        bad = good;
        bad[(size_t) address]     = 0xD4;
        bad[(size_t) address + 2] = 0xB7;
        AssertThirteenIsNotPlain (bad, L"An RDOS address field");

        bad = good;
        bad[(size_t) address + kThirteenAddress - kFieldMarks] = 0xDF;
        AssertThirteenIsNotPlain (bad, L"An address field that doesn't end DE AA");
    }


    //  A plain 13-sector track with a 16-sector or an RDOS address field more
    //  in the leftover before sector 0 isn't plain.
    TEST_METHOD (AThirteenSectorTrackWithAnotherFormatsField_IsNotPlain)
    {
        const std::vector<Byte>  good      = MakeThirteenRevolution (0);
        std::vector<Byte>        bad       = good;
        std::vector<Byte>        sixteen   = MakeStandardRevolution (0);
        auto                     addressAt = sixteen.begin() + (ptrdiff_t) kThirteenSyncs;



        bad.insert (bad.end(), addressAt, addressAt + (ptrdiff_t) kThirteenAddress);
        AssertThirteenIsNotPlain (bad, L"A 16-sector address field");

        bad = good;
        bad.insert (bad.end(), { 0xD4, 0xAA, 0xB7, 0xAA, 0xAA, 0xAA, 0xAA, 0xAA });
        AssertThirteenIsNotPlain (bad, L"An RDOS address field");
    }


    //  A 13-sector track whose reads each decode, but one with another
    //  sector's data, isn't plain.
    TEST_METHOD (AThirteenSectorTrackWhoseReadsDiffer_IsNotPlain)
    {
        static constexpr int       kSector = 5;
        static constexpr uint32_t  kSeed   = 4242;

        std::vector<Byte>           good    = MakeThirteenRevolution (0);
        std::vector<Byte>           other   = MakeThirteenRevolution (0, kSeed);
        std::vector<Byte>           differs = good;
        ptrdiff_t                   first   = (ptrdiff_t) GetThirteenDataAt (kSector);
        CassoLinkCapture::Position  position;



        std::copy_n (other.begin() + first, kThirteenBody, differs.begin() + first);
        Assert::IsFalse (differs == good, L"The sector's data differs");
        Assert::IsTrue  (CassoLinkCapture::IsPlainTrack (MakeThirteenPosition ({ differs }, kTwoZeroShare)), L"And decodes");

        position = MakeThirteenPosition ({ good, good, differs }, kTwoZeroShare);

        Assert::IsFalse (CassoLinkCapture::IsPlainTrack (position));
    }


    //  The bytes an earlier format left where a track's format began and
    //  ended, before sector 0, are plain when they are too few for a data
    //  field, though they have its prolog, and each read can frame them
    //  otherwise. Before any other sector they aren't.
    TEST_METHOD (AThirteenSectorTracksLeftoverBytes_ArePlainOnlyBeforeSectorZero)
    {
        static constexpr int     kOtherSector  = 5;
        static constexpr size_t  kLeftover     = 390;
        static constexpr size_t  kField        = kFieldMarks + kThirteenBody + 2;
        static constexpr size_t  kInto         = 50;
        static constexpr Byte    kDataProlog[] = { 0xD5, 0xAA, 0xAD };

        const std::vector<Byte>  good = MakeThirteenRevolution (0);
        std::vector<Byte>        first;
        std::vector<Byte>        other;
        std::vector<Byte>        bad;



        auto  makeLeftover = [] (size_t count, uint32_t seed)
        {
            std::vector<Byte>  bytes;

            for (size_t each = 0; each < count; each++)
            {
                seed = seed * 1103515245u + 12345u;
                bytes.push_back (DiskFieldFormat::TranslateValue (DiskFieldKind::Thirteen, (Byte) ((seed >> 16) % (DiskFieldFormat::kTableSize53 - 1))));
            }

            return bytes;
        };

        std::vector<Byte>  leftover  = makeLeftover (kLeftover, 77);
        std::vector<Byte>  otherwise = makeLeftover (kLeftover - 35, 99);
        std::vector<Byte>  field     = makeLeftover (kField, 77);

        first = good;
        first.insert (first.end(), leftover.begin(), leftover.end());
        other = good;
        other.insert (other.end(), otherwise.begin(), otherwise.end());
        Assert::IsTrue (CassoLinkCapture::IsPlainTrack (MakeThirteenPosition ({ first },               kTwoZeroShare)), L"Before sector 0");
        Assert::IsTrue (CassoLinkCapture::IsPlainTrack (MakeThirteenPosition ({ first, other, first }, kTwoZeroShare)), L"And with a read that frames them otherwise");

        bad = good;
        bad.insert (bad.begin() + (ptrdiff_t) (GetThirteenAt (kOtherSector) - kThirteenSyncs), leftover.begin(), leftover.end());
        AssertThirteenIsNotPlain (bad, L"Before another sector");

        bad = good;
        bad.insert (bad.end(), field.begin(), field.end());
        AssertThirteenIsNotPlain (bad, L"As many as a data field's");

        std::copy_n (std::begin (kDataProlog), kFieldMarks, first.begin() + (ptrdiff_t) (good.size() + kInto));
        Assert::IsTrue (CassoLinkCapture::IsPlainTrack (MakeThirteenPosition ({ first }, kTwoZeroShare)), L"With a data field's prolog");
    }


    //  A plain track's whole reads, with each read's junk after sector 4's
    //  data field's DE AA in place of its EB: `junks`, one for each read,
    //  then the sync bytes before sector 5, marked as a //c's are.
    static CassoLinkCapture::Position  MakeJunkPosition (const std::vector<std::vector<Byte>> & junks)
    {
        static constexpr int     kSector = 4;
        static constexpr size_t  kSyncs  = 24;
        static constexpr size_t  kEpilog = 2;

        std::vector<std::vector<Byte>>  revolutions;
        size_t                          after = GetDataAt (kSector, kSyncs) + NibbleFormat::kDataNibbleCount + kEpilog;
        CassoLinkCapture::Position      position;



        for (const std::vector<Byte> & junk : junks)
        {
            std::vector<Byte>  revolution = MakeStandardRevolution (0, kSyncs);

            revolution.erase  (revolution.begin() + (ptrdiff_t) after);
            revolution.insert (revolution.begin() + (ptrdiff_t) after, junk.begin(), junk.end());
            revolutions.push_back (std::move (revolution));
        }

        position = MakeReadsOf (0, revolutions);

        MarkAsIwm (position);

        return position;
    }


    //  Junk after a data field that each whole read reads otherwise, in a
    //  different length each time, as Archon's write splices are, but no
    //  longer than a write splice, so the stream of the reads as they are
    //  doesn't mark it weak: the plain track has nothing weak, and every
    //  sector reads from the WOZ's bits.
    TEST_METHOD (APlainTracksJunkNotMarkedWeak_IsNotWeak)
    {
        static constexpr int  kSectors = 16;

        std::vector<std::vector<Byte>>  junks  { { 0xEB, 0xF3, 0xC0, 0x9A, 0xE6, 0xAF, 0x9F, 0xB4, 0xCB, 0xED, 0xF5, 0xA7, 0xD3, 0xBE, 0xE9, 0xFA },
                                                 { 0xEB, 0x9B, 0xDA, 0xB2, 0xF7, 0xAB, 0xCE, 0xE5, 0xBD, 0xD6, 0xFC, 0x97, 0xEE },
                                                 { 0xEB, 0xB6, 0xDF, 0xA6, 0xF9, 0xCD, 0xE7, 0xB9, 0xDB, 0xF2 } };
        CassoLinkCapture::Position      plain  = MakeJunkPosition (junks);
        CassoLinkCapture::Result        result;
        std::string                     text;
        StampState                      state  = StampState::Absent;
        FormatStamp                     stamp;



        Assert::IsTrue  (CassoLinkCapture::IsPlainTrack (plain), L"The track is plain");
        AssertSucceeded (CassoLinkCapture::BuildWoz ({ plain }, 0, "2026-12-03T00:00:00Z", 1, result));
        AssertSucceeded (FormatStampChunk::GetStampFromFile (result.woz, text, state, stamp));

        Assert::IsTrue   (result.weak.empty(),     L"Nothing is weak");
        Assert::IsTrue   (result.unstable.empty(), L"Nor unstable");
        Assert::IsFalse  (stamp.tracks.empty());
        Assert::AreEqual (kSectors, stamp.tracks[0].sectorsGood, L"Every sector reads from the WOZ");
    }


    //  Junk for each of three reads, 16 bytes each and no byte in two of them.
    static std::vector<std::vector<Byte>>  MakeSpliceJunks()
    {
        return { { 0x96, 0x97, 0x9A, 0x9B, 0x9D, 0x9E, 0x9F, 0xA6, 0xA7, 0xAB, 0xAC, 0xAD, 0xAE, 0xAF, 0xB2, 0xB3 },
                 { 0xB4, 0xB5, 0xB6, 0xB7, 0xB9, 0xBA, 0xBB, 0xBC, 0xBD, 0xBE, 0xBF, 0xCB, 0xCD, 0xCE, 0xCF, 0xD3 },
                 { 0xD6, 0xD7, 0xD9, 0xDA, 0xDB, 0xDC, 0xDD, 0xDF, 0xE5, 0xE6, 0xE7, 0xE9, 0xEA, 0xEC, 0xED, 0xEE } };
    }


    //  A plain track's whole reads, with each read's junk after sector 4's
    //  data field's DE AA in place of its EB and `syncs` sync bytes before
    //  sector 5, one number for each read. `extraJunk` bytes of junk follow
    //  sector 9's data field in every read; 17 are more than a plain gap
    //  allows, so the track isn't plain. `earlySyncs`, when it isn't empty,
    //  is each read's sync bytes before sector 1's address field.
    static CassoLinkCapture::Position  MakeSplicePosition (const std::vector<std::vector<Byte>> & junks, const std::vector<size_t> & syncs, size_t extraJunk, const std::vector<size_t> & earlySyncs = {})
    {
        static constexpr int     kSector      = 4;
        static constexpr int     kLateSector  = 9;
        static constexpr size_t  kFieldSyncs  = 24;
        static constexpr size_t  kEpilog      = 2;
        static constexpr Byte    kExtraValue  = 0xA6;
        static constexpr size_t  kTenths      = 22;   // a whole revolution follows any start in a read

        std::vector<std::vector<Byte>>  revolutions;
        size_t                          after     = GetDataAt (kSector,     kFieldSyncs) + NibbleFormat::kDataNibbleCount + kEpilog;
        size_t                          lateAfter = GetDataAt (kLateSector, kFieldSyncs) + NibbleFormat::kDataNibbleCount + kEpilog;
        CassoLinkCapture::Position      position;



        for (size_t read = 0; read < junks.size(); read++)
        {
            std::vector<Byte>  revolution = MakeStandardRevolution (0, kFieldSyncs);

            if (extraJunk > 0)
            {
                revolution.erase  (revolution.begin() + (ptrdiff_t) lateAfter);
                revolution.insert (revolution.begin() + (ptrdiff_t) lateAfter, extraJunk, kExtraValue);
            }

            revolution.erase  (revolution.begin() + (ptrdiff_t) after);
            revolution.insert (revolution.begin() + (ptrdiff_t) after, junks[read].begin(), junks[read].end());
            revolution.erase  (revolution.begin() + (ptrdiff_t) (after + junks[read].size()),
                               revolution.begin() + (ptrdiff_t) (after + junks[read].size() + kFieldSyncs - syncs[read]));

            if (!earlySyncs.empty())
            {
                size_t  sectorStart = GetDataAt (1, kFieldSyncs) - GetDataAt (0, kFieldSyncs);

                revolution.erase (revolution.begin() + (ptrdiff_t) sectorStart, revolution.begin() + (ptrdiff_t) (sectorStart + kFieldSyncs - earlySyncs[read]));
            }

            revolutions.push_back (std::move (revolution));
        }

        position = MakeReadsOf (0, revolutions, kTenths);

        MarkAsIwm (position);

        return position;
    }


    //  The index in a framed track of the first byte that starts a weak
    //  stretch, a lone 80 with the zero bits of the weak bytes after it,
    //  or the track's length when the track has no weak stretch.
    static size_t  FindWeakStretch (const std::vector<std::pair<Byte, size_t>> & framed)
    {
        static constexpr Byte    kWeakStart = 0x80;
        static constexpr size_t  kLongRun   = 8 * 8;

        size_t  at = 0;



        while (at < framed.size() && !(framed[at].first == kWeakStart && framed[at].second >= kLongRun))
        {
            at++;
        }

        return at;
    }


    //  Junk after sector 4's data field that is different in every whole
    //  read, and a sync run a byte shorter in the later two, so the stream of
    //  the reads as they are is weak from the junk on into the syncs. The same
    //  reads as a plain track are weak in the junk and no further: the sync
    //  bytes after it are the first read's, and not weak.
    TEST_METHOD (APlainTracksWeakStretchRunningIntoItsSyncs_IsWeakOnlyInTheJunk)
    {
        static constexpr size_t  kPlainJunk = 16;
        static constexpr size_t  kSyncs     = 6;
        static constexpr size_t  kPastPlain = kPlainJunk + 1;
        static constexpr Byte    kFill      = 0xFF;
        static constexpr Byte    kProlog    = 0xD5;

        std::vector<std::vector<Byte>>        junks       = MakeSpliceJunks();
        std::vector<size_t>                   syncs       { kSyncs, kSyncs - 1, kSyncs - 1 };
        CassoLinkCapture::Position            plain       = MakeSplicePosition (junks, syncs, 0);
        CassoLinkCapture::Position            past        = MakeSplicePosition (junks, syncs, kPastPlain);
        CassoLinkCapture::Result              plainResult;
        CassoLinkCapture::Result              pastResult;
        std::vector<std::pair<Byte, size_t>>  plainFramed;
        std::vector<std::pair<Byte, size_t>>  pastFramed;
        size_t                                plainAt     = 0;
        size_t                                pastAt      = 0;



        Assert::IsTrue  (CassoLinkCapture::IsPlainTrack (plain), L"The track is plain");
        Assert::IsFalse (CassoLinkCapture::IsPlainTrack (past),  L"With junk past a plain gap's, it isn't");

        AssertSucceeded (CassoLinkCapture::BuildWoz ({ plain }, 0, "2026-12-03T00:00:00Z", 1, plainResult));
        AssertSucceeded (CassoLinkCapture::BuildWoz ({ past },  0, "2026-12-03T00:00:00Z", 1, pastResult));

        plainFramed = FrameTrack (plainResult.woz);
        pastFramed  = FrameTrack (pastResult.woz);
        plainAt     = FindWeakStretch (plainFramed);
        pastAt      = FindWeakStretch (pastFramed);

        Assert::IsTrue (pastAt  < pastFramed.size(),  L"The track that isn't plain is weak");
        Assert::IsTrue (plainAt < plainFramed.size(), L"The plain track is weak in the junk");

        //  The first weak byte has its seven zero bits, the others eight each.
        Assert::AreEqual ((kPlainJunk - 1) * 8, plainFramed[plainAt].second, L"The plain track's stretch is the junk's bytes");
        Assert::IsTrue   (pastFramed[pastAt].second > plainFramed[plainAt].second, L"The other track's stretch runs on into the syncs");

        for (size_t each = 1; each <= kSyncs; each++)
        {
            Assert::AreEqual (kFill, plainFramed[plainAt + each].first, L"The syncs after the junk aren't weak");
        }

        Assert::AreEqual (kProlog, plainFramed[plainAt + kSyncs + 1].first, L"And the address field follows them");
    }

    //  The same junk and sync bytes, but the first read has a sync byte
    //  fewer before sector 1 than the later two have, so the stream of the
    //  reads as they are has a byte more than the first read's revolution
    //  before sector 4's gap. The plain track is weak in that gap's junk all
    //  the same, and in no sync byte after it.
    TEST_METHOD (APlainTracksJunkAfterAByteTheRawStreamHasMore_IsWeak)
    {
        static constexpr size_t  kPlainJunk = 16;
        static constexpr size_t  kSyncs     = 6;
        static constexpr size_t  kEarly     = 24;
        static constexpr Byte    kFill      = 0xFF;
        static constexpr Byte    kProlog    = 0xD5;

        std::vector<std::vector<Byte>>        junks       = MakeSpliceJunks();
        std::vector<size_t>                   syncs       { kSyncs, kSyncs - 1, kSyncs - 1 };
        std::vector<size_t>                   earlySyncs  { kEarly - 1, kEarly, kEarly };
        CassoLinkCapture::Position            plain       = MakeSplicePosition (junks, syncs, 0, earlySyncs);
        CassoLinkCapture::Result              result;
        std::vector<std::pair<Byte, size_t>>  framed;
        size_t                                weakAt      = 0;



        Assert::IsTrue  (CassoLinkCapture::IsPlainTrack (plain), L"The track is plain");
        AssertSucceeded (CassoLinkCapture::BuildWoz ({ plain }, 0, "2026-12-03T00:00:00Z", 1, result));

        framed = FrameTrack (result.woz);
        weakAt = FindWeakStretch (framed);

        Assert::IsTrue   (weakAt < framed.size(), L"The junk is weak");
        Assert::AreEqual ((kPlainJunk - 1) * 8, framed[weakAt].second, L"And only the junk");

        for (size_t each = 1; each <= kSyncs; each++)
        {
            Assert::AreEqual (kFill, framed[weakAt + each].first, L"The syncs after it aren't weak");
        }

        Assert::AreEqual (kProlog, framed[weakAt + kSyncs + 1].first, L"And the address field follows them");
    }

    //  A track with an address field that doesn't end DE AA, as Ultima IV's
    //  track 0 has, isn't plain, though sync bytes follow the field.
    TEST_METHOD (ATrackWithAnAddressFieldWithNoEpilog_IsNotPlain)
    {
        static constexpr int     kSector  = 3;
        static constexpr size_t  kEpilog  = 3;
        static constexpr size_t  kBefore  = 3 + 8 + 3;

        std::vector<Byte>           revolution = MakeStandardRevolution (0);
        size_t                      ending     = GetDataAt (kSector) - kBefore;
        CassoLinkCapture::Position  position;



        std::fill (revolution.begin() + (ptrdiff_t) ending, revolution.begin() + (ptrdiff_t) (ending + kEpilog), (Byte) 0xFF);

        position = MakeReadsOf (0, { revolution });

        MarkAsIwm (position);

        Assert::IsFalse (CassoLinkCapture::IsPlainTrack (position));
    }


    //  A plain track's stream is the same with reads at kZeroBitDelay after
    //  its whole reads, as a capture made before plain tracks has, as without
    //  them.
    TEST_METHOD (APlainTracksStream_IsTheSameWithZeroBitReads)
    {
        static constexpr size_t  kStretch = 40;

        std::vector<CassoLinkCapture::Position>  whole    { MakeStandardPosition (0) };
        std::vector<CassoLinkCapture::Position>  zeroBits;
        CassoLinkCapture::Result                 wholeResult;
        CassoLinkCapture::Result                 zeroBitsResult;
        DiskImage                                wholeWoz;
        DiskImage                                zeroBitsWoz;



        MarkAsIwm (whole[0]);

        zeroBits = whole;

        for (int each = 0; each < 2 * CassoLinkCapture::kZeroBitReads; each++)
        {
            std::vector<Byte>  read = whole[0].reads[1];

            //  Reads at 10 cycles that read a stretch otherwise, which would
            //  change a stream made from every read.
            for (size_t at = 0; at < kStretch; at++)
            {
                read[read.size() / 2 + at] ^= 0x15;
            }

            zeroBits[0].reads.push_back (read);
            zeroBits[0].delays.push_back (CassoLinkCapture::kZeroBitDelay);
        }

        Assert::IsTrue (CassoLinkCapture::IsPlainTrack (zeroBits[0]), L"The track is plain with the zero-bit reads");

        AssertSucceeded (CassoLinkCapture::BuildWoz (whole,    0, "2026-12-03T00:00:00Z", 1, wholeResult));
        AssertSucceeded (CassoLinkCapture::BuildWoz (zeroBits, 0, "2026-12-03T00:00:00Z", 1, zeroBitsResult));
        AssertSucceeded (WozLoader::Load (wholeResult.woz,    wholeWoz));
        AssertSucceeded (WozLoader::Load (zeroBitsResult.woz, zeroBitsWoz));

        int     wholeTrack    = wholeWoz.ResolveQuarterTrack (0);
        int     zeroBitsTrack = zeroBitsWoz.ResolveQuarterTrack (0);
        size_t  bits          = wholeWoz.GetTrackBitCount (wholeTrack);

        Assert::AreEqual (bits, zeroBitsWoz.GetTrackBitCount (zeroBitsTrack), L"The track is as long");

        for (size_t at = 0; at < bits; at++)
        {
            Assert::AreEqual (wholeWoz.ReadBit (wholeTrack, at), zeroBitsWoz.ReadBit (zeroBitsTrack, at), std::format (L"And has the same bits: bit {} of {}", at, bits).c_str());
        }
    }


    //  The index of the first byte of `sent` that differs from the model's,
    //  for the assertion's message.
    static std::wstring  DescribeMismatch (const std::vector<Byte> & sent, const std::vector<Byte> & expected)
    {
        size_t  at = 0;



        while (at < sent.size() && at < expected.size() && sent[at] == expected[at])
        {
            at++;
        }

        return std::format (L"{} bytes sent, {} expected, first difference at {}", sent.size(), expected.size(), at);
    }


    //  `read` encoded by the module on an emulated 6502: the packets it sends
    //  are byte for byte the ones Capture.s specifies, the values as tokens,
    //  the marks in `encoding` and the last packet padded; and the PC decodes
    //  them to the read. Returns the marks' length in bytes.
    static size_t  AssertSendsTheEncoding (const std::vector<Byte> & read, Byte encoding, Byte delay = CaptureModuleCpu::kDelay10)
    {
        static constexpr size_t  kHeader = 6;
        static constexpr size_t  kPacket = 5 + CaptureModuleModel::kPayload + 1;

        CaptureModuleCpu   cpu;
        std::vector<Byte>  encoded = CaptureModuleModel::EncodeValues (read);
        size_t             values  = encoded.size();
        std::vector<Byte>  payload;
        std::vector<Byte>  decoded;
        std::vector<Byte>  expected;



        Assert::AreNotEqual ((size_t) 0, CaptureModuleModel::FindLength (read), L"the read repeats");

        CaptureModuleModel::AppendMarks (read, delay, encoded);
        Assert::AreEqual (encoding, encoded[values], L"the marks' encoding");

        expected = CaptureModuleModel::BuildPackets (encoded);

        cpu.Load();
        cpu.Encode (read, delay);

        Assert::AreEqual (LinkProgram::kCaptureModuleVersion, cpu.module[3], L"the module's version");
        Assert::IsTrue (cpu.sent == expected, DescribeMismatch (cpu.sent, expected).c_str());

        for (size_t start = 0; start + kPacket <= cpu.sent.size(); start += kPacket)
        {
            payload.insert (payload.end(), cpu.sent.begin() + start + kHeader, cpu.sent.begin() + start + kHeader + CaptureModuleModel::kPage);
        }

        Assert::IsTrue (CaptureStream::Decode (payload, read.size(), LinkProgram::kCaptureModuleVersion, decoded), L"the PC decodes it");
        Assert::IsTrue (decoded == read, L"to the read");

        Logger::WriteMessage (std::format ("{} bytes sent, {} of them the marks\n", cpu.sent.size(), encoded.size() - values - 1).c_str());

        return encoded.size() - values - 1;
    }


    //  A read at 8 cycles marks about one byte in four at random. Its runs
    //  are longer than RUNBUF, so its marks are sent as bits.
    TEST_METHOD (AReadWithManyMarks_SendsItsMarksAsBits)
    {
        static constexpr uint32_t  kStrayShare = 4;

        std::vector<Byte>  runs;
        std::vector<Byte>  read = CaptureModuleModel::MakeRead (1234, kStrayShare, 1);



        CaptureMarks::EncodeRuns (read, runs);
        Assert::IsTrue (runs.size() > CaptureModuleModel::kRunRoom, std::format (L"{} bytes of runs", runs.size()).c_str());

        Assert::AreEqual (CaptureModuleModel::kReadBytes / 8, AssertSendsTheEncoding (read, CaptureMarks::kBits));
    }


    //  A read at 10 cycles marks the sync bytes and few others, so its marks
    //  are sent as runs, in a fraction of the bits' bytes.
    TEST_METHOD (AReadWithFewMarks_SendsItsMarksAsRuns)
    {
        static constexpr uint32_t  kStrayShare = 500;

        std::vector<Byte>  read  = CaptureModuleModel::MakeRead (77, kStrayShare, 3);
        size_t             marks = AssertSendsTheEncoding (read, CaptureMarks::kRuns);



        Logger::WriteMessage (std::format ("marks: {} bytes as runs, against {} as bits\n", marks, CaptureModuleModel::kReadBytes / 8).c_str());
        Assert::IsTrue (marks < CaptureModuleModel::kReadBytes / 8);
    }

    //  A read at 8 cycles is sent as bits even when its runs would fit, and
    //  a read with many marks takes fewer cycles at 8 than at 10, where its
    //  runs are built until they pass RUNBUF's end.
    TEST_METHOD (AReadAt8Cycles_SendsItsMarksAsBits_WithNoRunsBuilt)
    {
        static constexpr uint32_t  kFewStrays  = 500;
        static constexpr uint32_t  kManyStrays = 4;

        std::vector<Byte>  few     = CaptureModuleModel::MakeRead (77, kFewStrays, 3);
        std::vector<Byte>  many    = CaptureModuleModel::MakeRead (1234, kManyStrays, 1);
        CaptureModuleCpu   at8;
        CaptureModuleCpu   at10;
        uint64_t           spent8  = 0;
        uint64_t           spent10 = 0;



        Assert::AreEqual (CaptureModuleModel::kReadBytes / 8, AssertSendsTheEncoding (few, CaptureMarks::kBits, CaptureModuleCpu::kDelay8));

        at8.Load();
        spent8 = at8.cycles;
        at8.Encode (many, CaptureModuleCpu::kDelay8);
        spent8 = at8.cycles - spent8;

        at10.Load();
        spent10 = at10.cycles;
        at10.Encode (many);
        spent10 = at10.cycles - spent10;

        Logger::WriteMessage (std::format ("{} cycles at 8, {} at 10 with the runs built\n", spent8, spent10).c_str());
        Assert::IsTrue (at8.sent == at10.sent);
        Assert::IsTrue (spent8 < spent10);
    }


    //  A read whose second turn has a sync byte more in a gap than the first:
    //  the copies stop at the gap's end, a move of -1 is sent, and a copy
    //  starts right after it.
    TEST_METHOD (ATurnWithAByteMoreInAGap_IsSentWithAMoveToken)
    {
        std::vector<Byte>    turns  = CaptureModuleModel::MakeRead (0, 0, 5);
        size_t               length = CaptureModuleModel::FindLength (turns);
        size_t               extra  = length + 2000;
        std::vector<Byte>    read;
        std::vector<Byte>    encoded;
        std::vector<size_t>  moves;



        Assert::AreNotEqual ((size_t) 0, length);

        while (!(turns[extra] == 0x7F && turns[extra + 1] == 0x7F))
        {
            extra++;
        }

        read.assign (turns.begin(), turns.begin() + extra);
        read.push_back (turns[extra]);
        read.insert (read.end(), turns.begin() + extra, turns.begin() + (turns.size() - 1));

        AssertSendsTheEncoding (read, CaptureMarks::kRuns);

        encoded = CaptureModuleModel::EncodeValues (read);
        moves   = CaptureModuleModel::FindMoves (encoded, read.size());

        Assert::AreEqual ((size_t) 1, moves.size(), L"one move");
        Assert::AreEqual ((Byte) 0xFF, encoded[moves[0] + 2], L"of -1");
        Assert::AreEqual ((Byte) 0, encoded[moves[0] + 3], L"and a copy after it");
        Assert::IsTrue (encoded[moves[0] + 4] != 0 && encoded[moves[0] + 4] < 0x80, L"a copy, not a repeat or a move");
    }


    //  Two turns alike to the end of the read, and a read whose second turn
    //  stops matching partway: neither has a move token.
    TEST_METHOD (AReadWithNoByteMoreOrLess_IsSentWithNoMoveToken)
    {
        std::vector<Byte>  alike   = CaptureModuleModel::MakeRead (300, 0, 6);
        std::vector<Byte>  unalike = alike;
        uint32_t           seed    = 7;



        for (size_t at = CaptureModuleModel::FindLength (alike) + 1500; at < unalike.size(); at++)
        {
            seed = seed * 1103515245u + 12345u;
            unalike[at] = (Byte) (0x96 + (seed >> 16) % 0x69);
        }

        for (const std::vector<Byte> * read : { &alike, &unalike })
        {
            AssertSendsTheEncoding (*read, CaptureMarks::kRuns);
            Assert::IsTrue (CaptureModuleModel::FindMoves (CaptureModuleModel::EncodeValues (*read), read->size()).empty());
        }
    }


    //  A move token decodes to copies from the moved place, and a move to
    //  the byte itself or before the read's first byte doesn't decode.
    TEST_METHOD (Decode_AMoveToken_MovesTheCopysPredecessor)
    {
        const Byte         encoded[]  = { 3, 0, 0xD5, 0xAA, 0x96, 0xEB, 0x00, 0x00, 0x01, 0x00, 0x01, 0xFE, 0x00 };
        const Byte         expected[] = { 0xD5, 0xAA, 0x96, 0xEB, 0x96, 0xEB, 0x96 };
        const Byte         ahead[]    = { 3, 0, 0xD5, 0xAA, 0x96, 0x00, 0x00, 0x03 };
        const Byte         before[]   = { 3, 0, 0xD5, 0xAA, 0x96, 0x00, 0x00, 0xFC };
        std::vector<Byte>  bytes;
        size_t             from       = 0;



        Assert::IsTrue  (CaptureStream::Decode (encoded, std::size (expected), kBitsVersion, bytes));
        Assert::IsTrue  (bytes == std::vector<Byte> (std::begin (expected), std::end (expected)));
        Assert::IsFalse (CaptureStream::Decode (ahead, 6, kBitsVersion, bytes), L"A move to the byte itself");
        Assert::IsFalse (CaptureStream::Decode (before, 6, kBitsVersion, bytes), L"A move before the first byte");

        Assert::IsTrue  (CaptureStream::GetPredecessor (10, 4, -2, from));
        Assert::AreEqual ((size_t) 4, from);
        Assert::IsFalse (CaptureStream::GetPredecessor (10, 0, 0, from), L"No revolution");
    }


    //  capbuild's copies of the longest loop, one a page, and its RTS, fit
    //  from CAPCODE to CAPBUF, and the module ends at or below CAPCODE.
    TEST_METHOD (TheCaptureModulesLoops_FitBelowCapbuf)
    {
        CaptureModuleCpu  cpu;
        size_t            copy  = 0;
        size_t            pages = 0;



        cpu.Load();

        copy  = std::max ({ cpu.GetModuleSymbol ("copy12end") - cpu.GetModuleSymbol ("copy12"), cpu.GetModuleSymbol ("copy8end") - cpu.GetModuleSymbol ("copy8") });
        pages = (cpu.GetModuleSymbol ("CAPEND") - cpu.GetModuleSymbol ("CAPBUF")) / CaptureModuleModel::kPage;

        Assert::AreEqual (CassoLinkCodec::kCapturePages, pages, L"the PC's page count");
        Assert::AreEqual ((size_t) CaptureModuleCpu::kCapBuf, (size_t) cpu.GetModuleSymbol ("CAPBUF"));
        Assert::IsTrue (CaptureModuleModel::GetLoopPlaces (cpu.GetModuleSymbol ("CAPCODE"), copy, pages).back() + 1 <= cpu.GetModuleSymbol ("CAPBUF"), L"the loops below CAPBUF");
        Assert::IsTrue (LinkProgram::kModuleAddress + cpu.module.size() <= cpu.GetModuleSymbol ("CAPCODE"), L"the module below CAPCODE");
    }


    //  tokcopy's compare, from the cycles of a copy of RUNMAX values less
    //  those of one of 3, at each place on a page: 17 cycles a value, and
    //  one more for an operand past a page from its base.
    TEST_METHOD (TheCopyCompare_TakesUnder19CyclesAValue)
    {
        static constexpr size_t  kLength = 6000;
        static constexpr Word    kPage   = 0x8000;
        static constexpr size_t  kShort  = 3;
        static constexpr size_t  kLong   = 129;

        CaptureModuleCpu  cpu;
        uint64_t          total = 0;



        cpu.Load();

        for (size_t at = 0; at < CaptureModuleCpu::kReadBytes; at++)
        {
            cpu.Poke ((Word) (CaptureModuleCpu::kCapBuf + at), 0x96);
        }

        for (size_t y = 0; y < CaptureModuleModel::kPage; y++)
        {
            uint64_t  spent[2] = {};

            for (size_t matched : { kShort, kLong })
            {
                uint64_t  start = 0;

                cpu.Poke ((Word) (kPage + y + 3), (Byte) (matched == kShort ? 0xD5 : 0x96));
                cpu.Poke (cpu.GetModuleSymbol ("ecount"), 0);
                cpu.PokeWord (cpu.GetModuleSymbol ("esrc"),  kPage);
                cpu.PokeWord (cpu.GetModuleSymbol ("epred"), (Word) (kPage - kLength));
                cpu.Poke (cpu.GetModuleSymbol ("eyy"), (Byte) y);

                start = cpu.cycles;
                cpu.Call (cpu.GetModuleSymbol ("tokcopy"));
                spent[matched == kShort ? 0 : 1] = cpu.cycles - start;
            }

            total += spent[1] - spent[0];
        }

        double  perValue = (double) total / (double) (CaptureModuleModel::kPage * (kLong - kShort));

        Logger::WriteMessage (std::format ("copy compare: {:.2f} cycles a value\n", perValue).c_str());
        Assert::IsTrue (perValue < 19.0, std::format (L"{:.2f} cycles a value", perValue).c_str());
    }


    //  The read loop's cycles from the read that finds a byte to the next
    //  poll, with a byte always in the latch: 27 at 8 cycles, 29 at 10, 30 at
    //  11, and 31 at 12, marked or not, in the copy for every page of the
    //  read. A page's last byte is a cycle shorter, or two longer where a
    //  JMP to the next copy follows it. A disk has a byte every 32 cycles,
    //  and a copy a cycle or two slower than 31 misses bytes of it.
    TEST_METHOD (TheReadLoop_TakesTheSameCycles_OnEveryPage)
    {
        static constexpr Word      kLatch = 0xC0EC;
        static constexpr Byte      kSlot6 = 0x60;
        static constexpr Byte      kByte  = 0x96;
        static constexpr uint64_t  kJump  = 3;

        struct LatchCpu : CaptureModuleCpu
        {
            bool    isMarking = false;
            size_t  reads     = 0;

            Byte  ReadByteSlow (Word address) override
            {
                Byte  value = kByte;

                if (address != kLatch)
                {
                    value = CaptureModuleCpu::ReadByteSlow (address);
                }
                else if (++reads % 2 == 0 && !isMarking)
                {
                    value = kByte & CaptureModuleModel::kLowBits;   // the second read: the byte is on its way out
                }

                return value;
            }
        };

        struct Timing
        {
            Byte      delay;
            bool      isMarking;
            uint64_t  cycles;
        };

        static constexpr Timing  kTimings[] =
        {
            { 0, false, 27 }, { 0, true, 27 },
            { 1, false, 31 }, { 1, true, 31 },
            { 2, false, 29 }, { 2, true, 29 },
            { 3, false, 30 }, { 3, true, 30 },
        };

        for (bool card : { false, true })
        {
            for (const Timing & timing : kTimings)
            {
                LatchCpu             cpu;
                std::vector<size_t>  places;
                size_t               pages  = 0;
                Byte                 stored = timing.isMarking ? (Byte) (kByte & CaptureModuleModel::kLowBits) : kByte;
                std::wstring         label  = std::format (L"card {}, delay {}, marked {}", card, timing.delay, timing.isMarking);

                cpu.Load (card);
                cpu.isMarking = timing.isMarking;
                cpu.Poke (cpu.GetProgramSymbol ("diskx"), kSlot6);

                cpu.RegA() = timing.delay;
                cpu.Call (cpu.GetModuleSymbol ("cpdelay"));
                cpu.Call (cpu.GetModuleSymbol ("capbuild"));

                pages  = (size_t) (cpu.GetModuleSymbol ("CAPEND") - cpu.GetModuleSymbol ("CAPBUF")) / CaptureModuleModel::kPage;
                places = CaptureModuleModel::GetLoopPlaces (cpu.GetModuleSymbol ("CAPCODE"), cpu.Peek (cpu.GetModuleSymbol ("clen")), pages);

                cpu.RegPC() = (Word) places[0];
                cpu.RegY()  = 0;

                for (size_t page = 0; page < pages; page++)
                {
                    uint64_t  start = cpu.cycles;
                    uint64_t  whole = CaptureModuleModel::kPage * timing.cycles;
                    uint64_t  spent = 0;

                    Assert::IsTrue (cpu.RunTo ((Word) places[page + 1]), label.c_str());
                    spent = cpu.cycles - start;

                    Assert::IsTrue (spent == whole - 1 || spent == whole - 1 + kJump, std::format (L"{}, page {}: {} cycles", label, page, spent).c_str());
                }

                Assert::AreEqual (stored, cpu.Peek (cpu.GetModuleSymbol ("CAPBUF")), label.c_str());
                Assert::AreEqual (stored, cpu.Peek ((Word) (cpu.GetModuleSymbol ("CAPEND") - 1)), label.c_str());
            }
        }
    }


    //  The bytes of a packet's 256 go out faster than the line takes them: at
    //  115,200 baud, a byte every 88 cycles of a 1.023 MHz 6502. The 6551
    //  here is always ready, so the gap between two stores to its data
    //  register is the send loop's time for a byte.
    TEST_METHOD (APacketsBytes_AreSentFasterThanTheLine)
    {
        static constexpr uint64_t  kLineCycles = 88;
        static constexpr size_t    kHeader     = 6;
        static constexpr size_t    kPacket     = 5 + CaptureModuleModel::kPayload + 1;

        CaptureModuleCpu   cpu;
        std::vector<Byte>  read    = CaptureModuleModel::MakeRead (0, 0, 2);
        uint64_t           slowest = 0;
        uint64_t           total   = 0;
        size_t             gaps    = 0;



        cpu.Load();
        cpu.Encode (read);

        Assert::AreEqual ((size_t) 0, cpu.sent.size() % kPacket, L"whole packets");
        Assert::IsTrue (cpu.sent.size() > kPacket, L"more than one packet");

        for (size_t start = 0; start < cpu.sent.size(); start += kPacket)
        {
            for (size_t at = start + kHeader + 1; at < start + kHeader + CaptureModuleModel::kPage; at++)
            {
                uint64_t  gap = cpu.sentAt[at] - cpu.sentAt[at - 1];

                slowest = std::max (slowest, gap);
                total  += gap;
                gaps++;
            }
        }

        Logger::WriteMessage (std::format ("send loop: {} cycles a byte at most, {:.1f} on average\n", slowest, (double) total / (double) gaps).c_str());
        Assert::IsTrue (slowest <= kLineCycles, std::format (L"{} cycles for a byte", slowest).c_str());
    }
};

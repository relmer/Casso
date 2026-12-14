#include "Pch.h"

#include "../EhmTestHelper.h"

#include "CassoLink/CassoLinkCodec.h"
#include "CassoLink/LinkProgram.h"
#include "CassoLink/Session/CaptureMarks.h"
#include "CassoLink/Session/CaptureStream.h"
#include "CassoLink/Session/CaptureTurn.h"
#include "CassoLink/Session/CassoLinkCapture.h"
#include "Core/TextEncoding.h"
#include "Devices/Disk/DiskFieldFormat.h"
#include "Machines/Apple2/Common/NibbleFormat.h"
#include "CaptureModuleCpu.h"
#include "CaptureModuleModel.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  CaptureCardTests
//
//  The capture module's build for a language card on an emulated 6502 with
//  a card: the stored turn's search, the encoding against it, the store, the
//  ROM selected around each packet and when a request ends, and the PC's
//  stored turn, which matches the Apple's after each read.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (CaptureCardTests)
{
public:

    static constexpr size_t  kHeader     = 6;
    static constexpr size_t  kPacket     = 5 + CaptureModuleModel::kPayload + 1;
    static constexpr size_t  kTurnHeader = 4;
    static constexpr Byte    kCompare    = CassoLinkCodec::kCompareTurn;
    static constexpr Byte    kStore      = CassoLinkCodec::kStoreTurn;
    static constexpr Byte    kEscape     = 0x9B;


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


    //  The payload of each Capture data packet in `sent`.
    static std::vector<Byte>  GetPayload (const std::vector<Byte> & sent)
    {
        std::vector<Byte>  payload;



        for (size_t start = 0; start + kPacket <= sent.size(); start += kPacket)
        {
            payload.insert (payload.end(), sent.begin() + (ptrdiff_t) (start + kHeader), sent.begin() + (ptrdiff_t) (start + kHeader + CaptureModuleModel::kPage));
        }

        return payload;
    }


    //  A read of the card's length of the same track as MakeRead's, from
    //  `first`.
    static std::vector<Byte>  MakeCardRead (size_t first, uint32_t strayShare = 0, uint32_t seed = 3)
    {
        return CaptureModuleModel::MakeRead (first, strayShare, seed, CaptureModuleModel::kCardBytes);
    }


    //  A CPU with a language card and the card's build loaded, its bank 2
    //  with `stored`.
    static void  LoadCard (CaptureModuleCpu & cpu, const std::vector<Byte> & stored)
    {
        cpu.hasCard = true;
        cpu.Load (true);
        cpu.SetStoredTurn (stored);
    }


    //  `read` encoded by the card's build with `request`, against the stored
    //  turn `stored`: the packets are byte for byte the model's, the PC
    //  decodes them to the read, and the ROM is selected at the end. Returns
    //  the encoding's values and the place.
    static std::vector<Byte>  AssertSendsTheEncoding (const std::vector<Byte> & read, const std::vector<Byte> & stored, Byte request, size_t & outPlace)
    {
        CaptureModuleCpu   cpu;
        bool               compare = (request & kCompare) != 0;
        std::vector<Byte>  values  = CaptureModuleModel::EncodeValues (read, CaptureModuleModel::kCardBuild, stored, compare);
        std::vector<Byte>  encoded = values;
        std::vector<Byte>  decoded;
        std::vector<Byte>  expected;



        CaptureModuleModel::AppendMarks (read, CaptureModuleCpu::kDelay10, encoded, CaptureModuleModel::kCardRoom);
        expected = CaptureModuleModel::BuildPackets (encoded);

        LoadCard (cpu, stored);
        cpu.Encode (read, CaptureModuleCpu::kDelay10, request);

        Assert::AreEqual (LinkProgram::kCaptureCardVersion, cpu.module[3], L"the card's build");
        Assert::IsTrue   (cpu.sent == expected, DescribeMismatch (cpu.sent, expected).c_str());
        Assert::IsFalse  (cpu.readsCard, L"the ROM selected when the encoding ends");

        Assert::IsTrue (CaptureStream::DecodeTurn (GetPayload (cpu.sent), read.size(), LinkProgram::kCaptureCardVersion, stored, decoded, outPlace), L"the PC decodes it");
        Assert::IsTrue (decoded == read, L"to the read");

        Logger::WriteMessage (std::format ("{} packets, place {}\n", cpu.sent.size() / kPacket, outPlace).c_str());

        return values;
    }


    //  capbuild's copies of the longest loop, one a page, and its RTS, fit
    //  from CAPCODE to CAPBUF, and the card's build ends at or below CAPCODE,
    //  for each program it is built for.
    TEST_METHOD (TheCardBuild_FitsBelowItsCapbuf)
    {
        for (LinkChip chip : { LinkChip::Acia, LinkChip::W5100, LinkChip::Cassette, LinkChip::Network })
        {
            for (bool faults : { false, true })
            {
                std::vector<Byte>                       module;
                std::unordered_map<std::string, Word>   symbols;
                std::string                             errors;
                HRESULT                                 hr      = LinkProgram::AssembleModule (LinkProgram::GetCaptureCardModuleSource(), module, errors, chip, faults, &symbols);
                size_t                                  copy    = 0;
                size_t                                  pages   = 0;
                size_t                                  end     = 0;
                std::wstring                            label   = std::format (L"chip {}, faults {}", (int) chip, faults);

                Assert::IsTrue (SUCCEEDED (hr), TextEncoding::NarrowToWide (errors).c_str());

                copy  = std::max ({ symbols["copy10end"] - symbols["copy10"], symbols["copy12end"] - symbols["copy12"], symbols["copy8end"] - symbols["copy8"] });
                pages = (symbols["CAPEND"] - symbols["CAPBUF"]) / CaptureModuleModel::kPage;
                end   = CaptureModuleModel::GetLoopPlaces (symbols["CAPCODE"], copy, pages).back() + 1;

                Logger::WriteMessage (std::format ("chip {}, faults {}: {} bytes, {} free below CAPCODE, {} between the loops and CAPBUF\n", (int) chip, faults, module.size(),
                                                   (ptrdiff_t) symbols["CAPCODE"] - (ptrdiff_t) (LinkProgram::kModuleAddress + module.size()), (ptrdiff_t) symbols["CAPBUF"] - (ptrdiff_t) end).c_str());

                Assert::AreEqual (CassoLinkCodec::kCaptureCardPages, pages, (label + L": the PC's page count").c_str());
                Assert::AreEqual ((size_t) CaptureModuleCpu::kCardCapBuf, (size_t) symbols["CAPBUF"], label.c_str());
                Assert::IsTrue   (end <= symbols["CAPBUF"], (label + L": the loops below CAPBUF").c_str());
                Assert::IsTrue   (LinkProgram::kModuleAddress + module.size() <= symbols["CAPCODE"], (label + L": the module below CAPCODE").c_str());
                Assert::AreEqual ((size_t) (symbols["CAPBUF"] - symbols["CAPCODE"]), CaptureModuleModel::kCardRoom, (label + L": RUNBUF's bytes").c_str());
            }
        }
    }


    //  The build with no card is the bytes of version 21 at kProgramVersion,
    //  whose symbols the module is assembled with. A module changed with no new
    //  version is never loaded on an Apple that has the old one, as the PC
    //  loads a module again only for another id or version.
    TEST_METHOD (TheBuildWithNoCard_IsUnchanged)
    {
        static constexpr Word      kHashedVersion = 126;
        static constexpr uint64_t  kHash          = 0x0F8819FC0A17B473;

        std::vector<Byte>  module;
        uint64_t           hash   = 14695981039346656037ull;



        AssertSucceeded (LinkProgram::BuildCaptureModule (module));

        for (Byte value : module)
        {
            hash = (hash ^ value) * 1099511628211ull;
        }

        Assert::AreEqual (LinkProgram::kCaptureModuleVersion, module[3]);
        Assert::AreEqual<int> (kHashedVersion, LinkProgram::kProgramVersion,
                               std::format (L"A new program version has a new hash: set the version, then the hash to 0x{:016X}.", hash).c_str());
        Assert::IsTrue (hash == kHash, std::format (L"The capture module changed with no new version: 0x{:016X}.", hash).c_str());
    }


    //  A second read of a track that starts elsewhere in the turn: its
    //  place is found, it is sent in the packets the model predicts, in
    //  fewer than without the stored turn, and decodes to the bytes read.
    TEST_METHOD (ASecondReadOfATrack_IsSentFromTheStoredTurn)
    {
        static constexpr size_t  kElsewhere = 1500;

        std::vector<Byte>  first   = MakeCardRead (0, 500);
        std::vector<Byte>  second  = MakeCardRead (kElsewhere, 500);
        std::vector<Byte>  stored  = CaptureModuleModel::MakeStoredTurn (first);
        size_t             place   = 0;
        std::vector<Byte>  without = AssertSendsTheEncoding (second, stored, 0, place);
        std::vector<Byte>  with    = AssertSendsTheEncoding (second, stored, kCompare, place);



        Assert::AreEqual (kElsewhere, place, L"the read's place in the stored turn");
        Assert::AreEqual (CaptureStream::kNoPlace, (size_t) (without[2] | (without[3] << 8)), L"no place without the request's bit");

        Logger::WriteMessage (std::format ("values: {} bytes with the stored turn, {} without\n", with.size(), without.size()).c_str());
        Assert::IsTrue (with.size() * 4 < without.size(), L"a fraction of the bytes");
    }


    //  A read whose place is in the last bytes of the turn: the stored
    //  turn's last page that has all of a page's predecessors is copied,
    //  the page after it is sent as values, and the read decodes.
    TEST_METHOD (AReadWhosePlaceIsAtTheTurnsEnd_IsDecoded)
    {
        static constexpr size_t  kBeforeEnd = 100;

        std::vector<Byte>  first  = MakeCardRead (0);
        size_t             length = CaptureModuleModel::FindLength (first);
        std::vector<Byte>  second = MakeCardRead (length - kBeforeEnd);
        size_t             place  = 0;



        Assert::AreNotEqual ((size_t) 0, length);

        AssertSendsTheEncoding (second, CaptureModuleModel::MakeStoredTurn (first), kCompare, place);

        Assert::AreEqual (length - kBeforeEnd, place);
        Assert::IsTrue (place + (CaptureStream::GetReadPage (length) - 1) * CaptureModuleModel::kPage + CaptureModuleModel::kPage > CaptureModuleModel::kStored,
                        L"the last page before the read's copies is past the stored turn");
    }


    //  A stored turn with a sync byte more in a gap than the read: the
    //  copies stop at the gap, a move of 1 is sent, and a copy follows it.
    TEST_METHOD (AStoredTurnWithAByteMoreInAGap_IsFollowedByAMoveToken)
    {
        static constexpr size_t  kGapFrom = 2000;

        std::vector<Byte>    read   = MakeCardRead (0);
        std::vector<Byte>    longer;
        std::vector<Byte>    values;
        std::vector<size_t>  moves;
        size_t               extra  = kGapFrom;
        size_t               place  = 0;



        while (!(read[extra] == 0x7F && read[extra + 1] == 0x7F))
        {
            extra++;
        }

        longer.assign (read.begin(), read.begin() + (ptrdiff_t) extra);
        longer.push_back (read[extra]);
        longer.insert (longer.end(), read.begin() + (ptrdiff_t) extra, read.end());

        values = AssertSendsTheEncoding (read, CaptureModuleModel::MakeStoredTurn (longer), kCompare, place);
        moves  = CaptureModuleModel::FindMoves (values, read.size(), kTurnHeader);

        Assert::AreEqual ((size_t) 0, place);
        Assert::IsFalse  (moves.empty(), L"a move");
        Assert::AreEqual ((Byte) 1, values[moves[0] + 2], L"of 1");
        Assert::AreEqual ((Byte) 0, values[moves[0] + 3], L"and a copy after it");
        Assert::IsTrue   (values[moves[0] + 4] != 0 && values[moves[0] + 4] < 0x80, L"a copy, not a repeat or a move");
    }


    //  A compared read at place 0 with a move soon after the bytes that
    //  confirm the place: no address from $C800 to $CFFF is read, by the
    //  6502 or by an NMOS 6502's read on the base's page when an index
    //  crosses a page, so a slot card's $C800 ROM stays on. The lowest such
    //  address is $D000, tokcopy's base on the stored turn's first page.
    TEST_METHOD (ACompareAtPlaceZero_ReadsNothingBelowD000)
    {
        static constexpr size_t  kGapFrom = CaptureModuleModel::kConfirmAt + CaptureModuleModel::kFindLength;
        static constexpr Word    kLowest  = 0xD000;

        std::vector<Byte>  read   = MakeCardRead (0);
        std::vector<Byte>  longer;
        size_t             extra  = kGapFrom;
        CaptureModuleCpu   cpu;
        Word               lowest = 0xFFFF;
        Word               stub   = 0;
        uint64_t           start  = 0;



        while (!(read[extra] == 0x7F && read[extra + 1] == 0x7F))
        {
            extra++;
        }

        longer.assign (read.begin(), read.begin() + (ptrdiff_t) extra);
        longer.push_back (read[extra]);
        longer.insert (longer.end(), read.begin() + (ptrdiff_t) extra, read.end());

        LoadCard (cpu, CaptureModuleModel::MakeStoredTurn (longer));
        cpu.Fill (read, CaptureModuleCpu::kDelay10, kCompare);
        cpu.Poke (CaptureModuleCpu::kStub, 0x20);
        cpu.PokeWord ((Word) (CaptureModuleCpu::kStub + 1), cpu.GetModuleSymbol ("encode"));
        cpu.RegPC() = CaptureModuleCpu::kStub;
        cpu.RegSP() = 0xFF;

        stub  = (Word) (CaptureModuleCpu::kStub + 3);
        start = cpu.cycles;

        while (cpu.RegPC() != stub && cpu.cycles - start < CaptureModuleCpu::kMaxCycles)
        {
            Word  crossRead = cpu.GetPageCrossRead();

            if (crossRead >= CaptureModuleCpu::kSlotRom)
            {
                lowest = std::min (lowest, crossRead);
            }

            cpu.cycles += cpu.StepAndCountCycles();
        }

        lowest = std::min (lowest, cpu.lowestHigh);

        Logger::WriteMessage (std::format ("the lowest address read from $C800 up: ${:04X}\n", lowest).c_str());

        Assert::AreEqual (stub, cpu.RegPC(), L"the encoding ends");
        Assert::AreEqual ((size_t) 0, CaptureModuleModel::FindPlace (read, CaptureModuleModel::MakeStoredTurn (longer)), L"at place 0");
        Assert::IsFalse  (CaptureModuleModel::FindMoves (CaptureModuleModel::EncodeValues (read, CaptureModuleModel::kCardBuild, CaptureModuleModel::MakeStoredTurn (longer), true), read.size(), kTurnHeader).empty(), L"with a move");
        Assert::IsTrue   (lowest >= kLowest, L"nothing below $D000");
    }


    //  A stored turn of another track: no place, $FFFF in the reply, and the
    //  read is sent as with no stored turn, and decodes.
    TEST_METHOD (ACompareWithNoMatch_HasNoPlace_AndDecodes)
    {
        static constexpr uint32_t  kOtherTrack = 99;

        std::vector<Byte>  read   = MakeCardRead (0, 500);
        std::vector<Byte>  stored = CaptureModuleModel::MakeStoredTurn (MakeCardRead (0, 0, kOtherTrack));
        size_t             place  = 0;
        std::vector<Byte>  with   = AssertSendsTheEncoding (read, stored, kCompare, place);
        std::vector<Byte>  none   = AssertSendsTheEncoding (read, stored, 0, place);



        Assert::AreEqual (CaptureStream::kNoPlace, place);
        Assert::IsTrue   (with == none, L"the same values");
    }


    //  The store writes the read's first pages with their top bits set, and
    //  the card's vectors at the stubs, written with the ROM read; with no
    //  REQSTORE, or no revolution, the card isn't written.
    TEST_METHOD (TheStore_KeepsTheReadsFirstPages_AndTheVectors)
    {
        static constexpr Word  kVectors = 0xFFFA;

        std::vector<Byte>  read    = MakeCardRead (0, 500);
        std::vector<Byte>  noise   (CaptureModuleModel::kCardBytes);
        std::vector<Byte>  blank   (CaptureModuleModel::kStored, 0);
        uint32_t           seed    = 11;
        CaptureModuleCpu   cpu;
        std::vector<Byte>  turn;



        for (Byte & value : noise)
        {
            seed  = seed * 1103515245u + 12345u;
            value = (Byte) (seed >> 16);
        }

        for (Byte request : { (Byte) 0, kStore })
        {
            LoadCard (cpu, blank);
            cpu.Encode (read, CaptureModuleCpu::kDelay10, request);
            cpu.Call (cpu.GetModuleSymbol ("cpstore"));

            turn = cpu.GetStoredTurn();
            turn.resize (CaptureModuleModel::kStored);

            Assert::IsFalse (cpu.readsCard || cpu.writesCard, L"the ROM selected, the card not written");

            if (request == 0)
            {
                Assert::IsTrue (turn == blank, L"no store without REQSTORE");
                continue;
            }

            Assert::IsTrue (turn == CaptureModuleModel::MakeStoredTurn (read), L"the stored turn");
            Assert::IsTrue ((cpu.upper[0] & 0x80) != 0, L"$E000 is neither JSR nor JMP, which DOS 3.3's INT and FP check for before they select a language in the card");

            const std::pair<Word, const char *>  vectors[] = { { kVectors, "cnmi" }, { (Word) (kVectors + 2), "creset" }, { (Word) (kVectors + 4), "cirq" } };

            for (const auto & [at, name] : vectors)
            {
                Word  vector = (Word) (cpu.upper[at - CaptureModuleCpu::kCardBank] | (cpu.upper[at + 1 - CaptureModuleCpu::kCardBank] << 8));

                Assert::AreEqual (cpu.GetModuleSymbol (name), vector, TextEncoding::NarrowToWide (name).c_str());
            }
        }

        LoadCard (cpu, blank);
        cpu.Encode (noise, CaptureModuleCpu::kDelay10, kStore);
        cpu.Call (cpu.GetModuleSymbol ("cpstore"));

        turn = cpu.GetStoredTurn();
        turn.resize (CaptureModuleModel::kStored);
        Assert::IsTrue (turn == blank, L"no store of a read with no revolution");
    }


    //  A request with a place in the stored turn, from its encoding to the
    //  program's main loop: the ROM is selected while each packet is sent,
    //  and when the request ends. With Escape pressed during a packet, the
    //  main loop goes on to exitlink with the ROM selected.
    TEST_METHOD (TheRom_IsSelectedForEachPacket_AndAfterARequest_AndAfterEscape)
    {
        std::vector<Byte>  first  = MakeCardRead (0, 500);
        std::vector<Byte>  second = MakeCardRead (700, 500);

        for (bool escape : { false, true })
        {
            CaptureModuleCpu  cpu;
            int               packets  = 0;
            uint64_t          start    = 0;
            bool              wasCard  = false;
            Word              sendpage = 0;
            Word              target   = 0;

            LoadCard (cpu, CaptureModuleModel::MakeStoredTurn (first));
            cpu.Fill (second, CaptureModuleCpu::kDelay10, kCompare);
            cpu.Poke (CaptureModuleCpu::kKeyboard, 0);
            cpu.RegPC() = cpu.GetModuleSymbol ("cpsend");
            cpu.RegSP() = 0xFF;

            sendpage = cpu.GetProgramSymbol ("sendpage");
            target   = cpu.GetProgramSymbol (escape ? "exitlink" : "main");
            start    = cpu.cycles;

            while (cpu.RegPC() != target && cpu.cycles - start < CaptureModuleCpu::kMaxCycles)
            {
                wasCard = wasCard || cpu.readsCard;

                if (cpu.RegPC() == sendpage)
                {
                    Assert::IsFalse (cpu.readsCard, L"the ROM selected for the packet");

                    if (escape)
                    {
                        cpu.Poke (CaptureModuleCpu::kKeyboard, kEscape);
                    }

                    packets++;
                }

                cpu.cycles += cpu.StepAndCountCycles();
            }

            Assert::IsTrue  (packets > 1, L"packets sent");
            Assert::IsTrue  (wasCard, L"the card read between them");
            Assert::AreEqual (target, cpu.RegPC(), escape ? L"Escape ends at exitlink" : L"the request ends in the main loop");
            Assert::IsFalse (cpu.readsCard, L"with the ROM selected");
        }
    }


    //  A reset of a ][ Plus during the encoding, with the card read: the
    //  6502 reads the card's reset vector, the stub selects the ROM and goes
    //  through the ROM's, and the program's exitlink follows.
    TEST_METHOD (AResetDuringTheEncoding_OnAPlusWithACard_EndsInExitlink)
    {
        static constexpr uint64_t  kIntoTheEncoding = 200'000;

        std::vector<Byte>  first  = MakeCardRead (0, 500);
        std::vector<Byte>  second = MakeCardRead (700, 500);
        CaptureModuleCpu   cpu;
        uint64_t           start  = 0;



        LoadCard (cpu, CaptureModuleModel::MakeStoredTurn (first));

        cpu.Encode (first, CaptureModuleCpu::kDelay10, kStore);
        cpu.Call (cpu.GetModuleSymbol ("cpstore"));
        cpu.SetResetToExitlink();

        cpu.Fill (second, CaptureModuleCpu::kDelay10, kCompare);
        cpu.Poke (CaptureModuleCpu::kStub, 0x20);
        cpu.PokeWord ((Word) (CaptureModuleCpu::kStub + 1), cpu.GetModuleSymbol ("encode"));
        cpu.RegPC() = CaptureModuleCpu::kStub;
        cpu.RegSP() = 0xFF;

        start = cpu.cycles;

        while (cpu.cycles - start < kIntoTheEncoding || !cpu.readsCard)
        {
            cpu.cycles += cpu.StepAndCountCycles();
            Assert::IsTrue (cpu.RegPC() != CaptureModuleCpu::kStub + 3, L"the encoding still runs");
        }

        cpu.PressReset();

        Assert::AreEqual (cpu.GetModuleSymbol ("creset"), cpu.RegPC(), L"the card's reset vector, the stub");
        Assert::IsTrue   (cpu.RunTo (cpu.GetProgramSymbol ("exitlink")), L"the ROM's reset goes on to exitlink");
        Assert::IsFalse  (cpu.readsCard, L"with the ROM selected");
    }


    //  A whole track's reads, each at another place in the turn, through
    //  each build on the 6502, the card's with its request's bits and stored
    //  turn from CaptureTurn, as in CassoLinkCapture: the PC's stored turn
    //  matches the Apple's after each read, every read decodes, the card's
    //  build sends fewer bytes, and the two captures build the same WOZ.
    TEST_METHOD (TheSameDisk_ThroughEachBuild_BuildsTheSameWoz)
    {
        static constexpr int     kTracks = 2;
        static constexpr size_t  kStep   = 997;

        std::vector<Byte>  wozes[2];
        size_t             sentBytes[2] = {};

        for (bool card : { false, true })
        {
            CaptureModuleCpu                          cpu;
            CaptureTurn                               turn;
            std::vector<CassoLinkCapture::Position>   positions;
            CassoLinkCapture::Result                  result;
            size_t                                    readBytes = card ? CaptureModuleModel::kCardBytes : CaptureModuleModel::kReadBytes;

            cpu.hasCard = true;
            cpu.Load (card);

            for (int track = 0; track < kTracks; track++)
            {
                CassoLinkCapture::Position  position;
                std::vector<Byte>           revolution = MakeRevolution (track);

                position.position = track * 4;

                for (size_t read = 0; read < CassoLinkCapture::kWholeReads; read++)
                {
                    std::vector<Byte>  bytes;
                    std::vector<Byte>  decoded;
                    std::vector<Byte>  payload;
                    Byte               delay   = CassoLinkCapture::kWholeDelays[read];
                    Byte               request = card ? turn.GetRequest (position.position) : (Byte) 0;
                    size_t             place   = CaptureStream::kNoPlace;

                    for (size_t at = 0; at < readBytes; at++)
                    {
                        bytes.push_back (revolution[(read * kStep + at) % revolution.size()]);
                    }

                    cpu.Encode (bytes, delay, request);

                    payload = GetPayload (cpu.sent);

                    if (card)
                    {
                        cpu.Call (cpu.GetModuleSymbol ("cpstore"));
                        Assert::IsTrue (CaptureStream::DecodeTurn (payload, readBytes, LinkProgram::kCaptureCardVersion, turn.GetStored(), decoded, place));
                        turn.Update (position.position, request, (size_t) (payload[0] | (payload[1] << 8)), place, decoded);
                        Assert::IsTrue (std::equal (turn.GetStored().begin(), turn.GetStored().end(), cpu.GetStoredTurn().begin()), L"the PC's stored turn is the Apple's");
                    }
                    else
                    {
                        Assert::IsTrue (CaptureStream::Decode (payload, readBytes, LinkProgram::kCaptureModuleVersion, decoded));
                    }

                    Assert::IsTrue (decoded == bytes, L"the read decodes");

                    sentBytes[card ? 1 : 0] += cpu.sent.size();
                    position.reads.push_back (decoded);
                    position.delays.push_back (delay);
                }

                positions.push_back (position);
            }

            AssertSucceeded (CassoLinkCapture::BuildWoz (positions, (kTracks - 1) * 4, "2026-11-28T00:00:00Z", 1, result));
            wozes[card ? 1 : 0] = result.woz;
        }

        Logger::WriteMessage (std::format ("{} bytes sent by version 15, {} by the card's build\n", sentBytes[0], sentBytes[1]).c_str());

        Assert::IsFalse (wozes[0].empty());
        Assert::IsTrue  (wozes[0] == wozes[1], L"the same WOZ");
        Assert::IsTrue  (sentBytes[1] < sentBytes[0], L"fewer bytes through the card's build");
    }


    //  A standard 16-sector track's revolution, each sync byte marked.
    static std::vector<Byte>  MakeRevolution (int track)
    {
        static constexpr int     kSectors = 16;
        static constexpr size_t  kSyncs   = 8;
        static constexpr Byte    kVolume  = 254;
        static constexpr Byte    kSync    = 0x7F;

        std::vector<Byte>  revolution;
        uint32_t           seed = (uint32_t) (track * 7919 + 1);



        auto  oddEven = [&revolution] (Byte value)
        {
            revolution.push_back ((Byte) ((value >> 1) | 0xAA));
            revolution.push_back ((Byte) (value | 0xAA));
        };

        for (int number = 0; number < kSectors; number++)
        {
            std::vector<Byte>  data (NibbleFormat::kSectorByteSize);
            std::vector<Byte>  nibbles;
            Byte               checksum = 0;

            for (Byte & value : data)
            {
                seed  = seed * 1103515245u + 12345u;
                value = (Byte) (seed >> 16);
            }

            DiskFieldFormat::EncodeData (DiskFieldKind::Sixteen, data, nibbles, checksum);
            nibbles.push_back (checksum);

            revolution.insert (revolution.end(), kSyncs, kSync);
            revolution.insert (revolution.end(), { 0xD5, 0xAA, 0x96 });
            oddEven (kVolume);
            oddEven ((Byte) track);
            oddEven ((Byte) number);
            oddEven ((Byte) (kVolume ^ track ^ number));
            revolution.insert (revolution.end(), { 0xDE, 0xAA, 0xEB });
            revolution.insert (revolution.end(), kSyncs, kSync);
            revolution.insert (revolution.end(), { 0xD5, 0xAA, 0xAD });
            revolution.insert (revolution.end(), nibbles.begin(), nibbles.end());
            revolution.insert (revolution.end(), { 0xDE, 0xAA, 0xEB });
        }

        return revolution;
    }


    //  The program's lccheck on a 6502 with a free card, with none, and with
    //  ProDOS in the card: only the free card is reported, the card's byte
    //  is put back, and the ROM is selected after.
    TEST_METHOD (TheProgram_ReportsOnlyAFreeLanguageCard)
    {
        static constexpr Byte  kDrives    = 0x03;
        static constexpr Byte  kCardByte  = 0x5A;
        static constexpr Word  kGlobal    = 0xBF00;
        static constexpr Byte  kJmp       = 0x4C;

        struct Case
        {
            bool              hasCard;
            bool              hasProDos;
            Byte              expected;
            const wchar_t   * label;
        };

        const Case  cases[] = { { true,  false, kDrives | LinkProgram::kReadyFreeCard, L"a free card" },
                                { false, false, kDrives,                               L"no card" },
                                { true,  true,  kDrives,                               L"a card with ProDOS in it" } };

        for (const Case & each : cases)
        {
            CaptureModuleCpu  cpu;
            Word              map = 0;

            cpu.hasCard = each.hasCard;
            cpu.Load();
            cpu.bank2[0] = kCardByte;

            if (each.hasProDos)
            {
                cpu.Poke (kGlobal,     kJmp);
                cpu.Poke (kGlobal + 3, kJmp);
            }

            map = cpu.GetProgramSymbol ("readymap");
            cpu.Poke (map, kDrives);
            cpu.Call (cpu.GetProgramSymbol ("lccheck"));

            Assert::AreEqual (each.expected, cpu.Peek (map), each.label);
            Assert::AreEqual (kCardByte, cpu.bank2[0], each.label);
            Assert::IsFalse  (cpu.readsCard || cpu.writesCard, each.label);
        }
    }
};

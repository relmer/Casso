#include "Pch.h"
#include "Assembler.h"
#include "AssemblerTypes.h"
#include "Core/MachineCards.h"
#include "Machines/Apple2/Common/Denibblizer.h"
#include "Machines/Apple2/Common/NibbleFormat.h"
#include "Machines/Apple2/Common/SectorDecodeReport.h"
#include "GuestWriteFixtures.h"
#include "../EhmTestHelper.h"
#include "TestMachine.h"
#include "Machines/Apple2/Common/BlankDiskBuilder.h"
#include "Devices/Disk/DiskImageStore.h"
#include "Devices/Disk/Store/DiskFlusher.h"
#include "Devices/Disk/Store/ExternalChangeMonitor.h"
#include "Devices/Disk/MountedImageState.h"
#include "Machines/Apple2/Common/Disk2Controller.h"
#include "Machines/Apple2/Common/Disk2NibbleEngine.h"
#include "Devices/Disk/DiskImage.h"
#include "Machines/Apple2/Common/NibbleImageCodec.h"
#include "Machines/Apple2/Common/Nibblizer.h"
#include "Machines/Apple2/Common/TrackstarImageCodec.h"
#include "Machines/Apple2/Common/WozLoader.h"
#include "HResultAssert.h"
#include "Machines/Apple2/Common/SectorDecodeReport.h"
#include "EmuTests/FixtureRomSource.h"
#include "DeferredDiskIoQueue.h"
#include "Core/TextEncoding.h"
#include "Devices/Disk/ChangePrompt.h"
#include "Devices/Disk/UnsavedDiskReport.h"
#include "Shell/Components/ShellDisks.h"
#include "Shell/CpuManager.h"
#include "Shell/EmulatorShell.h"
#include "Shell/HeadlessMachineFactory.h"
#include "Shell/MachineBuilder.h"
#include "Shell/MachineStateFile.h"
#include "Shell/ShellDebugger.h"
#include "Debugger/Reverse/ReverseCommand.h"
#include "resource.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  DiskWritePathTests
//
//  Hermetic gate for the Disk II LSS *write* path (GH #89). A real 6502
//  runs a DOS-cadence write loop (self-sync nibbles at 40 cyc, data
//  nibbles at 32 cyc) that streams a known nibble sequence onto a mounted
//  synthetic track. The test then frames the track's raw bit stream back
//  into nibbles and searches for the payload signature -- i.e. it asserts
//  that bytes written through the LSS read back as themselves.
//
//  This closes the fidelity gap #67 shipped without: the existing LSS
//  write tests only assert the image dirtied + the cursor advanced, never
//  that written data survives a round trip (Disk2Tests.cpp ~L419).
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (DiskWritePathTests)
{
public:

    static constexpr int   kSlot6       = 6;
    static constexpr int   kDrive1      = 0;
    static constexpr Word  kCodeOrg     = 0x6000;
    static constexpr Word  kPayloadAddr = 0x7000;

    // Distinct, valid 6-and-2 nibbles (all MSB-set, no illegal double-zero
    // bit runs) forming a signature unlikely to occur in the surrounding
    // synthesized zero-data track.
    static inline const std::vector<Byte>  s_kPayload =
    {
        0xD5, 0xAA, 0xAD,                    // data-field prologue
        0x96, 0x97, 0x9A, 0x9B, 0x9D, 0x9E, 0x9F,
        0xA6, 0xA7, 0xAB, 0xAC, 0xAD, 0xAE, 0xAF,
        0xB2, 0xB3, 0xB4, 0xB5, 0xB6, 0xB7,
        0xDE, 0xAA, 0xEB                     // data-field epilogue
    };


    // A DOS-cadence write routine. X = $60 selects slot 6, so the indexed
    // soft switches resolve to $C0E9/$C0EC/$C0ED/$C0EE/$C0EF. Each loop body
    // is padded with NOPs to the exact bit-cell budget the LSS expects: 40
    // cycles/nibble for self-sync $FF (10 bit cells) and 32 cycles/nibble
    // for the payload (8 bit cells). The time from one store to the next is a
    // multiple of 4 cycles across the loops too, since the sequencer loads a
    // byte only every fourth cycle once it is in write mode. PLEN is the payload length; the test
    // asserts it stays in step with s_kPayload before running the routine.
    static constexpr char  kWriteSource[] = R"(
                    .org $6000
        MOTOR = $C089
        Q6L   = $C08C
        Q6H   = $C08D
        Q7L   = $C08E
        Q7H   = $C08F
        ZERO  = $06
        COUNT = $07
        PTAB  = $7000
        PLEN  = 26                  ; == s_kPayload.size()
        start:
                    ldx #$60
                    ldy #0
                    sty ZERO
                    ldy #20
                    sty COUNT
                    lda MOTOR,x         ; motor on
                    lda Q6H,x           ; the write protect sense, which sets
                    lda Q7L,x           ; the sequencer's state to 0
                    lda #$FF
                    sta Q7H,x           ; write mode, a self-sync byte loaded
                    lda Q6L,x           ; 4  shift
                    ldy #40             ; 2

                    ; leading self-sync: 40 x $FF at 40 cycles/nibble. The
                    ; first store is 28 cycles after the one above.
                    nop                 ; 15 cycles
                    nop
                    nop
                    nop
                    nop
                    nop
                    bit ZERO
        sync1:
                    lda #$FF            ; 2
                    sta Q6H,x           ; 5  load
                    lda Q6L,x           ; 4  shift
                    dey                 ; 2
                    nop                 ; 12 nops = 24  -> 40 total
                    nop
                    nop
                    nop
                    nop
                    nop
                    nop
                    nop
                    nop
                    nop
                    nop
                    nop
                    bne sync1           ; 3

                    ; payload: PLEN nibbles at 32 cycles/nibble
                    ldy ZERO            ; 3: 44 from the last sync's store
        data1:
                    lda PTAB,y          ; 4
                    sta Q6H,x           ; 5  load
                    lda Q6L,x           ; 4  shift
                    iny                 ; 2
                    cpy #PLEN           ; 2
                    nop                 ; 6 nops = 12  -> 32 total
                    nop
                    nop
                    nop
                    nop
                    nop
                    bne data1           ; 3

                    ; trailing self-sync so the payload is bracketed by gaps
                    ldy COUNT           ; 3: 32 from the last data store
        sync2:
                    lda #$FF
                    sta Q6H,x
                    lda Q6L,x
                    dey
                    nop
                    nop
                    nop
                    nop
                    nop
                    nop
                    nop
                    nop
                    nop
                    nop
                    nop
                    nop
                    bne sync2

                    lda Q7L,x           ; Q7 off
        halt:
                    jmp halt
    )";


    // Frame a track's packed bit stream into nibbles exactly as the LSS
    // reader does: accumulate bits MSB-first until the MSB latches.
    std::vector<Byte>  FrameTrack (const DiskImage & img, int slot)
    {
        std::vector<Byte>  out;
        size_t             trackBits = img.GetTrackBitCount (slot);
        size_t             bitPos    = 0;

        // An unformatted track has no bits to frame; the loop condition already
        // says so, so the guard is only documentation.
        while (bitPos < trackBits)
        {
            Byte    value = 0;
            size_t  guard = 0;

            while ((value & 0x80) == 0 && bitPos < trackBits && guard < 16)
            {
                value = static_cast<Byte> ((value << 1) |
                        (img.ReadBit (slot, bitPos) & 1));
                bitPos++;
                guard++;
            }

            if (value & 0x80) { out.push_back (value); }
        }

        return out;
    }


    size_t  FindSubsequence (const std::vector<Byte> & hay, const std::vector<Byte> & needle)
    {
        size_t  at = std::string::npos;

        // An empty needle finds nothing rather than matching at 0: callers use
        // the result to assert a pattern IS present, so a vacuous hit would
        // pass a test that proved nothing.
        if (!needle.empty() && hay.size() >= needle.size())
        {
            for (size_t i = 0; at == std::string::npos && i + needle.size() <= hay.size(); i++)
            {
                bool  match = true;

                for (size_t j = 0; match && j < needle.size(); j++)
                {
                    match = (hay[i + j] == needle[j]);
                }

                if (match) { at = i; }
            }
        }

        return at;
    }

    // Engine-level round trip (no CPU, no controller): write a run of 0xFF
    // through the LSS write path, then read the deposited flux back through
    // the LSS read path and assert the 0xFF nibbles survive. Regression gate
    // for GH #89, where the write sampled the sequencer state bit instead of
    // the shift-register MSB and deposited ~AA garbage where FF sync belongs.
    TEST_METHOD (LssWrite_DirectEngine_FF_RoundTrips)
    {
        DiskImage          img;
        Disk2NibbleEngine  eng;
        constexpr int      kSyncBytes = 6;
        int                leadingFF  = 0;
        bool               counting   = false;

        img.ResizeTrack (0, 4096);
        eng.SetDiskImage (&img);
        eng.SetMotorOn   (true);
        eng.SetCurrentTrack (0);
        eng.SetWriteMode (true);

        for (int n = 0; n < kSyncBytes; n++)
        {
            eng.SetShiftLoadMode (true);                    // Q6 high (load)
            eng.WriteLatch (0xFF);
            eng.Tick (Disk2NibbleEngine::kCyclesPerBit);     // 1 cell to load
            eng.SetShiftLoadMode (false);                   // Q6 low (shift)
            eng.Tick (Disk2NibbleEngine::kCyclesPerBit * 8); // 8 cells shift
        }

        // Rewind and read the written flux back through the LSS reader.
        eng.Reset();
        eng.SetDiskImage (&img);
        eng.SetMotorOn   (true);
        eng.SetCurrentTrack (0);

        counting = true;
        for (int cell = 0; cell < 400 && counting; cell++)
        {
            uint8_t  nib = 0;
            eng.Tick (Disk2NibbleEngine::kCyclesPerBit);
            if (eng.ConsumeFreshNibble (nib))
            {
                if (nib == 0xFF) { leadingFF++; }
                else if (leadingFF > 0) { counting = false; }
            }
        }

        Assert::IsTrue (leadingFF >= kSyncBytes,
            L"0xFF written through the LSS must read back as 0xFF (GH #89).");
    }


    TEST_METHOD (LssWrite_KnownNibbles_RoundTripThroughBitstream)
    {
        TestMachine         machine ("Apple2e");
        DiskImage          * img       = nullptr;
        Cpu                  asmCpu;
        std::vector<Byte>    nibbles;
        size_t               payloadAt = 0;
        AssemblyResult       r;

        HRESULT  hr = S_OK;
        AssertSucceeded (hr, L"BuildApple2eWithDisk2 must succeed");

        machine.PowerCycle();

        // Mount a synthetic blank .dsk (nibblizes to a formatted track 0).
        std::vector<Byte>  blank (NibbleFormat::kImageByteSize, 0);
        hr = machine.GetDiskStore().MountFromBytes (kSlot6, kDrive1, "blank.dsk",
                                             DiskFormat::Dsk, blank);
        AssertSucceeded (hr, L"MountFromBytes must succeed");

        img = machine.GetDiskStore().GetImage (kSlot6, kDrive1);
        Assert::IsNotNull (img);

        // Poke the payload nibble table into RAM at $7000.
        for (size_t i = 0; i < s_kPayload.size(); i++)
        {
            machine.GetMemoryBus().WriteByte (static_cast<Word> (kPayloadAddr + i), s_kPayload[i]);
        }

        // Assemble + load the write routine. PLEN in kWriteSource is
        // hardcoded to the payload length; keep the two in step.
        Assert::AreEqual (size_t (26), s_kPayload.size(),
            L"kWriteSource hardcodes PLEN = 26; update both together");

        Assembler       assembler (asmCpu.GetInstructionSet());
        r = assembler.Assemble (kWriteSource);

        if (!r.success)
        {
            wchar_t  msg[256] = {};

            const char *  e = r.errors.empty() ? "(none)" : r.errors[0].message.c_str();
            swprintf_s (msg, L"write routine must assemble. First error: %hs", e);
            Assert::Fail (msg);
        }

        Assert::AreEqual (Word (kCodeOrg), r.startAddress, L"routine must .org $6000");

        for (size_t i = 0; i < r.bytes.size(); i++)
        {
            machine.GetMemoryBus().WriteByte (static_cast<Word> (kCodeOrg + i), r.bytes[i]);
        }

        machine.GetCpu()->SetPC (kCodeOrg);
        machine.GetRunner().RunCycles (200'000ULL);

        // Frame track 0 back into nibbles and search for the payload.
        nibbles = FrameTrack (*img, 0);
        payloadAt = FindSubsequence (nibbles, s_kPayload);

        Assert::IsTrue (payloadAt != std::string::npos,
            L"Nibbles written through the LSS must frame back to the payload (GH #89).");
    }


    //  Sync and an address prologue, written over a blank track.
    static inline const std::vector<Byte>  s_kBlankTrackWrite = { 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xD5, 0xAA, 0x96 };
    static inline const std::vector<Byte>  s_kPrologue        = { 0xD5, 0xAA, 0x96 };


    //  The cells WriteThroughEngine turns per nibble: one to load, eight to
    //  shift out.
    static constexpr size_t  kCellsPerWrittenNibble = 9;


    //  Writes `nibbles` through the engine's write path at the head's quarter
    //  track, as the controller does with Q7 high.
    static void WriteThroughEngine (Disk2NibbleEngine & eng, const std::vector<Byte> & nibbles)
    {
        eng.SetWriteMode (true);

        for (Byte nibble : nibbles)
        {
            eng.SetShiftLoadMode (true);
            eng.WriteLatch (nibble);
            eng.Tick (Disk2NibbleEngine::kCyclesPerBit);
            eng.SetShiftLoadMode (false);
            eng.Tick (Disk2NibbleEngine::kCyclesPerBit * 8);
        }

        eng.SetWriteMode (false);
    }


    //  `count` 512-bit tracks, record N for track N at quarter tracks 4N to
    //  4N+3, the first of them flux when `isFirstFlux`.
    static std::vector<WozSyntheticTrack> MakeWozTracks (int count, bool isFirstFlux)
    {
        std::vector<WozSyntheticTrack>  tracks (count);
        int                             n      = 0;



        for (n = 0; n < count; n++)
        {
            tracks[n].data.assign (64, 0xFF);
            tracks[n].bitCount      = 512;
            tracks[n].quarterTracks = { 4 * n, 4 * n + 1, 4 * n + 2, 4 * n + 3 };
        }

        if (isFirstFlux)
        {
            tracks[0].data.clear();
            tracks[0].bitCount = 0;
            tracks[0].isFlux   = true;
        }

        return tracks;
    }


    //  A chunk's payload, by its id, walking the chunk table from the header.
    static std::vector<Byte> GetChunk (const std::vector<Byte> & woz, const char * id)
    {
        size_t             pos   = WozLoader::kHeaderSize;
        uint32_t           size  = 0;
        std::vector<Byte>  chunk;



        while (chunk.empty() && pos + 8 <= woz.size())
        {
            size = (uint32_t) woz[pos + 4] | ((uint32_t) woz[pos + 5] << 8) | ((uint32_t) woz[pos + 6] << 16) | ((uint32_t) woz[pos + 7] << 24);

            if (memcmp (woz.data() + pos, id, 4) == 0)
            {
                chunk.assign (woz.begin() + pos + 8, woz.begin() + pos + 8 + size);
            }

            pos += 8 + size;
        }

        return chunk;
    }


    //  A guest write over a whole track a 35-track WOZ has no data for creates
    //  the track and lands, with the bit cursor where it would have been.
    TEST_METHOD (LssWrite_OverATrackTheWozLeavesBlank_LandsAndReadsBack)
    {
        constexpr int      kTrack36 = 36;
        DiskImage          img;
        Disk2NibbleEngine  eng;
        std::vector<Byte>  woz;
        int                slots    = 0;
        int                slot     = -1;
        size_t             before   = 0;
        size_t             cells    = s_kBlankTrackWrite.size() * kCellsPerWrittenNibble;



        AssertSucceeded (WozLoader::BuildSyntheticV21 (MakeWozTracks (35, false), woz));
        img.LoadFromBytes (DiskFormat::Woz, woz, "blank36.woz");
        slots = img.GetTrackCount();

        eng.SetDiskImage    (&img);
        eng.SetMotorOn      (true);
        eng.SetCurrentTrack (4 * kTrack36);

        before = eng.GetBitPosition();
        WriteThroughEngine (eng, s_kBlankTrackWrite);

        slot = img.ResolveQuarterTrack (4 * kTrack36);

        Assert::IsTrue   (slot >= 0, L"the write created track 36");
        Assert::AreEqual ((size_t) 51200, img.GetTrackBitCount (slot), L"at the length of a blank track");
        Assert::AreEqual (slots + 1, img.GetTrackCount(), L"in one new slot");
        Assert::AreEqual ((before + cells) % 51200, eng.GetBitPosition(), L"with the cursor where it would have been");
        Assert::IsTrue   (FindSubsequence (FrameTrack (img, slot), s_kPrologue) != std::string::npos, L"and the write reads back");
    }


    //  The same on a WOZ whose map refers to its last TRK record, so the image
    //  has every slot a WOZ has room for. No quarter track maps to one record.
    TEST_METHOD (LssWrite_OverAnUnmappedPositionOfAFullWoz_LandsAndIsSaved)
    {
        constexpr int                   kUnmapped = 4 * 20;
        DiskImage                       img;
        DiskImage                       reloaded;
        Disk2NibbleEngine               eng;
        std::vector<WozSyntheticTrack>  tracks (DiskImage::kQuarterTrackCount);
        std::vector<Byte>               woz;
        std::vector<Byte>               saved;
        int                             qt        = 0;
        int                             slot      = -1;



        for (qt = 0; qt < DiskImage::kQuarterTrackCount; qt++)
        {
            if (qt != kUnmapped)
            {
                tracks[qt].data.assign (64, 0xFF);
                tracks[qt].bitCount      = 512;
                tracks[qt].quarterTracks = { qt };
            }
        }

        AssertSucceeded (WozLoader::BuildSyntheticV21 (tracks, woz));
        img.LoadFromBytes (DiskFormat::Woz, woz, "full.woz");

        Assert::AreEqual (DiskImage::kQuarterTrackCount, img.GetTrackCount(), L"every slot is in use");
        Assert::AreEqual (-1, img.ResolveQuarterTrack (kUnmapped), L"and the position has no data");
        Assert::IsFalse  (img.IsWriteProtected());

        eng.SetDiskImage    (&img);
        eng.SetMotorOn      (true);
        eng.SetCurrentTrack (kUnmapped);

        WriteThroughEngine (eng, s_kBlankTrackWrite);
        eng.SetDiskImage (nullptr);

        slot = img.ResolveQuarterTrack (kUnmapped);

        Assert::IsTrue   (slot >= 0, L"the write has a slot");
        Assert::IsTrue   (img.IsDirty(), L"to be saved");
        Assert::AreEqual (DiskImage::kQuarterTrackCount, img.GetTrackCount());

        AssertSucceeded (WozLoader::Serialize (img, saved));
        reloaded.LoadFromBytes (DiskFormat::Woz, saved, "full.woz");

        slot = reloaded.ResolveQuarterTrack (kUnmapped);

        Assert::IsTrue (slot >= 0, L"the saved file has the track");
        Assert::IsTrue (FindSubsequence (FrameTrack (reloaded, slot), s_kPrologue) != std::string::npos, L"with the write");

        for (qt = 0; qt < DiskImage::kQuarterTrackCount; qt++)
        {
            Assert::AreEqual (qt, reloaded.ResolveQuarterTrack (qt), L"each other position plays its track");
        }
    }


    //  The same over a TRK record whose counts are zero.
    TEST_METHOD (LssWrite_OverAnEmptyBitRecord_LandsAndReadsBack)
    {
        DiskImage          img;
        Disk2NibbleEngine  eng;
        std::vector<Byte>  woz;
        size_t             recordAt = WozLoader::kHeaderSize + (8 + 60) + (8 + 160) + 8;
        int                slot     = -1;



        AssertSucceeded (WozLoader::BuildSyntheticV2 (1, false, std::vector<Byte>(), 0, woz));

        memset (woz.data() + recordAt, 0, 4);
        memset (woz.data() + 8, 0, 4);

        img.LoadFromBytes (DiskFormat::Woz, woz, "empty.woz");

        eng.SetDiskImage    (&img);
        eng.SetMotorOn      (true);
        eng.SetCurrentTrack (0);

        WriteThroughEngine (eng, s_kBlankTrackWrite);

        slot = img.ResolveQuarterTrack (0);

        Assert::IsTrue (slot >= 0, L"the write created track 0");
        Assert::IsTrue (FindSubsequence (FrameTrack (img, slot), s_kPrologue) != std::string::npos, L"and the write reads back");
    }


    TEST_METHOD (LssWrite_OverABlankTrackOfAProtectedWoz_LeavesItBlank)
    {
        DiskImage          img;
        Disk2NibbleEngine  eng;
        std::vector<Byte>  woz;



        AssertSucceeded (WozLoader::BuildSyntheticV21 (MakeWozTracks (35, false), woz));
        img.LoadFromBytes (DiskFormat::Woz, woz, "protected.woz");
        img.SetUserWriteProtected (true);

        eng.SetDiskImage    (&img);
        eng.SetMotorOn      (true);
        eng.SetCurrentTrack (4 * 36);

        WriteThroughEngine (eng, s_kBlankTrackWrite);

        Assert::AreEqual ((size_t) 0, img.GetTrackBitCount (36), L"a protected disk gains no track");
        Assert::IsFalse  (img.IsDirty());
    }


    //  The controller's disk in an empty drive is not loaded, and gains no
    //  track that would then read back as a disk.
    TEST_METHOD (LssWrite_IntoAnEmptyDrive_CreatesNothing)
    {
        std::unique_ptr<Disk2Controller>   controller = std::make_unique<Disk2Controller> (kSlot6);
        DiskImage                        * img        = controller->GetDrive (kDrive1).GetDisk();
        Disk2NibbleEngine                  eng;



        eng.SetDiskImage    (img);
        eng.SetMotorOn      (true);
        eng.SetCurrentTrack (0);

        WriteThroughEngine (eng, s_kBlankTrackWrite);

        Assert::AreEqual ((size_t) 0, img->GetTrackBitCount (0), L"an empty drive gains no track");
        Assert::AreEqual (-1, img->ResolveQuarterTrack (0));
    }



    //  On a WOZ with a flux track, a created track is a bit track: the saved
    //  TMAP has it, and the FLUX map has only the flux track.
    TEST_METHOD (LssWrite_OverABlankTrackOfAFluxWoz_CreatesABitTrack)
    {
        DiskImage          img;
        DiskImage          reloaded;
        Disk2NibbleEngine  eng;
        std::vector<Byte>  woz;
        std::vector<Byte>  saved;
        std::vector<Byte>  flux;
        int                qt       = 0;
        int                slot     = -1;



        AssertSucceeded (WozLoader::BuildSyntheticV21 (MakeWozTracks (35, true), woz));
        img.LoadFromBytes (DiskFormat::Woz, woz, "flux.woz");

        eng.SetDiskImage    (&img);
        eng.SetMotorOn      (true);
        eng.SetCurrentTrack (4 * 36);

        WriteThroughEngine (eng, s_kBlankTrackWrite);

        slot = img.ResolveQuarterTrack (4 * 36);
        Assert::IsTrue (slot >= 0 && img.GetTrackKind (slot) == TrackKind::Bits, L"the created track is a bit track");

        AssertSucceeded (WozLoader::Serialize (img, saved));

        Assert::AreNotEqual ((Byte) 0xFF, GetChunk (saved, "TMAP")[4 * 36], L"the saved TMAP has it");

        flux = GetChunk (saved, "FLUX");

        for (qt = 0; qt < (int) flux.size(); qt++)
        {
            Assert::IsTrue (flux[qt] == 0xFF || qt < 4, L"and the FLUX map has only the flux track");
        }

        reloaded.LoadFromBytes (DiskFormat::Woz, saved, "flux.woz");
        Assert::IsTrue (reloaded.GetTrackKind (reloaded.GetMappedSlot (0)) == TrackKind::Flux, L"which loads as flux");
    }


    //  A flush of a created track saves the write at track 36.
    TEST_METHOD (StoreFlush_OfACreatedTrack_SavesTheWrite)
    {
        DiskImageStore     store;
        DiskImage          reloaded;
        Disk2NibbleEngine  eng;
        std::vector<Byte>  woz;
        std::vector<Byte>  saved;
        int                slot     = -1;



        store.SetFlushSink ([&saved] (const std::string &, const std::vector<Byte> & bytes) { saved = bytes; return S_OK; });

        AssertSucceeded (WozLoader::BuildSyntheticV21 (MakeWozTracks (35, false), woz));
        AssertSucceeded (store.MountFromBytes (kSlot6, kDrive1, "created.woz", DiskFormat::Woz, woz));

        eng.SetDiskImage    (store.GetImage (kSlot6, kDrive1));
        eng.SetMotorOn      (true);
        eng.SetCurrentTrack (4 * 36);

        WriteThroughEngine (eng, s_kBlankTrackWrite);
        eng.SetDiskImage (nullptr);

        AssertSucceeded (store.GetFlusher().Flush (kSlot6, kDrive1));
        Assert::IsFalse (saved.empty(), L"the flush wrote the file");

        reloaded.LoadFromBytes (DiskFormat::Woz, saved, "created.woz");

        slot = reloaded.ResolveQuarterTrack (4 * 36);

        Assert::IsTrue (slot >= 0, L"the saved file maps track 36");
        Assert::IsTrue (FindSubsequence (FrameTrack (reloaded, slot), s_kPrologue) != std::string::npos, L"to a track with the write");
    }



    //  Turns the motor on, steps the head from track 0 to track 17.5 with the
    //  phase switches, lets the disk turn for a number of delays, and goes on
    //  to kWriteSource. The head moves a half track at each phase switch.
    static constexpr char  kSeekSource[] = R"(
                    .org $5E00
        TURNS  = $FB
        STEP   = $FA
        PHOFF  = $C07F
        PHON   = $C080
        MOTOR  = $C089
        WRITE  = $6000
        start:
                    ldx #$60
                    lda MOTOR,x
                    lda #1
                    sta STEP
        seek:
                    lda STEP
                    and #3
                    asl a
                    ora #$61
                    tax
                    lda PHON,x          ; this phase on
                    jsr wait
                    lda PHOFF,x         ; and off
                    inc STEP
                    lda STEP
                    cmp #36
                    bne seek
                    ldx TURNS
        turn:
                    jsr wait
                    dex
                    bne turn
                    jmp WRITE
        wait:
                    ldy #15
        wait1:
                    lda #0
        wait2:
                    sec
                    sbc #1
                    bne wait2
                    dey
                    bne wait1
                    rts
    )";


    static void  LoadProgram (TestMachine & machine, const char * source, Word address)
    {
        Cpu             asmCpu;
        Assembler       assembler (asmCpu.GetInstructionSet());
        AssemblyResult  program = assembler.Assemble (source);

        Assert::IsTrue   (program.success, L"the routine must assemble");
        Assert::AreEqual (address, program.startAddress);

        for (size_t i = 0; i < program.bytes.size(); i++)
        {
            machine.GetMemoryBus().WriteByte (static_cast<Word> (address + i), program.bytes[i]);
        }
    }


    //  The first cell of a sequence of 8-cell nibbles on a track, at any cell.
    static size_t  FindCells (const DiskImage & img, int slot, const std::vector<Byte> & nibbles)
    {
        size_t  trackBits = img.GetTrackBitCount (slot);
        size_t  cell      = 0;
        size_t  matched   = 0;

        for (cell = 0; cell < trackBits && matched < nibbles.size() * 8; cell++)
        {
            for (matched = 0; matched < nibbles.size() * 8; matched++)
            {
                if (img.ReadBit (slot, cell + matched) != ((nibbles[matched / 8] >> (7 - matched % 8)) & 1))
                {
                    break;
                }
            }
        }

        Assert::AreEqual (nibbles.size() * 8, matched, L"the nibbles must be on the track");

        return cell - 1;
    }


    //  A 6502 program writes 40 sync nibbles, the payload and 20 sync nibbles
    //  at track 17.5, at several points of a turn. Tracks 17 and 18 lose only
    //  the sectors with a cell in that stretch.
    static void  CheckHalfTrackWriteFromAProgram (const GuestWriteFixtures::TrackCodec & codec, DiskFormat format, const std::string & path)
    {
        static constexpr int     kDelays[]     = { 1, 3, 6 };
        static constexpr Word    kSeekAddr     = 0x5E00;
        static constexpr Word    kDelayAddr    = 0xFB;
        static constexpr size_t  kSyncBefore   = 40 * 10;
        static constexpr size_t  kSyncAfter    = 20 * 10;
        static constexpr size_t  kSlack        = 12;
        static constexpr size_t  kNewSyncCells = 90;
        static constexpr int     kReach        = DiskImage::kQuarterTracksPerWholeTrack / 2;
        static constexpr int     kHalf         = GuestWriteFixtures::kHalfTrack;

        DiskImage          built;
        DiskImage          before;
        std::vector<Byte>  file;
        std::vector<Byte>  saved;

        AssertSucceeded (Nibblizer::NibblizeDsk (GuestWriteFixtures::MakeSixteenSectorBytes(), built));
        AssertSucceeded (codec.serialize (built, std::vector<Byte>(), file));
        AssertSucceeded (codec.load (file, before));

        for (int delay : kDelays)
        {
            TestMachine   machine ("Apple2e");
            DiskImage   * image     = nullptr;
            DiskImage     reloaded;
            size_t        payload   = 0;
            size_t        trackBits = before.GetTrackBitCount (GuestWriteFixtures::kDriveTrack);

            machine.PowerCycle();
            machine.GetDiskStore().SetFlushSink ([] (const std::string &, const std::vector<Byte> &) { return S_OK; });

            AssertSucceeded (machine.GetDiskStore().MountFromBytes (kSlot6, kDrive1, path, format, file));
            image = machine.GetDiskStore().GetImage (kSlot6, kDrive1);

            for (size_t i = 0; i < s_kPayload.size(); i++)
            {
                machine.GetMemoryBus().WriteByte (static_cast<Word> (kPayloadAddr + i), s_kPayload[i]);
            }

            LoadProgram (machine, kSeekSource,  kSeekAddr);
            LoadProgram (machine, kWriteSource, kCodeOrg);
            machine.GetMemoryBus().WriteByte (kDelayAddr, static_cast<Byte> (delay));

            machine.GetCpu()->SetPC (kSeekAddr);
            machine.GetRunner().RunCycles (1'400'000ULL);

            Assert::AreEqual    (kHalf, machine.GetRefs().diskController->GetDrive (0).GetQuarterTrack(), L"the head must be at track 17.5");
            Assert::AreNotEqual (image->ResolveQuarterTrack (kHalf - kReach), image->ResolveQuarterTrack (kHalf), L"the write must be apart from track 17");

            payload = FindCells (*image, image->ResolveQuarterTrack (kHalf), s_kPayload);

            AssertSucceeded (codec.serialize (*image, file, saved));
            AssertSucceeded (codec.load (saved, reloaded));
            GuestWriteFixtures::AssertEveryByteIsANibble (reloaded);

            for (int quarterTrack = kHalf - kReach; quarterTrack <= kHalf + kReach; quarterTrack += 2 * kReach)
            {
                int           slot      = image->ResolveQuarterTrack (quarterTrack);
                size_t        ahead     = 0;
                size_t        behind    = 0;
                size_t        outside   = 0;
                std::wstring  label     = std::format (L"delay {}", delay);

                while (ahead < trackBits && image->ReadBit (slot, payload + trackBits - ahead - 1) == 0)
                {
                    ahead++;
                }

                while (behind < trackBits && image->ReadBit (slot, payload + behind) == 0)
                {
                    behind++;
                }

                label += std::format (L", {} cells erased before the payload and {} from it", ahead, behind);

                //  New sync for the next field can replace the last erased cells.
                Assert::IsTrue (ahead  >= kSyncBefore && ahead <= kSyncBefore + kSlack, label.c_str());
                Assert::IsTrue (behind >= s_kPayload.size() * 8 + kSyncAfter - kNewSyncCells && behind <= s_kPayload.size() * 8 + kSyncAfter + kSlack, label.c_str());

                outside = GuestWriteFixtures::AssertLosesOnlyWhatIsErased (before, *image, &reloaded, quarterTrack, payload + trackBits - ahead, ahead + behind, label);

                Assert::IsTrue (outside < NibbleFormat::kSectorsPerTrack, L"the write must erase part of a sector");
            }
        }
    }


    TEST_METHOD (LssWrite_AtAHalfTrackOfANib_ErasesOnlyWhatItOverlaps)
    {
        CheckHalfTrackWriteFromAProgram ({ NibbleImageCodec::Load, NibbleImageCodec::Serialize }, DiskFormat::Nib, "half.nib");
    }


    TEST_METHOD (LssWrite_AtAHalfTrackOfAnApp_ErasesOnlyWhatItOverlaps)
    {
        CheckHalfTrackWriteFromAProgram ({ TrackstarImageCodec::Load, TrackstarImageCodec::Serialize }, DiskFormat::App, "half.app");
    }
};





////////////////////////////////////////////////////////////////////////////////
//
//  WriteProtectToggleTests
//
//  Store-level contract behind the Disk-menu write-protect toggle: the WOZ
//  image flag round-trips through a forced flush, the flush-before-protect
//  ordering loses no dirty sectors, and the regular flush gate (which the
//  ordering exists to dodge) really does drop dirty content once the image
//  is protected.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (WriteProtectToggleTests)
{
public:

    static vector<Byte> BuildBlankWoz()
    {
        BlankDiskSpec  spec;
        vector<Byte>   woz;

        AssertSucceeded (BlankDiskBuilder::Build (spec, BootPayload{}, woz));

        return woz;
    }


    // Casso's writer always lays INFO down first, so its payload starts at
    // offset 20 and the write-protect flag sits two bytes into it. The tests
    // below assert that layout before relying on the offset.
    static constexpr size_t  kInfoPayloadOffset = 20;
    static constexpr size_t  kWpFlagOffset      = kInfoPayloadOffset + 2;
    static constexpr size_t  kHeaderCrcOffset   = 8;
    static constexpr size_t  kHeaderCrcSize     = 4;

    void AssertInfoIsFirstChunk (const vector<Byte> & woz)
    {
        Assert::IsTrue (woz.size() > kInfoPayloadOffset, L"too small to hold an INFO chunk");
        Assert::AreEqual (string ("INFO"),
            string (reinterpret_cast<const char *> (woz.data() + 12), 4),
            L"precondition: INFO is the first chunk, so its flag byte is at a known offset");
    }


    //  A nibble image of a real, varied disk: sectors encoded to GCR and
    //  rendered out as a nibble file, which is what the emulator will be
    //  handed. Built rather than read, so no test needs a .nib on disk.
    static vector<Byte>  BuildNibbleImage()
    {
        DiskImage     img;
        vector<Byte>  sectors (NibbleFormat::kImageByteSize, 0);
        vector<Byte>  file;
        size_t        i  = 0;
        HRESULT       hr = S_OK;

        for (i = 0; i < sectors.size(); i++)
        {
            sectors[i] = static_cast<Byte> ((i * 13 + (i / 256)) & 0xFF);
        }

        hr = Nibblizer::NibblizeDsk (sectors, img);
        IGNORE_RETURN_VALUE (hr, S_OK);

        hr = NibbleImageCodec::Serialize (img, vector<Byte>(), file);
        IGNORE_RETURN_VALUE (hr, S_OK);

        return file;
    }



    TEST_METHOD (NibbleFlush_WritesOnlyTheTrackTheGuestTouched)
    {
        DiskImageStore  store;
        DiskImage     * img     = nullptr;
        vector<Byte>    file    = BuildNibbleImage();
        vector<Byte>    before  = file;
        int             track   = 0;
        int             differs = 0;

        store.SetFlushSink ([&file] (const string &, const vector<Byte> & bytes)
        {
            file = bytes;
            return S_OK;
        });

        AssertSucceeded (store.MountFromBytes (6, 0, "t.nib", DiskFormat::Nib, before));

        img = store.GetImage (6, 0);
        Assert::IsNotNull (img);

        //  FLIP the bit rather than writing a value it may already hold. The
        //  derivation is an exact inverse of the load for a track of legal
        //  nibbles, so re-deriving after a no-op write reproduces the original
        //  bytes and nothing differs -- the first version of this test wrote a
        //  1 over a 1 and found zero changed tracks, which looked like a
        //  broken flush and was the codec being right.
        img->WriteBit (7, 40, img->ReadBit (7, 40) ^ 1);
        store.Eject (6, 0);

        Assert::AreEqual (before.size(), file.size(), L"the container keeps its length");

        for (track = 0; track < NibbleImageCodec::kTrackCount; track++)
        {
            size_t  offset = static_cast<size_t> (track) * NibbleImageCodec::kNibTrackSize;

            if (memcmp (&before[offset], &file[offset], NibbleImageCodec::kNibTrackSize) != 0)
            {
                differs++;
            }
        }

        Assert::AreEqual (1, differs,
            L"exactly the written track may change; every other is copied verbatim");
    }



    TEST_METHOD (NibbleFlush_WritesNothingWhenTheGuestWroteNothing)
    {
        DiskImageStore  store;
        vector<Byte>    file   = BuildNibbleImage();
        int             writes = 0;

        store.SetFlushSink ([&writes] (const string &, const vector<Byte> &)
        {
            writes++;
            return S_OK;
        });

        AssertSucceeded (store.MountFromBytes (6, 0, "t.nib", DiskFormat::Nib, file));

        store.Eject (6, 0);

        Assert::AreEqual (0, writes,
            L"a mount nothing wrote to must not rewrite the user's file at all");
    }



    TEST_METHOD (NibbleFlush_SurvivesRepeatedWriteAndReloadCycles)
    {
        DiskImageStore        store;
        DiskImage           * img       = nullptr;
        DiskImage             reloaded;
        vector<Byte>          file      = BuildNibbleImage();
        vector<Byte>          recovered;
        SectorDecodeReport    report;
        int                   cycle     = 0;
        int                   cycles    = 0;

        store.SetFlushSink ([&file] (const string &, const vector<Byte> & bytes)
        {
            file = bytes;
            return S_OK;
        });

        //  Each pass re-reads what the last one wrote. A padding rule that ate
        //  a little more of the track every time would show as a track that
        //  stops decoding after a few rounds -- which a single round cannot see.
        for (cycle = 0; cycle < 5; cycle++)
        {
            AssertSucceeded (store.MountFromBytes (6, 0, "t.nib", DiskFormat::Nib, file));

            img = store.GetImage (6, 0);
            Assert::IsNotNull (img);

            img->WriteBit (9, 24 + cycle, 1);
            store.Eject (6, 0);

            Assert::AreEqual (NibbleImageCodec::kNibImageSize, file.size(),
                L"the container must not grow or shrink across cycles");

            AssertSucceeded (NibbleImageCodec::Load (file, reloaded));
            AssertSucceeded (Denibblizer::Denibblize (reloaded, DiskFormat::Dsk,
                                                           recovered, report));
            cycles++;
        }

        Assert::AreEqual (5, cycles, L"the loop must actually have run");
    }



    TEST_METHOD (WozWpFlag_RoundTripsThroughTheFileItPatches)
    {
        DiskImageStore  store;
        DiskImage     * img  = nullptr;
        DiskImage       reloaded;
        vector<Byte>    file = BuildBlankWoz();



        // Paired read and write seams: one in-memory buffer standing in for
        // the backing file, so the patch is a real read-modify-write.
        store.SetImageReader ([&file] (const string &, vector<Byte> & out)
        {
            out = file;
            return S_OK;
        });

        store.SetFlushSink ([&file] (const string &, const vector<Byte> & bytes)
        {
            file = bytes;
            return S_OK;
        });

        AssertSucceeded (store.MountFromBytes (6, 0, "t.woz", DiskFormat::Woz, file));

        img = store.GetImage (6, 0);
        Assert::IsNotNull (img);

        AssertSucceeded (store.GetFlusher().SetImageWriteProtect (6, 0, true));

        AssertSucceeded (WozLoader::Load (file, reloaded));
        Assert::IsTrue (reloaded.GetWriteProtectInfo().imageFlag,
            L"the flag must land in the file's INFO chunk");
        Assert::IsTrue (img->GetWriteProtectInfo().imageFlag,
            L"and the live image must agree with the file");

        AssertSucceeded (store.GetFlusher().SetImageWriteProtect (6, 0, false));

        AssertSucceeded (WozLoader::Load (file, reloaded));
        Assert::IsFalse (reloaded.GetWriteProtectInfo().imageFlag,
            L"clearing the flag must round-trip too -- un-protecting is what a "
            L"user does to a preservation dump before writing to it");
        Assert::IsFalse (img->GetWriteProtectInfo().imageFlag);
    }


    TEST_METHOD (WriteProtectToggle_TouchesOnlyTheFlagByteAndTheChecksum)
    {
        // The whole point of the operation. Flipping this flag must not be an
        // excuse to rewrite the file: a preservation dump carries chunks and
        // INFO fields Casso cannot reproduce, and a click on a menu item is
        // not a reason to put any of them at risk.
        DiskImageStore  store;
        vector<Byte>    file     = BuildBlankWoz();
        vector<Byte>    original;
        size_t          i        = 0;
        size_t          diffs    = 0;
        bool            crcMoved = false;



        AssertInfoIsFirstChunk (file);
        original = file;

        store.SetImageReader ([&file] (const string &, vector<Byte> & out)
        {
            out = file;
            return S_OK;
        });

        store.SetFlushSink ([&file] (const string &, const vector<Byte> & bytes)
        {
            file = bytes;
            return S_OK;
        });

        AssertSucceeded (store.MountFromBytes (6, 0, "t.woz", DiskFormat::Woz, file));
        AssertSucceeded (store.GetFlusher().SetImageWriteProtect (6, 0, true));

        Assert::AreEqual (original.size(), file.size(),
            L"patching one flag must not resize the file");

        for (i = 0; i < original.size(); i++)
        {
            if (original[i] == file[i])
            {
                continue;
            }

            diffs++;

            if (i >= kHeaderCrcOffset && i < kHeaderCrcOffset + kHeaderCrcSize)
            {
                crcMoved = true;
                continue;
            }

            Assert::AreEqual (kWpFlagOffset, i,
                L"the only byte outside the header checksum that may change is "
                L"the write-protect flag itself");
        }

        Assert::IsTrue (crcMoved,
            L"the stored checksum must be recomputed, or the file now fails its own check");
        Assert::AreEqual (Byte (1), file[kWpFlagOffset], L"the flag must actually be set");
        Assert::IsTrue (diffs >= 2 && diffs <= 1 + kHeaderCrcSize,
            L"exactly the flag byte plus some or all of the four checksum bytes");
    }


    TEST_METHOD (WriteProtectToggle_PersistsPendingGuestWritesFirst)
    {
        // Protecting a disk closes the gate that guest writes go through, so
        // anything still dirty has to be written before the flag is set. The
        // ordering used to live in the menu handler; it now lives inside the
        // operation, which is why this test no longer performs it by hand.
        DiskImageStore  store;
        DiskImage     * img  = nullptr;
        DiskImage       reloaded;
        vector<Byte>    file = BuildBlankWoz();
        uint8_t         bit0 = 0;



        store.SetImageReader ([&file] (const string &, vector<Byte> & out)
        {
            out = file;
            return S_OK;
        });

        store.SetFlushSink ([&file] (const string &, const vector<Byte> & bytes)
        {
            file = bytes;
            return S_OK;
        });

        AssertSucceeded (store.MountFromBytes (6, 0, "t.woz", DiskFormat::Woz, file));

        img = store.GetImage (6, 0);
        Assert::IsNotNull (img);

        bit0 = img->ReadBit (0, 0);
        img->WriteBit (0, 0, (uint8_t) (bit0 ^ 1));
        Assert::IsTrue (img->IsDirty(), L"precondition: there is a pending guest write");

        AssertSucceeded (store.GetFlusher().SetImageWriteProtect (6, 0, true));

        AssertSucceeded (WozLoader::Load (file, reloaded));

        Assert::IsTrue (reloaded.GetWriteProtectInfo().imageFlag,
            L"the flag must be set in the final file");
        Assert::AreEqual ((int) (bit0 ^ 1), (int) reloaded.ReadBit (0, 0),
            L"and the guest write must survive -- the caller no longer has to "
            L"remember to flush before protecting");
    }


    TEST_METHOD (RegularFlush_DropsDirtyOnceProtected)
    {
        DiskImageStore  store;
        DiskImage     * img        = nullptr;
        int             sinkCalls  = 0;
        uint8_t         bit0       = 0;



        store.SetFlushSink ([&sinkCalls] (const string &, const vector<Byte> &)
        {
            sinkCalls++;
            return S_OK;
        });

        AssertSucceeded (store.MountFromBytes (6, 0, "t.woz", DiskFormat::Woz, BuildBlankWoz()));

        img = store.GetImage (6, 0);
        Assert::IsNotNull (img);

        bit0 = img->ReadBit (0, 0);
        img->WriteBit (0, 0, (uint8_t) (bit0 ^ 1));
        img->SetImageWriteProtected (true);

        // The gate the toggle's ordering exists for: a protected image's
        // regular flush drops the dirty content without writing.
        AssertSucceeded (store.GetFlusher().Flush (6, 0));
        Assert::AreEqual (0, sinkCalls, L"no write may happen through the gate");
        Assert::IsFalse (img->IsDirty(), L"the dirty bit is consumed");
    }
};





////////////////////////////////////////////////////////////////////////////////
//
//  DiskShellCommandTests
//
//  The disk commands as the shell runs them, over a //e the headless factory
//  builds. The store's saves go to an in-memory file through a flush sink,
//  and its disk is mounted from bytes, so no save is written to a real file.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (DiskShellCommandTests)
{
public:

    static constexpr const char *  kShellDiskPath = "C:\\work\\shell.nib";


    //  A shell, with a disk in slot 6 drive 1. Every save is added to
    //  `writes`, and lands in `file` when `writeResult` is a success. A file
    //  dialog at exit is canceled, and no box opens.
    struct TestShell : public EmulatorShell
    {
        using EmulatorShell::RequestExitForTest;

        //  A state for the load command, in place of a state file.
        std::vector<Byte>  state;
        int                loads  = 0;
        HRESULT            hrLoad = S_OK;

        void  LoadMachineState (const std::filesystem::path &) override
        {
            MachineStateError               error;
            std::vector<MachineCardChange>  changes;



            loads++;
            hrLoad = LoadMachineStateBytes (state, error, changes);
        }
    };


    struct ShellRig
    {
        //  Ahead of the shell, whose destructor saves the disk through the sink.
        std::vector<Byte>           file        = WriteProtectToggleTests::BuildNibbleImage();
        std::vector<std::string>    writes;
        HRESULT                     writeResult = S_OK;

        std::unique_ptr<TestShell>  shell       = std::make_unique<TestShell>();
        MachineBuildServices        services;
        MachineBuilder              builder     { shell->GetMachine(), services };



        ShellRig()
        {
            FixtureRomSource  source;
            std::string       error;
            HRESULT           hr     = S_OK;



            hr = HeadlessMachineFactory::Build (shell->GetMachine(), builder, source, "Apple2e", TestMachine::Slots::AsShipped, TestMachine::kSeed, error);
            AssertSucceeded (hr, L"the shell's machine builds");

            shell->GetMachine().PowerCycle();

            GetStore().SetImageReader ([this] (const std::string &, std::vector<Byte> & bytes) { bytes = file; return S_OK; });
            GetStore().SetFlushSink   ([this] (const std::string & path, const std::vector<Byte> & bytes)
            {
                writes.push_back (path);

                if (SUCCEEDED (writeResult))
                {
                    file = bytes;
                }

                return writeResult;
            });

            SetRescueSink();
            shell->SetExitPicker ([] (const std::string &, std::wstring &) { return false; });
            shell->SetExitReport ([] (const std::wstring &) {});

            hr = GetStore().MountFromBytes (6, 0, kShellDiskPath, DiskFormat::Nib, file);
            AssertSucceeded (hr, L"MountFromBytes");
        }



        void  SetRescueSink()
        {
            GetStore().SetRescueSink ([] (const std::string &, std::string &) { return false; });
        }



        //  The shell's rescue sink opens a file dialog, so the rig's replaces it.
        void  InstallChangeReporting()
        {
            shell->GetDisks().InstallChangeReporting();
            SetRescueSink();
        }



        DiskImageStore &  GetStore() { return shell->GetMachine().GetDiskStore(); }
        DiskImage *       GetImage() { return GetStore().GetImage (6, 0); }



        void  WriteOneBit()
        {
            GetImage()->WriteBit (0, 0, (uint8_t) (GetImage()->ReadBit (0, 0) ^ 1));
        }



        //  The window's shutdown. The state folder is under a file, so no
        //  state is saved.
        void  StopWithNoState()
        {
            wchar_t  module[MAX_PATH] = {};
            DWORD    length           = GetModuleFileNameW (nullptr, module, MAX_PATH);



            Assert::IsTrue (length > 0, L"the test host's path");

            shell->SetStateFolder (std::filesystem::path (module) / L"States");
            shell->StopCpuThreadAndSaveState();
        }



        //  A command, dispatched as the CPU thread dispatches it.
        void  Dispatch (WORD id, const std::string & payload, bool isUnattended = false)
        {
            EmulatorCommand  command;



            command.id           = id;
            command.payload      = payload;
            command.isUnattended = isUnattended;

            shell->DispatchCpuCommand (command);
        }
    };


    //  A state of the same machine kind, given as bytes, over a disk whose
    //  writes cannot be saved, is declined with the approved text, and the
    //  bay has the same dirty image.
    TEST_METHOD (AStateLoadOverADiskWhoseWritesCannotBeSavedChangesNothing)
    {
        ShellRig                        rig;
        std::vector<Byte>               state;
        MachineStateError               error;
        std::vector<MachineCardChange>  changes;
        DiskImage                     * image = nullptr;
        HRESULT                         hr    = S_OK;



        hr = MachineStateFile::Build (rig.shell->GetMachine(), state, error);
        AssertSucceeded (hr, L"Build");

        rig.writeResult = HRESULT_FROM_WIN32 (ERROR_DISK_FULL);
        rig.WriteOneBit();
        image = rig.GetImage();

        hr = rig.shell->LoadMachineStateBytes (state, error, changes);

        AssertFailed (hr, L"the state is not loaded");
        Assert::AreEqual (std::string ("disk not saved"), error.label);
        Assert::AreEqual (std::string ("\"shell.nib\" has changes that couldn't be saved, so nothing was loaded."), error.detail);
        Assert::IsTrue   (rig.GetImage() == image, L"the bay has the same disk");
        Assert::IsTrue   (image->IsDirty(), L"with its changes");
    }


    //  The disk's file is gone and the disk can't be saved. A state load and a
    //  machine switch are declined with the text for a disk that is only in
    //  memory.
    static void CheckDeclinesOverADiskOnlyInMemory (bool isWritten)
    {
        int64_t                         nowMs = 0;
        int                             asked = 0;
        ShellRig                        rig;
        std::vector<Byte>               state;
        MachineStateError               error;
        std::vector<MachineCardChange>  changes;
        HRESULT                         hr    = S_OK;



        hr = MachineStateFile::Build (rig.shell->GetMachine(), state, error);
        AssertSucceeded (hr, L"Build");

        rig.GetStore().SetClock       ([&nowMs] { return nowMs; });
        rig.GetStore().SetImageReader ([] (const std::string &, std::vector<Byte> &) { return E_FAIL; });
        rig.GetStore().SetAskSink     ([&asked] (int, int, const ChangePrompt &) { asked++; return true; });

        rig.GetStore().GetChangeMonitor().NoteExternalChange (kShellDiskPath, ExternalChangeIntent::Unstated, false);
        nowMs += MountedImageState::kQuietPeriodMs;
        rig.GetStore().GetChangeMonitor().ApplyPendingReload();
        Assert::AreEqual (1, asked, L"the question about the lost file is on screen");

        if (isWritten)
        {
            rig.WriteOneBit();
        }

        rig.writeResult = HRESULT_FROM_WIN32 (ERROR_DISK_FULL);

        SetNotifyFunction ([] (const wchar_t *) {});

        hr = rig.shell->LoadMachineStateBytes (state, error, changes);
        AssertFailed     (hr, L"the state is not loaded");
        Assert::AreEqual (std::string ("disk not saved"), error.label);
        Assert::AreEqual (std::string ("\"shell.nib\" is only in memory and couldn't be saved, so nothing was loaded."), error.detail);

        hr = rig.shell->SaveBeforeSwitch (true);
        AssertFailed     (hr, L"the machine is not changed");
        Assert::AreEqual (std::wstring (L"\"shell.nib\" is only in memory and couldn't be saved, so the machine wasn't changed."), rig.shell->FormatUnsavedAtSwitch());

        SetNotifyFunction (nullptr);
    }


    //  A switch after the automatic state is saved. The disk's file is gone, and
    //  the state has the disk.
    TEST_METHOD (ASwitchWithASavedStateReportsNothingAboutADiskOnlyInMemory)
    {
        for (bool isWritten : { false, true })
        {
            ScopedNoticeCapture  notices;
            int64_t              nowMs   = 0;
            int                  asked   = 0;
            int                  reports = 0;
            ShellRig             rig;



            rig.GetStore().SetClock            ([&nowMs] { return nowMs; });
            rig.GetStore().SetImageReader      ([] (const std::string &, std::vector<Byte> &) { return E_FAIL; });
            rig.GetStore().SetAskSink          ([&asked] (int, int, const ChangePrompt &) { asked++; return true; });
            rig.GetStore().SetChangeReportSink ([&reports] (int, int, const ChangePrompt &) { reports++; });

            rig.GetStore().GetChangeMonitor().NoteExternalChange (kShellDiskPath, ExternalChangeIntent::Unstated, false);
            nowMs += MountedImageState::kQuietPeriodMs;
            rig.GetStore().GetChangeMonitor().ApplyPendingReload();
            Assert::AreEqual (1, asked, L"the question about the lost file is on screen");

            if (isWritten)
            {
                rig.WriteOneBit();
            }

            rig.writeResult = HRESULT_FROM_WIN32 (ERROR_DISK_FULL);

            AssertSucceeded  (rig.shell->SaveDisksBeforeSwitch (true), L"the switch goes ahead");
            Assert::IsTrue   (rig.shell->GetUnsavedAtSwitch().empty());
            Assert::AreEqual (1, asked);
            Assert::AreEqual (0, reports);
            Assert::AreEqual (0, ScopedNoticeCapture::s_count);
        }
    }


    TEST_METHOD (AStateLoadAndASwitchOverADiskOnlyInMemoryAreDeclined)
    {
        CheckDeclinesOverADiskOnlyInMemory (false);
    }


    TEST_METHOD (AStateLoadAndASwitchOverADiskOnlyInMemoryWithGuestWritesAreDeclined)
    {
        CheckDeclinesOverADiskOnlyInMemory (true);
    }


    //  Behind live, before a write that is in the disk's file, a load of a
    //  state with a damaged disk is declined and the file has the write. The
    //  write is on the disk again at live.
    TEST_METHOD (BehindLive_ADeclinedStateLoadWritesNoFile)
    {
        ShellRig                        rig;
        std::vector<Byte>               state   = BuildStateWithADamagedDisk (rig);
        std::vector<Byte>               written;
        MachineStateError               error;
        std::vector<MachineCardChange>  changes;
        HRESULT                         hr      = S_OK;



        StepBehindASavedWrite (rig);
        written = rig.file;

        hr = rig.shell->LoadMachineStateBytes (state, error, changes);

        AssertFailed (hr, L"the state is not loaded");
        Assert::AreEqual (std::string ("damaged disk in state"), error.label);
        Assert::IsTrue   (rig.file == written, L"the file has the guest's write");
        Assert::IsTrue   (rig.shell->GetDebugger().GetHistory().IsBehindLive(), L"the machine is where it was in history");

        rig.shell->GetDebugger().GetHistory().RunCommand (ReverseCommand::GoLive, 0);
        AssertSucceeded  (rig.GetStore().GetFlusher().FlushAll(), L"FlushAll at live");
        Assert::IsTrue   (rig.file == written, L"and has it after a save at live");
    }


    //  The ways back into history from live that replay nothing from before the last frame, after a guest write that isn't in
    //  the disk's file yet. Each one saves the write first. A second step back,
    //  and going back again with no new write, write nothing. At live the disk
    //  has nothing unsaved, and a later write is saved as usual.
    TEST_METHOD (BehindLive_EveryWayThereSavesTheNewestWrite)
    {
        static constexpr struct
        {
            ReverseCommand  command;
            uint64_t        argument;
        } kWays[] =
        {
            { ReverseCommand::StepBack,        0   },
            { ReverseCommand::StepBackOver,    0   },
            { ReverseCommand::Seek,            0   },
            { ReverseCommand::SeekCycle,       0   },
            { ReverseCommand::ScrubCycle,      0   },
            { ReverseCommand::SeekBack,        100 },
        };

        for (const auto & way : kWays)
        {
            ScopedNoticeCapture  notices;
            ShellRig             rig;
            std::vector<Byte>    before   = rig.file;
            std::vector<Byte>    newest;
            std::wstring         label    = std::format (L"command {}: ", (int) way.command);
            uint64_t             start    = StartHistory (rig);
            ShellHistory       & history  = rig.shell->GetDebugger().GetHistory();
            uint64_t             argument = (way.argument != 0) ? way.argument : start;



            rig.WriteOneBit();
            RunFrames (rig);
            AssertSucceeded  (rig.GetImage()->Serialize (newest), (label + L"the disk serializes").c_str());

            history.RunCommand (way.command, argument);
            Assert::IsTrue   (history.IsBehindLive(), (label + L"the machine is behind live").c_str());
            Assert::AreEqual ((size_t) 1, rig.writes.size(), (label + L"one save").c_str());
            Assert::IsTrue   (rig.file == newest, (label + L"with the newest write").c_str());
            Assert::IsFalse  (rig.file == before, (label + L"which is new").c_str());

            history.RunCommand (ReverseCommand::StepBack, 0);
            history.RunCommand (ReverseCommand::GoLive, 0);
            Assert::IsFalse  (history.IsBehindLive(), (label + L"live again").c_str());
            Assert::IsFalse  (rig.GetImage()->IsDirty(), (label + L"nothing is unsaved at live").c_str());

            history.RunCommand (way.command, argument);
            history.RunCommand (ReverseCommand::GoLive, 0);
            AssertSucceeded  (rig.GetStore().GetFlusher().FlushAll(), (label + L"a save with no new write").c_str());
            Assert::AreEqual ((size_t) 1, rig.writes.size(), (label + L"writes nothing").c_str());

            rig.WriteOneBit();
            AssertSucceeded  (rig.GetStore().GetFlusher().FlushAll(), (label + L"a save after a later write").c_str());
            Assert::AreEqual ((size_t) 2, rig.writes.size(), (label + L"writes once").c_str());
            Assert::IsTrue   (rig.file == before, (label + L"the later write").c_str());
        }
    }


    //  A state load from the debugger's console or a client behind live changes
    //  nothing. The File menu's load, posted after a yes to its question, goes
    //  ahead.
    TEST_METHOD (BehindLive_ADebuggersStateLoadIsDeclined)
    {
        static constexpr struct
        {
            bool  isUnattended;
            bool  isFromDebugger;
        } kSources[] = { { false, true }, { true, true }, { false, false } };



        for (const auto & source : kSources)
        {
            ScopedNoticeCapture  notices;
            ShellRig             rig;
            EmulatorCommand      command;
            MachineStateError    error;
            std::vector<Byte>    written;
            uint64_t             position = 0;
            bool                 isLoaded = !source.isFromDebugger;



            AssertSucceeded (MachineStateFile::Build (rig.shell->GetMachine(), rig.shell->state, error), L"Build");

            StepBehindASavedWrite (rig);
            written  = rig.file;
            position = rig.shell->GetMachine().GetRunner().GetPosition();

            command.id             = IDM_FILE_LOAD_STATE;
            command.isUnattended   = source.isUnattended;
            command.isFromDebugger = source.isFromDebugger;
            rig.shell->DispatchCpuCommand (command);

            Assert::AreEqual (isLoaded ? 1 : 0, rig.shell->loads);
            Assert::IsTrue   (rig.file == written, L"the disk's file has the newest write");
            Assert::AreEqual (!isLoaded, rig.shell->GetDebugger().GetHistory().IsBehindLive());
            Assert::AreEqual (0, ScopedNoticeCapture::s_count, L"no dialog");

            if (!isLoaded)
            {
                Assert::AreEqual (position, rig.shell->GetMachine().GetRunner().GetPosition());

                rig.shell->GetDebugger().GetHistory().RunCommand (ReverseCommand::GoLive, 0);
                rig.shell->DispatchCpuCommand (command);
                Assert::AreEqual (1, rig.shell->loads, L"at live the load goes ahead");
                AssertSucceeded  (rig.shell->hrLoad, L"LoadMachineStateBytes");
            }
        }
    }


    //  The debugger's load command, run by the CPU thread behind live. The
    //  state file can't be read, so the history after this point is not
    //  dropped.
    TEST_METHOD (BehindLive_AStateFileThatCannotBeReadDropsNoHistory)
    {
        ShellRig           rig;
        std::vector<Byte>  written;



        StepBehindASavedWrite (rig);
        written = rig.file;

        rig.Dispatch (IDM_FILE_LOAD_STATE, CpuCommandDispatcher::PathToPayload (GetUnreadablePath()));

        Assert::IsTrue (rig.shell->GetDebugger().GetHistory().IsBehindLive(), L"the history after this point is there");

        rig.shell->GetDebugger().GetHistory().RunCommand (ReverseCommand::GoLive, 0);
        AssertSucceeded (rig.GetStore().GetFlusher().FlushAll(), L"FlushAll at live");
        Assert::IsTrue  (rig.file == written, L"and the write is on the disk at live");
    }


    //  A state load that succeeds behind live drops the history after this
    //  point and replaces the disk. The disk's file has the newest write,
    //  whether the write was saved before the machine went back or as it did.
    TEST_METHOD (BehindLive_ALoadedStateLeavesTheNewestWriteInTheFile)
    {
        for (bool isSavedFirst : { true, false })
        {
            ScopedNoticeCapture             notices;
            ShellRig                        rig;
            std::vector<Byte>               original = rig.file;
            std::vector<Byte>               newest;
            std::vector<Byte>               state;
            MachineStateError               error;
            std::vector<MachineCardChange>  changes;
            uint64_t                        before   = 0;



            AssertSucceeded  (MachineStateFile::Build (rig.shell->GetMachine(), state, error), L"Build");

            before = StartHistory (rig);
            rig.WriteOneBit();
            AssertSucceeded  (rig.GetImage()->Serialize (newest), L"Serialize");

            if (isSavedFirst)
            {
                AssertSucceeded (rig.GetStore().GetFlusher().FlushAll(), L"FlushAll");
            }

            RunFrames (rig);
            rig.shell->GetDebugger().GetHistory().RunCommand (ReverseCommand::Seek, before);
            Assert::IsTrue   (rig.shell->GetDebugger().GetHistory().IsBehindLive());

            AssertSucceeded  (rig.shell->LoadMachineStateBytes (state, error, changes), L"LoadMachineStateBytes");

            Assert::IsTrue   (rig.file == newest, L"the file has the newest write");
            Assert::IsFalse  (rig.file == original);
            Assert::AreEqual ((size_t) 1, rig.writes.size(), L"the load wrote nothing");
            Assert::IsFalse  (rig.shell->GetDebugger().GetHistory().IsBehindLive(), L"and the machine is live");
        }
    }


    //  The same load once the machine has run on from the past, which marks the
    //  store as replaying, writes nothing.
    TEST_METHOD (BehindLive_AStateLoadsAfterAStepFromThePast)
    {
        ScopedNoticeCapture             notices;
        ShellRig                        rig;
        std::vector<Byte>               newest;
        std::vector<Byte>               state;
        MachineStateError               error;
        std::vector<MachineCardChange>  changes;



        AssertSucceeded (MachineStateFile::Build (rig.shell->GetMachine(), state, error), L"Build");

        StepBehindASavedWrite (rig);
        newest = rig.file;

        rig.shell->GetMachine().GetRunner().StepOne();
        Assert::IsTrue  (rig.GetStore().IsReplaying());

        AssertSucceeded (rig.shell->LoadMachineStateBytes (state, error, changes), L"LoadMachineStateBytes");
        Assert::IsTrue  (rig.file == newest, L"the file has the newest write");
    }


    //  The ways the save before a step back can fail to write the disk's file.
    //  Each is reported once, with no question, and the step back goes ahead. At
    //  live the newest version is in the file, in a new file, or on the disk.
    TEST_METHOD (GoingBehindLive_AFailedSaveIsReportedOnce)
    {
        struct
        {
            const wchar_t  * label;
            bool             isFull;
            bool             isChanged;
            bool             isLost;
            bool             isReadOnly;
            int              notices;
            int              reports;
        } kCases[] =
        {
            { L"disk full",                   true,  false, false, false, 1, 0 },
            { L"changed file",                false, true,  false, false, 0, 1 },
            { L"changed file with no copy",   true,  true,  false, false, 1, 0 },
            { L"lost file",                   false, false, true,  false, 0, 1 },
            { L"read-only file",              false, false, false, true,  0, 1 },
            { L"read-only file with no copy", true,  false, false, true,  1, 0 },
        };

        for (const auto & test : kCases)
        {
            ScopedNoticeCapture  notices;
            IdentityRig          rig;
            std::vector<Byte>    newest;
            uint64_t             start   = StartHistory (rig);
            ShellHistory       & history = rig.shell->GetDebugger().GetHistory();
            bool                 isKept  = test.isFull;



            rig.WriteOneBit();
            AssertSucceeded  (rig.GetImage()->Serialize (newest), test.label);
            RunFrames (rig);

            rig.isFull               = test.isFull;
            rig.identity.recorded    = !test.isLost;
            rig.identity.stamp.sizeBytes = test.isChanged ? 2 : 1;

            if (test.isReadOnly)
            {
                rig.GetStore().SetFileWriteProtect (6, 0, true, false);
            }

            history.RunCommand (ReverseCommand::Seek, start);
            Assert::IsTrue   (history.IsBehindLive(), test.label);
            Assert::AreEqual (test.notices, ScopedNoticeCapture::s_count, test.label);
            Assert::AreEqual (0, rig.reports, test.label);
            Assert::AreEqual (isKept ? 1 : 0, rig.GetStore().GetFlusher().CountUnsavedAtLeave(), test.label);

            history.RunCommand (ReverseCommand::GoLive, 0);
            history.RunCommand (ReverseCommand::StepBack, 0);
            history.RunCommand (ReverseCommand::GoLive, 0);
            Assert::IsFalse  (history.IsBehindLive(), test.label);
            Assert::AreEqual (test.notices, ScopedNoticeCapture::s_count, test.label);
            Assert::AreEqual (test.reports, rig.reports, test.label);
            Assert::AreEqual (0, rig.asked, test.label);
            Assert::AreEqual (isKept, rig.GetImage()->IsDirty(), test.label);

            rig.isFull = false;
            AssertSucceeded  (rig.GetStore().GetFlusher().FlushAll(), test.label);
            Assert::IsFalse  (rig.GetImage()->IsDirty(), test.label);
            Assert::AreEqual ((size_t) 1, rig.saved.size(), test.label);
            Assert::IsTrue   (rig.saved.begin()->second == newest, test.label);
            Assert::AreEqual (test.isChanged || test.isLost || test.isReadOnly, rig.saved.begin()->first != kShellDiskPath, test.label);
        }
    }


    //  With the newest write in no file, a state load behind live is declined
    //  and changes nothing. At live, once the disk can be saved, it is.
    TEST_METHOD (BehindLive_AFailedSaveDeclinesAStateLoad)
    {
        ScopedNoticeCapture             notices;
        ShellRig                        rig;
        std::vector<Byte>               original = rig.file;
        std::vector<Byte>               newest;
        std::vector<Byte>               state;
        MachineStateError               error;
        std::vector<MachineCardChange>  changes;
        uint64_t                        start    = 0;
        ShellHistory                  & history  = rig.shell->GetDebugger().GetHistory();



        AssertSucceeded (MachineStateFile::Build (rig.shell->GetMachine(), state, error), L"Build");

        start = StartHistory (rig);
        rig.WriteOneBit();
        AssertSucceeded (rig.GetImage()->Serialize (newest), L"Serialize");
        RunFrames (rig);

        rig.writeResult = HRESULT_FROM_WIN32 (ERROR_DISK_FULL);
        history.RunCommand (ReverseCommand::Seek, start);
        rig.writeResult = S_OK;

        AssertFailed     (rig.shell->LoadMachineStateBytes (state, error, changes), L"the load is declined");
        Assert::AreEqual (std::string ("\"shell.nib\" has changes that couldn't be saved, so nothing was loaded."), error.detail);
        Assert::IsTrue   (history.IsBehindLive());
        Assert::IsTrue   (rig.file == original, L"and writes nothing");

        history.RunCommand (ReverseCommand::GoLive, 0);
        AssertSucceeded  (rig.shell->LoadMachineStateBytes (state, error, changes), L"the load at live");
        Assert::IsTrue   (rig.file == newest, L"saves the disk first");
        Assert::AreEqual (1, ScopedNoticeCapture::s_count);
    }


    //  The wait for the save runs out, and the machine moves before the file
    //  work runs. The file, or the new file when another program changed it,
    //  gets the bytes from live, and the report comes at live.
    TEST_METHOD (GoingBehindLive_ASaveInFlightWritesTheLiveVersion)
    {
        for (bool isChanged : { false, true })
        {
            ScopedNoticeCapture  notices;
            StuckQueue           queue;
            IdentityRig          rig;
            std::vector<Byte>    newest;
            uint64_t             start   = StartHistory (rig);
            ShellHistory       & history = rig.shell->GetDebugger().GetHistory();



            rig.GetStore().SetIoQueue (&queue);
            rig.WriteOneBit();
            AssertSucceeded  (rig.GetImage()->Serialize (newest));
            RunFrames (rig);
            rig.identity.stamp.sizeBytes = isChanged ? 2 : 1;

            queue.isStuck = true;
            history.RunCommand (ReverseCommand::Seek, start);
            Assert::IsTrue   (history.IsBehindLive());
            Assert::IsTrue   (rig.saved.empty(), L"the save is in flight");
            Assert::AreEqual (1, rig.GetStore().GetFlusher().CountUnsavedAtLeave());

            queue.isStuck = false;
            queue.RunAll();
            Assert::AreEqual ((size_t) 1, rig.saved.size());
            Assert::IsTrue   (rig.saved.begin()->second == newest, L"with the live version");
            Assert::AreEqual (0, rig.GetStore().GetFlusher().CountUnsavedAtLeave());
            Assert::AreEqual (0, rig.reports);

            history.RunCommand (ReverseCommand::GoLive, 0);
            AssertSucceeded  (rig.GetStore().GetFlusher().FlushAll());
            Assert::AreEqual ((size_t) 1, rig.saved.size());
            Assert::IsTrue   (rig.saved.begin()->second == newest);
            Assert::AreEqual (isChanged ? 1 : 0, rig.reports);
            Assert::AreEqual (0, rig.asked);

            rig.GetStore().SetIoQueue (nullptr);
        }
    }


    //  A second write while the spindown's save is in flight. The save queued
    //  for it does not write the disk from behind live, a state load is
    //  declined, and the write is saved at live.
    TEST_METHOD (GoingBehindLive_ASaveQueuedBehindAnotherWritesNothing)
    {
        ScopedNoticeCapture             notices;
        StuckQueue                      queue;
        ShellRig                        rig;
        std::vector<Byte>               first;
        std::vector<Byte>               newest;
        std::vector<Byte>               state;
        MachineStateError               error;
        std::vector<MachineCardChange>  changes;
        uint64_t                        start   = 0;
        ShellHistory                  & history = rig.shell->GetDebugger().GetHistory();



        AssertSucceeded  (MachineStateFile::Build (rig.shell->GetMachine(), state, error), L"Build");
        rig.GetStore().SetIoQueue (&queue);

        start = StartHistory (rig);
        rig.WriteOneBit();
        AssertSucceeded  (rig.GetImage()->Serialize (first), L"the first write");
        rig.GetStore().GetFlusher().SaveAllUnlessHeld();

        rig.GetImage()->WriteBit (0, 8, (uint8_t) (rig.GetImage()->ReadBit (0, 8) ^ 1));
        AssertSucceeded  (rig.GetImage()->Serialize (newest), L"the second write");
        RunFrames (rig);

        queue.isStuck = true;
        history.RunCommand (ReverseCommand::Seek, start);
        queue.isStuck = false;
        queue.RunAll();

        Assert::AreEqual ((size_t) 1, rig.writes.size());
        Assert::IsTrue   (rig.file == first);
        AssertFailed     (rig.shell->LoadMachineStateBytes (state, error, changes), L"the load is declined");

        history.RunCommand (ReverseCommand::GoLive, 0);
        Assert::IsTrue   (rig.GetImage()->IsDirty());
        AssertSucceeded  (rig.GetStore().GetFlusher().FlushAll(), L"FlushAll at live");
        Assert::IsTrue   (rig.file == newest);

        rig.GetStore().SetIoQueue (nullptr);
    }


    //  A reverse command posted for a debugger client is marked as one, and the
    //  user's isn't.
    TEST_METHOD (GoingBehindLive_AClientsCommandIsMarked)
    {
        std::mutex         lock;
        std::vector<bool>  marks;
        ShellRig           rig;
        CpuManager       & cpu     = rig.shell->GetCpuManager();
        ShellHistory     & history = rig.shell->GetDebugger().GetHistory();
        auto               count   = [&]
        {
            std::lock_guard<std::mutex>  guard (lock);

            return marks.size();
        };



        AssertSucceeded (cpu.Start (nullptr, [&] (const EmulatorCommand & cmd)
        {
            std::lock_guard<std::mutex>  guard (lock);

            marks.push_back (cmd.isUnattended);
        }, nullptr, nullptr), L"Start");

        history.PostCommand (ReverseCommand::StepBack, 0, true);
        history.PostCommand (ReverseCommand::StepBack);

        while (count() < 2)
        {
            std::this_thread::yield();
        }

        cpu.Stop();
        Assert::IsTrue (marks == std::vector<bool> { true, false });
    }


    //  A debugger client's step back whose save fails puts its notice in an
    //  infobar, and the user's step back opens a dialog. No input in history
    //  makes the write, so a replay over it would cut the history. The frames
    //  after it put a keyframe between it and the step.
    TEST_METHOD (GoingBehindLive_AClientsStepBackOpensNoDialog)
    {
        for (bool isUnattended : { true, false })
        {
            ScopedRouteCapture  routes;
            ShellRig            rig;
            EmulatorCommand     command;



            ScopedRouteCapture::s_shell = rig.shell.get();
            StartHistory (rig);
            rig.writeResult = HRESULT_FROM_WIN32 (ERROR_DISK_FULL);
            rig.WriteOneBit();
            RunFrames (rig);

            command.id           = IDM_DEBUG_REVERSE;
            command.isUnattended = isUnattended;
            command.call         = [] (IDebugCommandTarget & debug) { debug.RunReverseCommand (ReverseCommand::StepBack, 0); };
            rig.shell->DispatchCpuCommand (command);

            Assert::IsTrue (rig.shell->GetDebugger().GetHistory().IsBehindLive(), L"the machine is behind live");
            Assert::IsTrue (ScopedRouteCapture::s_isInfobar == std::vector<bool> { isUnattended }, L"one notice, in an infobar for a client and a dialog for the user");

            rig.writeResult = S_OK;
        }
    }


    //  A debugger client's close in place doesn't write the older disk over its
    //  file, so the close lists the disk. At live the disk has the later write.
    TEST_METHOD (BehindLive_AClientsCloseThatStopsLosesNoLaterWrite)
    {
        ShellRig                        rig;
        std::vector<Byte>               written;
        std::vector<UnsavedDiskReport>  disks;



        StepBehindASavedWrite (rig);
        written = rig.file;

        rig.GetStore().GetFlusher().FlushAllForClose (false, disks);
        Assert::AreEqual ((size_t) 1, disks.size());
        Assert::IsTrue   (rig.file == written, L"the close doesn't write the file");

        rig.shell->GetDebugger().GetHistory().RunCommand (ReverseCommand::GoLive, 0);
        AssertSucceeded  (rig.GetStore().GetFlusher().FlushAll(), L"FlushAll at live");
        Assert::IsTrue   (rig.file == written, L"the file has the later write");
    }


    //  Each choice of a debugger client's EXIT for a 5.25-inch disk whose file
    //  can't be written, through the whole exit, with room for a new file and
    //  then with none. No question, notice, box or file dialog opens.
    TEST_METHOD (AClientsExitTreatsAnUnsaved525InchDiskAsItsChoiceSpecifies)
    {
        static constexpr struct
        {
            UnsavedDisksChoice  choice;
            bool                canWrite;
            bool                hasRoom;
            bool                isClosing;
            size_t              lines;
        } kCases[] =
        {
            { UnsavedDisksChoice::Copy,    false, true,  true,  1 },
            { UnsavedDisksChoice::Copy,    false, false, false, 0 },
            { UnsavedDisksChoice::Copy,    true,  true,  true,  0 },
            { UnsavedDisksChoice::Discard, false, true,  true,  1 },
            { UnsavedDisksChoice::Discard, true,  true,  true,  0 },
            { UnsavedDisksChoice::Fail,    false, true,  false, 0 },
            { UnsavedDisksChoice::Fail,    true,  true,  true,  0 },
        };



        for (const auto & test : kCases)
        {
            ScopedNoticeCapture                       notices;
            std::map<std::string, std::vector<Byte>>  saved;
            int                                       asked   = 0;
            ShellRig                                  rig;
            ExitOutcome                               outcome;
            std::string                               path;
            bool                                      isCopy  = test.choice == UnsavedDisksChoice::Copy && !test.canWrite && test.hasRoom;



            rig.GetStore().SetAskSink          ([&asked] (int, int, const ChangePrompt &)      { asked++; return true; });
            rig.GetStore().SetChangeReportSink ([&asked] (int, int, const ChangePrompt &)      { asked++; });
            rig.GetStore().SetRescueSink       ([&asked] (const std::string &, std::string &) { asked++; return false; });
            rig.GetStore().SetFlushSink        ([&saved, &test] (const std::string & file, const std::vector<Byte> & bytes)
            {
                bool  isWritable = (file == kShellDiskPath) ? test.canWrite : test.hasRoom;



                if (isWritable)
                {
                    saved[file] = bytes;
                }

                return isWritable ? S_OK : HRESULT_FROM_WIN32 (ERROR_DISK_FULL);
            });

            rig.shell->SetStateFolder (GetUnreadablePath());
            rig.shell->SetExitReport  ([&asked] (const std::wstring &) { asked++; });
            rig.WriteOneBit();

            outcome = rig.shell->RequestExitForTest ({ SavedStateChoice::Keep, test.choice });
            path    = rig.GetStore().GetSourcePath (6, 0);

            Assert::AreEqual (test.isClosing, outcome.IsClosing(), TextEncoding::Utf8ToWide (outcome.problem).c_str());
            Assert::AreEqual (test.lines, outcome.lines.size());
            Assert::AreEqual (isCopy, path != kShellDiskPath, L"the drive is on the new file");
            Assert::AreEqual ((size_t) (test.canWrite || isCopy ? 1 : 0), saved.size());

            if (isCopy)
            {
                Assert::AreEqual (std::format ("\"{}\" was saved as \"{}\".", kShellDiskPath, path), outcome.lines[0]);
                Assert::AreEqual ((size_t) 1, saved.count (path));
            }
            else if (test.lines != 0)
            {
                Assert::AreEqual (std::format ("The changes to \"{}\" weren't saved.", kShellDiskPath), outcome.lines[0]);
            }

            if (test.isClosing)
            {
                static_cast<IDxuiHostClient &> (*rig.shell).OnClose();
                rig.shell->StopCpuThreadAndSaveState();
                rig.shell.reset();
            }
            else
            {
                Assert::AreEqual (std::format ("\"{}\" has changes that couldn't be saved. Casso is still open.", kShellDiskPath), outcome.problem);
                Assert::IsTrue   (rig.GetImage()->IsDirty(), L"with its changes in the drive");
            }

            DrainPostedCloses();

            Assert::AreEqual (0, asked);
            Assert::AreEqual (0, ScopedNoticeCapture::s_count);
        }
    }


    //  A client's exit over a disk with no guest writes whose file is gone. The
    //  reply is about the disk, not about changes. With guest writes it is
    //  about the changes.
    TEST_METHOD (AClientsExitOverADiskOnlyInMemoryHasTheTextAboutTheDisk)
    {
        for (bool isWritten : { false, true })
        {
            for (UnsavedDisksChoice choice : { UnsavedDisksChoice::Discard, UnsavedDisksChoice::Fail, UnsavedDisksChoice::Copy })
            {
                ScopedNoticeCapture  notices;
                int64_t              nowMs = 0;
                int                  asked = 0;
                ShellRig             rig;
                ExitOutcome          outcome;



                rig.GetStore().SetClock       ([&nowMs] { return nowMs; });
                rig.GetStore().SetImageReader ([] (const std::string &, std::vector<Byte> &) { return E_FAIL; });
                rig.GetStore().SetAskSink     ([&asked] (int, int, const ChangePrompt &) { asked++; return true; });

                rig.GetStore().GetChangeMonitor().NoteExternalChange (kShellDiskPath, ExternalChangeIntent::Unstated, false);
                nowMs += MountedImageState::kQuietPeriodMs;
                rig.GetStore().GetChangeMonitor().ApplyPendingReload();
                Assert::AreEqual (1, asked, L"the question about the lost file is on screen");

                if (isWritten)
                {
                    rig.WriteOneBit();
                }

                rig.writeResult = HRESULT_FROM_WIN32 (ERROR_DISK_FULL);
                rig.shell->SetStateFolder (GetUnreadablePath());
                rig.shell->SetExitReport  ([&asked] (const std::wstring &) { asked++; });

                outcome = rig.shell->RequestExitForTest ({ SavedStateChoice::Keep, choice });
                DrainPostedCloses();

                if (choice == UnsavedDisksChoice::Discard)
                {
                    Assert::IsTrue   (outcome.IsClosing());
                    Assert::AreEqual ((size_t) 1, outcome.lines.size());
                    Assert::AreEqual (isWritten ? std::format ("The changes to \"{}\" weren't saved.", kShellDiskPath)
                                                : std::format ("\"{}\" was only in memory and wasn't saved.", kShellDiskPath), outcome.lines[0]);
                }
                else
                {
                    Assert::AreEqual (isWritten ? std::format ("\"{}\" has changes that couldn't be saved. Casso is still open.", kShellDiskPath)
                                                : std::format ("\"{}\" is only in memory and couldn't be saved. Casso is still open.", kShellDiskPath), outcome.problem);
                }

                Assert::AreEqual (1, asked);
                Assert::AreEqual (0, ScopedNoticeCapture::s_count);
            }
        }
    }


    //  A client's command returns after the saves it started, so a failure is
    //  reported while the command is unattended. Another command's saves are
    //  in flight when it returns.
    TEST_METHOD (AClientsCommandWaitsForItsDiskSaves)
    {
        for (bool isUnattended : { false, true })
        {
            DeferredDiskIoQueue  queue;
            ShellRig             rig;
            EmulatorCommand      command;



            rig.GetStore().SetIoQueue (&queue);
            rig.WriteOneBit();

            command.id           = IDM_DEBUG_VIEW;
            command.isUnattended = isUnattended;
            command.call         = [&rig] (IDebugCommandTarget &) { rig.GetStore().GetFlusher().SaveAllUnlessHeld(); };

            rig.shell->DispatchCpuCommand (command);

            Assert::AreEqual (!isUnattended, queue.IsBusy());
            Assert::AreEqual (isUnattended ? (size_t) 1 : (size_t) 0, rig.writes.size());

            queue.RunAll();
            rig.GetStore().SetIoQueue (nullptr);
        }
    }


    //  A client's save and the user's, one queued behind the other, both of
    //  which fail after the client's command stopped waiting for them. Each
    //  failure is reported where the command that started the save has its
    //  reports: in an infobar for the client, and in a dialog for the user.
    TEST_METHOD (AClientsSaveThatFailsAfterTheWaitOpensNoDialog)
    {
        for (bool isClientFirst : { true, false })
        {
            ScopedRouteCapture  routes;
            TimedOutQueue       queue;
            ShellRig            rig;

            ScopedRouteCapture::s_shell = rig.shell.get();
            rig.GetStore().SetIoQueue (&queue);
            rig.writeResult = HRESULT_FROM_WIN32 (ERROR_DISK_FULL);
            rig.WriteOneBit();

            DispatchSave (rig, isClientFirst);
            DispatchSave (rig, !isClientFirst);
            Assert::IsTrue (queue.IsBusy(), L"the saves are in flight after the commands");

            queue.RunAll();
            rig.GetStore().SetIoQueue (nullptr);

            Assert::IsTrue (ScopedRouteCapture::s_isInfobar == std::vector<bool> { isClientFirst, !isClientFirst });
        }
    }


    //  A failed insert by a client, and one that fails after the client's
    //  command stopped waiting for it.
    TEST_METHOD (AClientsInsertThatFailsOpensNoDialog)
    {
        for (bool isLate : { false, true })
        {
            ScopedNoticeCapture  notices;
            TimedOutQueue        queue;
            ShellRig             rig;
            EmulatorCommand      command;
            auto                 report  = [&rig]
            {
                FloppyMountReport  failed;



                failed.path              = kShellDiskPath;
                failed.result            = E_FAIL;
                failed.diagnosis.failure = MountFailure::FileUnreadable;
                rig.shell->GetDisks().OnMountCompleted (failed);
            };



            rig.GetStore().SetIoQueue (&queue);

            command.id           = IDM_DEBUG_VIEW;
            command.isUnattended = true;
            command.call         = [&] (IDebugCommandTarget &)
            {
                if (isLate)
                {
                    rig.GetStore().GetIoQueue().Post (nullptr, report);
                }
                else
                {
                    report();
                }
            };

            rig.shell->DispatchCpuCommand (command);
            queue.RunAll();
            rig.GetStore().SetIoQueue (nullptr);

            Assert::AreEqual (0, ScopedNoticeCapture::s_count);
        }
    }


    //  After a client's state load, a posted command has the answer for a file
    //  another program changed, and the disk in the drive is the state's.
    TEST_METHOD (AClientsLoadAnswersTheQuestionAboutAChangedFile)
    {
        std::vector<std::string>  payloads;
        int64_t                   nowMs    = 0;
        ShellRig                  rig;
        ImageIdentity             identity;
        std::vector<Byte>         saved    = rig.file;



        //  Two sync bytes of the file differ from the state's.
        rig.file[0] = 0x96;
        rig.file[1] = 0x97;

        identity.recorded        = true;
        identity.stamp.sizeBytes = 1;

        rig.InstallChangeReporting();
        rig.shell->GetDisks().SetIsClientLoad (true);
        rig.shell->GetCpuManager().SetCommandGate ([&payloads] (WORD id, const std::string & payload)
        {
            if (id == IDM_DISK_RESOLVE_CHANGE)
            {
                payloads.push_back (payload);
            }

            return true;
        });

        rig.GetStore().SetClock          ([&nowMs] { return nowMs; });
        rig.GetStore().SetIdentityReader ([] (const std::string &)
        {
            ImageIdentity  changed;



            changed.recorded        = true;
            changed.stamp.sizeBytes = 2;
            return changed;
        });

        AssertSucceeded (rig.GetStore().MountRestored (6, 0, kShellDiskPath, DiskFormat::Nib, saved, identity, false), L"MountRestored");

        nowMs += MountedImageState::kQuietPeriodMs;
        rig.GetStore().GetChangeMonitor().ApplyPendingReload();
        Assert::AreEqual ((size_t) 1, payloads.size());

        rig.Dispatch (IDM_DISK_RESOLVE_CHANGE, payloads[0], true);

        Assert::AreNotEqual (std::string (kShellDiskPath), rig.GetStore().GetSourcePath (6, 0), L"the disk is on its new file");
        Assert::AreEqual    ((size_t) 1, rig.writes.size());
        Assert::AreEqual    (rig.GetStore().GetSourcePath (6, 0), rig.writes[0]);
    }


    //  Casso closes before the disk in the drive is written to its new file.
    //  The drive has the new file before the store is destroyed.
    TEST_METHOD (AnAnswersCopyInProgressAtExitIsFinished)
    {
        DeferredDiskIoQueue  queue;
        int64_t              nowMs      = 0;
        uint64_t             questionId = 0;
        bool                 isAsked    = false;
        ShellRig             rig;
        std::vector<Byte>    saved      = rig.file;
        std::string          path;



        MountWithAQuestion (rig, saved, nowMs, questionId, isAsked);
        Assert::IsTrue (isAsked);

        rig.GetStore().SetIoQueue (&queue);
        rig.Dispatch (IDM_DISK_RESOLVE_CHANGE, std::format ("6 0 {} {} ", (int) ChangeAction::KeepHeld, questionId));
        Assert::IsTrue (rig.writes.empty(), L"the copy is not written yet");

        rig.StopWithNoState();

        path = rig.GetStore().GetSourcePath (6, 0);
        Assert::AreNotEqual (std::string (kShellDiskPath), path, L"the disk is on its new file");
        Assert::IsTrue      (std::ranges::find (rig.writes, path) != rig.writes.end());

        rig.shell.reset();
    }


    //  No answer to a question is possible once Casso is closing, so none is
    //  open.
    TEST_METHOD (AQuestionAsCassoClosesIsNotOpened)
    {
        ShellRig                  rig;
        std::vector<std::string>  payloads;
        std::vector<Byte>         saved      = rig.file;
        int64_t                   nowMs      = 0;
        uint64_t                  questionId = 0;
        bool                      isAsked    = false;



        rig.shell->GetDisks().SetIsClientLoad (true);
        rig.shell->GetCpuManager().SetCommandGate ([&payloads] (WORD, const std::string & payload) { payloads.push_back (payload); return true; });
        rig.shell->GetCpuManager().Stop();

        MountWithAQuestion (rig, saved, nowMs, questionId, isAsked, true);

        Assert::IsTrue (payloads.empty());
    }


    //  Casso closes while an insert is reading its file.
    TEST_METHOD (AnInsertInProgressAtExitIsFinished)
    {
        const std::string    next   = "C:\\work\\next.nib";
        DeferredDiskIoQueue  queue;
        ShellRig             rig;
        bool                 isDone = false;



        rig.GetStore().SetIoQueue (&queue);
        rig.GetStore().Mount (6, 0, next, [&isDone] (HRESULT, const MountDiagnosis &) { isDone = true; });
        Assert::IsFalse (isDone);

        rig.StopWithNoState();

        Assert::IsTrue   (isDone);
        Assert::AreEqual (next, rig.GetStore().GetSourcePath (6, 0));

        rig.shell.reset();
    }


    //  The last save of a disk times out, and then fails. The user picks
    //  another file, and the disk is written to it.
    TEST_METHOD (ASaveThatTimesOutAtExitAndFailsAsksForAnotherFile)
    {
        const std::string  picked = "C:\\work\\rescued.nib";
        StuckQueue         queue;
        ShellRig           rig;
        int                asked  = 0;



        rig.WriteOneBit();
        rig.writeResult = HRESULT_FROM_WIN32 (ERROR_DISK_FULL);

        rig.GetStore().SetIoQueue    (&queue);
        rig.GetStore().SetRescueSink ([&] (const std::string &, std::string & chosen)
        {
            asked++;
            queue.isStuck   = false;
            rig.writeResult = S_OK;
            chosen          = picked;
            return asked == 1;
        });

        queue.isStuck = true;
        rig.shell.reset();

        Assert::AreEqual (1, asked);
        Assert::IsFalse  (rig.writes.empty());
        Assert::AreEqual (picked, rig.writes.back());
    }


    //  The drive's write-protect switch saves the guest's writes before it
    //  protects the drive, because a protected disk is never saved.
    TEST_METHOD (DriveWriteProtectSwitch_PersistsPendingGuestWritesFirst)
    {
        ShellRig  rig;



        rig.WriteOneBit();
        rig.Dispatch (IDM_DISK_WRITEPROTECT1, "1");

        Assert::IsTrue  (rig.writes == std::vector<std::string> { kShellDiskPath }, L"the guest's write is saved");
        Assert::IsFalse (rig.GetImage()->IsDirty(), L"so none is unsaved");
        Assert::IsTrue  (rig.GetImage()->IsUserWriteProtected(), L"and the drive is protected");
    }


    //  A protect whose save fails is declined, so the next apply that sends
    //  the same value saves again.
    TEST_METHOD (DriveWriteProtect_AfterADeclinedProtect_ASecondApplyRetriesTheSave)
    {
        ShellRig  rig;



        rig.writeResult = HRESULT_FROM_WIN32 (ERROR_DISK_FULL);
        rig.WriteOneBit();
        rig.Dispatch (IDM_DISK_WRITEPROTECT1, "1");

        Assert::IsFalse (rig.GetImage()->IsUserWriteProtected(), L"a protect whose save fails is declined");

        rig.writeResult = S_OK;
        rig.Dispatch (IDM_DISK_WRITEPROTECT1, "1");

        Assert::AreEqual ((size_t) 2, rig.writes.size(), L"the second apply saves again");
        Assert::IsTrue   (rig.GetImage()->IsUserWriteProtected(), L"and protects the drive");
    }


    //  Behind live, under the flush hold and during a replay, a protect from
    //  Settings writes nothing and raises its notice, and the drive is
    //  unprotected.
    TEST_METHOD (BehindLive_AProtectFromSettingsChangesNothing)
    {
        for (bool isReplaying : { false, true })
        {
            ScopedNoticeCapture  notices;
            ShellRig             rig;



            rig.WriteOneBit();

            SetBehindLive (rig, isReplaying, true);
            rig.Dispatch (IDM_DISK_WRITEPROTECT1, "1");
            SetBehindLive (rig, isReplaying, false);

            Assert::IsTrue   (rig.writes.empty(), L"nothing is written");
            Assert::IsFalse  (rig.GetImage()->IsUserWriteProtected(), L"the drive is unprotected");
            Assert::AreEqual (1, ScopedNoticeCapture::s_count, L"one notice");
            Assert::AreEqual (std::wstring (L"Casso did not change write protection for drive 1, because the Wayback Machine was rewound "
                                            L"to the past when the change ran. Go live and try again."),
                              ScopedNoticeCapture::s_last, L"in the approved text");
        }
    }


    //  Settings sends both drives' values on every apply, so a value equal to
    //  the drive's setting raises no notice, behind live or not.
    TEST_METHOD (BehindLive_AnUnchangedWriteProtectValueRaisesNoNotice)
    {
        for (bool isReplaying : { false, true })
        {
            ScopedNoticeCapture  notices;
            ShellRig             rig;



            rig.WriteOneBit();

            SetBehindLive (rig, isReplaying, true);
            rig.Dispatch (IDM_DISK_WRITEPROTECT1, "0");
            SetBehindLive (rig, isReplaying, false);

            Assert::IsTrue   (rig.writes.empty(), L"nothing is written");
            Assert::IsFalse  (rig.GetImage()->IsUserWriteProtected(), L"the drive is unprotected");
            Assert::AreEqual (0, ScopedNoticeCapture::s_count, L"and there is no notice");
        }
    }


private:

    //  The store's notices for the span of a test, and the last one's text.
    struct ScopedNoticeCapture
    {
        static inline int           s_count = 0;
        static inline std::wstring  s_last;

        static void  Capture (const wchar_t * message) { s_count++; s_last = (message != nullptr) ? message : L""; }

        ScopedNoticeCapture()  { s_count = 0; s_last.clear(); SetNotifyFunction (Capture); }
        ~ScopedNoticeCapture() { SetNotifyFunction (nullptr); }
    };


    //  Whether each notice of a shell goes to an infobar, in order.
    struct ScopedRouteCapture
    {
        static inline EmulatorShell      * s_shell = nullptr;
        static inline std::vector<bool>    s_isInfobar;

        static void  Capture (const wchar_t *) { s_isInfobar.push_back (s_shell->IsUnattended()); }

        ScopedRouteCapture()  { s_isInfobar.clear(); SetNotifyFunction (Capture); }
        ~ScopedRouteCapture() { SetNotifyFunction (nullptr); s_shell = nullptr; }
    };


    //  A queue whose work outlasts every wait for it to be idle.
    struct TimedOutQueue : public DeferredDiskIoQueue
    {
        HRESULT  WaitUntilIdle (DWORD) override { return HRESULT_FROM_WIN32 (ERROR_TIMEOUT); }
    };


    //  A state's disk whose file another program changed, and the question
    //  about it.
    static void MountWithAQuestion (ShellRig                & rig,
                                    const std::vector<Byte> & saved,
                                    int64_t                 & nowMs,
                                    uint64_t                & questionId,
                                    bool                    & isAsked,
                                    bool                      isShellAsking = false)
    {
        ImageIdentity  identity;



        //  Two sync bytes of the file differ from the state's.
        rig.file[0] = 0x96;
        rig.file[1] = 0x97;

        identity.recorded        = true;
        identity.stamp.sizeBytes = 1;

        if (isShellAsking)
        {
            rig.InstallChangeReporting();
        }
        else
        {
            rig.GetStore().SetAskSink ([&questionId, &isAsked] (int, int, const ChangePrompt & prompt)
            {
                questionId = prompt.questionId;
                isAsked    = true;
                return true;
            });
        }

        rig.GetStore().SetClock          ([&nowMs] { return nowMs; });
        rig.GetStore().SetIdentityReader ([] (const std::string &)
        {
            ImageIdentity  changed;



            changed.recorded        = true;
            changed.stamp.sizeBytes = 2;
            return changed;
        });

        AssertSucceeded (rig.GetStore().MountRestored (6, 0, kShellDiskPath, DiskFormat::Nib, saved, identity, false), L"MountRestored");

        nowMs += MountedImageState::kQuietPeriodMs;
        rig.GetStore().GetChangeMonitor().ApplyPendingReload();
    }


    //  A command that saves the disk in drive 1, for a client or the user.
    static void DispatchSave (ShellRig & rig, bool isUnattended)
    {
        EmulatorCommand  command;



        command.id           = IDM_DEBUG_VIEW;
        command.isUnattended = isUnattended;
        command.call         = [&rig] (IDebugCommandTarget &) { rig.GetStore().GetFlusher().Flush (6, 0, [] (HRESULT) {}); };

        rig.shell->DispatchCpuCommand (command);
    }


    //  A queue whose work does not run in a wait while it is stuck.
    struct StuckQueue : public DeferredDiskIoQueue
    {
        bool     isStuck = false;

        HRESULT  WaitUntil (const std::function<bool()> & isDone, DWORD timeoutMs) override
        {
            return isStuck ? HRESULT_FROM_WIN32 (ERROR_TIMEOUT) : DeferredDiskIoQueue::WaitUntil (isDone, timeoutMs);
        }
    };


    //  A rig whose disk's file has an identity. Every file written is in
    //  `saved`, and each question and report is counted.
    struct IdentitySink
    {
        std::map<std::string, std::vector<Byte>>  saved;
        ImageIdentity                             identity;
        bool                                      isFull  = false;
        int                                       asked   = 0;
        int                                       reports = 0;
    };


    struct IdentityRig : public IdentitySink, public ShellRig
    {
        IdentityRig()
        {
            identity.recorded        = true;
            identity.stamp.sizeBytes = 1;

            GetStore().SetRescueSink       ([] (const std::string &, std::string &) { return false; });
            GetStore().SetAskSink          ([this] (int, int, const ChangePrompt &) { asked++; return true; });
            GetStore().SetChangeReportSink ([this] (int, int, const ChangePrompt &) { reports++; });
            GetStore().SetIdentityReader   ([this] (const std::string & path)
            {
                ImageIdentity  copied;



                copied.recorded        = saved.contains (path);
                copied.stamp.sizeBytes = 3;

                return (path == kShellDiskPath) ? identity : copied;
            });
            GetStore().SetFlushSink ([this] (const std::string & path, const std::vector<Byte> & bytes)
            {
                if (!isFull)
                {
                    saved[path] = bytes;
                }

                return isFull ? HRESULT_FROM_WIN32 (ERROR_DISK_FULL) : S_OK;
            });

            AssertSucceeded (GetStore().MountRestored (6, 0, kShellDiskPath, DiskFormat::Nib, file, identity, false), L"MountRestored");
        }
    };


    //  The WM_CLOSE an exit posts to the absent window.
    static void DrainPostedCloses()
    {
        MSG  msg = {};



        while (PeekMessageW (&msg, nullptr, WM_CLOSE, WM_CLOSE, PM_REMOVE))
        {
        }
    }


    static constexpr uint64_t  kFrameCycles = 17'030;
    static constexpr int       kFrames      = 60;
    static constexpr int       kBudgetMb    = 16;


    static void RunFrames (ShellRig & rig)
    {
        int  i = 0;



        for (i = 0; i < kFrames; i++)
        {
            rig.shell->GetDebugger().GetHistory().RecordFrame();
            rig.shell->GetMachine().GetRunner().RunCycles (kFrameCycles);
        }
    }


    //  Starts history over a loop with no soft switch in it, and runs on.
    //  Returns a position in that history.
    static uint64_t StartHistory (ShellRig & rig)
    {
        static constexpr Word  kStart   = 0x0800;
        static constexpr Byte  kLoop[]  = { 0x4C, 0x00, 0x08 };   // JMP $0800

        MachineHost          & machine  = rig.shell->GetMachine();
        EmulatorCommand        options;
        uint64_t               before   = 0;
        size_t                 i        = 0;



        for (i = 0; i < sizeof (kLoop); i++)
        {
            machine.GetMemoryBus().WriteByte (static_cast<Word> (kStart + i), kLoop[i]);
        }

        machine.GetCpu()->SetPC (kStart);
        rig.shell->GetDebugger().PrepareFramebuffers();

        options.id   = IDM_DEBUG_REVERSE_OPTIONS;
        options.call = [] (IDebugCommandTarget & debug) { debug.ApplyReverseOptions (true, kBudgetMb); };
        rig.shell->DispatchCpuCommand (options);

        RunFrames (rig);
        before = machine.GetRunner().GetPosition();
        RunFrames (rig);

        return before;
    }


    //  Writes to the disk after a run of history, saves it, and moves back to
    //  before the write.
    static void StepBehindASavedWrite (ShellRig & rig)
    {
        ShellHistory  & history = rig.shell->GetDebugger().GetHistory();
        uint64_t        before  = StartHistory (rig);



        rig.WriteOneBit();
        AssertSucceeded (rig.GetStore().GetFlusher().FlushAll(), L"FlushAll after the write");
        RunFrames (rig);

        history.RunCommand (ReverseCommand::Seek, before);
        Assert::IsTrue (history.IsBehindLive(), L"the machine is behind live");
    }


    //  The rig's machine, with a disk too short to be one.
    static std::vector<Byte> BuildStateWithADamagedDisk (ShellRig & rig)
    {
        static constexpr size_t  kShortBytes = 16;

        std::vector<Byte>        bytes;
        MachineStateContents     contents;
        MachineStateError        error;
        SavedDisk                damaged;



        AssertSucceeded (MachineStateFile::Build (rig.shell->GetMachine(), bytes, error), L"Build");
        AssertSucceeded (MachineStateFile::Parse (bytes, contents, error), L"Parse");

        damaged.slot   = 6;
        damaged.image  = std::vector<Byte> (kShortBytes, Byte (0));
        contents.disks = { damaged };

        AssertSucceeded (MachineStateFile::Write (contents, bytes, error), L"Write");
        return bytes;
    }


    //  A path below a file, so an open of it always fails.
    static std::filesystem::path GetUnreadablePath()
    {
        wchar_t  module[MAX_PATH] = {};
        DWORD    length           = GetModuleFileNameW (nullptr, module, MAX_PATH);



        Assert::IsTrue (length > 0, L"the test host's path");
        return std::filesystem::path (module) / L"State.state";
    }


    //  Behind live, by the flush hold or by a replay.
    static void SetBehindLive (ShellRig & rig, bool isReplaying, bool isBehind)
    {
        if (isReplaying)
        {
            rig.GetStore().SetReplaying (isBehind);
        }
        else
        {
            rig.GetStore().SetFlushHold (isBehind);
        }
    }
};


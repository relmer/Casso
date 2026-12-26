#pragma once

#include "Pch.h"

#include "Assembler.h"
#include "Cpu.h"
#include "../EhmTestHelper.h"
#include "GuestRun.h"
#include "Core/TextEncoding.h"
#include "Machines/Apple2/Common/Disk2Controller.h"
#include "Machines/Apple2/Common/Dos33Skeleton.h"
#include "Machines/Apple2/Common/Dos33Volume.h"
#include "Machines/Apple2/Common/NibbleFormat.h"
#include "Shell/MachineHost.h"





////////////////////////////////////////////////////////////////////////////////
//
//  GuestSectorRig
//
//  A 6502 program that reads and writes sectors through the Disk II card in
//  slot 6, with no DOS. The machine must be powered on, with a disk in drive
//  1. The program is in memory at $6000 and its command table is at $7700.
//
//  The program is written for the tests from the published DOS 3.3 format:
//  address prologue D5 AA 96, 4-and-4 address values, data prologue D5 AA AD,
//  342 nibbles from the 64-entry nibble list, each value exclusive-ORed with
//  the one before it, and a checksum nibble. The list and the sector skew
//  below are from the same description. No code or table in it comes from
//  Casso's encoder or decoder.
//
//  Sectors are DOS 3.3 sector numbers, as in a .dsk file.
//
////////////////////////////////////////////////////////////////////////////////

class GuestSectorRig
{
public:
    static constexpr int     kSlot         = 6;
    static constexpr int     kDrive        = 0;
    static constexpr size_t  kSectorBytes  = NibbleFormat::kSectorByteSize;

    //  The most bytes a DOS 3.3 binary file has in one sector, after its
    //  four-byte address and length.
    static constexpr size_t  kOneSectorBinary = kSectorBytes - 4;
    static constexpr Word    kLoadAddress     = 0x6000;

    //  Ten revolutions a sector.
    static constexpr uint64_t  kSectorCap = 2'000'000ULL;

    struct Address
    {
        int  track  = 0;
        int  sector = 0;
    };


    explicit GuestSectorRig (MachineHost & host) : m_host (host)
    {
        const AssemblyResult &  program    = GetProgram();
        Disk2Controller *       controller = host.GetRefs().diskController;



        Assert::IsNotNull (controller, L"the machine has a Disk II card");

        Poke (kCodeAddress, program.bytes);

        for (size_t i = 0; i < std::size (kNibbles); i++)
        {
            Poke (static_cast<Word> (kEncodeTable + i),           { kNibbles[i] });
            Poke (static_cast<Word> (kDecodeTable + kNibbles[i]), { static_cast<Byte> (i) });
        }

        Poke (kHeadAddress,     { 0xD5, 0xAA, 0xAD });
        Poke (kTailAddress,     { 0xDE, 0xAA, 0xEB, 0xFF });
        Poke (kHalfTrackOfHead, { static_cast<Byte> (controller->GetLines().GetQuarterTrack() / 2) });

        host.GetCpu()->EnableTrace (0);
    }


    //  Reads sectors, and turns the drive off. A sector whose data checksum is
    //  wrong fails the test.
    std::vector<std::vector<Byte>>  Read (const std::vector<Address> & sectors)
    {
        std::vector<std::vector<Byte>>  read;



        StartCommands (kRead, sectors, false);
        RunToEnd      (sectors.size(), L"the guest reads the sectors");
        AssertNoReadErrors();

        for (size_t i = 0; i < sectors.size(); i++)
        {
            read.push_back (Peek (GetBuffer (i), kSectorBytes));
        }

        return read;
    }


    std::vector<Byte>  Read (int track, int sector)
    {
        return Read ({ Address { track, sector } })[0];
    }


    //  Writes every sector in which `after` differs from `before`, both in DOS
    //  3.3 sector order, and turns the drive off. Returns the sectors written.
    std::vector<Address>  WriteChanges (const std::vector<Byte> & before, const std::vector<Byte> & after)
    {
        std::vector<Address>  sectors = FindChanges (before, after);



        Assert::IsFalse (sectors.empty(), L"there is something to write");
        Assert::IsTrue  (sectors.size() <= kMostCommands, L"and it fits in the program's command table");

        for (size_t i = 0; i < sectors.size(); i++)
        {
            Poke (GetBuffer (i), GetSector (after, sectors[i]));
        }

        StartCommands (kWrite, sectors, false);
        RunToEnd      (sectors.size(), L"the guest writes the sectors");

        return sectors;
    }


    //  Starts a loop that writes `bytes` to one sector and never ends.
    void  StartWriteLoop (const Address & sector, const std::vector<Byte> & bytes)
    {
        Poke          (GetBuffer (0), bytes);
        StartCommands (kWrite, { sector }, true);
    }


    //  Starts a loop that reads one sector and compares every byte with both
    //  versions of it. It never ends.
    void  StartCompareLoop (const Address & sector, const std::vector<Byte> & oldBytes, const std::vector<Byte> & newBytes)
    {
        Poke          (kOldVersion, oldBytes);
        Poke          (kNewVersion, newBytes);
        StartCommands (kCompare, { sector }, true);
    }


    //  What the compare loop read since it started.
    bool  HasReadOld () const { return Peek (kSawOld);   }
    bool  HasReadNew () const { return Peek (kSawNew);   }
    bool  HasReadMix () const { return Peek (kSawMixed); }


    void  AssertNoReadErrors() const
    {
        Assert::AreEqual (0, static_cast<int> (Peek (kReadErrors)), L"every sector the guest read has a good checksum");
    }


    //  A binary file, found and read as DOS 3.3 does it: the catalog's first
    //  sector, the file's track and sector list, and then its data sectors.
    std::vector<Byte>  ReadBinary (const std::string & name)
    {
        std::vector<Byte>     catalog = Read (Dos33Skeleton::kVtocTrack, kCatalogSector);
        size_t                entry   = FindEntry (catalog, name);
        std::vector<Byte>     list    = Read (catalog[entry], catalog[entry + 1]);
        std::vector<Address>  sectors;
        std::vector<Byte>     file;
        size_t                length  = 0;



        for (size_t at = kFirstPair; at + 1 < list.size() && list[at] != 0; at += 2)
        {
            sectors.push_back ({ list[at], list[at + 1] });
        }

        Assert::IsFalse (sectors.empty(), L"the file has data sectors");

        for (const std::vector<Byte> & bytes : Read (sectors))
        {
            file.insert (file.end(), bytes.begin(), bytes.end());
        }

        length = file[2] | (file[3] << 8);
        Assert::AreEqual (static_cast<int> (kLoadAddress), file[0] | (file[1] << 8), L"the file has its load address");
        Assert::IsTrue   (length + 4 <= file.size(), L"and all of its bytes");

        return std::vector<Byte> (file.begin() + 4, file.begin() + 4 + length);
    }


    //  An empty DOS 3.3 disk, in DOS 3.3 sector order.
    static std::vector<Byte>  MakeEmptyDisk()
    {
        constexpr Byte  kVolumeNumber = 254;

        std::vector<Byte>  disk (NibbleFormat::kImageByteSize, 0);



        AssertSucceeded (Dos33Skeleton::Write (disk, kVolumeNumber));

        return disk;
    }


    //  `disk` with a binary file added.
    static std::vector<Byte>  AddBinary (const std::vector<Byte> & disk, const std::string & name, const std::vector<Byte> & bytes)
    {
        Dos33Volume        volume (disk);
        FilePayload        payload;
        std::vector<Byte>  edited;



        payload.type           = Dos33Volume::kTypeBinary;
        payload.loadAddress    = kLoadAddress;
        payload.hasLoadAddress = true;
        payload.bytes          = bytes;

        AssertSucceeded (volume.Write (FilePath::Parse (name), payload, edited));

        return edited;
    }


    //  A program for one sector, with bytes that differ from one seed to the
    //  next at every offset.
    static std::vector<Byte>  MakePattern (Byte seed)
    {
        constexpr size_t  kStep = 7;

        std::vector<Byte>  bytes (kOneSectorBinary, 0);



        for (size_t i = 0; i < bytes.size(); i++)
        {
            bytes[i] = static_cast<Byte> ((i * kStep + seed) & 0xFF);
        }

        return bytes;
    }


    static std::vector<Address>  FindChanges (const std::vector<Byte> & before, const std::vector<Byte> & after)
    {
        std::vector<Address>  sectors;



        Assert::AreEqual (before.size(), after.size());

        for (int index = 0; index < static_cast<int> (after.size() / kSectorBytes); index++)
        {
            Address  sector = { index / NibbleFormat::kSectorsPerTrack, index % NibbleFormat::kSectorsPerTrack };



            if (GetSector (before, sector) != GetSector (after, sector))
            {
                sectors.push_back (sector);
            }
        }

        return sectors;
    }


    static std::vector<Byte>  GetSector (const std::vector<Byte> & disk, const Address & sector)
    {
        size_t  at = Dos33Skeleton::GetSectorOffset (sector.track, sector.sector);



        return std::vector<Byte> (disk.begin() + at, disk.begin() + at + kSectorBytes);
    }


private:
    using Assert = Microsoft::VisualStudio::CppUnitTestFramework::Assert;

    //  The program's commands: a command byte, a track, the sector number in
    //  the address field, and the page of its buffer.
    static constexpr Byte    kEnd          = 0;
    static constexpr Byte    kRead         = 1;
    static constexpr Byte    kWrite        = 2;
    static constexpr Byte    kCompare      = 3;
    static constexpr Byte    kLoop         = 4;
    static constexpr size_t  kCommandBytes = 4;
    static constexpr size_t  kMostCommands = 63;

    static constexpr Word  kFirstBuffer     = 0x1000;
    static constexpr Word  kOldVersion      = 0x5E00;
    static constexpr Word  kNewVersion      = 0x5F00;
    static constexpr Word  kCodeAddress     = 0x6000;
    static constexpr Word  kHeadAddress     = 0x70A7;
    static constexpr Word  kTailAddress     = 0x72FC;
    static constexpr Word  kDecodeTable     = 0x7500;
    static constexpr Word  kEncodeTable     = 0x7600;
    static constexpr Word  kCommandTable    = 0x7700;
    static constexpr Word  kDone            = 0x7800;
    static constexpr Word  kReadErrors      = 0x7801;
    static constexpr Word  kSawOld          = 0x7802;
    static constexpr Word  kSawNew          = 0x7803;
    static constexpr Word  kSawMixed        = 0x7804;
    static constexpr Word  kWriteProtected  = 0x7805;
    static constexpr Word  kHalfTrackOfHead = 0x7806;

    //  A DOS 3.3 catalog sector.
    static constexpr int     kCatalogSector = 15;
    static constexpr size_t  kFirstEntry    = 0x0B;
    static constexpr size_t  kEntryBytes    = 0x23;
    static constexpr size_t  kEntryName     = 0x03;
    static constexpr size_t  kNameBytes     = 30;
    static constexpr size_t  kFirstPair     = 0x0C;
    static constexpr Byte    kDeletedFile   = 0xFF;

    //  The 6-and-2 nibbles, in value order.
    static constexpr Byte  kNibbles[] =
    {
        0x96, 0x97, 0x9A, 0x9B, 0x9D, 0x9E, 0x9F, 0xA6,
        0xA7, 0xAB, 0xAC, 0xAD, 0xAE, 0xAF, 0xB2, 0xB3,
        0xB4, 0xB5, 0xB6, 0xB7, 0xB9, 0xBA, 0xBB, 0xBC,
        0xBD, 0xBE, 0xBF, 0xCB, 0xCD, 0xCE, 0xCF, 0xD3,
        0xD6, 0xD7, 0xD9, 0xDA, 0xDB, 0xDC, 0xDD, 0xDE,
        0xDF, 0xE5, 0xE6, 0xE7, 0xE9, 0xEA, 0xEB, 0xEC,
        0xED, 0xEE, 0xEF, 0xF2, 0xF3, 0xF4, 0xF5, 0xF6,
        0xF7, 0xF9, 0xFA, 0xFB, 0xFC, 0xFD, 0xFE, 0xFF,
    };

    //  The number in the address field of each DOS 3.3 sector.
    static constexpr Byte  kSkew[] =
    {
        0x0, 0xD, 0xB, 0x9, 0x7, 0x5, 0x3, 0x1,
        0xE, 0xC, 0xA, 0x8, 0x6, 0x4, 0x2, 0xF,
    };


    //  BURST is on one page, since a branch to another page takes a cycle
    //  more. Its comments are the cycles of each instruction: 40 from one self-sync
    //  nibble to the next, and 32 between the others.
    static constexpr char  kSource[] = R"(
                    .org $6000
        PHOFF   = $C080
        PHON    = $C081
        MOTOFF  = $C088
        MOTON   = $C089
        DRV1    = $C08A
        Q6L     = $C08C
        Q6H     = $C08D
        Q7L     = $C08E
        Q7H     = $C08F
        OLDVER  = $5E00
        NEWVER  = $5F00
        HEADTOP = $7000
        RAWTWO  = $70AA
        RAWSIX  = $7100
        TAILTOP = $7200
        TWOS    = $7300
        SIXES   = $7400
        DECODE  = $7500
        ENCODE  = $7600
        CMDS    = $7700
        DONE    = $7800
        ERRORS  = $7801
        SAWOLD  = $7802
        SAWNEW  = $7803
        SAWMIX  = $7804
        WPROT   = $7805
        HALFTRK = $7806
        ADDRESS = $7808
        BUF     = $06
        PTR     = $08
        PREV    = $0A
        ODD     = $0B
        CMDX    = $0C
        CMD     = $0D
        TRK     = $0E
        SECT    = $0F
        WANT    = $10
        CHECK   = $11
        FIRST   = $12
        NOTOLD  = $13
        NOTNEW  = $14
        entry:
                    jmp start

                    ; writes a data field, right after its address field
        burst:
                    lda Q6H,x
                    lda Q7L,x
                    bpl ready
                    lda Q6L,x
                    inc WPROT
                    rts
        ready:
                    lda #$FF
                    sta Q7H,x
                    cmp Q6L,x           ; 4
                    ldy #4              ; 2
                    nop                 ; 26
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
                    jmp sync            ; 3
        sync:
                    sta Q6H,x           ; 5
                    cmp Q6L,x           ; 4
                    nop                 ; 26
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
                    dey                 ; 2
                    bne sync            ; 3
                    ldy #$A8            ; 2
                    lda FIRST           ; 3
                    sta Q6H,x           ; 5
                    cmp Q6L,x           ; 4
                    nop                 ; 16
                    nop
                    nop
                    nop
                    nop
                    nop
                    nop
                    nop
                    jmp head            ; 3
        head:
                    lda HEADTOP,y       ; 4
                    sta Q6H,x           ; 5
                    cmp Q6L,x           ; 4
                    iny                 ; 2
                    nop                 ; 14
                    nop
                    nop
                    nop
                    nop
                    nop
                    nop
                    bne head            ; 3
                    lda (PTR),y         ; 5
                    sta Q6H,x           ; 5
                    cmp Q6L,x           ; 4
                    iny                 ; 2
                    nop                 ; 14
                    nop
                    nop
                    nop
                    nop
                    nop
                    nop
                    jmp body            ; 3
        body:
                    lda RAWSIX,y        ; 4
                    sta Q6H,x           ; 5
                    cmp Q6L,x           ; 4
                    iny                 ; 2
                    nop                 ; 14
                    nop
                    nop
                    nop
                    nop
                    nop
                    nop
                    bne body            ; 3
                    ldy #$FC            ; 2
                    lda CHECK           ; 3
                    sta Q6H,x           ; 5
                    cmp Q6L,x           ; 4
                    nop                 ; 16
                    nop
                    nop
                    nop
                    nop
                    nop
                    nop
                    nop
                    jmp tail            ; 3
        tail:
                    lda TAILTOP,y       ; 4
                    sta Q6H,x           ; 5
                    cmp Q6L,x           ; 4
                    iny                 ; 2
                    nop                 ; 14
                    nop
                    nop
                    nop
                    nop
                    nop
                    nop
                    bne tail            ; 3
                    lda Q7L,x
                    lda Q6L,x
                    rts
        burstend:

        start:
                    sei
                    cld
                    ldx #$FF
                    txs
                    lda #0
                    sta CMDX
                    sta BUF
                    lda #<RAWSIX
                    sta PTR
                    lda #>RAWSIX
                    sta PTR+1
                    lda #$D5
                    sta FIRST
                    ldx #$60
                    lda Q7L,x
                    lda Q6L,x
                    lda DRV1,x
                    lda MOTON,x

                    ; the boot ROM ends with phase 0 on, and a step is the pull
                    ; of one phase alone
                    lda PHOFF,x
                    lda PHOFF+2,x
                    lda PHOFF+4,x
                    lda PHOFF+6,x

        next:
                    ldy CMDX
                    lda CMDS,y
                    beq finish
                    cmp #4
                    beq again
                    sta CMD
                    lda CMDS+1,y
                    sta TRK
                    lda CMDS+2,y
                    sta SECT
                    lda CMDS+3,y
                    sta BUF+1
                    tya
                    clc
                    adc #4
                    sta CMDX
                    jsr seek
                    lda CMD
                    cmp #2
                    beq store
                    jsr read
                    lda CMD
                    cmp #3
                    bne next
                    jsr compare
                    jmp next
        store:
                    jsr encode
                    jsr find
                    jsr burst
                    jmp next
        again:
                    lda #0
                    sta CMDX
                    beq next
        finish:
                    lda MOTOFF,x
                    inc DONE
        halt:
                    jmp halt

                    ; the emulated head moves at once, so a step is short
        seek:
                    lda TRK
                    asl a
                    sta WANT
        step:
                    lda HALFTRK
                    cmp WANT
                    beq seekend
                    bcs outward
                    inc HALFTRK
                    jmp magnet
        outward:
                    dec HALFTRK
        magnet:
                    lda HALFTRK
                    and #3
                    asl a
                    ora #$60
                    tay
                    lda PHON,y
                    ldx #0
        settle:
                    dex
                    bne settle
                    lda PHOFF,y
                    jmp step
        seekend:
                    ldx #$60
                    rts

                    ; returns just past the address field of SECT on TRK
        find:
                    lda Q6L,x
                    bpl find
        find1:
                    cmp #$D5
                    bne find
        find2:
                    lda Q6L,x
                    bpl find2
                    cmp #$AA
                    bne find1
        find3:
                    lda Q6L,x
                    bpl find3
                    cmp #$96
                    bne find1
                    ldy #3
        find4:
                    lda Q6L,x
                    bpl find4
                    sec
                    rol a
                    sta ODD
        find5:
                    lda Q6L,x
                    bpl find5
                    and ODD
                    sta ADDRESS,y
                    dey
                    bpl find4
                    lda ADDRESS+2
                    cmp TRK
                    bne find
                    lda ADDRESS+1
                    cmp SECT
                    bne find
        find6:
                    lda Q6L,x
                    bpl find6
                    cmp #$DE
                    bne find
        find7:
                    lda Q6L,x
                    bpl find7
                    cmp #$AA
                    bne find
                    rts

        read:
                    jsr find
        read1:
                    lda Q6L,x
                    bpl read1
        read2:
                    cmp #$D5
                    bne read1
        read3:
                    lda Q6L,x
                    bpl read3
                    cmp #$AA
                    bne read2
        read4:
                    lda Q6L,x
                    bpl read4
                    cmp #$AD
                    bne read
                    ldy #0
        read5:
                    lda Q6L,x
                    bpl read5
                    sta RAWTWO,y
                    iny
                    cpy #86
                    bne read5
                    ldy #0
        read6:
                    lda Q6L,x
                    bpl read6
                    sta RAWSIX,y
                    iny
                    bne read6
        read7:
                    lda Q6L,x
                    bpl read7
                    sta CHECK

                    lda #0
                    sta PREV
                    ldy #0
        read8:
                    ldx RAWTWO,y
                    lda DECODE,x
                    eor PREV
                    sta PREV
                    sta TWOS,y
                    iny
                    cpy #86
                    bne read8
                    ldy #0
        read9:
                    ldx RAWSIX,y
                    lda DECODE,x
                    eor PREV
                    sta PREV
                    sta SIXES,y
                    iny
                    bne read9
                    ldx CHECK
                    lda DECODE,x
                    ldx #$60
                    cmp PREV
                    beq readgood
                    inc ERRORS
                    jmp read
        readgood:
                    ldy #0
                    ldx #0
        read10:
                    lda SIXES,y
                    lsr TWOS,x
                    rol a
                    lsr TWOS,x
                    rol a
                    sta (BUF),y
                    inx
                    cpx #86
                    bne read11
                    ldx #0
        read11:
                    iny
                    bne read10
                    ldx #$60
                    rts

                    ; the nibbles of the buffer's data field
        encode:
                    lda #0
                    ldy #85
        enc1:
                    sta TWOS,y
                    dey
                    bpl enc1
                    ldy #255
                    ldx #83
        enc2:
                    lda (BUF),y
                    lsr a
                    rol TWOS,x
                    lsr a
                    rol TWOS,x
                    sta SIXES,y
                    dex
                    bpl enc3
                    ldx #85
        enc3:
                    dey
                    cpy #$FF
                    bne enc2
                    iny
                    sty PREV
        enc4:
                    lda TWOS,y
                    pha
                    eor PREV
                    tax
                    lda ENCODE,x
                    sta RAWTWO,y
                    pla
                    sta PREV
                    iny
                    cpy #86
                    bne enc4
                    ldy #0
        enc5:
                    lda SIXES,y
                    pha
                    eor PREV
                    tax
                    lda ENCODE,x
                    sta RAWSIX,y
                    pla
                    sta PREV
                    iny
                    bne enc5
                    ldx PREV
                    lda ENCODE,x
                    sta CHECK
                    ldx #$60
                    rts

        compare:
                    ldy #0
                    sty NOTOLD
                    sty NOTNEW
        comp1:
                    lda (BUF),y
                    cmp OLDVER,y
                    beq comp2
                    ldx #1
                    stx NOTOLD
        comp2:
                    cmp NEWVER,y
                    beq comp3
                    ldx #1
                    stx NOTNEW
        comp3:
                    iny
                    bne comp1
                    ldx #$60
                    lda NOTOLD
                    bne comp4
                    lda #1
                    sta SAWOLD
                    rts
        comp4:
                    lda NOTNEW
                    bne comp5
                    lda #1
                    sta SAWNEW
                    rts
        comp5:
                    lda #1
                    sta SAWMIX
                    rts
    )";


    static const AssemblyResult &  GetProgram()
    {
        static const AssemblyResult  s_program = Assemble();



        return s_program;
    }


    static AssemblyResult  Assemble()
    {
        constexpr size_t  kPageBytes = 256;

        Cpu             cpu;
        Assembler       assembler (cpu.GetInstructionSet());
        AssemblyResult  program   = assembler.Assemble (kSource);



        Assert::IsTrue   (program.success, program.errors.empty() ? L"the program assembles" : TextEncoding::NarrowToWide (std::format ("line {}: {}", program.errors[0].lineNumber, program.errors[0].message)).c_str());
        Assert::AreEqual (kCodeAddress, program.startAddress);
        Assert::IsTrue   (program.symbols.at ("burstend") <= kCodeAddress + kPageBytes, L"the timed loops are on one page");
        Assert::IsTrue   (kCodeAddress + program.bytes.size() <= (kHeadAddress & 0xFF00), L"the program ends before its buffers");

        return program;
    }


    static size_t  FindEntry (const std::vector<Byte> & catalog, const std::string & name)
    {
        std::string  wanted = name;
        size_t       found  = 0;



        wanted.resize (kNameBytes, ' ');

        for (size_t entry = kFirstEntry; found == 0 && entry + kEntryBytes <= catalog.size(); entry += kEntryBytes)
        {
            std::string  text;



            for (size_t i = 0; i < kNameBytes; i++)
            {
                text.push_back (static_cast<char> (catalog[entry + kEntryName + i] & 0x7F));
            }

            found = (catalog[entry] != 0 && catalog[entry] != kDeletedFile && text == wanted) ? entry : 0;
        }

        Assert::IsTrue (found != 0, L"the catalog the guest read has the file");

        return found;
    }


    static Word  GetBuffer (size_t command)
    {
        return static_cast<Word> (kFirstBuffer + command * kSectorBytes);
    }


    void  StartCommands (Byte command, const std::vector<Address> & sectors, bool isLoop)
    {
        std::vector<Byte>  table;



        Assert::IsTrue (sectors.size() <= kMostCommands, L"the commands fit in the table");

        for (size_t i = 0; i < sectors.size(); i++)
        {
            table.insert (table.end(), { command, static_cast<Byte> (sectors[i].track), kSkew[sectors[i].sector], static_cast<Byte> (GetBuffer (i) / kSectorBytes) });
        }

        table.push_back (isLoop ? kLoop : kEnd);

        Poke (kCommandTable, table);
        Poke (kDone,         { 0, 0, 0, 0, 0, 0 });

        m_host.GetCpu()->SetPC (kCodeAddress);
    }


    void  RunToEnd (size_t sectors, const std::wstring & what)
    {
        GuestRun::RunUntil (m_host, [this] () { return Peek (kDone) != 0; }, kSectorCap * sectors, what);

        Assert::AreEqual (0, static_cast<int> (Peek (kWriteProtected)), L"the disk is not write-protected");
    }


    Byte  Peek (Word address) const
    {
        return m_host.GetMemoryBus().ReadByte (address);
    }


    std::vector<Byte>  Peek (Word address, size_t length) const
    {
        std::vector<Byte>  bytes;



        for (size_t i = 0; i < length; i++)
        {
            bytes.push_back (Peek (static_cast<Word> (address + i)));
        }

        return bytes;
    }


    void  Poke (Word address, const std::vector<Byte> & bytes)
    {
        for (size_t i = 0; i < bytes.size(); i++)
        {
            m_host.GetMemoryBus().WriteByte (static_cast<Word> (address + i), bytes[i]);
        }
    }


    MachineHost &  m_host;
};

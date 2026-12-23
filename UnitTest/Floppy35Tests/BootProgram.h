#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  BootProgram
//
//  A 6502 program for a boot disk with no operating system on it. Each call
//  adds one step: a block read or write through a slot's ProDOS block driver,
//  a SmartPort CONTROL call, or a sector read through the Disk II firmware.
//  Finish adds the end, which writes a marker and then loops. The loop reads
//  the keyboard: the drives' clock advances only when the Apple reads I/O or
//  writes memory, so with a jump alone a motor never stops.
//
//  Without another origin, the program is at $0801, where the Disk II ROM and
//  every block device's firmware start a boot sector or block 0. MakeBootDisk
//  makes the disk for one of those. For a program that BlockBootBuilder or
//  DirectBootBuilder loads from the disk, pass its load address.
//
//  A driver or SmartPort error writes $FF to the failure byte and the error
//  code after it, and the program stops there with no marker.
//
////////////////////////////////////////////////////////////////////////////////

class BootProgram
{
public:

    static constexpr Word  kBootOrigin     = 0x0801;
    static constexpr Word  kMarkerAddress  = 0x0A00;
    static constexpr Word  kFailureAddress = 0x0A01;
    static constexpr Word  kErrorAddress   = 0x0A02;
    static constexpr Byte  kMarker         = 0x5A;
    static constexpr Byte  kFailed         = 0xFF;

    //  ProDOS's block driver commands.
    static constexpr Byte  kReadBlock  = 0x01;
    static constexpr Byte  kWriteBlock = 0x02;

    //  The SmartPort control code that ejects a 3.5-inch disk.
    static constexpr Byte  kEjectCode = 0x04;


    explicit BootProgram (Word origin = kBootOrigin)
        : m_origin (origin)
    {
        Emit ({ 0x4C, Low (GetIdleAddress() + kIdleBytes), High (GetIdleAddress() + kIdleBytes) });     //  JMP the first step

        Assert::AreEqual ((size_t) (GetFailAddress() - m_origin), m_code.size());
        Emit ({ 0x8D, Low (kErrorAddress),   High (kErrorAddress) });                 //  fail:  STA error
        Emit ({ 0xA9, kFailed });                                                     //         LDA #$FF
        Emit ({ 0x8D, Low (kFailureAddress), High (kFailureAddress) });               //         STA failure

        Assert::AreEqual ((size_t) (GetIdleAddress() - m_origin), m_code.size());
        Emit ({ 0xAD, 0x00, 0xC0 });                                                  //  idle:  LDA KBD
        Emit ({ 0x4C, Low (GetIdleAddress()), High (GetIdleAddress()) });             //         JMP idle

        //  The power-on fill is in these bytes until the program clears them.
        Emit ({ 0xA9, 0x00 });
        Emit ({ 0x8D, Low (kMarkerAddress),  High (kMarkerAddress) });
        Emit ({ 0x8D, Low (kFailureAddress), High (kFailureAddress) });
        Emit ({ 0x8D, Low (kErrorAddress),   High (kErrorAddress) });
    }


    //  Reads or writes `count` blocks from `firstBlock` through the driver of
    //  the firmware in `slot`. `buffer` begins a page.
    void  TransferBlocks (Byte command, int slot, Byte unit, Word firstBlock, Byte count, Word buffer)
    {
        constexpr Word  kCommand    = 0x42;
        constexpr Word  kUnit       = 0x43;
        constexpr Word  kBufferLow  = 0x44;
        constexpr Word  kBufferHigh = 0x45;
        constexpr Word  kBlockLow   = 0x46;
        constexpr Word  kBlockHigh  = 0x47;

        Word  loop = 0;
        Word  call = 0;



        Assert::AreEqual<int> (0, Low (buffer), L"the buffer begins a page");

        Emit ({ 0xA9, count,             0x8D, Low (kLeftAddress),       High (kLeftAddress) });          //        LDA #count   / STA left
        Emit ({ 0xA9, High (buffer),     0x8D, Low (kPageAddress),       High (kPageAddress) });          //        LDA #page    / STA page
        Emit ({ 0xA9, Low (firstBlock),  0x8D, Low (kBlockAddress),      High (kBlockAddress) });         //        LDA #block   / STA block
        Emit ({ 0xA9, High (firstBlock), 0x8D, Low (kBlockAddress + 1),  High (kBlockAddress + 1) });

        loop = GetAddress();
        Emit ({ 0xA9, command,                                          0x85, (Byte) kCommand });         //  loop: LDA #command / STA $42
        Emit ({ 0xA9, unit,                                             0x85, (Byte) kUnit });            //        LDA #unit    / STA $43
        Emit ({ 0xA9, 0x00,                                             0x85, (Byte) kBufferLow });       //        LDA #$00     / STA $44
        Emit ({ 0xAD, Low (kPageAddress),      High (kPageAddress),      0x85, (Byte) kBufferHigh });      //        LDA page     / STA $45
        Emit ({ 0xAD, Low (kBlockAddress),     High (kBlockAddress),     0x85, (Byte) kBlockLow });        //        LDA block    / STA $46
        Emit ({ 0xAD, Low (kBlockAddress + 1), High (kBlockAddress + 1), 0x85, (Byte) kBlockHigh });

        //  The driver's entry is $Cn00 plus the byte at $CnFF.
        call = (Word) (GetAddress() + 6);
        Emit ({ 0xAD, 0xFF, GetSlotPage (slot),  0x8D, Low (call + 1), High (call + 1) });                //        LDA $CnFF    / STA call + 1
        Emit ({ 0x20, 0x00, GetSlotPage (slot) });                                                        //  call: JSR $Cnxx
        EmitErrorCheck();

        Emit ({ 0xEE, Low (kPageAddress),  High (kPageAddress) });                                        //        INC page
        Emit ({ 0xEE, Low (kPageAddress),  High (kPageAddress) });                                        //        INC page
        Emit ({ 0xEE, Low (kBlockAddress), High (kBlockAddress), 0xD0, 0x03 });                           //        INC block    / BNE next
        Emit ({ 0xEE, Low (kBlockAddress + 1), High (kBlockAddress + 1) });
        Emit ({ 0xCE, Low (kLeftAddress),  High (kLeftAddress),  0xF0, 0x03 });                           //  next: DEC left     / BEQ end
        Emit ({ 0x4C, Low (loop),          High (loop) });                                                //        JMP loop
    }


    //  A SmartPort CONTROL call with an empty control list. The SmartPort's
    //  entry is three bytes after the block driver's.
    void  Control (int slot, Byte unit, Byte code)
    {
        constexpr Byte  kControlCommand = 0x04;
        constexpr Byte  kParamCount     = 0x03;

        Word  call   = (Word) (GetAddress() + 9);
        Word  params = (Word) (call + 6 + kErrorCheckBytes + 3);
        Word  list   = (Word) (params + 5);



        Emit ({ 0xAD, 0xFF, GetSlotPage (slot), 0x18, 0x69, 0x03, 0x8D, Low (call + 1), High (call + 1) });     //        LDA $CnFF / CLC / ADC #3 / STA call + 1
        Emit ({ 0x20, 0x00, GetSlotPage (slot), kControlCommand, Low (params), High (params) });                //  call: JSR $Cnxx, with the command and its parameters
        EmitErrorCheck();
        Emit ({ 0x4C, Low (list + 2), High (list + 2) });                                                       //        JMP past the parameters
        Emit ({ kParamCount, unit, Low (list), High (list), code });
        Emit ({ 0x00, 0x00 });
    }


    //  Reads one sector through the Disk II firmware in `slot`, with the head
    //  already on `track`. The firmware reads one sector and then jumps to
    //  $0801, so the program's first instruction is changed to a jump to the
    //  step after this one.
    void  ReadDisk2Sector (int slot, int drive, Byte track, Byte sector, Word buffer)
    {
        constexpr Byte  kReadEntry    = 0x5C;
        constexpr Word  kMotorOn      = 0xC089;
        constexpr Word  kDriveOne     = 0xC08A;
        constexpr Word  kSectorsToGet = 0x0800;
        constexpr Word  kDestination  = 0x26;
        constexpr Word  kSector       = 0x3D;
        constexpr Word  kTrack        = 0x41;
        constexpr Word  kAfter        = 42;      //  from this step's first byte to the next step

        Word  switches = (Word) (slot << 4);
        Word  after    = (Word) (GetAddress() + kAfter);



        Assert::AreEqual (kBootOrigin, m_origin, L"the firmware's jump is to $0801");
        Assert::AreEqual<int> (0, Low (buffer),  L"the buffer begins a page");

        Emit ({ 0xAD, Low (kDriveOne + drive + switches), High (kDriveOne) });       //  LDA $C08A,slot
        Emit ({ 0xAD, Low (kMotorOn + switches),          High (kMotorOn) });        //  LDA $C089,slot
        Emit ({ 0xA9, Low (after),   0x8D, Low (m_origin + 1), High (m_origin + 1) });
        Emit ({ 0xA9, High (after),  0x8D, Low (m_origin + 2), High (m_origin + 2) });
        Emit ({ 0xA2, (Byte) switches });                                            //  LDX #slot * 16
        Emit ({ 0xA9, 0x00,          0x85, (Byte) kDestination });
        Emit ({ 0xA9, High (buffer), 0x85, (Byte) (kDestination + 1) });
        Emit ({ 0xA9, track,         0x85, (Byte) kTrack });
        Emit ({ 0xA9, sector,        0x85, (Byte) kSector });
        Emit ({ 0xA9, (Byte) (sector + 1), 0x8D, Low (kSectorsToGet), High (kSectorsToGet) });
        Emit ({ 0x4C, kReadEntry, GetSlotPage (slot) });                             //  JMP $Cn5C

        Assert::AreEqual (after, GetAddress());
    }


    //  Adds instructions to the program.
    void  Emit (std::initializer_list<Byte> bytes)
    {
        m_code.insert (m_code.end(), bytes.begin(), bytes.end());
    }


    //  The program, with its end added.
    std::vector<Byte>  Finish (Byte marker = kMarker)
    {
        Emit ({ 0xA9, marker, 0x8D, Low (kMarkerAddress), High (kMarkerAddress) });
        Emit ({ 0x4C, Low (GetIdleAddress()), High (GetIdleAddress()) });

        return m_code;
    }


    //  The address of the next step.
    Word  GetAddress() const { return (Word) (m_origin + m_code.size()); }


    //  The loop the program is in after its end or a failure.
    Word  GetIdleAddress() const { return (Word) (m_origin + 11); }


    static bool  IsIdleAt (Word pc, Word idleAddress) { return pc >= idleAddress && pc < idleAddress + kIdleBytes; }


    //  An image of `bytes` bytes with a program at $0801 as its boot sector or
    //  block 0. The rest of the 512 bytes is a pattern.
    static std::vector<Byte>  MakeBootDisk (const std::vector<Byte> & program, size_t bytes)
    {
        constexpr size_t  kBlockBytes = 512;
        constexpr size_t  kStride     = 7;

        std::vector<Byte>  image (bytes, 0);



        Assert::IsTrue (program.size() < kBlockBytes, L"the program fits in block 0");

        for (size_t i = 0; i < kBlockBytes; i++)
        {
            image[i] = (Byte) (i * kStride + 1);
        }

        image[0] = 1;
        std::copy (program.begin(), program.end(), image.begin() + 1);

        return image;
    }


private:

    using Assert = Microsoft::VisualStudio::CppUnitTestFramework::Assert;

    //  TransferBlocks's variables.
    static constexpr Word  kLeftAddress  = 0x0A03;
    static constexpr Word  kPageAddress  = 0x0A04;
    static constexpr Word  kBlockAddress = 0x0A05;

    static constexpr Word  kErrorCheckBytes = 5;
    static constexpr Word  kIdleBytes       = 6;


    static Byte  Low         (int value) { return (Byte) (value & 0xFF); }
    static Byte  High        (int value) { return (Byte) (value >> 8); }
    static Byte  GetSlotPage (int slot)  { return (Byte) (0xC0 | slot); }

    Word  GetFailAddress() const { return (Word) (m_origin + 3); }


    //  The driver and the SmartPort return an error with the C flag set and its
    //  code in A.
    void  EmitErrorCheck()
    {
        Emit ({ 0x90, 0x03 });                                                //  BCC past the jump
        Emit ({ 0x4C, Low (GetFailAddress()), High (GetFailAddress()) });     //  JMP fail
    }


    Word               m_origin = kBootOrigin;
    std::vector<Byte>  m_code;
};

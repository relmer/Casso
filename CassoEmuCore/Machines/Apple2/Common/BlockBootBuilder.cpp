#include "Pch.h"

#include "Machines/Apple2/Common/BlockBootBuilder.h"





////////////////////////////////////////////////////////////////////////////////
//
//  The boot block, assembled.
//
//  The driver's parameters are ProDOS's: $42 the command, 1 to read; $43 the
//  unit, the slot times 16 for drive 1; $44-$45 the buffer; $46-$47 the
//  block. The driver's entry is written into the JMP at `call`, and the
//  payload's into the JMP at $0845. A read that fails ends in the monitor.
//
//      0800  01                  .byte 1
//      0801  86 43               STX $43        ; the unit: slot * 16
//      0803  8A                  TXA
//      0804  4A 4A 4A 4A         LSR / LSR / LSR / LSR
//      0808  09 C0               ORA #$C0
//      080A  8D 1A 08            STA $081A      ; -> LDA $CnFF
//      080D  8D 4A 08            STA $084A      ; -> JMP $Cnxx
//      0810  A9 01               LDA #$01
//      0812  85 42               STA $42        ; read
//      0814  A9 00               LDA #$00
//      0816  85 44               STA $44        ; whole pages only
//      0818  AD FF C0            LDA $C0FF      ; the driver's entry's low byte
//      081B  8D 49 08            STA $0849
//      081E  AD F1 08    loop    LDA page
//      0821  85 45               STA $45
//      0823  AD F2 08            LDA block
//      0826  85 46               STA $46
//      0828  AD F3 08            LDA block+1
//      082B  85 47               STA $47
//      082D  20 48 08            JSR call
//      0830  B0 19               BCS fail
//      0832  EE F1 08            INC page
//      0835  EE F1 08            INC page       ; 512 bytes
//      0838  EE F2 08            INC block
//      083B  D0 03               BNE next
//      083D  EE F3 08            INC block+1
//      0840  CE F0 08    next    DEC count
//      0843  D0 D9               BNE loop
//      0845  4C 00 00            JMP entry
//      0848  4C 00 00    call    JMP driver
//      084B  4C 69 FF    fail    JMP $FF69      ; the monitor
//
////////////////////////////////////////////////////////////////////////////////

static constexpr Byte  s_kBootBlock[] =
{
    0x01,
    0x86, 0x43,
    0x8A,
    0x4A, 0x4A, 0x4A, 0x4A,
    0x09, 0xC0,
    0x8D, 0x1A, 0x08,
    0x8D, 0x4A, 0x08,
    0xA9, 0x01,
    0x85, 0x42,
    0xA9, 0x00,
    0x85, 0x44,
    0xAD, 0xFF, 0xC0,
    0x8D, 0x49, 0x08,
    0xAD, 0xF1, 0x08,
    0x85, 0x45,
    0xAD, 0xF2, 0x08,
    0x85, 0x46,
    0xAD, 0xF3, 0x08,
    0x85, 0x47,
    0x20, 0x48, 0x08,
    0xB0, 0x19,
    0xEE, 0xF1, 0x08,
    0xEE, 0xF1, 0x08,
    0xEE, 0xF2, 0x08,
    0xD0, 0x03,
    0xEE, 0xF3, 0x08,
    0xCE, 0xF0, 0x08,
    0xD0, 0xD9,
    0x4C, 0x00, 0x00,
    0x4C, 0x00, 0x00,
    0x4C, 0x69, 0xFF,
};

static_assert (sizeof (s_kBootBlock) == 0x4E, "the listing above ends at $084D");





////////////////////////////////////////////////////////////////////////////////
//
//  BlockBootBuilder::Build
//
////////////////////////////////////////////////////////////////////////////////

HRESULT BlockBootBuilder::Build (const std::vector<Byte> & payload,
                                 const DirectBootSpec    & spec,
                                 size_t                    blocks,
                                 std::vector<Byte>       & outImage,
                                 std::string             & outRefusal)
{
    HRESULT            hr         = S_OK;
    size_t             count      = (payload.size() + kBlockSize - 1) / kBlockSize;
    size_t             end        = (size_t) spec.loadAddress + count * kBlockSize;
    bool               loadable   = false;
    std::vector<Byte>  image;



    outRefusal.clear();

    if ((spec.loadAddress & 0xFF) != 0 || spec.loadAddress < kLowestLoadAddress)
    {
        outRefusal = std::format ("The payload must load at a page from ${:04X}.", kLowestLoadAddress);
    }
    else if (payload.empty())
    {
        outRefusal = "The payload is empty.";
    }
    else if (end > kMemoryCeiling || count > 255)
    {
        outRefusal = std::format ("The payload doesn't fit below ${:04X}.", kMemoryCeiling);
    }
    else if (spec.entryAddress < spec.loadAddress || spec.entryAddress >= spec.loadAddress + payload.size())
    {
        outRefusal = "The entry is outside the payload.";
    }
    else if (count + 1 > blocks)
    {
        outRefusal = "The payload doesn't fit on the disk.";
    }

    loadable = outRefusal.empty();
    CBREx (loadable, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    image.assign (blocks * kBlockSize, 0);
    std::copy (std::begin (s_kBootBlock), std::end (s_kBootBlock), image.begin());

    image[kBlockCountOffset]     = (Byte) count;
    image[kLoadPageOffset]       = (Byte) (spec.loadAddress >> 8);
    image[kFirstBlockOffset]     = 1;
    image[kFirstBlockOffset + 1] = 0;
    image[kEntryLowOffset]       = (Byte) (spec.entryAddress & 0xFF);
    image[kEntryHighOffset]      = (Byte) (spec.entryAddress >> 8);

    std::copy (payload.begin(), payload.end(), image.begin() + kBlockSize);

    outImage = std::move (image);

Error:
    return hr;
}

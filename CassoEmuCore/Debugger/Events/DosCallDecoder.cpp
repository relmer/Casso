#include "Pch.h"

#include "Debugger/Events/DosCallDecoder.h"
#include "Shell/MachineHost.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DosCallDecoder::Seed
//
//  ProDOS takes its return address off the stack and has it in its global page
//  while a call is active. DOS's calls are found by their return addresses on
//  the stack, each just after a JSR to an entry point; the innermost of each
//  kind is taken.
//
////////////////////////////////////////////////////////////////////////////////

void DosCallDecoder::Seed (MachineHost & machine)
{
    constexpr Byte  kActiveBit = 0x80;
    constexpr int   kStackTop  = 0xFF;
    int             at         = 0;
    Word            returnPc   = 0;
    Word            target     = 0;



    m_mliReturn    = 0;
    m_fileReturn   = 0;
    m_sectorReturn = 0;
    m_sectorBlock  = 0;

    if (IsProDos (machine) && (Read (machine, kMliActive) & kActiveBit) != 0)
    {
        m_mliReturn = ReadWord (machine, kMliReturn);
    }

    if (!IsDos (machine))
    {
        return;
    }

    for (at = machine.GetCpu()->GetSP() + 1; at < kStackTop; at++)
    {
        returnPc = static_cast<Word> (ReadWord (machine, static_cast<Word> (kStackPage + at)) + 1);

        if (Read (machine, static_cast<Word> (returnPc - 3)) != kJsr)
        {
            continue;
        }

        target = ReadWord (machine, static_cast<Word> (returnPc - 2));

        if (target == kSectorEntry && m_sectorReturn == 0)
        {
            m_sectorReturn = returnPc;
            m_sectorBlock  = ReadWord (machine, kSectorBlockAt);
        }
        else if (IsFileEntry (target) && m_fileReturn == 0)
        {
            m_fileReturn = returnPc;
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DosCallDecoder::OnCall
//
////////////////////////////////////////////////////////////////////////////////

bool DosCallDecoder::OnCall (
    MachineHost  & machine,
    Word           target,
    Decoded      & outDecoded)
{
    const EmuCpu  & cpu      = *machine.GetCpu();
    Word            returnPc = 0;



    if (target != kMliEntry && target != kSectorEntry && !IsFileEntry (target))
    {
        return false;
    }

    returnPc   = static_cast<Word> (Read (machine, static_cast<Word> (kStackPage + static_cast<Byte> (cpu.GetSP() + 1))) |
                                   (Read (machine, static_cast<Word> (kStackPage + static_cast<Byte> (cpu.GetSP() + 2))) << 8));
    returnPc++;
    outDecoded = Decoded();

    if (target == kMliEntry && IsProDos (machine))
    {
        m_mliReturn = static_cast<Word> (returnPc + kMliInlineBytes);
        ReadProDosCall (machine, m_mliReturn, outDecoded);
    }
    else if (target == kSectorEntry && IsDos (machine))
    {
        m_sectorReturn = returnPc;
        m_sectorBlock  = static_cast<Word> (cpu.GetY() | (cpu.GetA() << 8));
        ReadSectorCall (machine, m_sectorBlock, outDecoded);
    }
    else if (IsFileEntry (target) && IsDos (machine))
    {
        m_fileReturn = returnPc;
        ReadFileCall (machine, outDecoded);
    }
    else
    {
        return false;
    }

    outDecoded.event.address = static_cast<Word> (returnPc - 3);

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DosCallDecoder::OnReturn
//
//  The call's number is read again from where the call was made, so a call
//  found by Seed has it too.
//
////////////////////////////////////////////////////////////////////////////////

bool DosCallDecoder::OnReturn (
    MachineHost  & machine,
    Word           pc,
    Decoded      & outDecoded)
{
    constexpr Byte  kCarry      = 0x01;
    constexpr Word  kFileError  = 0x0A;
    constexpr Word  kSectorErr  = 0x0D;
    const EmuCpu  & cpu         = *machine.GetCpu();
    bool            isFailed    = (cpu.GetCpu6502()->GetP() & kCarry) != 0;
    bool            isMli       = pc == m_mliReturn    && m_mliReturn    != 0;
    bool            isFile      = pc == m_fileReturn   && m_fileReturn   != 0;
    bool            isSector    = pc == m_sectorReturn && m_sectorReturn != 0;



    outDecoded = Decoded();

    if (isMli)
    {
        m_mliReturn = 0;
        ReadProDosCall (machine, pc, outDecoded);
        outDecoded.event.kind    = IoEventKind::ProDosError;
        outDecoded.event.address = static_cast<Word> (pc - kMliInlineBytes - 3);
        outDecoded.event.value   = cpu.GetA();
    }
    else if (isSector)
    {
        m_sectorReturn = 0;
        ReadSectorCall (machine, m_sectorBlock, outDecoded);
        outDecoded.event.kind    = IoEventKind::DosSectorError;
        outDecoded.event.address = static_cast<Word> (pc - 3);
        outDecoded.event.value   = Read (machine, static_cast<Word> (m_sectorBlock + kSectorErr));
    }
    else if (isFile)
    {
        m_fileReturn = 0;
        ReadFileCall (machine, outDecoded);
        outDecoded.event.kind    = IoEventKind::DosFileError;
        outDecoded.event.address = static_cast<Word> (pc - 3);
        outDecoded.event.value   = Read (machine, kFileParameters + kFileError);
    }

    outDecoded.text.clear();

    return isFailed && (isMli || isSector || isFile);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DosCallDecoder::ReadProDosCall
//
//  The call number and the parameter list's address are the three bytes before
//  the return address.
//
////////////////////////////////////////////////////////////////////////////////

void DosCallDecoder::ReadProDosCall (
    MachineHost  & machine,
    Word           returnPc,
    Decoded      & outDecoded)
{
    constexpr Byte  kHighBit = 0x80;
    Byte            call     = Read     (machine, static_cast<Word> (returnPc - kMliInlineBytes));
    Word            list     = ReadWord (machine, static_cast<Word> (returnPc - kMliInlineBytes + 1));
    Word            path     = 0;
    int             length   = 0;
    int             i        = 0;



    outDecoded.event.kind    = IoEventKind::ProDosCall;
    outDecoded.event.command = call;

    switch (call)
    {
    case 0xC0:
    case 0xC1:
    case 0xC2:
    case 0xC3:
    case 0xC4:
    case 0xC6:
    case 0xC8:
        path   = ReadWord (machine, static_cast<Word> (list + 1));
        length = std::min<int> (Read (machine, path), kMaxPath);

        for (i = 1; i <= length; i++)
        {
            outDecoded.text += static_cast<char> (Read (machine, static_cast<Word> (path + i)) & ~kHighBit);
        }

        break;

    case 0x80:
    case 0x81:
    case 0xCA:
    case 0xCB:
        outDecoded.event.reg   = Read     (machine, static_cast<Word> (list + 1));
        outDecoded.event.block = ReadWord (machine, static_cast<Word> (list + 4));
        break;

    case 0xCE:
    case 0xD0:
        outDecoded.event.reg   = Read     (machine, static_cast<Word> (list + 1));
        outDecoded.event.block = ReadWord (machine, static_cast<Word> (list + 2)) | (Read (machine, static_cast<Word> (list + 4)) << 16);
        break;

    case 0xC5:
    case 0xC9:
    case 0xCC:
    case 0xCD:
    case 0xCF:
    case 0xD1:
    case 0xD2:
    case 0xD3:
        outDecoded.event.reg = Read (machine, static_cast<Word> (list + 1));
        break;

    default:
        break;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DosCallDecoder::ReadFileCall
//
//  The file manager's parameter list is at a fixed address in a 48K DOS 3.3.
//  The calls that take a file's name have its drive in the list too, and a
//  read or write of a range has its length.
//
////////////////////////////////////////////////////////////////////////////////

void DosCallDecoder::ReadFileCall (
    MachineHost  & machine,
    Decoded      & outDecoded)
{
    constexpr Byte  kHighBit    = 0x80;
    constexpr Byte  kRangeCall  = 2;
    constexpr Word  kSubcall    = 1;
    constexpr Word  kDrive      = 5;
    constexpr Word  kLength     = 6;
    constexpr Word  kNameAt     = 8;
    Byte            call        = Read (machine, kFileParameters);
    Word            name        = 0;
    int             i           = 0;



    outDecoded.event.kind    = IoEventKind::DosFileCall;
    outDecoded.event.command = call;

    switch (call)
    {
    case 0x01:
    case 0x05:
    case 0x07:
    case 0x08:
    case 0x09:
    case 0x0C:
        outDecoded.event.chip = Read     (machine, kFileParameters + kDrive);
        name                  = ReadWord (machine, kFileParameters + kNameAt);

        for (i = 0; i < kDosNameLength; i++)
        {
            outDecoded.text += static_cast<char> (Read (machine, static_cast<Word> (name + i)) & ~kHighBit);
        }

        outDecoded.text.erase (outDecoded.text.find_last_not_of (' ') + 1);
        break;

    case 0x06:
    case 0x0B:
        outDecoded.event.chip = Read (machine, kFileParameters + kDrive);
        break;

    case 0x03:
    case 0x04:
        outDecoded.event.reg   = Read (machine, kFileParameters + kSubcall);
        outDecoded.event.block = (outDecoded.event.reg == kRangeCall) ? ReadWord (machine, kFileParameters + kLength) : 1;
        break;

    default:
        break;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DosCallDecoder::ReadSectorCall
//
////////////////////////////////////////////////////////////////////////////////

void DosCallDecoder::ReadSectorCall (
    MachineHost  & machine,
    Word           block,
    Decoded      & outDecoded)
{
    constexpr Word  kSlot      = 1;
    constexpr Word  kDrive     = 2;
    constexpr Word  kTrack     = 4;
    constexpr Word  kSector    = 5;
    constexpr Word  kCommand   = 0x0C;
    constexpr int   kSlotShift = 4;



    outDecoded.event.kind    = IoEventKind::DosSectorCall;
    outDecoded.event.slot    = static_cast<Byte> (Read (machine, static_cast<Word> (block + kSlot)) >> kSlotShift);
    outDecoded.event.chip    = Read (machine, static_cast<Word> (block + kDrive));
    outDecoded.event.reg     = Read (machine, static_cast<Word> (block + kTrack));
    outDecoded.event.lines   = Read (machine, static_cast<Word> (block + kSector));
    outDecoded.event.command = Read (machine, static_cast<Word> (block + kCommand));
}





////////////////////////////////////////////////////////////////////////////////
//
//  DosCallDecoder::IsProDos
//
//  Whether the MLI's entry point is there: the global page begins with a JMP.
//
////////////////////////////////////////////////////////////////////////////////

bool DosCallDecoder::IsProDos (MachineHost & machine)
{
    return Read (machine, kMliEntry) == kJmp;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DosCallDecoder::IsDos
//
//  Whether RWTS is there, by its first four bytes, which store the parameter
//  block's address.
//
////////////////////////////////////////////////////////////////////////////////

bool DosCallDecoder::IsDos (MachineHost & machine)
{
    static constexpr std::array<Byte, 4>  kRwtsStart = { 0x84, 0x48, 0x85, 0x49 };
    size_t                                i          = 0;
    bool                                  isDos      = true;



    for (i = 0; i < kRwtsStart.size(); i++)
    {
        isDos = isDos && Read (machine, static_cast<Word> (kSectorEntry + i)) == kRwtsStart[i];
    }

    return isDos;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DosCallDecoder::Read
//
//  A byte of the page mapped for reads. I/O and ROM with no page read as 0;
//  none of what the calls take is there.
//
////////////////////////////////////////////////////////////////////////////////

Byte DosCallDecoder::Read (MachineHost & machine, Word address)
{
    constexpr Word  kOffsetMask = 0xFF;
    const Byte    * page        = machine.GetMemoryBus().GetShadowReadPage (address);



    return (page != nullptr) ? page[address & kOffsetMask] : 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DosCallDecoder::ReadWord
//
////////////////////////////////////////////////////////////////////////////////

Word DosCallDecoder::ReadWord (MachineHost & machine, Word address)
{
    return static_cast<Word> (Read (machine, address) | (Read (machine, static_cast<Word> (address + 1)) << 8));
}

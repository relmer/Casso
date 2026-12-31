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
    Word            lastFile   = m_fileReturn;
    Range           lastRange  = m_fileRange;



    m_fileRange    = {};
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
            m_fileRange  = (returnPc == lastFile) ? lastRange : Range();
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
        ReadRange      (machine, GetProDosRange (machine, m_mliReturn, false), outDecoded.data);
    }
    else if (target == kSectorEntry && IsDos (machine))
    {
        m_sectorReturn = returnPc;
        m_sectorBlock  = static_cast<Word> (cpu.GetY() | (cpu.GetA() << 8));
        ReadSectorCall (machine, m_sectorBlock, outDecoded);
        ReadRange      (machine, GetSectorRange (machine, m_sectorBlock, false), outDecoded.data);
    }
    else if (IsFileEntry (target) && IsDos (machine))
    {
        m_fileReturn = returnPc;
        m_fileRange  = GetFileRange (machine, true);
        ReadFileCall (machine, outDecoded);
        ReadRange    (machine, GetFileRange (machine, false), outDecoded.data);
    }
    else
    {
        return false;
    }

    outDecoded.event.address  = static_cast<Word> (returnPc - 3);
    outDecoded.event.turnedOn = FindCaller (machine, outDecoded.event.address);

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DosCallDecoder::FindCaller
//
//  For a call that DOS or BASIC.SYSTEM makes, the JSR a program below them
//  called them by: the first one on the stack from outside their memory. 0
//  for a call that a program makes itself, or with no such JSR.
//
////////////////////////////////////////////////////////////////////////////////

Word DosCallDecoder::FindCaller (MachineHost & machine, Word address)
{
    constexpr Word  kFirstResident = 0x9600;
    constexpr Word  kLastResident  = 0xBFFF;
    constexpr int   kStackTop      = 0xFF;
    constexpr int   kReturnBytes   = 2;
    constexpr Word  kFromReturn    = 2;     // a JSR's address is this far before the one it pushes
    auto            isResident     = [] (Word at) { return at >= kFirstResident && at <= kLastResident; };
    Word            caller         = 0;



    if (!isResident (address))
    {
        return 0;
    }

    for (int at = machine.GetCpu()->GetSP() + 1 + kReturnBytes; at < kStackTop; at++)
    {
        caller = static_cast<Word> (ReadWord (machine, static_cast<Word> (kStackPage + at)) - kFromReturn);

        if (Read (machine, caller) == kJsr && !isResident (caller))
        {
            return caller;
        }
    }

    return 0;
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
    constexpr Byte  kOpen       = 0xC8;
    constexpr Word  kReference  = 5;     // where an OPEN returns its reference number, in its parameters
    const EmuCpu  & cpu         = *machine.GetCpu();
    bool            isFailed    = (cpu.GetCpu6502()->GetP() & kCarry) != 0;
    bool            isMli       = pc == m_mliReturn    && m_mliReturn    != 0;
    bool            isFile      = pc == m_fileReturn   && m_fileReturn   != 0;
    bool            isSector    = pc == m_sectorReturn && m_sectorReturn != 0;
    Range           range;
    IoEventKind     call        = IoEventKind::ProDosCall;
    bool            isRead      = false;



    outDecoded = Decoded();

    if (isMli)
    {
        m_mliReturn = 0;
        range       = GetProDosRange (machine, pc, true);
        isRead      = range.length > 0;
        ReadProDosCall (machine, pc, outDecoded);
        outDecoded.event.kind    = IoEventKind::ProDosError;
        outDecoded.event.address = static_cast<Word> (pc - kMliInlineBytes - 3);
        outDecoded.event.value   = cpu.GetA();
    }
    else if (isSector)
    {
        m_sectorReturn = 0;
        range          = GetSectorRange (machine, m_sectorBlock, true);
        isRead         = range.length > 0;
        call           = IoEventKind::DosSectorCall;
        ReadSectorCall (machine, m_sectorBlock, outDecoded);
        outDecoded.event.kind    = IoEventKind::DosSectorError;
        outDecoded.event.address = static_cast<Word> (pc - 3);
        outDecoded.event.value   = Read (machine, static_cast<Word> (m_sectorBlock + kSectorErr));
    }
    else if (isFile)
    {
        m_fileReturn = 0;
        range        = m_fileRange;
        m_fileRange  = {};
        call         = IoEventKind::DosFileCall;
        ReadFileCall (machine, outDecoded);
        isRead       = IsFileRead (machine);
        outDecoded.event.kind    = IoEventKind::DosFileError;
        outDecoded.event.address = static_cast<Word> (pc - 3);
        outDecoded.event.value   = Read (machine, kFileParameters + kFileError);
    }

    outDecoded.text.clear();

    if (!isFailed)
    {
        outDecoded.event.kind    = IoEventKind::DosReturn;
        outDecoded.event.control = static_cast<Byte> (call);
        outDecoded.event.value   = 0;
    }

    if (isMli && outDecoded.event.command == kOpen)
    {
        outDecoded.event.reg = Read (machine, static_cast<Word> (ReadWord (machine, static_cast<Word> (pc - kMliInlineBytes + 1)) + kReference));
    }

    if (!isFailed && isRead)
    {
        outDecoded.event.kind = IoEventKind::DosData;

        ReadRange (machine, range, outDecoded.data);
    }

    return isMli || isSector || isFile;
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
    constexpr Byte  kPlaceRange = 4;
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
        outDecoded.event.block = (outDecoded.event.reg == kRangeCall || outDecoded.event.reg == kPlaceRange) ? ReadWord (machine, kFileParameters + kLength) : 1;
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
//  DosCallDecoder::GetProDosRange
//
//  A block call moves a block. A file read has the count it read on its
//  return, and a file write the count to write.
//
////////////////////////////////////////////////////////////////////////////////

DosCallDecoder::Range DosCallDecoder::GetProDosRange (
    MachineHost  & machine,
    Word           returnPc,
    bool           isReturn)
{
    constexpr Byte  kReadBlock   = 0x80;
    constexpr Byte  kWriteBlock  = 0x81;
    constexpr Byte  kRead        = 0xCA;
    constexpr Byte  kWrite       = 0xCB;
    constexpr Word  kBuffer      = 2;
    constexpr Word  kRequested   = 4;
    constexpr Word  kTransferred = 6;
    constexpr Word  kBlockBytes  = 512;
    Byte            call         = Read     (machine, static_cast<Word> (returnPc - kMliInlineBytes));
    Word            list         = ReadWord (machine, static_cast<Word> (returnPc - kMliInlineBytes + 1));
    Word            buffer       = ReadWord (machine, static_cast<Word> (list + kBuffer));



    if (call == (isReturn ? kReadBlock : kWriteBlock))
    {
        return { buffer, kBlockBytes };
    }

    if (call == (isReturn ? kRead : kWrite))
    {
        return { buffer, ReadWord (machine, static_cast<Word> (list + (isReturn ? kTransferred : kRequested))) };
    }

    return {};
}





////////////////////////////////////////////////////////////////////////////////
//
//  DosCallDecoder::IsFileRead
//
//  Whether the file manager's parameters are a read's.
//
////////////////////////////////////////////////////////////////////////////////

bool DosCallDecoder::IsFileRead (MachineHost & machine)
{
    constexpr Byte  kNoOperation = 0;



    return Read (machine, kFileParameters) == kFileReadCall && Read (machine, kFileParameters + kFileSubcall) != kNoOperation;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DosCallDecoder::GetFileRange
//
//  A read's or a write's bytes in the file manager's parameters at a call. One
//  byte is in the parameters, where a range's address is for a range.
//
////////////////////////////////////////////////////////////////////////////////

DosCallDecoder::Range DosCallDecoder::GetFileRange (
    MachineHost  & machine,
    bool           isRead)
{
    constexpr Word  kLength = 6;
    constexpr Word  kBuffer = 8;
    Byte            call    = Read (machine, kFileParameters);
    Byte            subcall = Read (machine, kFileParameters + kFileSubcall);



    if (call != (isRead ? kFileReadCall : kFileWriteCall))
    {
        return {};
    }

    switch (subcall)
    {
    case 1:
    case 3:
        return { kFileParameters + kBuffer, 1 };

    case 2:
    case 4:
        return { ReadWord (machine, kFileParameters + kBuffer), ReadWord (machine, kFileParameters + kLength) };

    default:
        return {};
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DosCallDecoder::GetSectorRange
//
////////////////////////////////////////////////////////////////////////////////

DosCallDecoder::Range DosCallDecoder::GetSectorRange (
    MachineHost  & machine,
    Word           block,
    bool           isReturn)
{
    constexpr Word  kBuffer      = 8;
    constexpr Word  kCommand     = 0x0C;
    constexpr Byte  kRead        = 1;
    constexpr Byte  kWrite       = 2;
    constexpr Word  kSectorBytes = 256;



    if (Read (machine, static_cast<Word> (block + kCommand)) != (isReturn ? kRead : kWrite))
    {
        return {};
    }

    return { ReadWord (machine, static_cast<Word> (block + kBuffer)), kSectorBytes };
}





////////////////////////////////////////////////////////////////////////////////
//
//  DosCallDecoder::ReadRange
//
////////////////////////////////////////////////////////////////////////////////

void DosCallDecoder::ReadRange (
    MachineHost        & machine,
    const Range        & range,
    std::vector<Byte>  & outBytes)
{
    outBytes.resize (range.length);

    for (size_t i = 0; i < outBytes.size(); i++)
    {
        outBytes[i] = Read (machine, static_cast<Word> (range.address + i));
    }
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

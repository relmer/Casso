#include "Pch.h"

#include "Debugger/Project/ProgramStartMonitor.h"

#include "CpuFetchObservers.h"
#include "Debugger/Events/DosCallDecoder.h"
#include "Machines/Apple2/Common/Disk2Controller.h"
#include "Shell/MachineHost.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ProgramStartMonitor::Follow
//
////////////////////////////////////////////////////////////////////////////////

void ProgramStartMonitor::Follow (const bool * isLive)
{
    m_isLive      = isLive;
    m_mliReturn   = 0;
    m_fileReturn  = 0;
    m_systemRead  = FileRead();
    m_commandRead = FileRead();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProgramStartMonitor::GetStarts
//
////////////////////////////////////////////////////////////////////////////////

const ProgramStarts & ProgramStartMonitor::GetStarts()
{
    Trim();

    return m_changes.empty() ? m_none : m_changes.back().starts;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProgramStartMonitor::SetStarts
//
//  From a machine state, whose position is before every change of the machine it
//  replaces or unrelated to them.
//
////////////////////////////////////////////////////////////////////////////////

void ProgramStartMonitor::SetStarts (const ProgramStarts & starts, const std::string & prefix)
{
    m_changes.clear();
    m_changes.push_back ({ 0, starts });

    m_prefix = prefix;
    m_openFiles.fill (std::string());
    m_systemRead  = FileRead();
    m_commandRead = FileRead();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProgramStartMonitor::Trim
//
//  The machine is at live again at an earlier position than the last change, so
//  the history with that change was dropped.
//
////////////////////////////////////////////////////////////////////////////////

void ProgramStartMonitor::Trim()
{
    uint64_t  position = m_machine.GetRunner().GetPosition();



    while (IsLive() && !m_changes.empty() && m_changes.back().position > position)
    {
        m_changes.pop_back();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProgramStartMonitor::Add
//
////////////////////////////////////////////////////////////////////////////////

void ProgramStartMonitor::Add (const ProgramStarts & starts)
{
    if (starts == GetStarts())
    {
        return;
    }

    if (m_changes.size() >= kMostChanges)
    {
        m_changes.pop_front();
    }

    m_changes.push_back ({ m_machine.GetRunner().GetPosition(), starts });

    if (m_listener)
    {
        m_listener();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProgramStartMonitor::NoteHostFile
//
////////////////////////////////////////////////////////////////////////////////

void ProgramStartMonitor::NoteHostFile (const std::string & path)
{
    ProgramStarts  starts = GetStarts();



    starts.program     = ProgramStarts::Program::HostFile;
    starts.programPath = path;
    starts.programFile.clear();

    Add (starts);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProgramStartMonitor::OnPowerCycle
//
//  The boot that follows finds the disk again. Until then the disk is the last
//  one booted, unless it isn't in its drive.
//
////////////////////////////////////////////////////////////////////////////////

void ProgramStartMonitor::OnPowerCycle()
{
    ProgramStarts  starts;



    if (!IsLive())
    {
        return;
    }

    starts = GetStarts();
    starts.program = ProgramStarts::Program::None;
    starts.programPath.clear();
    starts.programFile.clear();

    if (starts.bootDisk.empty() || GetDiskPath (starts.bootSlot, starts.bootDrive) != starts.bootDisk)
    {
        starts = ProgramStarts();
    }

    m_mliReturn   = 0;
    m_fileReturn  = 0;
    m_systemRead  = FileRead();
    m_commandRead = FileRead();

    Add (starts);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProgramStartMonitor::GetJumpPages
//
//  A jump from a card's ROM, DOS 3.3 or BASIC.SYSTEM, or to a system program.
//  Other jumps aren't reported, since a jump is a common instruction.
//
////////////////////////////////////////////////////////////////////////////////

const Byte * ProgramStartMonitor::GetJumpPages()
{
    static constexpr int                      kPageShift = 8;
    static constexpr std::array<Byte, 0x100>  s_kPages   = []
    {
        std::array<Byte, 0x100>  pages {};



        for (size_t page = kCardRomFirst >> kPageShift; page <= kCardRomLast >> kPageShift; page++)
        {
            pages[page] = CpuFetchObservers::kFromPage;
        }

        for (size_t page = kBasicSysFirst >> kPageShift; page <= kSystemLast >> kPageShift; page++)
        {
            pages[page] = CpuFetchObservers::kFromPage;
        }

        pages[kSystemAddress >> kPageShift] = CpuFetchObservers::kToPage;

        return pages;
    }();



    return s_kPages.data();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProgramStartMonitor::OnJump
//
////////////////////////////////////////////////////////////////////////////////

void ProgramStartMonitor::OnJump (Word from, Word target)
{
    bool  isFromCard    = from >= kCardRomFirst  && from <= kCardRomLast;
    bool  isFromCommand = from >= kBasicSysFirst && from <= kSystemLast;



    if (!IsLive())
    {
        return;
    }

    if (isFromCard && (target == kBootAddress || target == kBootAddress13))
    {
        OnBoot (from);
    }
    else if (from < kCardRomFirst && target == m_systemRead.address)
    {
        StartDiskFile (m_systemRead);
    }
    else if (isFromCommand && target == m_commandRead.address)
    {
        StartDiskFile (m_commandRead);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProgramStartMonitor::OnBoot
//
//  A boot sector that loads the rest of itself through the card's ROM gets here
//  again for each sector, with the same result.
//
////////////////////////////////////////////////////////////////////////////////

void ProgramStartMonitor::OnBoot (Word from)
{
    constexpr int   kPageShift  = 8;
    constexpr int   kUnitShift  = 4;
    constexpr Byte  kSlotMask   = 0x07;
    constexpr Byte  kSecondUnit = 0x80;
    ProgramStarts   starts;
    Byte            unit        = m_machine.GetCpu()->GetX();



    if (from < kSharedRomFirst)
    {
        starts.bootSlot = (from >> kPageShift) & kSlotMask;
    }
    else
    {
        starts.bootSlot  = (unit >> kUnitShift) & kSlotMask;
        starts.bootDrive = (unit & kSecondUnit) != 0 ? 1 : 0;
    }

    starts.bootDisk = GetDiskPath (starts.bootSlot, starts.bootDrive);

    if (starts.bootDisk.empty())
    {
        starts = ProgramStarts();
    }

    m_prefix.clear();
    m_openFiles.fill (std::string());
    m_systemRead  = FileRead();
    m_commandRead = FileRead();

    Add (starts);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProgramStartMonitor::StartDiskFile
//
//  The read is used once, so a program that jumps to its first instruction isn't
//  started again.
//
////////////////////////////////////////////////////////////////////////////////

void ProgramStartMonitor::StartDiskFile (FileRead & read)
{
    ProgramStarts  starts = GetStarts();



    if (!read.disk.empty() && !read.file.empty())
    {
        starts.program     = ProgramStarts::Program::DiskFile;
        starts.programPath = read.disk;
        starts.programFile = read.file;

        Add (starts);
    }

    read = FileRead();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProgramStartMonitor::OnCall
//
////////////////////////////////////////////////////////////////////////////////

void ProgramStartMonitor::OnCall (Word target)
{
    if (!IsLive())
    {
        return;
    }

    if (target == DosCallDecoder::kMliEntry && DosCallDecoder::IsProDos (m_machine))
    {
        BeginProDosCall();
    }
    else if (DosCallDecoder::IsFileEntry (target) && DosCallDecoder::IsDos (m_machine))
    {
        BeginFileCall();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProgramStartMonitor::OnReturn
//
////////////////////////////////////////////////////////////////////////////////

void ProgramStartMonitor::OnReturn (Word pc)
{
    constexpr Byte  kCarry   = 0x01;
    bool            isFailed = (m_machine.GetCpu()->GetCpu6502()->GetP() & kCarry) != 0;



    if (pc == m_mliReturn && m_mliReturn != 0)
    {
        if (!isFailed)
        {
            EndProDosCall();
        }

        m_mliReturn = 0;
    }
    else if (pc == m_fileReturn && m_fileReturn != 0)
    {
        if (!isFailed)
        {
            EndFileCall();
        }

        m_fileReturn = 0;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProgramStartMonitor::BeginProDosCall
//
//  The call's number and the parameter list's address follow the JSR. The path is
//  read here, since the call can write over it.
//
////////////////////////////////////////////////////////////////////////////////

void ProgramStartMonitor::BeginProDosCall()
{
    constexpr Word  kInlineBytes = 3;
    constexpr Byte  kSetPrefix   = 0xC6;
    constexpr Byte  kOpen        = 0xC8;
    constexpr Byte  kRead        = 0xCA;
    Word            at           = GetReturn();
    Byte            call         = Read (at);



    if (call != kSetPrefix && call != kOpen && call != kRead)
    {
        return;
    }

    m_mliReturn = static_cast<Word> (at + kInlineBytes);
    m_mliPath   = (call == kRead) ? std::string() : ReadProDosPath (ReadWord (static_cast<Word> (at + 1)));
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProgramStartMonitor::EndProDosCall
//
//  $BF30 is the drive ProDOS last accessed, which after a read is the drive with
//  the file.
//
////////////////////////////////////////////////////////////////////////////////

void ProgramStartMonitor::EndProDosCall()
{
    constexpr Word  kInlineBytes  = 3;
    constexpr Byte  kSetPrefix    = 0xC6;
    constexpr Byte  kOpen         = 0xC8;
    constexpr Word  kOpenNumber   = 5;           // in OPEN's parameter list
    constexpr Word  kReadNumber   = 1;           // and in READ's
    constexpr Word  kReadBuffer   = 2;
    constexpr Word  kLastUnit     = 0xBF30;
    constexpr Byte  kSlotMask     = 0x07;
    constexpr Byte  kSecondDrive  = 0x80;
    constexpr int   kSlotShift    = 4;
    constexpr Word  kFileType     = 0xBEB8;      // of the file BASIC.SYSTEM's command is for
    constexpr Byte  kApplesoft    = 0xFC;
    Byte            call          = Read (static_cast<Word> (m_mliReturn - kInlineBytes));
    Word            list          = ReadWord (static_cast<Word> (m_mliReturn - kInlineBytes + 1));
    Byte            unit          = Read (kLastUnit);
    bool            isFromCommand = m_mliReturn >= kBasicSysFirst && m_mliReturn <= kSystemLast;
    FileRead        read;



    if (call == kSetPrefix)
    {
        m_prefix = GetVolumePath (m_mliPath);
        return;
    }

    if (call == kOpen)
    {
        m_openFiles[Read (static_cast<Word> (list + kOpenNumber)) % kOpenFiles] = GetVolumePath (m_mliPath);
        return;
    }

    read.address = ReadWord (static_cast<Word> (list + kReadBuffer));
    read.file    = m_openFiles[Read (static_cast<Word> (list + kReadNumber)) % kOpenFiles];
    read.disk    = GetDiskPath ((unit >> kSlotShift) & kSlotMask, (unit & kSecondDrive) != 0 ? 1 : 0);

    if (read.address == kSystemAddress)
    {
        m_systemRead = read;
    }

    if (isFromCommand && IsBasicAt (read.address) && Read (kFileType) == kApplesoft)
    {
        StartDiskFile (read);
    }
    else if (isFromCommand)
    {
        m_commandRead = read;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProgramStartMonitor::BeginFileCall
//
//  A read of a range changes its address and length as it goes, so both are read
//  here.
//
////////////////////////////////////////////////////////////////////////////////

void ProgramStartMonitor::BeginFileCall()
{
    constexpr Byte  kOpen       = 0x01;
    constexpr Byte  kRead       = 0x03;
    constexpr Byte  kRange      = 2;
    constexpr Word  kSubcall    = 1;
    constexpr Word  kDrive      = 5;
    constexpr Word  kSlot       = 6;
    constexpr Word  kLength     = 6;
    constexpr Word  kPointer    = 8;             // to the name, or to the buffer
    constexpr int   kNameLength = 30;
    constexpr Byte  kHighBit    = 0x80;
    constexpr Word  kList       = DosCallDecoder::kFileParameters;
    Byte            call        = Read (kList);
    Word            pointer     = ReadWord (kList + kPointer);



    if (call == kOpen)
    {
        m_fileReturn = GetReturn();
        m_dosDisk    = GetDiskPath (Read (kList + kSlot), std::max (Read (kList + kDrive) - 1, 0));
        m_dosFile.clear();

        for (int i = 0; i < kNameLength; i++)
        {
            m_dosFile += static_cast<char> (Read (static_cast<Word> (pointer + i)) & ~kHighBit);
        }

        m_dosFile.erase (m_dosFile.find_last_not_of (' ') + 1);
    }
    else if (call == kRead && Read (kList + kSubcall) == kRange)
    {
        m_fileReturn = GetReturn();
        m_dosBuffer  = pointer;
        m_dosLength  = ReadWord (kList + kLength);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProgramStartMonitor::EndFileCall
//
//  DOS reads a file's address and length, two bytes each, ahead of its contents.
//  Integer BASIC's programs end at HIMEM, so theirs have no fixed address.
//
////////////////////////////////////////////////////////////////////////////////

void ProgramStartMonitor::EndFileCall()
{
    constexpr Byte  kOpen       = 0x01;
    constexpr Word  kFileType   = 7;             // in OPEN's parameters after it returns
    constexpr Byte  kTypeMask   = 0x7F;          // the high bit is a locked file's
    constexpr Byte  kInteger    = 0x01;
    constexpr Byte  kApplesoft  = 0x02;
    constexpr Word  kHeaderSize = 2;
    constexpr Word  kList       = DosCallDecoder::kFileParameters;
    FileRead        read        = { m_dosBuffer, m_dosDisk, m_dosFile };



    if (Read (kList) == kOpen)
    {
        m_dosType = Read (kList + kFileType) & kTypeMask;
        return;
    }

    if (m_dosLength <= kHeaderSize)
    {
        return;
    }

    if (m_dosType == kInteger || (m_dosType == kApplesoft && IsBasicAt (read.address)))
    {
        StartDiskFile (read);
    }
    else
    {
        m_commandRead = read;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProgramStartMonitor::GetDiskPath
//
//  The image in a card's drive, or empty. A SCSI card boots the disk with the
//  highest ID, and its ProDOS drives are in that order. The //c's disk port has no
//  slot in the machine's list of drives, and its ROM is slot 5's.
//
////////////////////////////////////////////////////////////////////////////////

std::string ProgramStartMonitor::GetDiskPath (int slot, int drive) const
{
    constexpr int               kPortSlot = 5;
    std::string                 path;
    std::map<int, std::string>  hardDisks;
    std::map<int, std::string>  floppies;
    std::map<int, std::string>  portFloppies;



    for (const Disk2Controller * controller : m_machine.GetRefs().diskControllers)
    {
        if (controller->GetSlot() == slot)
        {
            return m_machine.GetDiskStore().GetSourcePath (slot, drive);
        }
    }

    m_machine.GetStorage().VisitImageDrives ([&] (ISavedImageDrive & image, bool isHardDisk, int imageSlot, int index)
    {
        if (!image.HasImage())
        {
            return;
        }

        if (imageSlot == slot && isHardDisk)
        {
            hardDisks[-index] = image.GetImagePath();
        }
        else if (imageSlot == slot)
        {
            floppies[index] = image.GetImagePath();
        }
        else if (imageSlot == 0 && slot == kPortSlot)
        {
            portFloppies[index] = image.GetImagePath();
        }
    });

    for (const std::map<int, std::string> * disks : { &hardDisks, &floppies, &portFloppies })
    {
        if (disks->size() > static_cast<size_t> (drive))
        {
            path = std::next (disks->begin(), drive)->second;
            break;
        }
    }

    return path;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProgramStartMonitor::GetVolumePath
//
//  A path without its volume's name, since the disk's image is the volume. A path
//  with no slash at its start goes after the prefix.
//
////////////////////////////////////////////////////////////////////////////////

std::string ProgramStartMonitor::GetVolumePath (const std::string & path) const
{
    bool         isWhole = path.starts_with ('/');
    size_t       slash   = isWhole ? path.find ('/', 1) : 0;
    std::string  file;



    if (isWhole)
    {
        file = (slash == std::string::npos) ? std::string() : path.substr (slash + 1);
    }
    else if (!path.empty())
    {
        file = m_prefix.empty() ? path : m_prefix + "/" + path;
    }

    while (file.ends_with ('/'))
    {
        file.pop_back();
    }

    return file;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProgramStartMonitor::ReadProDosPath
//
////////////////////////////////////////////////////////////////////////////////

std::string ProgramStartMonitor::ReadProDosPath (Word list) const
{
    constexpr int   kMostLetters = 64;
    constexpr Byte  kHighBit     = 0x80;
    Word            path         = ReadWord (static_cast<Word> (list + 1));
    int             length       = std::min<int> (Read (path), kMostLetters);
    std::string     text;



    for (int i = 1; i <= length; i++)
    {
        text += static_cast<char> (std::toupper (Read (static_cast<Word> (path + i)) & ~kHighBit));
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProgramStartMonitor::Read
//
////////////////////////////////////////////////////////////////////////////////

Byte ProgramStartMonitor::Read (Word address) const
{
    return DosCallDecoder::Read (m_machine, address);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProgramStartMonitor::ReadWord
//
////////////////////////////////////////////////////////////////////////////////

Word ProgramStartMonitor::ReadWord (Word address) const
{
    return DosCallDecoder::ReadWord (m_machine, address);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProgramStartMonitor::GetReturn
//
//  The address the JSR that was just made returns to.
//
////////////////////////////////////////////////////////////////////////////////

Word ProgramStartMonitor::GetReturn() const
{
    constexpr Word  kStackPage = 0x0100;
    Byte            sp         = m_machine.GetCpu()->GetSP();
    Byte            low        = Read (static_cast<Word> (kStackPage + static_cast<Byte> (sp + 1)));
    Byte            high       = Read (static_cast<Word> (kStackPage + static_cast<Byte> (sp + 2)));



    return static_cast<Word> ((low | (high << 8)) + 1);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProgramStartMonitor::IsBasicAt
//
//  Whether the address is where Applesoft BASIC's programs go.
//
////////////////////////////////////////////////////////////////////////////////

bool ProgramStartMonitor::IsBasicAt (Word address) const
{
    constexpr Word  kProgramStart = 0x0067;



    return ReadWord (kProgramStart) == address;
}

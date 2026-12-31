#include "Pch.h"

#include "Debugger/Project/ProgramStartMonitor.h"

#include "CpuFetchObservers.h"
#include "Debugger/Basic/BusinessBasicProgram.h"
#include "Debugger/Basic/BusinessBasicRelease.h"
#include "Debugger/Events/DosCallDecoder.h"
#include "Machines/Apple2/Common/Disk2Controller.h"
#include "Machines/Apple3/Apple3System.h"
#include "Machines/Apple3/SosCallNames.h"
#include "Shell/MachineHost.h"

static constexpr Byte         kSosSetPrefix     = 0xC6;
static constexpr Byte         kSosOpen          = 0xC8;
static constexpr Byte         kSosRead          = 0xCA;
static constexpr const char * s_kpszInterpreter = "SOS.INTERP";





////////////////////////////////////////////////////////////////////////////////
//
//  ProgramStartMonitor::Follow
//
////////////////////////////////////////////////////////////////////////////////

void ProgramStartMonitor::Follow (const bool * isLive)
{
    m_isLive     = isLive;
    m_mliReturn  = 0;
    m_fileReturn = 0;
    m_sosReturn  = 0;

    ForgetFiles();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProgramStartMonitor::ForgetFiles
//
//  The files read or opened and not started yet.
//
////////////////////////////////////////////////////////////////////////////////

void ProgramStartMonitor::ForgetFiles()
{
    m_systemRead  = FileRead();
    m_commandRead = FileRead();
    m_interpreter = FileRead();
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
    ForgetFiles();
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

    m_mliReturn  = 0;
    m_fileReturn = 0;
    m_sosReturn  = 0;

    ForgetFiles();
    Add (starts);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProgramStartMonitor::GetJumpPages
//
//  A jump from a card's ROM, DOS 3.3 or BASIC.SYSTEM, or to a system program.
//  Other jumps aren't reported, since a jump is a common instruction. An Apple
//  /// has these in its Apple II mode, and in its native mode a jump to the boot
//  block and one from the SOS loader.
//
////////////////////////////////////////////////////////////////////////////////

const Byte * ProgramStartMonitor::GetJumpPages() const
{
    using Pages = std::array<Byte, 0x100>;

    static constexpr int    kPageShift    = 8;
    static constexpr Pages  s_kPages      = []
    {
        Pages  pages {};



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
    static constexpr Pages  s_kSosPages   = []
    {
        Pages  pages = s_kPages;



        pages[kSosBootAddress >> kPageShift] |= CpuFetchObservers::kToPage;
        pages[kSosLoaderPage  >> kPageShift] |= CpuFetchObservers::kFromPage;

        return pages;
    }();



    return (m_machine.GetApple3() != nullptr) ? s_kSosPages.data() : s_kPages.data();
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

    if (IsSos())
    {
        if (from >= kSosRomFirst && target == kSosBootAddress)
        {
            OnSosBoot();
        }
        else if (!m_interpreter.file.empty())
        {
            StartInterpreter (from);
        }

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
    ForgetFiles();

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
    if (!IsLive() || IsSos())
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
    else if (pc == m_sosReturn && m_sosReturn != 0)
    {
        if (m_machine.GetCpu()->GetA() == 0)
        {
            EndSosCall();
        }

        m_sosReturn = 0;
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
//  ProgramStartMonitor::IsSos
//
//  Whether the machine is an Apple /// in its native mode.
//
////////////////////////////////////////////////////////////////////////////////

bool ProgramStartMonitor::IsSos() const
{
    Apple3System  * apple3 = m_machine.GetApple3();



    return apple3 != nullptr && !apple3->GetVideo().IsEmulationMode();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProgramStartMonitor::OnSosBoot
//
////////////////////////////////////////////////////////////////////////////////

void ProgramStartMonitor::OnSosBoot()
{
    ProgramStarts  starts;



    starts.bootSlot = Apple3DiskController::kDiskIiSlot;
    starts.bootDisk = GetDiskPath (starts.bootSlot, starts.bootDrive);

    if (starts.bootDisk.empty())
    {
        starts = ProgramStarts();
    }

    m_prefix.clear();
    m_openFiles.fill (std::string());
    ForgetFiles();

    Add (starts);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProgramStartMonitor::StartInterpreter
//
//  The SOS loader's last instruction is a JMP through the interpreter's address.
//
////////////////////////////////////////////////////////////////////////////////

void ProgramStartMonitor::StartInterpreter (Word from)
{
    constexpr Byte  kJmpIndirect = 0x6C;



    if (Read (from) == kJmpIndirect && ReadWord (static_cast<Word> (from + 1)) == kSosStartPointer)
    {
        StartDiskFile (m_interpreter);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProgramStartMonitor::OnDiskRead
//
////////////////////////////////////////////////////////////////////////////////

void ProgramStartMonitor::OnDiskRead (int slot, int drive)
{
    m_readSlot  = slot;
    m_readDrive = drive;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProgramStartMonitor::OnBreak
//
////////////////////////////////////////////////////////////////////////////////

void ProgramStartMonitor::OnBreak (Word pc)
{
    if (IsLive() && IsSos())
    {
        BeginSosCall (pc);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProgramStartMonitor::BeginSosCall
//
//  The call's number and the parameter list's address follow the BRK. The path is
//  read here, since the call can write over it.
//
////////////////////////////////////////////////////////////////////////////////

void ProgramStartMonitor::BeginSosCall (Word pc)
{
    Byte  call = Read (static_cast<Word> (pc + 1));



    if (call != kSosSetPrefix && call != kSosOpen && call != kSosRead)
    {
        return;
    }

    m_sosReturn = static_cast<Word> (pc + SosCallNames::kCallBytes);
    m_sosCall   = call;
    m_sosList   = ReadWord (static_cast<Word> (pc + 2));
    m_sosPath   = (call == kSosRead) ? std::string() : ReadSosPath (m_sosList);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProgramStartMonitor::EndSosCall
//
//  The interpreter is the first file with its name that is opened after a boot,
//  which is the SOS loader's.
//
////////////////////////////////////////////////////////////////////////////////

void ProgramStartMonitor::EndSosCall()
{
    constexpr Word  kOpenNumber  = 3;            // in OPEN's parameter list
    constexpr Word  kReadNumber  = 1;            // and in READ's
    constexpr Word  kReadBuffer  = 2;
    constexpr Byte  kDeviceBit   = 0x80;         // in the number of an open device
    Byte            number       = Read (static_cast<Word> (m_sosList + (m_sosCall == kSosRead ? kReadNumber : kOpenNumber)));
    std::string     file         = GetVolumePath (m_sosPath);
    FileRead        read;



    if (m_sosCall == kSosSetPrefix)
    {
        m_prefix = file;
    }
    else if ((number & kDeviceBit) != 0)
    {
        return;
    }
    else if (m_sosCall == kSosOpen)
    {
        m_openFiles[number % kOpenFiles] = file;

        if (GetStarts().program == ProgramStarts::Program::None && file == s_kpszInterpreter)
        {
            m_interpreter = { 0, GetDiskPath (m_readSlot, m_readDrive), file };
        }
    }
    else if (IsSosBasicAt (ReadWord (static_cast<Word> (m_sosList + kReadBuffer))))
    {
        read = { 0, GetDiskPath (m_readSlot, m_readDrive), m_openFiles[number % kOpenFiles] };
        StartDiskFile (read);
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
//  A path without its volume's name, since the disk's image is the volume, or
//  without its device's, which starts with a period in SOS. Any other path goes
//  after the prefix.
//
////////////////////////////////////////////////////////////////////////////////

std::string ProgramStartMonitor::GetVolumePath (const std::string & path) const
{
    bool         isWhole = path.starts_with ('/') || (IsSos() && path.starts_with ('.'));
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
//  ProgramStartMonitor::ReadSosPath
//
//  A pointer in the parameter list below $0100 is the zero page address of one,
//  which can be an extended address.
//
////////////////////////////////////////////////////////////////////////////////

std::string ProgramStartMonitor::ReadSosPath (Word list) const
{
    constexpr int   kMostLetters = 128;
    constexpr Byte  kHighBit     = 0x80;
    constexpr Word  kPageMask    = 0xFF00;
    Word            pointer      = ReadWord (static_cast<Word> (list + 1));
    bool            isIndirect   = (pointer & kPageMask) == 0;
    Word            path         = isIndirect ? ReadWord (pointer) : pointer;
    int             length       = 0;
    std::string     text;
    auto            read         = [&] (int index)
    {
        Apple3Mmu     & mmu     = m_machine.GetApple3()->GetMmu();
        Word            address = static_cast<Word> (path + index);
        DebugAddress    resolved;
        const Byte    * cell    = nullptr;



        if (isIndirect && mmu.TryResolveExtendedAccess (static_cast<Byte> (pointer + 1), address, resolved))
        {
            cell = mmu.GetDebugCell (resolved);
        }

        return (cell != nullptr) ? *cell : Read (address);
    };



    length = std::min<int> (read (0), kMostLetters);

    for (int i = 1; i <= length; i++)
    {
        text += static_cast<char> (std::toupper (read (i) & ~kHighBit));
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProgramStartMonitor::IsSosBasicAt
//
//  Whether a READ's buffer, through a zero page pointer, is where Business
//  BASIC's programs go.
//
////////////////////////////////////////////////////////////////////////////////

bool ProgramStartMonitor::IsSosBasicAt (Word pointer) const
{
    constexpr Word  kPageMask = 0xFF00;
    Word            start     = BusinessBasicProgram::kZeroPage + BusinessBasicProgram::kTxtTab;
    Word            buffer    = static_cast<Word> (BusinessBasicProgram::kZeroPage + pointer);
    Word            extension = BusinessBasicProgram::kExtension + 1;



    return (pointer & kPageMask) == 0 &&
           ReadWord (buffer) == ReadWord (start) &&
           Read (static_cast<Word> (extension + pointer)) == Read (extension + BusinessBasicProgram::kTxtTab) &&
           BusinessBasicRelease::Find ([this] (Word address) { return Read (address); }) != nullptr;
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

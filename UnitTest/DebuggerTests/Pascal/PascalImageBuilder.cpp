#include "Pch.h"

#include "DebuggerTests/MockDebugTarget.h"
#include "DebuggerTests/Pascal/PascalImageBuilder.h"
#include "Devices/Disk/FilePath.h"
#include "Machines/Apple2/Common/PascalVolume.h"
#include "Machines/Apple2/Common/VolumeTypes.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





static constexpr size_t  s_kBlockBytes = 512;





////////////////////////////////////////////////////////////////////////////////
//
//  AddWord
//
////////////////////////////////////////////////////////////////////////////////

static void AddWord (std::vector<Byte> & ioBytes, size_t value)
{
    ioBytes.push_back ((Byte) value);
    ioBytes.push_back ((Byte) (value >> 8));
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalImageBuilder::MakeProcedure
//
////////////////////////////////////////////////////////////////////////////////

BuiltProcedure PascalImageBuilder::MakeProcedure (int lexLevel)
{
    BuiltProcedure  procedure;
    Byte            word      = (lexLevel == 0) ? 3 : 1;



    //  X := X + 2, with X the first variable: a program has INPUT and OUTPUT ahead
    //  of it.
    procedure.lexLevel  = lexLevel;
    procedure.dataBytes = 4;
    procedure.code      = { (Byte) ((Byte) PCodeOp::Sldl + word - 1), 2, (Byte) PCodeOp::Adi, (Byte) PCodeOp::Stl, word, (Byte) PCodeOp::Rnp, 0 };

    return procedure;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalImageBuilder::MakeSegment
//
////////////////////////////////////////////////////////////////////////////////

std::vector<Byte> PascalImageBuilder::MakeSegment (const BuiltSegment & segment)
{
    std::vector<Byte>    bytes;
    std::vector<size_t>  tables;



    for (size_t i = 0; i < segment.procedures.size(); i++)
    {
        const BuiltProcedure & procedure = segment.procedures[i];
        size_t                 enter     = bytes.size();
        size_t                 exit      = enter + procedure.code.size() - 2;

        bytes.insert (bytes.end(), procedure.code.begin(), procedure.code.end());

        if (bytes.size() % 2 != 0)
        {
            bytes.push_back (0);
        }

        if (!procedure.isAssembly)
        {
            for (size_t j = procedure.jumps.size(); j > 0; j--)
            {
                AddWord (bytes, bytes.size() - enter - procedure.jumps[j - 1]);
            }

            AddWord (bytes, procedure.dataBytes);
            AddWord (bytes, procedure.parameterBytes);
            AddWord (bytes, bytes.size() - exit);
        }

        AddWord (bytes, bytes.size() - enter);
        tables.push_back (bytes.size());

        bytes.push_back (procedure.isAssembly ? (Byte) 0 : (Byte) (i + 1));
        bytes.push_back ((Byte) procedure.lexLevel);
    }

    for (size_t i = tables.size(); i > 0; i--)
    {
        AddWord (bytes, bytes.size() - tables[i - 1]);
    }

    bytes.push_back ((Byte) segment.number);
    bytes.push_back ((Byte) segment.procedures.size());

    return bytes;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalImageBuilder::MakeCodeFile
//
////////////////////////////////////////////////////////////////////////////////

std::vector<Byte> PascalImageBuilder::MakeCodeFile (std::span<const BuiltSegment> segments)
{
    std::vector<Byte>  file (s_kBlockBytes, 0);



    std::fill (file.begin() + 0x40, file.begin() + 0xC0, (Byte) ' ');

    for (size_t slot = 0; slot < segments.size(); slot++)
    {
        std::vector<Byte>  code  = MakeSegment (segments[slot]);
        size_t             block = file.size() / s_kBlockBytes;

        file[slot * 4]         = (Byte) block;
        file[slot * 4 + 1]     = (Byte) (block >> 8);
        file[slot * 4 + 2]     = (Byte) code.size();
        file[slot * 4 + 3]     = (Byte) (code.size() >> 8);
        file[0x100 + slot * 2] = (Byte) segments[slot].number;
        file[0x101 + slot * 2] = 2;

        for (size_t i = 0; i < segments[slot].name.size(); i++)
        {
            file[0x40 + slot * 8 + i] = (Byte) segments[slot].name[i];
        }

        file.insert (file.end(), code.begin(), code.end());
        file.resize ((file.size() + s_kBlockBytes - 1) / s_kBlockBytes * s_kBlockBytes, 0);
    }

    return file;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalImageBuilder::MakeDisk
//
////////////////////////////////////////////////////////////////////////////////

std::vector<Byte> PascalImageBuilder::MakeDisk (const std::string & volume)
{
    std::vector<Byte>  sectors (PascalVolume::kUnitCount * PascalVolume::kBlockBytes, 0);



    PascalVolume::WriteBlank (volume, PascalVolume::MakeDate (1984, 1, 1), sectors);

    return sectors;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalImageBuilder::AddFile
//
////////////////////////////////////////////////////////////////////////////////

void PascalImageBuilder::AddFile (std::vector<Byte> & ioSectors, const std::string & name, std::vector<Byte> bytes, int day)
{
    constexpr int      kYear = 84;
    PascalVolume       volume (ioSectors);
    FilePayload        payload;
    std::vector<Byte>  changed;



    payload.bytes = std::move (bytes);
    payload.type  = PascalVolume::GetKindFromName (name);

    if (day != 0)
    {
        payload.hasDates     = true;
        payload.modifiedDate = (Word) ((kYear << 9) | (1 << 5) | day);
    }

    Assert::AreEqual (S_OK, volume.Write (FilePath::FromName (name), payload, changed));
    ioSectors = std::move (changed);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalImageBuilder::AddCode
//
////////////////////////////////////////////////////////////////////////////////

void PascalImageBuilder::AddCode (std::vector<Byte> & ioSectors, const std::string & name, const BuiltSegment & segment, int day)
{
    AddFile (ioSectors, name, MakeCodeFile ({ &segment, 1 }), day);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalImageBuilder::AddText
//
////////////////////////////////////////////////////////////////////////////////

void PascalImageBuilder::AddText (std::vector<Byte> & ioSectors, const std::string & name, const std::string & text, int day)
{
    std::vector<Byte>  bytes;
    size_t             badOffset = 0;



    Assert::AreEqual (S_OK, PascalVolume::EncodeText (text, bytes, badOffset));
    AddFile (ioSectors, name, std::move (bytes), day);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalImageBuilder::GetRow
//
////////////////////////////////////////////////////////////////////////////////

const PascalInterpreterTable::Row & PascalImageBuilder::GetRow (PascalVersion version, bool is128K, PascalBuild build)
{
    for (const PascalInterpreterTable::Row & row : PascalInterpreterTable::GetRows())
    {
        if (row.info.version == version && row.info.is128K == is128K && row.info.build == build)
        {
            return row;
        }
    }

    Assert::Fail (L"The interpreter table has no such row.");

    return PascalInterpreterTable::GetRows()[0];
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalImageBuilder::PutInterpreter
//
////////////////////////////////////////////////////////////////////////////////

void PascalImageBuilder::PutInterpreter (const PascalInterpreterTable::Row & row)
{
    if (m_info.IsApple3() && m_target.banks.empty())
    {
        SetExtensions (0x80, 0x80, kDefaultBanks);
    }

    for (size_t i = 0; i < row.signature.size(); i++)
    {
        PokeAt (DebugAddress ((Word) (row.info.loader + i)), row.signature[i]);
    }

    for (Word fetch : { m_info.fetch, m_info.otherFetches[0], m_info.otherFetches[1], m_info.otherFetches[2] })
    {
        if (fetch != 0)
        {
            PokeAt (DebugAddress (fetch),              0xB1);
            PokeAt (DebugAddress ((Word) (fetch + 1)), m_info.ipc);
        }
    }

    m_target.registers.pc    = m_info.fetch;
    m_target.isCardRamMapped = true;

    if (m_info.is128K)
    {
        m_target.spaces = { { "MAIN", 0, 0xBFFF }, { "AUX", 0, 0xBFFF } };
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalImageBuilder::SetExtensions
//
//  The 6502 has the highest bank mapped, which has the interpreter.
//
////////////////////////////////////////////////////////////////////////////////

void PascalImageBuilder::SetExtensions (Byte data, Byte code, int banks)
{
    constexpr size_t  kBankBytes = 0x8000;



    m_dataExtension = data;
    m_codeExtension = code;

    for (int bank = (int) m_target.banks.size(); bank < banks; bank++)
    {
        m_target.banks[(Byte) bank] = std::vector<Byte> (kBankBytes, 0);
        m_target.spaces.push_back ({ DebugAddress::MakeBank ((Byte) bank, 0).GetWord(), DebugAddress::kFirstBanked, DebugAddress::kLastBanked });
    }

    m_interpreterBank   = (Byte) (banks - 1);
    m_target.mappedBank = m_interpreterBank;

    for (Byte pointer : { m_info.base, m_info.mp, m_info.np, m_info.kp })
    {
        m_target.memory[(size_t) 0x1601 + pointer] = data;
    }

    for (Byte pointer : { m_info.seg, m_info.jtab, m_info.ipc })
    {
        m_target.memory[(size_t) 0x1601 + pointer] = code;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalImageBuilder::MapCode
//
////////////////////////////////////////////////////////////////////////////////

Word PascalImageBuilder::MapCode (Word address)
{
    DebugAddress  at = PascalAddress::GetDebugAddress (GetCode (address));



    if (!at.IsCurrentView())
    {
        m_target.mappedBank = at.GetBank();
    }

    return at.GetAddress();
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalImageBuilder::MapInterpreter
//
////////////////////////////////////////////////////////////////////////////////

void PascalImageBuilder::MapInterpreter()
{
    if (!m_target.banks.empty())
    {
        m_target.mappedBank = m_interpreterBank;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalImageBuilder::PokeAt
//
//  A byte of the interpreter, whose addresses are those the 6502 has.
//
////////////////////////////////////////////////////////////////////////////////

void PascalImageBuilder::PokeAt (const DebugAddress & address, Byte value)
{
    if (address.IsInBankedRegion() && !m_target.banks.empty())
    {
        m_target.banks[m_interpreterBank][(size_t) address.GetAddress() - DebugAddress::kFirstBanked] = value;
        return;
    }

    m_target.memory[address.GetAddress()] = value;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalImageBuilder::LoadSegment
//
////////////////////////////////////////////////////////////////////////////////

Word PascalImageBuilder::LoadSegment (const BuiltSegment & segment, Word first)
{
    std::vector<Byte>  bytes = MakeSegment (segment);
    Word               seg   = (Word) (first + bytes.size() - 2);



    for (size_t i = 0; i < bytes.size(); i++)
    {
        PokeCode ((Word) (first + i), bytes[i]);
    }

    PokeSystem ((Word) (m_info.segmentTable + segment.number * 2), seg);

    if (m_info.IsApple3())
    {
        m_target.memory[(size_t) m_info.GetExtensions() + segment.number] = m_codeExtension;
    }

    SetCount (segment.number, 1);

    return seg;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalImageBuilder::GetJtab
//
////////////////////////////////////////////////////////////////////////////////

Word PascalImageBuilder::GetJtab (Word seg, int procedure) const
{
    Word  pointer = (Word) (seg - procedure * 2);



    return (Word) (pointer - PeekCode (pointer));
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalImageBuilder::GetEnter
//
////////////////////////////////////////////////////////////////////////////////

Word PascalImageBuilder::GetEnter (Word seg, int procedure) const
{
    Word  at = (Word) (GetJtab (seg, procedure) - 2);



    return (Word) (at - PeekCode (at));
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalImageBuilder::SetCount
//
////////////////////////////////////////////////////////////////////////////////

void PascalImageBuilder::SetCount (int segment, Word count)
{
    PokeSystem ((Word) (m_info.segmentCounts + segment * 2), count);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalImageBuilder::PutFrame
//
////////////////////////////////////////////////////////////////////////////////

void PascalImageBuilder::PutFrame (const BuiltFrame & frame)
{
    PokeData ((Word) (frame.mp),      frame.staticLink);
    PokeData ((Word) (frame.mp + 2),  frame.dynamicLink);
    PokeData ((Word) (frame.mp + 4),  frame.jtab);
    PokeData ((Word) (frame.mp + 6),  frame.seg);
    PokeData ((Word) (frame.mp + 8),  frame.ipc);
    PokeData ((Word) (frame.mp + 10), (Word) (frame.sp | (m_codeExtension << 8)));

    for (size_t i = 0; i < frame.words.size(); i++)
    {
        PokeData ((Word) (frame.mp + 12 + i * 2), frame.words[i]);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalImageBuilder::Run
//
////////////////////////////////////////////////////////////////////////////////

void PascalImageBuilder::Run (Word seg, int procedure, int offset, Word mp)
{
    PokeSystem (m_info.seg,  seg);
    PokeSystem (m_info.jtab, GetJtab (seg, procedure));
    PokeSystem (m_info.ipc,  (Word) (GetEnter (seg, procedure) + offset));
    PokeSystem (m_info.mp,   mp);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalImageBuilder::Push
//
////////////////////////////////////////////////////////////////////////////////

void PascalImageBuilder::Push (Word value)
{
    m_target.registers.sp -= 2;
    PokeSystem ((Word) (0x101 + m_target.registers.sp), value);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalImageBuilder::PokeSystem
//
////////////////////////////////////////////////////////////////////////////////

void PascalImageBuilder::PokeSystem (Word address, Word value)
{
    constexpr Word  kPages    = 0x0200;
    constexpr Word  kZeroPage = 0x1A00;
    Word            at        = (m_info.IsApple3() && address < kPages) ? (Word) (address + kZeroPage) : address;



    m_target.memory[at]              = (Byte) value;
    m_target.memory[(Word) (at + 1)] = (Byte) (value >> 8);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalImageBuilder::PokeData
//
////////////////////////////////////////////////////////////////////////////////

void PascalImageBuilder::PokeData (Word address, Word value)
{
    if (m_info.IsApple3())
    {
        m_target.TryPoke (PascalAddress::GetDebugAddress (PascalAddress::Make (m_dataExtension, address)),                (Byte) value);
        m_target.TryPoke (PascalAddress::GetDebugAddress (PascalAddress::Make (m_dataExtension, (Word) (address + 1))), (Byte) (value >> 8));
        return;
    }

    m_target.memory[address]              = (Byte) value;
    m_target.memory[(Word) (address + 1)] = (Byte) (value >> 8);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalImageBuilder::PokeCode
//
////////////////////////////////////////////////////////////////////////////////

void PascalImageBuilder::PokeCode (Word address, Byte value)
{
    if (m_info.IsApple3())
    {
        m_target.TryPoke (PascalAddress::GetDebugAddress (PascalAddress::Make (m_codeExtension, address)), value);
        return;
    }

    (m_info.is128K ? m_target.auxMemory : m_target.memory)[address] = value;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalImageBuilder::PeekCode
//
////////////////////////////////////////////////////////////////////////////////

Word PascalImageBuilder::PeekCode (Word address) const
{
    const std::vector<Byte> & memory = m_info.is128K ? m_target.auxMemory : m_target.memory;
    Byte                      low    = 0;
    Byte                      high   = 0;



    if (m_info.IsApple3())
    {
        m_target.TryPeek (PascalAddress::GetDebugAddress (PascalAddress::Make (m_codeExtension, address)),                low);
        m_target.TryPeek (PascalAddress::GetDebugAddress (PascalAddress::Make (m_codeExtension, (Word) (address + 1))), high);
        return (Word) (low | (high << 8));
    }

    return (Word) (memory[address] | (memory[(Word) (address + 1)] << 8));
}

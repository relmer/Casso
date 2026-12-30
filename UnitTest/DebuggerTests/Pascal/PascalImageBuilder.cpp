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
    std::copy (row.signature.begin(), row.signature.end(), m_target.memory.begin() + row.info.loader);

    for (Word fetch : { m_info.fetch, m_info.secondFetch })
    {
        if (fetch != 0)
        {
            m_target.memory[fetch]     = 0xB1;
            m_target.memory[fetch + 1] = m_info.ipc;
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

    PokeData ((Word) (m_info.segmentTable + segment.number * 2), seg);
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
    PokeData ((Word) (m_info.segmentCounts + segment * 2), count);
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
    PokeData ((Word) (frame.mp + 10), frame.sp);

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
    PokeData (m_info.seg,  seg);
    PokeData (m_info.jtab, GetJtab (seg, procedure));
    PokeData (m_info.ipc,  (Word) (GetEnter (seg, procedure) + offset));
    PokeData (m_info.mp,   mp);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalImageBuilder::Push
//
////////////////////////////////////////////////////////////////////////////////

void PascalImageBuilder::Push (Word value)
{
    m_target.registers.sp -= 2;
    PokeData ((Word) (0x101 + m_target.registers.sp), value);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalImageBuilder::PokeData
//
////////////////////////////////////////////////////////////////////////////////

void PascalImageBuilder::PokeData (Word address, Word value)
{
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



    return (Word) (memory[address] | (memory[(Word) (address + 1)] << 8));
}

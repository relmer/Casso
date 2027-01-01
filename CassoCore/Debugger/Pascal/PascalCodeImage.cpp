#include "Pch.h"

#include "Debugger/Pascal/PascalCodeImage.h"
#include "Sha1.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PascalCodeSegment::FindProcedure
//
////////////////////////////////////////////////////////////////////////////////

const PascalCodeProcedure * PascalCodeSegment::FindProcedure (int procedure) const
{
    bool  isInRange = procedure >= 1 && (size_t) procedure <= procedures.size();



    return (isInRange && procedures[procedure - 1].isPresent) ? &procedures[procedure - 1] : nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalCodeSegment::GetInstructions
//
////////////////////////////////////////////////////////////////////////////////

void PascalCodeSegment::GetInstructions (int procedure, std::vector<PCodeLine> & outLines) const
{
    const PascalCodeProcedure  * found = FindProcedure (procedure);



    outLines.clear();

    if (found == nullptr || found->isDamaged || found->isAssembly)
    {
        return;
    }

    PCodeDisassembler::Disassemble (PCodeDialect::Get (PCodeDialectId::Apple2), bytes, found->enter, found->end, found->attributes, outLines);

    for (PCodeLine & line : outLines)
    {
        auto  variable = std::ranges::find_if (variables, [&] (const Variable & one) { return std::ranges::contains (one.operands, line.offset + 1); });

        if (variable != variables.end())
        {
            line.first += variable->offset;
        }

        line.offset -= found->enter;

        if (line.target.has_value())
        {
            line.target = *line.target - found->enter;
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalCodeSegment::GetCode
//
////////////////////////////////////////////////////////////////////////////////

void PascalCodeSegment::GetCode (int procedure, std::vector<PCodeLine> & outLines) const
{
    const PCodeLine  * last = nullptr;



    GetInstructions (procedure, outLines);
    last = FindReturn (procedure, outLines);

    if (last != nullptr)
    {
        outLines.resize ((size_t) (last - outLines.data()) + 1);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalCodeSegment::FindReturn
//
//  The outer block of the operating system ends with XIT, and so does that of a
//  program compiled as part of it.
//
////////////////////////////////////////////////////////////////////////////////

const PCodeLine * PascalCodeSegment::FindReturn (int procedure, const std::vector<PCodeLine> & lines) const
{
    const PascalCodeProcedure  * found = FindProcedure (procedure);
    int                          exit  = (found != nullptr) ? (int) found->exit - (int) found->enter : 0;
    auto                         line  = std::ranges::find_if (lines, [=] (const PCodeLine & row) { return (int) row.offset >= exit && !row.isCase && row.isDefined && (PCodeDisassembler::IsReturn (row) || (PCodeOp) row.opcode == PCodeOp::Xit); });



    return (line != lines.end()) ? &*line : nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalCodeSegment::GetInstructionAt
//
////////////////////////////////////////////////////////////////////////////////

int PascalCodeSegment::GetInstructionAt (int procedure, int offset) const
{
    std::vector<PCodeLine>  lines;



    GetInstructions (procedure, lines);

    for (const PCodeLine & line : lines)
    {
        if (offset >= (int) line.offset && offset < (int) (line.offset + line.bytes.size()))
        {
            return (int) line.offset;
        }
    }

    return offset;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalCodeImage::ReadWord
//
////////////////////////////////////////////////////////////////////////////////

size_t PascalCodeImage::ReadWord (std::span<const Byte> bytes, size_t at)
{
    return (size_t) bytes[at] | ((size_t) bytes[at + 1] << 8);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalCodeImage::ReadProcedure
//
//  A pointer in the dictionary is the distance back to the attribute table,
//  and 0 is a procedure the segment doesn't have.
//
////////////////////////////////////////////////////////////////////////////////

PascalCodeProcedure PascalCodeImage::ReadProcedure (std::span<const Byte> bytes, int number, size_t pointer)
{
    PascalCodeProcedure  procedure;
    size_t               distance = ReadWord (bytes, pointer);



    if (distance == 0 || distance > pointer)
    {
        procedure.number    = number;
        procedure.isPresent = distance != 0;
        procedure.isDamaged = distance != 0;
        return procedure;
    }

    return ReadTable (bytes, number, pointer - distance);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalCodeImage::ReadTable
//
//  Below the attribute table's first word are the distances back to the first
//  instruction and to the exit code, then the sizes of the parameters and of the
//  data. On a 128K system the interpreter moves an assembly procedure from
//  auxiliary memory, where the segment is, to main memory.
//
////////////////////////////////////////////////////////////////////////////////

PascalCodeProcedure PascalCodeImage::ReadTable (std::span<const Byte> bytes, int number, size_t attributes)
{
    HRESULT              hr       = S_OK;
    PascalCodeProcedure  procedure;
    size_t               enterAt  = 0;
    size_t               exitAt   = 0;
    bool                 isInside = attributes >= 2;



    procedure.number    = number;
    procedure.isPresent = true;

    CBRF (isInside, procedure.isDamaged = true);

    procedure.attributes = attributes;
    procedure.isAssembly = bytes[attributes] == 0;

    enterAt  = attributes - 2;
    isInside = ReadWord (bytes, enterAt) <= enterAt;

    if (!isInside && procedure.isAssembly)
    {
        procedure.isMoved = true;
        procedure.enter   = enterAt;
        procedure.end     = enterAt;
        BAIL_OUT_IF (true, S_OK);
    }

    CBRF (isInside, procedure.isDamaged = true);

    procedure.enter = enterAt - ReadWord (bytes, enterAt);
    procedure.end   = enterAt;

    BAIL_OUT_IF (procedure.isAssembly, S_OK);

    isInside = attributes >= kPCodeTableBytes;
    CBRF (isInside, procedure.isDamaged = true);

    exitAt   = attributes - 4;
    isInside = ReadWord (bytes, exitAt) <= exitAt;
    CBRF (isInside, procedure.isDamaged = true);

    procedure.lexLevel       = (int8_t) bytes[attributes + 1];
    procedure.exit           = exitAt - ReadWord (bytes, exitAt);
    procedure.parameterBytes = (int) ReadWord (bytes, attributes - 6);
    procedure.dataBytes      = (int) ReadWord (bytes, attributes - kPCodeTableBytes);
    procedure.end            = attributes - kPCodeTableBytes;
    procedure.isDamaged      = procedure.exit < procedure.enter || procedure.enter > procedure.end;

Error:
    return procedure;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalCodeImage::ComputeHash
//
//  Each p-code procedure from its first instruction to its attribute table.
//  What is between two procedures isn't known in memory, where the operating
//  system's segment is in two parts, and doesn't run.
//
////////////////////////////////////////////////////////////////////////////////

std::string PascalCodeImage::ComputeHash (const PascalCodeSegment & segment)
{
    std::vector<Byte>  code;



    for (const PascalCodeProcedure & procedure : segment.procedures)
    {
        if (!procedure.isPresent || procedure.isDamaged || procedure.isAssembly)
        {
            continue;
        }

        code.insert (code.end(), segment.bytes.begin() + procedure.enter, segment.bytes.begin() + procedure.attributes + 2);
    }

    return Sha1::ToHex (Sha1::Compute (code));
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalCodeImage::TryReadSegment
//
////////////////////////////////////////////////////////////////////////////////

bool PascalCodeImage::TryReadSegment (std::vector<Byte> bytes, PascalCodeSegment & outSegment)
{
    size_t  size  = bytes.size();
    size_t  count = (size >= 2) ? bytes[size - 1] : 0;
    size_t  top   = (size >= 2) ? size - 2 : 0;
    bool    fits  = count > 0 && count * 2 <= top;



    if (!fits)
    {
        return false;
    }

    outSegment.number = bytes[top];
    outSegment.bytes  = std::move (bytes);
    outSegment.procedures.clear();

    for (size_t i = 1; i <= count; i++)
    {
        outSegment.procedures.push_back (ReadProcedure (outSegment.bytes, (int) i, top - i * 2));
    }

    outSegment.hash = ComputeHash (outSegment);

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalCodeImage::IsCodeFile
//
//  At least one slot has code, every slot with code is inside the file, and
//  every character of a segment's name can be typed.
//
////////////////////////////////////////////////////////////////////////////////

bool PascalCodeImage::IsCodeFile (std::span<const Byte> bytes)
{
    int   used   = 0;
    bool  isCode = bytes.size() > kBlockBytes;



    for (int slot = 0; slot < kSlots && isCode; slot++)
    {
        size_t  block  = ReadWord (bytes, slot * 4);
        size_t  length = ReadWord (bytes, slot * 4 + 2);

        if (block == 0 || length == 0)
        {
            continue;
        }

        isCode = block * kBlockBytes + length <= bytes.size();
        used++;

        for (size_t i = 0; i < kNameBytes && isCode; i++)
        {
            Byte  c = bytes[kNamesAt + slot * kNameBytes + i];

            isCode = c >= 0x20 && c < 0x7F;
        }
    }

    return isCode && used > 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalCodeImage::JoinSystemSegment
//
//  The operating system's segment 0 is in two slots, whose bytes are loaded to two
//  parts of memory. The dictionary is in the first one's, and its distances to the
//  procedures of the other are across what is between the parts. The parts are put
//  together here, the second first, and the distance between them is the one that
//  leads to every procedure's number.
//
////////////////////////////////////////////////////////////////////////////////

void PascalCodeImage::JoinSystemSegment (std::vector<PascalCodeSegment> & ioSegments)
{
    auto                  first     = std::ranges::find (ioSegments, 0, &PascalCodeSegment::number);
    auto                  second    = std::ranges::find_if (ioSegments, [] (const PascalCodeSegment & segment) { return segment.name.empty(); });
    size_t                top       = 0;
    size_t                size      = 0;
    PascalCodeSegment     joined;
    std::vector<size_t>   distances;
    std::optional<size_t> gap;



    if (first == ioSegments.end() || second == ioSegments.end() || first == second)
    {
        return;
    }

    top  = first->bytes.size() - 2;
    size = second->bytes.size();

    for (const PascalCodeProcedure & procedure : first->procedures)
    {
        size_t  pointer = top - (size_t) procedure.number * 2;

        distances.push_back ((procedure.isPresent && procedure.isDamaged) ? ReadWord (first->bytes, pointer) - pointer : 0);
    }

    //  How far below the first part an offset of 0 in the second one is.
    for (size_t start = size; start <= kMaxGap && !gap.has_value(); start++)
    {
        bool  isEach = true;

        for (size_t i = 0; i < distances.size() && isEach; i++)
        {
            isEach = distances[i] == 0 || (distances[i] <= start && start - distances[i] + 1 < size && start - distances[i] >= kPCodeTableBytes && second->bytes[start - distances[i]] == (Byte) (i + 1));
        }

        gap = isEach ? std::optional<size_t> (start) : std::nullopt;
    }

    if (!gap.has_value())
    {
        return;
    }

    joined       = *first;
    joined.bytes = second->bytes;
    joined.bytes.insert (joined.bytes.end(), first->bytes.begin(), first->bytes.end());

    for (size_t i = 0; i < joined.procedures.size(); i++)
    {
        PascalCodeProcedure  & procedure = joined.procedures[i];

        if (distances[i] != 0)
        {
            procedure = ReadTable (joined.bytes, (int) i + 1, *gap - distances[i]);
        }
        else if (procedure.isPresent)
        {
            procedure = ReadTable (joined.bytes, (int) i + 1, procedure.attributes + size);
        }
    }

    joined.hash = ComputeHash (joined);
    *first      = std::move (joined);
    ioSegments.erase (std::ranges::find_if (ioSegments, [] (const PascalCodeSegment & segment) { return segment.name.empty(); }));
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalCodeImage::ReadVariables
//
//  A record has an identifier, its kind, the format of the operands, and how many places
//  there are. The places follow, in separate records.
//
////////////////////////////////////////////////////////////////////////////////

void PascalCodeImage::ReadVariables (std::span<const Byte> bytes, size_t at, PascalCodeSegment & ioSegment)
{
    constexpr size_t  kKindAt  = 8;
    constexpr size_t  kCountAt = 12;
    constexpr size_t  kWordsAt = 14;
    size_t            kind     = kPublicVariable;
    size_t            count    = 0;
    int               next     = kFirstVariable;



    for (; at + kRecordBytes <= bytes.size() && kind != 0; at += kRecordBytes)
    {
        PascalCodeSegment::Variable  variable;

        kind  = ReadWord (bytes, at + kKindAt);
        count = (kind > 0 && kind <= kLastReference) ? ReadWord (bytes, at + kCountAt) : 0;

        if (kind == kPublicVariable || kind == kPrivateVariable)
        {
            variable.identifier.assign ((const char *) bytes.data() + at, kNameBytes);
            variable.identifier.erase (variable.identifier.find_last_not_of (' ') + 1);
            variable.isPrivate = kind == kPrivateVariable;
            variable.words     = (std::max) (1, (int) ReadWord (bytes, at + kWordsAt));
        }

        for (size_t i = 0; i < count && at + kRecordBytes + (i + 1) * 2 <= bytes.size(); i++)
        {
            size_t  place = ReadWord (bytes, at + kRecordBytes + i * 2);

            if (place + 1 < ioSegment.bytes.size())
            {
                variable.words = (std::max) (variable.words, (ioSegment.bytes[place] & 0x7F) * 0x100 + ioSegment.bytes[place + 1] + 1);
                variable.operands.push_back (place);
            }
        }

        at += (count + kPlacesPerRecord - 1) / kPlacesPerRecord * kRecordBytes;

        if (!variable.identifier.empty())
        {
            ioSegment.variables.push_back (std::move (variable));
        }
    }

    std::ranges::stable_sort (ioSegment.variables, {}, &PascalCodeSegment::Variable::isPrivate);

    for (PascalCodeSegment::Variable & variable : ioSegment.variables)
    {
        variable.offset = next;
        next           += variable.words;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalCodeImage::Read
//
//  A segment number is in the low byte of the slot's information word, and
//  in the segment's last word. A slot with no block is a data segment.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT PascalCodeImage::Read (
    std::span<const Byte>   bytes,
    PascalCodeImage       & outImage,
    std::string           & outError)
{
    HRESULT          hr           = S_OK;
    PascalCodeImage  image;
    std::string      hashes;
    bool             isLongEnough = bytes.size() > kBlockBytes;
    bool             hasSegments  = false;



    CBRF (isLongEnough, outError = "The file is shorter than a segment dictionary.");

    for (int slot = 0; slot < kSlots; slot++)
    {
        PascalCodeSegment  segment;
        size_t             block     = ReadWord (bytes, slot * 4);
        size_t             length    = ReadWord (bytes, slot * 4 + 2);
        size_t             start     = block * kBlockBytes;
        bool               isInside  = start + length <= bytes.size();
        bool               isSegment = false;

        if (block == 0 || length == 0)
        {
            continue;
        }

        for (size_t i = 0; i < kNameBytes; i++)
        {
            segment.name += (char) (bytes[kNamesAt + slot * kNameBytes + i] & 0x7F);
        }

        while (!segment.name.empty() && segment.name.back() == ' ')
        {
            segment.name.pop_back();
        }

        CBRF (isInside, outError = std::format ("Segment {} ends past the end of the file.", segment.name));

        isSegment = TryReadSegment (std::vector<Byte> (bytes.begin() + start, bytes.begin() + start + length), segment);
        CBRF (isSegment, outError = std::format ("The procedure dictionary of segment {} is damaged.", segment.name));

        if (ReadWord (bytes, kKindsAt + slot * 2) == kUnitKind)
        {
            ReadVariables (bytes, (start + length + kBlockBytes - 1) / kBlockBytes * kBlockBytes, segment);
        }

        hashes           += segment.hash;
        image.m_compiler  = bytes[kInfoAt + slot * 2 + 1] >> kCompilerShift;
        image.m_segments.push_back (std::move (segment));
    }

    JoinSystemSegment (image.m_segments);
    hasSegments = !image.m_segments.empty();
    CBRF (hasSegments, outError = "The file has no segments.");

    image.m_id.hash = Sha1::ToHex (Sha1::Compute (std::span<const Byte> ((const Byte *) hashes.data(), hashes.size())));
    outImage        = std::move (image);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalCodeImage::SetSource
//
////////////////////////////////////////////////////////////////////////////////

void PascalCodeImage::SetSource (const std::string & volume, const std::string & file, Word date)
{
    m_id.volume = volume;
    m_id.file   = file;
    m_date      = date;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalCodeImage::FindSegment
//
////////////////////////////////////////////////////////////////////////////////

const PascalCodeSegment * PascalCodeImage::FindSegment (int number) const
{
    auto  found = std::ranges::find_if (m_segments, [number] (const PascalCodeSegment & segment) { return segment.number == number; });



    return (found != m_segments.end()) ? &*found : nullptr;
}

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
        line.offset -= found->enter;

        if (line.target.has_value())
        {
            line.target = *line.target - found->enter;
        }
    }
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
//  and 0 is a procedure the segment doesn't have. Below the table's first
//  word are the distances back to the first instruction and to the exit
//  code, then the sizes of the parameters and of the data.
//
////////////////////////////////////////////////////////////////////////////////

PascalCodeProcedure PascalCodeImage::ReadProcedure (std::span<const Byte> bytes, int number, size_t pointer)
{
    HRESULT              hr         = S_OK;
    PascalCodeProcedure  procedure;
    size_t               distance   = ReadWord (bytes, pointer);
    size_t               attributes = pointer - distance;
    size_t               enterAt    = 0;
    size_t               exitAt     = 0;
    bool                 isInside   = distance <= pointer && attributes >= 2;



    procedure.number    = number;
    procedure.isPresent = distance != 0;

    BAIL_OUT_IF (!procedure.isPresent, S_OK);
    CBRF (isInside, procedure.isDamaged = true);

    procedure.attributes = attributes;
    procedure.isAssembly = bytes[attributes] == 0;

    enterAt  = attributes - 2;
    isInside = ReadWord (bytes, enterAt) <= enterAt;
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

        hashes += segment.hash;
        image.m_segments.push_back (std::move (segment));
    }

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

void PascalCodeImage::SetSource (const std::string & volume, const std::string & file)
{
    m_id.volume = volume;
    m_id.file   = file;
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

#include "Pch.h"

#include "Devices/Disk/Inspector/Rw18TrackDecoder.h"
#include "Devices/Disk/Rw18Format.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Rw18TrackDecoder::Decode
//
//  Every D5 9D with AA four nibbles later is an address field, whatever its
//  check value, so a bad one is listed at its place. Its data field follows
//  it when one is found.
//
////////////////////////////////////////////////////////////////////////////////

void Rw18TrackDecoder::Decode (const FramedTrack & track, const FieldMarks & marks, vector<LocatedField> & outFields) const
{
    int           n         = static_cast<int> (track.nibbles.size());
    size_t        standard  = outFields.size();
    int           i         = 0;
    int           dataIndex = 0;
    int           address   = 0;
    LocatedField  field;



    UNREFERENCED_PARAMETER (marks);

    if (n < Rw18Format::kAddressLength + Rw18Format::kDataLength)
    {
        return;
    }

    for (i = 0; i < n; i++)
    {
        if (!IsAddressAt (track, i) || IsInsideField (outFields, standard, i, n))
        {
            continue;
        }

        field = LocatedField();
        ReadAddressField (track, i, field);
        SetCellSpan      (track, field);

        address = static_cast<int> (outFields.size());
        outFields.push_back (field);

        if (!TryFindDataField (track, i + Rw18Format::kAddressLength, dataIndex))
        {
            continue;
        }

        field = LocatedField();
        ReadDataField (track, dataIndex % n, field);
        SetCellSpan   (track, field);

        field.pairedField              = address;
        outFields[address].pairedField = address + 1;
        outFields.push_back (field);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Rw18TrackDecoder::GetNibble
//
////////////////////////////////////////////////////////////////////////////////

Byte Rw18TrackDecoder::GetNibble (const FramedTrack & track, int index)
{
    return track.nibbles[static_cast<size_t> (index) % track.nibbles.size()].value;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Rw18TrackDecoder::IsInsideField
//
//  True when the nibble is inside one of the first fieldCount fields, the
//  ones the decoders before this one found.
//
////////////////////////////////////////////////////////////////////////////////

bool Rw18TrackDecoder::IsInsideField (const vector<LocatedField> & fields, size_t fieldCount, int index, int nibbleCount)
{
    bool    isInside = false;
    size_t  f        = 0;
    int     offset   = 0;



    for (f = 0; f < fieldCount && !isInside; f++)
    {
        offset   = (index + nibbleCount - fields[f].firstNibble % nibbleCount) % nibbleCount;
        isInside = offset < fields[f].nibbleCount;
    }

    return isInside;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Rw18TrackDecoder::IsAddressAt
//
////////////////////////////////////////////////////////////////////////////////

bool Rw18TrackDecoder::IsAddressAt (const FramedTrack & track, int index)
{
    return GetNibble (track, index) == Rw18Format::kMark0
        && GetNibble (track, index + 1) == Rw18Format::kMark1
        && GetNibble (track, index + Rw18Format::kAddressLength - 1) == Rw18Format::kAddressEnd;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Rw18TrackDecoder::ReadAddressField
//
//  A nibble outside the table makes the check value fail.
//
////////////////////////////////////////////////////////////////////////////////

void Rw18TrackDecoder::ReadAddressField (const FramedTrack & track, int index, LocatedField & outField)
{
    static constexpr int  kTrack  = 0;
    static constexpr int  kSector = 1;
    static constexpr int  kCheck  = 2;



    std::array<Byte, Rw18Format::kAddressNibbles>  values  = {};
    int                                            body    = index + Rw18Format::kMarkNibbles;
    bool                                           isValid = true;
    int                                            i       = 0;



    outField.role             = FieldRole::Address;
    outField.kind             = DiskFieldKind::Rw18;
    outField.firstNibble      = index;
    outField.bodyNibble       = body;
    outField.nibbleCount      = Rw18Format::kAddressLength;
    outField.prologueFound[0] = Rw18Format::kMark0;
    outField.prologueFound[1] = Rw18Format::kMark1;
    outField.epilogueFound[0] = Rw18Format::kAddressEnd;

    outField.isEpilogueStandard = true;

    for (i = 0; i < Rw18Format::kAddressNibbles; i++)
    {
        values[i] = DiskFieldFormat::TranslateNibble (DiskFieldKind::Sixteen, GetNibble (track, body + i));
        isValid   = isValid && values[i] != DiskFieldFormat::kNotInTable;
    }

    outField.track            = values[kTrack];
    outField.sector           = values[kSector];
    outField.checksumStored   = values[kCheck];
    outField.checksumComputed = static_cast<Byte> (values[kTrack] ^ values[kSector]);

    outField.isAddressChecksumGood = isValid && outField.checksumStored == outField.checksumComputed;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Rw18TrackDecoder::TryFindDataField
//
//  The data field's ID nibble is at most kIdSearchNibbles after the address
//  field. The place whose data field ends in D4 is taken; with none, the
//  first nibble that is not FF, since sync nibbles are between the fields.
//
////////////////////////////////////////////////////////////////////////////////

bool Rw18TrackDecoder::TryFindDataField (const FramedTrack & track, int afterAddress, int & outIndex)
{
    static constexpr Byte  kSync = 0xFF;



    bool  isFound = false;
    int   firstId = -1;
    int   k       = 0;



    for (k = 0; k <= Rw18Format::kIdSearchNibbles && !isFound; k++)
    {
        if (GetNibble (track, afterAddress + k + Rw18Format::kDataLength - 1) == Rw18Format::kDataEnd)
        {
            outIndex = afterAddress + k;
            isFound  = true;
        }
        else if (firstId < 0 && GetNibble (track, afterAddress + k) != kSync)
        {
            firstId = afterAddress + k;
        }
    }

    if (!isFound && firstId >= 0)
    {
        outIndex = firstId;
        isFound  = true;
    }

    return isFound;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Rw18TrackDecoder::ReadDataField
//
//  The ID nibble, the body and the checksum nibble. D4 is counted into the
//  field only when it is there.
//
////////////////////////////////////////////////////////////////////////////////

void Rw18TrackDecoder::ReadDataField (const FramedTrack & track, int index, LocatedField & outField)
{
    vector<Byte>      body (Rw18Format::kBodyNibbles, 0);
    Rw18SectorDecode  decode;
    int               i      = 0;
    int               end    = index + 1 + Rw18Format::kBodyNibbles + 1;
    bool              hasEnd = GetNibble (track, end) == Rw18Format::kDataEnd;
    bool              isSeen = false;



    outField.role             = FieldRole::Data;
    outField.kind             = DiskFieldKind::Rw18;
    outField.firstNibble      = index;
    outField.bodyNibble       = index + 1;
    outField.nibbleCount      = Rw18Format::kDataLength - (hasEnd ? 0 : 1);
    outField.prologueFound[0] = GetNibble (track, index);
    outField.epilogueFound[0] = GetNibble (track, end);

    outField.isEpilogueStandard = hasEnd;

    for (i = 0; i < Rw18Format::kBodyNibbles; i++)
    {
        body[i] = GetNibble (track, outField.bodyNibble + i);
    }

    Rw18Format::DecodeSector (body, GetNibble (track, end - 1), decode);

    outField.wideBytes             = decode.bytes;
    outField.invalidBody           = decode.invalidNibbles;
    outField.data.storedChecksum   = decode.storedChecksum;
    outField.data.computedChecksum = decode.computedChecksum;
    outField.data.isStoredValid    = decode.isStoredValid;
    outField.data.isChecksumGood   = decode.isChecksumGood;

    for (int at : decode.invalidNibbles)
    {
        isSeen = false;

        for (InvalidNibbleCount & seen : outField.data.invalidNibbles)
        {
            if (seen.value == body[at])
            {
                seen.count++;
                isSeen = true;
            }
        }

        if (!isSeen)
        {
            outField.data.invalidNibbles.push_back ({ body[at], 1 });
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Rw18TrackDecoder::SetCellSpan
//
//  The field's first and last cells, and whether noise or random bits are
//  inside it.
//
////////////////////////////////////////////////////////////////////////////////

void Rw18TrackDecoder::SetCellSpan (const FramedTrack & track, LocatedField & inOutField)
{
    int       n     = static_cast<int> (track.nibbles.size());
    uint32_t  cells = std::max<uint32_t> (track.cellCount, 1);
    int       last  = (inOutField.firstNibble + inOutField.nibbleCount - 1) % n;
    int       i     = 0;
    uint32_t  span  = 0;
    uint32_t  cell  = 0;



    inOutField.startCell = track.nibbles[inOutField.firstNibble % n].startCell;
    inOutField.endCell   = (track.nibbles[last].startCell + LatchFramer::kNibbleCells) % cells;
    inOutField.hasNoise  = false;

    for (i = 0; i < inOutField.nibbleCount && !inOutField.hasNoise; i++)
    {
        inOutField.hasNoise = track.nibbles[(inOutField.firstNibble + i) % n].isNoise;
    }

    span = (track.nibbles[last].startCell + LatchFramer::kNibbleCells + cells - inOutField.startCell) % cells;

    for (cell = 0; cell < span && !inOutField.hasNoise && cell < track.isRandomCell.size(); cell++)
    {
        inOutField.hasNoise = track.isRandomCell[(inOutField.startCell + cell) % cells] != 0;
    }
}

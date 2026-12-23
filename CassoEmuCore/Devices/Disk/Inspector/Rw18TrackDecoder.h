#pragma once

#include "Pch.h"

#include "Devices/Disk/Inspector/ITrackFormatDecoder.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Rw18TrackDecoder
//
//  RW18 address and data fields (Rw18Format). Decode adds them to the fields
//  already in the list, so it runs after the standard decoder, and a
//  candidate that starts inside a field already found is passed over.
//
//  An address field's check value is in checksumStored, with the exclusive OR
//  of its track and sector in checksumComputed. A data field's ID nibble is
//  its one prologue nibble, and its 768 bytes are in wideBytes.
//
////////////////////////////////////////////////////////////////////////////////

class Rw18TrackDecoder : public ITrackFormatDecoder
{
public:
    void  Decode (const FramedTrack & track, const FieldMarks & marks, vector<LocatedField> & outFields) const override;

private:
    static Byte  GetNibble        (const FramedTrack & track, int index);
    static bool  IsInsideField    (const vector<LocatedField> & fields, size_t fieldCount, int index, int nibbleCount);
    static bool  IsAddressAt      (const FramedTrack & track, int index);
    static void  ReadAddressField (const FramedTrack & track, int index, LocatedField & outField);
    static bool  TryFindDataField (const FramedTrack & track, int afterAddress, int & outIndex);
    static void  ReadDataField    (const FramedTrack & track, int index, LocatedField & outField);
    static void  SetCellSpan      (const FramedTrack & track, LocatedField & inOutField);
};

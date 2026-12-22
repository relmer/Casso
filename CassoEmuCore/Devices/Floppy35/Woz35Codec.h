#pragma once

#include "Pch.h"

class DiskImage;





////////////////////////////////////////////////////////////////////////////////
//
//  Woz35Codec
//
//  A WOZ image of a 3.5-inch disk as a buffer of 512-byte blocks, and an
//  edited buffer as the image again. Only the data fields of the blocks that
//  changed are written, so the rest of each track stays as it was captured.
//
////////////////////////////////////////////////////////////////////////////////

class Woz35Codec
{
public:
    static bool     IsWoz35 (const std::vector<Byte> & fileBytes);

    //  800 blocks for a one-sided disk or 1,600 for two. Fails when a block
    //  is missing or doesn't decode.
    static HRESULT  Load    (const std::vector<Byte> & fileBytes, std::vector<Byte> & outBlocks);

    //  On failure, outRefusalReason has a clause that follows the file's
    //  name, and outFileBytes is empty.
    static HRESULT  Save    (const std::vector<Byte>  & originalFileBytes,
                             const std::vector<Byte>  & editedBlocks,
                             std::vector<Byte>        & outFileBytes,
                             std::string              & outRefusalReason);

private:
    static int   GetSides        (const std::vector<Byte> & fileBytes);
    static void  ReadTrackBits   (const DiskImage & image, int slot, std::vector<Byte> & outBits);
    static void  WriteTrackBits  (DiskImage & image, int slot, const std::vector<Byte> & bits);

    //  Writes the changed sectors of one track and side. False when a changed
    //  sector isn't on the track.
    static bool  ReplaceSectors  (DiskImage                 & image,
                                  int                         track,
                                  int                         side,
                                  std::span<const Byte>       prior,
                                  std::span<const Byte>       edited);
};

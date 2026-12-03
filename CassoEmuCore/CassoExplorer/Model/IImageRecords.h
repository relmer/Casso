#pragma once

#include "Pch.h"

struct ImageContents;





////////////////////////////////////////////////////////////////////////////////
//
//  IImageRecords
//
//  What a disk image's volume directory contains, so a later read of the
//  same image, in this run or a later one, doesn't read and decode it again.
//  A small image's record is keyed by its content, and a large volume's by
//  its volume directory's blocks. A change to the image changes its key, so
//  a record is never used for bytes that aren't there.
//
//  Whether the image is a game's saved game is in the same record, since
//  finding out decodes the image too.
//
////////////////////////////////////////////////////////////////////////////////

class IImageRecords
{
public:
    enum class SavedGame
    {
        Unknown,
        None,
        Present,
    };

    virtual ~IImageRecords () = default;

    virtual bool       FindContents   (const std::wstring & path, ImageContents & outContents) = 0;
    virtual void       StoreContents  (const std::wstring & path, const ImageContents & contents) = 0;
    virtual SavedGame  FindSavedGame  (const std::wstring & path) = 0;
    virtual void       StoreSavedGame (const std::wstring & path, bool hasSavedGame) = 0;

    //  Deletes the image's record, so its next read decodes the image again.
    virtual void       Remove         (const std::wstring & path) = 0;

    //  Copies a large image's record to the path it was copied or moved to,
    //  so the copy isn't read again. A move deletes the record at the source.
    virtual void       CopyRecord     (const std::wstring & from, const std::wstring & to, bool isMove) = 0;
};

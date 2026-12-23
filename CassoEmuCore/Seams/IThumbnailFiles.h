#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  IThumbnailFiles
//
//  The files ThumbnailStore reads and writes: the disk images it has
//  thumbnails for, with their alternate data streams, and the files of its
//  cache folder. A stream's path is the image's with the stream's name after
//  it.
//
////////////////////////////////////////////////////////////////////////////////

class IThumbnailFiles
{
public:
    virtual ~IThumbnailFiles() = default;

    //  A whole file or stream. outBytes is empty on a failure to open it.
    virtual HRESULT  ReadFile   (const std::filesystem::path & path, std::vector<Byte> & outBytes) const = 0;

    //  A cache file, replaced when it exists. A missing folder is created.
    virtual HRESULT  WriteFile  (const std::filesystem::path & path, std::span<const Byte> bytes) = 0;

    //  A missing file isn't an error.
    virtual void     RemoveFile (const std::filesystem::path & path) = 0;

    virtual std::vector<std::filesystem::path>  ListFiles (const std::filesystem::path & folder) const = 0;

    //  The image's size and last write time.
    virtual HRESULT  GetStamp     (const std::filesystem::path & image, uint64_t & outSize, int64_t & outTime) const = 0;

    //  The picture and record streams of an image, with the image's times and
    //  attributes restored afterward. An empty PNG deletes the picture's
    //  stream, and an empty record deletes the record's.
    virtual HRESULT  WriteStreams (const std::filesystem::path & image, std::span<const Byte> png, const std::string & record) = 0;

    //  False for a path with no file to read a size from.
    virtual bool     TryGetSize   (const std::filesystem::path & file, uint64_t & outSize) const = 0;
    virtual int64_t  GetWriteTime (const std::filesystem::path & file) const = 0;

    //  Each file anywhere under a folder. False for a path that isn't a
    //  folder.
    virtual bool     TryListTree  (const std::filesystem::path & folder, std::vector<std::filesystem::path> & outFiles) const = 0;
};

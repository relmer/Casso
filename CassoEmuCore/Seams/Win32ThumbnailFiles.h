#pragma once

#include "Pch.h"

#include "Seams/IThumbnailFiles.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Win32ThumbnailFiles
//
//  IThumbnailFiles on the host's drives. It has no state, so any number of
//  threads can call it.
//
////////////////////////////////////////////////////////////////////////////////

class Win32ThumbnailFiles : public IThumbnailFiles
{
public:
    HRESULT  ReadFile   (const std::filesystem::path & path, std::vector<Byte> & outBytes) const override;
    HRESULT  WriteFile  (const std::filesystem::path & path, std::span<const Byte> bytes) override;
    void     RemoveFile (const std::filesystem::path & path) override;

    std::vector<std::filesystem::path>  ListFiles (const std::filesystem::path & folder) const override;

    HRESULT  GetStamp     (const std::filesystem::path & image, uint64_t & outSize, int64_t & outTime) const override;
    HRESULT  WriteStreams (const std::filesystem::path & image, std::span<const Byte> png, const std::string & record) override;
    bool     TryGetSize   (const std::filesystem::path & file, uint64_t & outSize) const override;
    int64_t  GetWriteTime (const std::filesystem::path & file) const override;
    bool     TryListTree  (const std::filesystem::path & folder, std::vector<std::filesystem::path> & outFiles) const override;

private:
    static bool  HasStreams (const std::filesystem::path & image);
};

#pragma once

#include "Pch.h"

#include "DiskCheck/ThumbnailStore.h"
#include "Seams/IThumbnailFiles.h"





////////////////////////////////////////////////////////////////////////////////
//
//  FakeThumbnailFiles
//
//  IThumbnailFiles in memory: each file's bytes and last write time by path,
//  and each stream's bytes by the image's path with the stream's name after
//  it.
//
////////////////////////////////////////////////////////////////////////////////

class FakeThumbnailFiles : public IThumbnailFiles
{
public:
    std::map<std::wstring, std::vector<Byte>>  files;
    std::map<std::wstring, std::vector<Byte>>  streams;
    std::map<std::wstring, int64_t>            times;

    bool  hasStreams   = true;    // false for a drive without them, as FAT is
    int   streamWrites = 0;       // calls to WriteStreams that wrote or deleted a stream


    //  Writes a file as another program does, with a new last write time. The
    //  streams of an earlier file at the path aren't removed.
    void  AddFile (const std::filesystem::path & path, const std::vector<Byte> & bytes)
    {
        files[path.wstring()] = bytes;
        times[path.wstring()] = ++m_clock;
    }


    //  The file and its streams under a new path.
    void  Rename (const std::filesystem::path & from, const std::filesystem::path & to)
    {
        files[to.wstring()] = files[from.wstring()];
        times[to.wstring()] = times[from.wstring()];

        for (const wchar_t * name : { ThumbnailStore::kStreamName, ThumbnailStore::kRecordStreamName })
        {
            if (streams.contains (from.wstring() + name))
            {
                streams[to.wstring() + name] = streams[from.wstring() + name];
            }
        }

        files.erase (from.wstring());
        times.erase (from.wstring());
        RemoveStreams (from);
    }


    void  RemoveStreams (const std::filesystem::path & image)
    {
        streams.erase (image.wstring() + ThumbnailStore::kStreamName);
        streams.erase (image.wstring() + ThumbnailStore::kRecordStreamName);
    }


    bool  HasStream (const std::filesystem::path & image, const wchar_t * name) const
    {
        return streams.contains (image.wstring() + name);
    }


    //  The picture's stream; empty with none.
    std::vector<Byte>  GetPicture (const std::filesystem::path & image) const
    {
        auto  found = streams.find (image.wstring() + ThumbnailStore::kStreamName);



        return found != streams.end() ? found->second : std::vector<Byte>();
    }


    HRESULT  ReadFile (const std::filesystem::path & path, std::vector<Byte> & outBytes) const override
    {
        auto  file   = files.find (path.wstring());
        auto  stream = streams.find (path.wstring());



        outBytes.clear();

        if (file == files.end() && stream == streams.end())
        {
            return HRESULT_FROM_WIN32 (ERROR_FILE_NOT_FOUND);
        }

        outBytes = file != files.end() ? file->second : stream->second;

        return S_OK;
    }


    HRESULT  WriteFile (const std::filesystem::path & path, std::span<const Byte> bytes) override
    {
        AddFile (path, std::vector<Byte> (bytes.begin(), bytes.end()));

        return S_OK;
    }


    void  RemoveFile (const std::filesystem::path & path) override
    {
        files.erase (path.wstring());
        times.erase (path.wstring());
    }


    std::vector<std::filesystem::path>  ListFiles (const std::filesystem::path & folder) const override
    {
        std::vector<std::filesystem::path>  found;



        for (const auto & [path, bytes] : files)
        {
            if (std::filesystem::path (path).parent_path() == folder)
            {
                found.push_back (path);
            }
        }

        return found;
    }


    HRESULT  GetStamp (const std::filesystem::path & image, uint64_t & outSize, int64_t & outTime) const override
    {
        bool  isFound = TryGetSize (image, outSize);



        outTime = GetWriteTime (image);

        return isFound ? S_OK : HRESULT_FROM_WIN32 (ERROR_FILE_NOT_FOUND);
    }


    HRESULT  WriteStreams (const std::filesystem::path & image, std::span<const Byte> png, const std::string & record) override
    {
        std::wstring  picture = image.wstring() + ThumbnailStore::kStreamName;
        std::wstring  fields  = image.wstring() + ThumbnailStore::kRecordStreamName;



        if (!files.contains (image.wstring()))
        {
            return HRESULT_FROM_WIN32 (ERROR_FILE_NOT_FOUND);
        }

        if (!hasStreams)
        {
            return HRESULT_FROM_WIN32 (ERROR_NOT_SUPPORTED);
        }

        streams.erase (picture);
        streams.erase (fields);

        if (!png.empty())
        {
            streams[picture].assign (png.begin(), png.end());
        }

        if (!record.empty())
        {
            streams[fields].assign (record.begin(), record.end());
        }

        streamWrites++;

        return S_OK;
    }


    bool  TryGetSize (const std::filesystem::path & file, uint64_t & outSize) const override
    {
        auto  found = files.find (file.wstring());



        outSize = found != files.end() ? found->second.size() : 0;

        return found != files.end();
    }


    int64_t  GetWriteTime (const std::filesystem::path & file) const override
    {
        auto  found = times.find (file.wstring());



        return found != times.end() ? found->second : 0;
    }


    bool  TryListTree (const std::filesystem::path & folder, std::vector<std::filesystem::path> & outFiles) const override
    {
        std::wstring  prefix = folder.wstring() + L"\\";



        outFiles.clear();

        for (const auto & [path, bytes] : files)
        {
            if (path.starts_with (prefix))
            {
                outFiles.push_back (path);
            }
        }

        return !outFiles.empty();
    }

private:
    int64_t  m_clock = 0;
};

#pragma once

#include "Pch.h"

#include "Core/JsonValue.h"
#include "Seams/Win32ThumbnailFiles.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ThumbnailRecord
//
//  What is stored beside a disk image's thumbnail: its boot result as the
//  manifest has it, the machine it was booted on, the reason, and the title
//  found on its text screen.
//
//  The version is the boot check's revision when the record was written.
//  Raise kVersion when a change to the boot check changes the verdict for
//  some images; a booted thumbnail with an older record is then booted again.
//  When only the images with one verdict can change, add a rule for them to
//  ThumbnailStore::IsCurrent, so the rest aren't booted again.
//
//  A disk the boot check didn't test, as one for hardware Casso doesn't
//  emulate, has a record and no thumbnail. So does a disk with no boot code,
//  unless the picture is of a saved game on it.
//
////////////////////////////////////////////////////////////////////////////////

struct ThumbnailRecord
{
    static constexpr int  kVersion              = 5;
    static constexpr int  kVersionNoZ80s        = 2;     // the last boot check with no machine that has a Z80 card
    static constexpr int  kVersionNoiseThirteen = 4;     // the last one that could boot a protected disk as 13-sector

    std::string  verdict;
    std::string  machine;
    std::string  reason;
    std::string  title;
    int          version     = kVersion;
    bool         isSavedGame = false;     // the picture is of a saved game, not a boot
};





////////////////////////////////////////////////////////////////////////////////
//
//  ThumbnailStore
//
//  A disk image's thumbnail, found by the image's content and not by its
//  path: a PNG in a cache folder whose file name is the SHA-256 of the image
//  file, with a JSON record beside it. A thumbnail the user set is a second
//  PNG for that hash, and is the one returned while it exists.
//
//  A copy of the thumbnail returned is in the image file's alternate data
//  stream, and its record in a second stream, with whether the user set it
//  and the cache's clear count when it was written. The streams go with the
//  file through a move or a copy on an NTFS volume, and through a write that
//  replaces the file, which changes its hash. A copy of a file's bytes alone,
//  a zip and a FAT volume have no streams; Find writes them again from the
//  cache, and takes streams the cache lacks into the cache, unless they were
//  written before the cache was last cleared. The file's last write time is
//  restored after a write to the streams.
//
//  The hash of a file is stored with its path, size and last write time,
//  so a file with the same three isn't read again.
//
////////////////////////////////////////////////////////////////////////////////

class ThumbnailStore
{
public:
    static constexpr const wchar_t *  kStreamName       = L":casso.thumbnail";
    static constexpr const wchar_t *  kRecordStreamName = L":casso.thumbnail.json";

    //  The images, their streams and the cache folder are read and written
    //  through `files`, or on the host's drives with none.
    explicit ThumbnailStore (std::filesystem::path folder, IThumbnailFiles * files = nullptr);

    IThumbnailFiles &  GetFiles () const { return m_files; }

    //  The folder under the user's local application data.
    static std::filesystem::path  GetDefaultFolder ();

    //  The SHA-256 of the image file, as lowercase hex.
    HRESULT  GetHash          (const std::filesystem::path & image, std::string & outHash);

    //  outPng is empty with no thumbnail in the cache or the stream. A
    //  current record stored with no thumbnail is returned with an empty
    //  outPng; otherwise outRecord has no verdict, and has the machine of an
    //  earlier check so the image is booted on it again.
    HRESULT  Find             (const std::filesystem::path & image, std::vector<Byte> & outPng, ThumbnailRecord & outRecord, bool & outIsUserSet);

    //  The thumbnail made by booting, and its record. An empty PNG stores
    //  the record alone.
    HRESULT  Store            (const std::filesystem::path & image, std::span<const Byte> png, const ThumbnailRecord & record);

    //  The thumbnail the user set, returned in place of the booted one.
    HRESULT  SetByUser        (const std::filesystem::path & image, std::span<const Byte> png);

    //  Removes the thumbnail the user set; the booted one is returned again.
    HRESULT  Remove           (const std::filesystem::path & image);

    //  Every thumbnail of an image and its streams; the image is booted again
    //  for a new one.
    HRESULT  RemoveAll        (const std::filesystem::path & image);

    //  Everything for a hash, for an image that was deleted.
    HRESULT  RemoveForDeleted (const std::string & hash);

    //  Every booted thumbnail and record, and with includeUserSet those the
    //  user set too. outUserSet is the count of those the user set.
    HRESULT  Clear            (bool includeUserSet, int & outUserSet);

    int      CountUserSet     () const;

    //  Whether a change to a file of the cache folder is to a thumbnail the
    //  user set, or a clear, which another process can make: a booted
    //  thumbnail is written only by the process that has it in view.
    static bool     IsUserChange (const std::filesystem::path & file);

    //  Whether a record is from the current boot check, or from an earlier
    //  one with a result that hasn't changed: any but an unclear one, or that
    //  of a disk for a Z80 card. A thumbnail the user set has no boot result, so its
    //  record is always current.
    static bool     IsCurrent    (const ThumbnailRecord & record, bool isUserSet);

    //  Whether a not-bootable result's reason is that the disk has no working
    //  boot code. The screen is then from the Apple's ROM, and isn't a
    //  thumbnail. A data disk whose boot code prints a message has boot code.
    static bool     IsNoBootCode (std::string_view reason);

    //  Whether a picture is the screen of a disk with no boot code, which an
    //  earlier version of Casso saved. The image is checked again.
    static bool     IsUnwanted   (const ThumbnailRecord & record, bool isUserSet, std::span<const Byte> png);

    //  A record from the cache or the stream. A record with no version is
    //  from before versions, which is version 0.
    static HRESULT  ParseRecord  (std::span<const Byte> bytes, ThumbnailRecord & outRecord, bool & outIsUserSet, int & outClears);

    //  The streams of one file written to another, for a write that replaces
    //  an image with a temporary file. A file with no stream isn't an error.
    static HRESULT  CopyStream (const std::filesystem::path & from, const std::filesystem::path & to);

private:
    struct Indexed
    {
        uint64_t     size = 0;
        int64_t      time = 0;
        std::string  hash;
    };

    using Fields = std::vector<std::pair<std::string, JsonValue>>;

    std::filesystem::path  GetPath            (const std::string & hash, const wchar_t * suffix) const;
    int                    GetClears          () const;
    std::string            FormatStreamRecord (const ThumbnailRecord & record, bool isUserSet) const;
    static Fields          GetRecordFields    (const ThumbnailRecord & record);
    static bool            IsHashName         (const std::wstring & file);
    HRESULT                ReadRecord         (const std::string & hash, ThumbnailRecord & outRecord) const;
    HRESULT                WriteRecord        (const std::string & hash, const ThumbnailRecord & record) const;
    HRESULT                RefreshStreams     (const std::filesystem::path & image, std::span<const Byte> png, const ThumbnailRecord & record, bool isUserSet) const;

    static constexpr const wchar_t *  s_kBooted    = L".png";
    static constexpr const wchar_t *  s_kByUser    = L".user.png";
    static constexpr const wchar_t *  s_kRecord    = L".json";
    static constexpr const wchar_t *  s_kClears    = L"clears.txt";
    static constexpr size_t           s_kHashChars = 64;

    Win32ThumbnailFiles                  m_hostFiles;
    IThumbnailFiles                    & m_files;
    std::filesystem::path                m_folder;
    mutable std::mutex                   m_lock;
    std::map<std::wstring, Indexed>      m_index;
};

#include "Pch.h"

#include "DiskCheck/ThumbnailStore.h"

#include "CassoLink/FullSend/FullSendDisk.h"
#include "CassoLink/FullSend/FullSendManifest.h"
#include "Core/JsonParser.h"
#include "Core/JsonValue.h"
#include "Core/JsonWriter.h"
#include "Core/PathResolver.h"
#include "Core/TextEncoding.h"
#include "DiskCheck/BootProbe.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ThumbnailStore::ThumbnailStore
//
////////////////////////////////////////////////////////////////////////////////

ThumbnailStore::ThumbnailStore (std::filesystem::path folder, IThumbnailFiles * files) :
    m_files  (files != nullptr ? *files : m_hostFiles),
    m_folder (std::move (folder))
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  ThumbnailStore::GetDefaultFolder
//
////////////////////////////////////////////////////////////////////////////////

std::filesystem::path ThumbnailStore::GetDefaultFolder()
{
    std::filesystem::path  dataFolder = PathResolver::GetDataFolder();



    return dataFolder.empty() ? std::filesystem::path() : dataFolder / L"Thumbnails";
}





////////////////////////////////////////////////////////////////////////////////
//
//  ThumbnailStore::GetPath
//
////////////////////////////////////////////////////////////////////////////////

std::filesystem::path ThumbnailStore::GetPath (const std::string & hash, const wchar_t * suffix) const
{
    return m_folder / (TextEncoding::NarrowToWide (hash) + suffix);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ThumbnailStore::CopyStream
//
//  A write that renames a temporary file over an image replaces the image's
//  streams with the temporary's, so the thumbnail and its record are copied
//  to it first. The image's hash changes with the write; Find takes the
//  streams into the cache for the new hash, a thumbnail the user set as one
//  the user set.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ThumbnailStore::CopyStream (const std::filesystem::path & from, const std::filesystem::path & to)
{
    HRESULT              hr        = S_OK;
    HRESULT              hrRead    = S_OK;
    Win32ThumbnailFiles  files;
    std::vector<Byte>    png;
    std::vector<Byte>    record;
    bool                 hasStream = false;



    hrRead = files.ReadFile (std::filesystem::path (from.wstring() + kStreamName), png);
    IGNORE_RETURN_VALUE (hrRead, S_OK);

    hrRead = files.ReadFile (std::filesystem::path (from.wstring() + kRecordStreamName), record);
    IGNORE_RETURN_VALUE (hrRead, S_OK);

    //  A record with no picture is for a disk the boot check didn't test.
    hasStream = !png.empty() || !record.empty();
    BAIL_OUT_IF (!hasStream, S_OK);

    hr = files.WriteStreams (to, png, std::string (record.begin(), record.end()));
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ThumbnailStore::GetHash
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ThumbnailStore::GetHash (const std::filesystem::path & image, std::string & outHash)
{
    HRESULT            hr      = S_OK;
    uint64_t           size    = 0;
    int64_t            time    = 0;
    std::wstring       key     = image.wstring();
    std::vector<Byte>  bytes;
    bool               isKnown = false;



    outHash.clear();

    hr = m_files.GetStamp (image, size, time);
    CHR (hr);

    {
        std::lock_guard  lock (m_lock);
        auto             found = m_index.find (key);

        isKnown = found != m_index.end() && found->second.size == size && found->second.time == time;
        outHash = isKnown ? found->second.hash : std::string();
    }

    BAIL_OUT_IF (isKnown, S_OK);

    hr = m_files.ReadFile (image, bytes);
    CHR (hr);

    hr = FullSendDisk::ComputeHash (bytes, outHash);
    CHR (hr);

    {
        std::lock_guard  lock (m_lock);

        m_index[key] = { size, time, outHash };
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ThumbnailStore::GetRecordFields
//
////////////////////////////////////////////////////////////////////////////////

ThumbnailStore::Fields ThumbnailStore::GetRecordFields (const ThumbnailRecord & record)
{
    Fields  fields;



    fields.emplace_back ("verdict", JsonValue (record.verdict));
    fields.emplace_back ("machine", JsonValue (record.machine));
    fields.emplace_back ("reason",  JsonValue (record.reason));
    fields.emplace_back ("title",   JsonValue (record.title));
    fields.emplace_back ("version", JsonValue ((double) record.version));

    if (record.isSavedGame)
    {
        fields.emplace_back ("savedGame", JsonValue (true));
    }

    return fields;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ThumbnailStore::ParseRecord
//
//  A record from the cache has neither of the stream's fields, and is not
//  the user's, with a clear count of 0.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ThumbnailStore::ParseRecord (std::span<const Byte> bytes, ThumbnailRecord & outRecord, bool & outIsUserSet, int & outClears)
{
    HRESULT         hr      = S_OK;
    JsonValue       root;
    JsonParseError  parseError;
    double          clears  = 0;
    double          version = 0;



    outRecord         = ThumbnailRecord();
    outRecord.version = 0;
    outIsUserSet      = false;
    outClears         = 0;

    hr = JsonParser::Parse (std::string (bytes.begin(), bytes.end()), root, parseError);
    CHR (hr);

    root.HasString ("verdict", outRecord.verdict);
    root.HasString ("machine", outRecord.machine);
    root.HasString ("reason",  outRecord.reason);
    root.HasString ("title",   outRecord.title);
    root.HasBool   ("userSet", outIsUserSet);
    root.HasBool   ("savedGame", outRecord.isSavedGame);

    if (root.HasNumber ("version", version))
    {
        outRecord.version = (int) version;
    }

    if (root.HasNumber ("clears", clears))
    {
        outClears = (int) clears;
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ThumbnailStore::FormatStreamRecord
//
////////////////////////////////////////////////////////////////////////////////

std::string ThumbnailStore::FormatStreamRecord (const ThumbnailRecord & record, bool isUserSet) const
{
    HRESULT              hr     = S_OK;
    Fields               fields = GetRecordFields (record);
    JsonWriter::Options  options;
    std::string          text;



    fields.emplace_back ("userSet", JsonValue (isUserSet));
    fields.emplace_back ("clears",  JsonValue ((double) GetClears()));

    hr = JsonWriter::Write (JsonValue (std::move (fields)), options, text);
    IGNORE_RETURN_VALUE (hr, S_OK);

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ThumbnailStore::GetClears
//
//  The count of clears of the cache, in a separate file in the cache's
//  folder, so every process that uses the cache reads the same count.
//
////////////////////////////////////////////////////////////////////////////////

int ThumbnailStore::GetClears() const
{
    std::vector<Byte>  bytes;
    HRESULT            hr     = m_files.ReadFile (m_folder / s_kClears, bytes);
    int                clears = 0;



    if (SUCCEEDED (hr))
    {
        clears = atoi (std::string (bytes.begin(), bytes.end()).c_str());
    }

    return clears;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ThumbnailStore::IsHashName
//
//  A cache file: an image's hash, then a suffix.
//
////////////////////////////////////////////////////////////////////////////////

bool ThumbnailStore::IsHashName (const std::wstring & file)
{
    return file.size() > s_kHashChars && std::all_of (file.begin(), file.begin() + s_kHashChars, [] (wchar_t ch) { return iswxdigit (ch) != 0; });
}





////////////////////////////////////////////////////////////////////////////////
//
//  ThumbnailStore::IsCurrent
//
//  An Apple /// disk that wasn't tested has an outdated record, from before
//  the boot check had the machine. Only those images are booted again, where
//  a new ThumbnailRecord::kVersion would boot every image again. An unclear
//  result can be a protected 16-sector disk that was booted as 13-sector.
//
////////////////////////////////////////////////////////////////////////////////

bool ThumbnailStore::IsCurrent (const ThumbnailRecord & record, bool isUserSet)
{
    bool  isUnclear    = record.verdict == FullSendManifest::kBootUnclear;
    bool  isBeforeZ80s = record.version == ThumbnailRecord::kVersionNoZ80s && record.reason != BootProbe::kpszNoZ80Before;
    bool  isSameResult = !isUnclear && (isBeforeZ80s || record.version == ThumbnailRecord::kVersionNoiseThirteen);
    bool  isApple3     = record.reason == BootProbe::kpszNoApple3;



    return isUserSet || (!isApple3 && (isSameResult || record.version >= ThumbnailRecord::kVersion));
}





////////////////////////////////////////////////////////////////////////////////
//
//  ThumbnailStore::IsNoBootCode
//
//  Only BootProbe's constants are used here. A call to BootProbe would link
//  the emulated machine into every program that copies a thumbnail.
//
////////////////////////////////////////////////////////////////////////////////

bool ThumbnailStore::IsNoBootCode (std::string_view reason)
{
    return reason == BootProbe::kpszNoBootCode   || reason == BootProbe::kpszNoBootSector
        || reason == BootProbe::kpszNoBootLoader || reason == BootProbe::kpszCpmDataDisk;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ThumbnailStore::IsUnwanted
//
////////////////////////////////////////////////////////////////////////////////

bool ThumbnailStore::IsUnwanted (const ThumbnailRecord & record, bool isUserSet, std::span<const Byte> png)
{
    return !isUserSet && !png.empty() && !record.isSavedGame && IsNoBootCode (record.reason);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ThumbnailStore::IsUserChange
//
////////////////////////////////////////////////////////////////////////////////

bool ThumbnailStore::IsUserChange (const std::filesystem::path & file)
{
    std::wstring  name = file.filename().wstring();



    return (IsHashName (name) && name.ends_with (s_kByUser)) || name == s_kClears;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ThumbnailStore::RefreshStreams
//
//  The streams written again when they don't have the thumbnail returned,
//  its record and the cache's clear count. A failure to write them, as on a
//  FAT volume or a read-only file, isn't an error.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ThumbnailStore::RefreshStreams (const std::filesystem::path & image, std::span<const Byte> png, const ThumbnailRecord & record, bool isUserSet) const
{
    HRESULT            hrPng        = S_OK;
    HRESULT            hrFields     = S_OK;
    HRESULT            hrParse      = S_OK;
    HRESULT            hrWrite      = S_OK;
    std::vector<Byte>  stream;
    std::vector<Byte>  fields;
    std::string        wanted       = FormatStreamRecord (record, isUserSet);
    bool               isSame       = false;
    bool               isValid      = false;
    ThumbnailRecord    streamRecord;
    bool               streamIsUser = false;
    int                streamClears = 0;



    hrPng    = m_files.ReadFile (std::filesystem::path (image.wstring() + kStreamName), stream);
    hrFields = m_files.ReadFile (std::filesystem::path (image.wstring() + kRecordStreamName), fields);

    //  A record with no picture matches a file with no picture's stream.
    isSame = (SUCCEEDED (hrPng) || png.empty()) && std::equal (stream.begin(), stream.end(), png.begin(), png.end());

    //  Streams with a current thumbnail of the same kind are left as they
    //  are, even when this cache's picture or record differs, as a disk
    //  booted on another machine does. Each Casso Explorer has its own cache,
    //  so two of them showing one folder would otherwise overwrite each
    //  other's streams without end.
    if (SUCCEEDED (hrPng) && !stream.empty() && SUCCEEDED (hrFields) && !png.empty())
    {
        hrParse = ParseRecord (fields, streamRecord, streamIsUser, streamClears);
        isValid = SUCCEEDED (hrParse)
                  && streamIsUser == isUserSet
                  && streamClears >= GetClears()
                  && IsCurrent (streamRecord, streamIsUser)
                  && !IsUnwanted (streamRecord, streamIsUser, stream);
    }

    if (!isValid && (!isSame || FAILED (hrFields) || std::string (fields.begin(), fields.end()) != wanted))
    {
        hrWrite = m_files.WriteStreams (image, png, wanted);
        IGNORE_RETURN_VALUE (hrWrite, S_OK);
    }

    return S_OK;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ThumbnailStore::ReadRecord
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ThumbnailStore::ReadRecord (const std::string & hash, ThumbnailRecord & outRecord) const
{
    HRESULT            hr        = S_OK;
    std::vector<Byte>  bytes;
    bool               isUserSet = false;
    int                clears    = 0;



    outRecord         = ThumbnailRecord();
    outRecord.version = 0;

    hr = m_files.ReadFile (GetPath (hash, s_kRecord), bytes);
    CHR (hr);

    hr = ParseRecord (bytes, outRecord, isUserSet, clears);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ThumbnailStore::WriteRecord
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ThumbnailStore::WriteRecord (const std::string & hash, const ThumbnailRecord & record) const
{
    HRESULT              hr = S_OK;
    JsonWriter::Options  options;
    std::string          text;



    hr = JsonWriter::Write (JsonValue (GetRecordFields (record)), options, text);
    CHR (hr);

    hr = m_files.WriteFile (GetPath (hash, s_kRecord), std::span<const Byte> ((const Byte *) text.data(), text.size()));
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ThumbnailStore::Find
//
//  The thumbnail the user set, or the booted one, or the streams' when the
//  cache has neither, which are then taken into the cache. Streams that
//  don't have the thumbnail returned are written again. A booted thumbnail
//  whose record is from an older boot check is not returned. With neither
//  thumbnail, a current record with a verdict is returned, and the image's
//  streams have the record and no picture.
//
//  Streams with an unwanted picture are left alone once this cache has the
//  image's record. An earlier Casso with the folder open writes its picture to
//  them again, and the two would overwrite each other's streams without end.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ThumbnailStore::Find (const std::filesystem::path & image, std::vector<Byte> & outPng, ThumbnailRecord & outRecord, bool & outIsUserSet)
{
    HRESULT            hr           = S_OK;
    HRESULT            hrRead       = S_OK;
    HRESULT            hrStream     = S_OK;
    std::string        hash;
    std::vector<Byte>  stream;
    std::vector<Byte>  fields;
    ThumbnailRecord    streamRecord;
    bool               streamIsUser = false;
    int                streamClears = 0;
    bool               isTaken      = false;
    bool               isUnwanted   = false;
    std::string        machine;



    outPng.clear();
    outRecord    = ThumbnailRecord();
    outIsUserSet = false;

    hr = GetHash (image, hash);
    CHR (hr);

    hrRead       = m_files.ReadFile (GetPath (hash, s_kByUser), outPng);
    outIsUserSet = SUCCEEDED (hrRead);

    if (!outIsUserSet)
    {
        hrRead = m_files.ReadFile (GetPath (hash, s_kBooted), outPng);
    }

    //  The streams the cache lacks, unless they are from before a clear:
    //  streams written with no record stream are treated as from before one.
    //  A record stream with no picture is taken when it has a verdict.
    if (FAILED (hrRead))
    {
        hrRead   = m_files.ReadFile (std::filesystem::path (image.wstring() + kStreamName), stream);
        hrStream = m_files.ReadFile (std::filesystem::path (image.wstring() + kRecordStreamName), fields);
        hrStream = SUCCEEDED (hrStream) ? ParseRecord (fields, streamRecord, streamIsUser, streamClears) : hrStream;
        isTaken  = SUCCEEDED (hrStream) ? streamClears >= GetClears() : GetClears() == 0;
        isTaken  = isTaken && (!stream.empty() || (SUCCEEDED (hrStream) && !streamIsUser && !streamRecord.verdict.empty()));

        //  A booted thumbnail from an older boot check is booted again.
        isUnwanted = IsUnwanted (streamRecord, streamIsUser, stream);
        isTaken    = isTaken && IsCurrent (streamRecord, streamIsUser) && !isUnwanted;
    }

    if (isTaken)
    {
        outPng       = stream;
        outIsUserSet = streamIsUser;

        if (!outPng.empty())
        {
            hrRead = m_files.WriteFile (GetPath (hash, streamIsUser ? s_kByUser : s_kBooted), outPng);
            IGNORE_RETURN_VALUE (hrRead, S_OK);
        }

        if (SUCCEEDED (hrStream))
        {
            hrRead = WriteRecord (hash, streamRecord);
            IGNORE_RETURN_VALUE (hrRead, S_OK);
        }
    }

    hrRead = ReadRecord (hash, outRecord);
    IGNORE_RETURN_VALUE (hrRead, S_OK);

    //  A thumbnail or record from an older boot check isn't returned, so the
    //  image is booted again. A record with no thumbnail needs a verdict.
    if (!IsCurrent (outRecord, outIsUserSet) || IsUnwanted (outRecord, outIsUserSet, outPng) || (outPng.empty() && outRecord.verdict.empty()))
    {
        machine = outRecord.machine.empty() ? streamRecord.machine : outRecord.machine;

        outPng.clear();
        outRecord         = ThumbnailRecord();
        outRecord.machine = machine;
        BAIL_OUT_IF (true, S_OK);
    }

    BAIL_OUT_IF (outPng.empty() && isUnwanted, S_OK);

    hr = RefreshStreams (image, outPng, outRecord, outIsUserSet);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ThumbnailStore::Store
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ThumbnailStore::Store (const std::filesystem::path & image, std::span<const Byte> png, const ThumbnailRecord & record)
{
    HRESULT            hr       = S_OK;
    HRESULT            hrUser   = S_OK;
    std::string        hash;
    std::vector<Byte>  byUser;



    hr = GetHash (image, hash);
    CHR (hr);

    if (png.empty())
    {
        m_files.RemoveFile (GetPath (hash, s_kBooted));
    }
    else
    {
        hr = m_files.WriteFile (GetPath (hash, s_kBooted), png);
        CHR (hr);
    }

    hr = WriteRecord (hash, record);
    CHR (hr);

    hrUser = m_files.ReadFile (GetPath (hash, s_kByUser), byUser);

    hr = SUCCEEDED (hrUser) ? RefreshStreams (image, byUser, record, true) : RefreshStreams (image, png, record, false);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ThumbnailStore::SetByUser
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ThumbnailStore::SetByUser (const std::filesystem::path & image, std::span<const Byte> png)
{
    HRESULT          hr       = S_OK;
    HRESULT          hrRecord = S_OK;
    std::string      hash;
    ThumbnailRecord  record;



    hr = GetHash (image, hash);
    CHR (hr);

    hr = m_files.WriteFile (GetPath (hash, s_kByUser), png);
    CHR (hr);

    hrRecord = ReadRecord (hash, record);
    IGNORE_RETURN_VALUE (hrRecord, S_OK);

    hr = RefreshStreams (image, png, record, true);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ThumbnailStore::Remove
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ThumbnailStore::Remove (const std::filesystem::path & image)
{
    HRESULT            hr       = S_OK;
    HRESULT            hrBooted = S_OK;
    HRESULT            hrStream = S_OK;
    std::string        hash;
    std::vector<Byte>  booted;
    ThumbnailRecord    record;



    hr = GetHash (image, hash);
    CHR (hr);

    m_files.RemoveFile (GetPath (hash, s_kByUser));

    hrBooted = m_files.ReadFile (GetPath (hash, s_kBooted), booted);

    //  With no booted thumbnail, the streams are deleted, so the one the user
    //  set isn't taken from them again.
    if (SUCCEEDED (hrBooted))
    {
        hrStream = ReadRecord (hash, record);
        IGNORE_RETURN_VALUE (hrStream, S_OK);

        hr = RefreshStreams (image, booted, record, false);
        CHR (hr);
    }
    else
    {
        hrStream = m_files.WriteStreams (image, {}, std::string());
        IGNORE_RETURN_VALUE (hrStream, S_OK);
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ThumbnailStore::RemoveAll
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ThumbnailStore::RemoveAll (const std::filesystem::path & image)
{
    HRESULT      hr       = S_OK;
    HRESULT      hrStream = S_OK;
    std::string  hash;



    hr = GetHash (image, hash);
    CHR (hr);

    hr = RemoveForDeleted (hash);
    CHR (hr);

    hrStream = m_files.WriteStreams (image, {}, std::string());
    IGNORE_RETURN_VALUE (hrStream, S_OK);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ThumbnailStore::RemoveForDeleted
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ThumbnailStore::RemoveForDeleted (const std::string & hash)
{
    for (const wchar_t * suffix : { s_kBooted, s_kByUser, s_kRecord })
    {
        m_files.RemoveFile (GetPath (hash, suffix));
    }

    return S_OK;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ThumbnailStore::CountUserSet
//
////////////////////////////////////////////////////////////////////////////////

int ThumbnailStore::CountUserSet() const
{
    int  count = 0;



    for (const std::filesystem::path & path : m_files.ListFiles (m_folder))
    {
        std::wstring  file = path.filename().wstring();

        count += (IsHashName (file) && file.ends_with (s_kByUser)) ? 1 : 0;
    }

    return count;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ThumbnailStore::Clear
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ThumbnailStore::Clear (bool includeUserSet, int & outUserSet)
{
    HRESULT                             hr     = S_OK;
    std::vector<std::filesystem::path>  doomed;
    std::string                         clears = std::to_string (GetClears() + 1);



    outUserSet = CountUserSet();

    for (const std::filesystem::path & path : m_files.ListFiles (m_folder))
    {
        std::wstring  file     = path.filename().wstring();
        bool          isByUser = file.ends_with (s_kByUser);
        bool          isOurs   = IsHashName (file) && (isByUser || file.ends_with (s_kBooted) || file.ends_with (s_kRecord));

        if (isOurs && (includeUserSet || !isByUser))
        {
            doomed.push_back (path);
        }
    }

    for (const std::filesystem::path & path : doomed)
    {
        m_files.RemoveFile (path);
    }

    //  An image's streams from before this are no longer taken into the cache.
    hr = m_files.WriteFile (m_folder / s_kClears, std::span<const Byte> ((const Byte *) clears.data(), clears.size()));
    CHR (hr);

Error:
    return hr;
}

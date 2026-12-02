#include "Pch.h"

#include "DiskCheck/ImageRecordStore.h"
#include "CassoLink/FullSend/FullSendDisk.h"
#include "Core/PathResolver.h"
#include "Core/TextEncoding.h"
#include "Devices/Disk/BlockVolumeOpener.h"
#include "Devices/Disk/IDiskFileIo.h"
#include "Devices/Disk/Partitions/PhysicalCards.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ImageRecordStore::ImageRecordStore
//
////////////////////////////////////////////////////////////////////////////////

ImageRecordStore::ImageRecordStore (std::filesystem::path folder) :
    m_folder (std::move (folder))
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  ImageRecordStore::GetDefaultFolder
//
////////////////////////////////////////////////////////////////////////////////

std::filesystem::path ImageRecordStore::GetDefaultFolder()
{
    std::filesystem::path  dataFolder = PathResolver::GetDataFolder();



    return dataFolder.empty() ? std::filesystem::path() : dataFolder / L"ImageRecords";
}





////////////////////////////////////////////////////////////////////////////////
//
//  ImageRecordStore::FindContents
//
////////////////////////////////////////////////////////////////////////////////

bool ImageRecordStore::FindContents (const std::wstring & path, ImageContents & outContents)
{
    Record  record;
    bool    isFound = Load (path, record) && record.hasContents;



    if (isFound)
    {
        outContents = std::move (record.contents);
    }

    return isFound;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ImageRecordStore::StoreContents
//
//  Replaces the contents in the image's record. A saved game found for the
//  same bytes stays in it.
//
////////////////////////////////////////////////////////////////////////////////

void ImageRecordStore::StoreContents (const std::wstring & path, const ImageContents & contents)
{
    Record  record;
    bool    isLoaded = Load (path, record);



    IGNORE_RETURN_VALUE (isLoaded, true);

    record.hasContents = true;
    record.contents    = contents;

    Save (path, record);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ImageRecordStore::FindSavedGame
//
////////////////////////////////////////////////////////////////////////////////

IImageRecords::SavedGame ImageRecordStore::FindSavedGame (const std::wstring & path)
{
    Record  record;
    bool    isFound = Load (path, record);



    return isFound ? record.savedGame : SavedGame::Unknown;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ImageRecordStore::StoreSavedGame
//
////////////////////////////////////////////////////////////////////////////////

void ImageRecordStore::StoreSavedGame (const std::wstring & path, bool hasSavedGame)
{
    Record     record;
    bool       isLoaded  = Load (path, record);
    SavedGame  savedGame = hasSavedGame ? SavedGame::Present : SavedGame::None;



    IGNORE_RETURN_VALUE (isLoaded, true);

    if (record.savedGame != savedGame || record.hash.empty())
    {
        record.savedGame = savedGame;
        Save (path, record);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ImageRecordStore::Remove
//
////////////////////////////////////////////////////////////////////////////////

void ImageRecordStore::Remove (const std::wstring & path)
{
    HRESULT          hr = S_OK;
    std::string      hash;
    std::error_code  error;



    hr = GetHash (path, hash);
    CHR (hr);

    {
        std::lock_guard  lock (m_lock);

        m_records.erase (hash);
        m_previous.erase (path);
    }

    std::filesystem::remove (GetCachePath (hash), error);

Error:
    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ImageRecordStore::CopyRecord
//
//  Windows copies a file's size and last write time with it, so the source's
//  key is made from the destination's.
//
////////////////////////////////////////////////////////////////////////////////

void ImageRecordStore::CopyRecord (const std::wstring & from, const std::wstring & to, bool isMove)
{
    HRESULT          hr      = S_OK;
    uint64_t         size    = 0;
    int64_t          time    = 0;
    std::string      fromKey;
    std::string      toKey;
    Record           record;
    bool             isFound = false;
    std::error_code  error;



    BAIL_OUT_IF (!TryStat (to, size, time) || !IsPathKeyed (to, size), S_OK);

    hr = GetPathKey (from, size, time, fromKey);
    CHR (hr);

    hr = GetPathKey (to, size, time, toKey);
    CHR (hr);

    isFound = LoadKey (fromKey, record);
    BAIL_OUT_IF (!isFound, S_OK);

    record.hash = toKey;
    Save (to, record);

    if (isMove)
    {
        {
            std::lock_guard  lock (m_lock);

            m_records.erase (fromKey);
            m_previous.erase (from);
        }

        std::filesystem::remove (GetCachePath (fromKey), error);
    }

Error:
    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ImageRecordStore::TryStat
//
//  The size and last write time of the file, or for a partition, of the
//  image file before the '|'.
//
////////////////////////////////////////////////////////////////////////////////

bool ImageRecordStore::TryStat (const std::wstring & path, uint64_t & outSize, int64_t & outTime)
{
    std::wstring               file    = path.substr (0, path.find (L'|'));
    WIN32_FILE_ATTRIBUTE_DATA  data    = {};
    BOOL                       hasData = ::GetFileAttributesExW (file.c_str(), GetFileExInfoStandard, &data);



    outSize = ((uint64_t) data.nFileSizeHigh << 32) | data.nFileSizeLow;
    outTime = (int64_t) (((uint64_t) data.ftLastWriteTime.dwHighDateTime << 32) | data.ftLastWriteTime.dwLowDateTime);

    return hasData && (data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) == 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ImageRecordStore::IsPathKeyed
//
////////////////////////////////////////////////////////////////////////////////

bool ImageRecordStore::IsPathKeyed (const std::wstring & path, uint64_t size)
{
    return size > kMaxImageBytes || path.find (L'|') != std::wstring::npos;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ImageRecordStore::GetPathKey
//
//  The path in lowercase, since Windows paths ignore case.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ImageRecordStore::GetPathKey (const std::wstring & path, uint64_t size, int64_t time, std::string & outKey)
{
    std::wstring       lower = path;
    std::string        text;
    std::vector<Byte>  bytes;



    std::transform (lower.begin(), lower.end(), lower.begin(), [] (wchar_t c) { return (wchar_t) ::towlower (c); });

    text = std::format ("path:{}|{}|{}", TextEncoding::WideToUtf8 (lower), size, time);
    bytes.assign (text.begin(), text.end());

    return FullSendDisk::ComputeHash (bytes, outKey);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ImageRecordStore::TryGetVolumeKey
//
////////////////////////////////////////////////////////////////////////////////

bool ImageRecordStore::TryGetVolumeKey (const std::wstring & path, std::string & outKey)
{
    HRESULT            hr     = S_OK;
    bool               isRead = false;
    std::vector<Byte>  bytes;



    outKey.clear();
    CBREx (m_fileIo != nullptr, E_NOTIMPL);

    isRead = BlockVolumeOpener::TryReadKeyBlocks (*m_fileIo, TextEncoding::WideToNarrow (path), bytes);
    CBR (isRead);

    //  A prefix no image file starts with, so a key is never the hash of a
    //  small image's bytes.
    bytes.insert (bytes.begin(), kVolumeKeyPrefix.begin(), kVolumeKeyPrefix.end());

    hr = FullSendDisk::ComputeHash (bytes, outKey);
    CHR (hr);

Error:
    return SUCCEEDED (hr);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ImageRecordStore::GetHash
//
//  A storage card has no write time, so its volume's key blocks are read on
//  every call. A card volume that isn't ProDOS or HFS has no record.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ImageRecordStore::GetHash (const std::wstring & path, std::string & outHash)
{
    HRESULT            hr          = S_OK;
    uint64_t           size        = 0;
    int64_t            time        = 0;
    bool               hasData     = false;
    std::string        text;
    std::vector<Byte>  bytes;
    bool               isKnown     = false;
    bool               isRead      = false;
    bool               isLarge     = false;
    bool               isOnCard    = false;
    bool               hasKey      = false;



    outHash.clear();

    isOnCard = PhysicalCards::IsOnCard (path);

    if (isOnCard)
    {
        hasKey = TryGetVolumeKey (path, outHash);
        CBREx (hasKey, E_NOTIMPL);
    }

    BAIL_OUT_IF (isOnCard, S_OK);

    hasData = TryStat (path, size, time);
    CBREx (hasData, HRESULT_FROM_WIN32 (ERROR_FILE_NOT_FOUND));

    {
        std::lock_guard  lock (m_lock);
        auto             found = m_index.find (path);

        isKnown = found != m_index.end() && found->second.size == size && found->second.time == time;
        outHash = isKnown ? found->second.hash : std::string();
    }

    BAIL_OUT_IF (isKnown, S_OK);

    isLarge = IsPathKeyed (path, size);

    if (isLarge && !TryGetVolumeKey (path, outHash))
    {
        hr = GetPathKey (path, size, time, outHash);
        CHR (hr);
    }
    else if (!isLarge)
    {
        isRead = ReadText (path, text);
        CBREx (isRead, HRESULT_FROM_WIN32 (ERROR_READ_FAULT));

        bytes.assign (text.begin(), text.end());

        hr = FullSendDisk::ComputeHash (bytes, outHash);
        CHR (hr);
    }

    {
        std::lock_guard  lock (m_lock);

        m_index[path] = { size, time, outHash };
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ImageRecordStore::Load
//
//  The record for the image's bytes: from memory, then the cache folder.
//  On false, outRecord is empty except for its hash.
//
////////////////////////////////////////////////////////////////////////////////

bool ImageRecordStore::Load (const std::wstring & path, Record & outRecord)
{
    HRESULT      hr      = S_OK;
    std::string  hash;
    bool         isFound = false;



    outRecord = Record();

    hr = GetHash (path, hash);

    if (SUCCEEDED (hr))
    {
        isFound = LoadKey (hash, outRecord);
    }

    if (!isFound)
    {
        outRecord      = Record();
        outRecord.hash = hash;
    }

    return isFound;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ImageRecordStore::LoadKey
//
//  The record for a key: from memory, then the cache folder.
//
////////////////////////////////////////////////////////////////////////////////

bool ImageRecordStore::LoadKey (const std::string & hash, Record & outRecord)
{
    HRESULT      hr        = S_OK;
    std::string  text;
    bool         isFound   = false;
    bool         isInCache = false;



    outRecord = Record();

    {
        std::lock_guard  lock (m_lock);
        auto             found = m_records.find (hash);

        isFound   = found != m_records.end();
        outRecord = isFound ? found->second : Record();
    }

    BAIL_OUT_IF (isFound, S_OK);

    isInCache = ReadText (GetCachePath (hash).wstring(), text);
    isFound   = isInCache && ImageRecordCodec::Parse (text, outRecord) && outRecord.hash == hash;

    if (isFound)
    {
        std::lock_guard  lock (m_lock);

        m_records[hash] = outRecord;
    }

Error:
    return isFound;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ImageRecordStore::Save
//
//  The record into memory and the cache folder. A
//  record of the path's earlier bytes is deleted from the cache, so each
//  image has the one record for what it contains now.
//
////////////////////////////////////////////////////////////////////////////////

void ImageRecordStore::Save (const std::wstring & path, const Record & record)
{
    HRESULT      hr       = S_OK;
    std::string  text;
    std::string  earlier;



    BAIL_OUT_IF (record.hash.empty(), S_OK);

    text = ImageRecordCodec::Format (record);

    {
        std::lock_guard  lock (m_lock);
        auto             found = m_previous.find (path);

        //  Every card put in a slot has the slot's path, so a record saved
        //  for another card isn't deleted.
        earlier = (found != m_previous.end() && found->second != record.hash && !PhysicalCards::IsOnCard (path)) ? found->second : std::string();

        m_records[record.hash] = record;
        m_previous[path]       = record.hash;
    }

    if (!earlier.empty())
    {
        std::error_code  error;

        std::filesystem::remove (GetCachePath (earlier), error);
    }

    hr = WriteText (GetCachePath (record.hash).wstring(), text);
    IGNORE_RETURN_VALUE (hr, S_OK);

Error:
    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ImageRecordStore::GetCachePath
//
////////////////////////////////////////////////////////////////////////////////

std::filesystem::path ImageRecordStore::GetCachePath (const std::string & hash) const
{
    return m_folder / (TextEncoding::NarrowToWide (hash) + L".json");
}





////////////////////////////////////////////////////////////////////////////////
//
//  ImageRecordStore::ReadText
//
////////////////////////////////////////////////////////////////////////////////

bool ImageRecordStore::ReadText (const std::wstring & path, std::string & outText)
{
    std::ifstream  in (path, std::ios::binary);
    bool           isOpen = in.is_open();



    outText.clear();

    if (isOpen)
    {
        outText.assign (std::istreambuf_iterator<char> (in), std::istreambuf_iterator<char>());
    }

    return isOpen && !in.bad();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ImageRecordStore::WriteText
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ImageRecordStore::WriteText (const std::wstring & path, const std::string & text)
{
    HRESULT          hr     = S_OK;
    std::error_code  error;
    std::ofstream    out;
    bool             isGood = false;



    std::filesystem::create_directories (std::filesystem::path (path).parent_path(), error);

    out.open (path, std::ios::binary | std::ios::trunc);
    out.write (text.data(), (std::streamsize) text.size());

    isGood = out.good();
    CBREx (isGood, HRESULT_FROM_WIN32 (ERROR_WRITE_FAULT));

Error:
    return hr;
}

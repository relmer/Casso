#pragma once

#include "Pch.h"

#include "CassoExplorer/Model/IImageRecords.h"
#include "CassoExplorer/Model/ImageRecordCodec.h"

class IDiskFileIo;





////////////////////////////////////////////////////////////////////////////////
//
//  ImageRecordStore
//
//  Image records as JSON files in a cache folder. The image file itself is
//  never written.
//
//  An image up to kMaxImageBytes is keyed by the SHA-256 of its file, so a
//  copy or rename made outside Casso finds its record. Hashing a larger image
//  costs more than reading its catalog, so a larger ProDOS or HFS volume, or
//  one on a storage card, is keyed by the SHA-256 of the blocks a change to
//  its volume directory writes. The record then follows the volume through a
//  copy, a rename or a card moved to another slot. Any other large image, or
//  a partition of an image file, is keyed by its path, size and last write
//  time.
//
//  The hash of a file is stored with its path, size and last write time,
//  so a file with the same three isn't read again. Safe to call from any
//  thread.
//
////////////////////////////////////////////////////////////////////////////////

class ImageRecordStore : public IImageRecords
{
public:
    static constexpr uint64_t          kMaxImageBytes   = 1024 * 1024;
    static constexpr std::string_view  kVolumeKeyPrefix = "CassoVolumeKey";

    explicit ImageRecordStore (std::filesystem::path folder);

    //  The file access a volume's key blocks are read through, which reads
    //  storage cards too. With none, every large image is keyed by its path.
    void  SetFileIo (IDiskFileIo * fileIo) { m_fileIo = fileIo; }

    //  The folder under the user's local application data.
    static std::filesystem::path  GetDefaultFolder ();

    bool       FindContents   (const std::wstring & path, ImageContents & outContents) override;
    void       StoreContents  (const std::wstring & path, const ImageContents & contents) override;
    SavedGame  FindSavedGame  (const std::wstring & path) override;
    void       StoreSavedGame (const std::wstring & path, bool hasSavedGame) override;
    void       Remove         (const std::wstring & path) override;
    void       CopyRecord     (const std::wstring & from, const std::wstring & to, bool isMove) override;

private:
    using Record = ImageRecordCodec::Record;

    struct Indexed
    {
        uint64_t     size = 0;
        int64_t      time = 0;
        std::string  hash;
    };

    static bool            TryStat         (const std::wstring & path, uint64_t & outSize, int64_t & outTime);
    static bool            IsPathKeyed     (const std::wstring & path, uint64_t size);
    static HRESULT         GetPathKey      (const std::wstring & path, uint64_t size, int64_t time, std::string & outKey);
    bool                   TryGetVolumeKey (const std::wstring & path, std::string & outKey);
    HRESULT                GetHash         (const std::wstring & path, std::string & outHash);
    bool                   Load            (const std::wstring & path, Record & outRecord);
    bool                   LoadKey         (const std::string & hash, Record & outRecord);
    void                   Save            (const std::wstring & path, const Record & record);
    std::filesystem::path  GetCachePath    (const std::string & hash) const;
    static bool            ReadText        (const std::wstring & path, std::string & outText);
    static HRESULT         WriteText       (const std::wstring & path, const std::string & text);

    std::filesystem::path                 m_folder;
    IDiskFileIo                         * m_fileIo = nullptr;
    std::mutex                            m_lock;
    std::map<std::wstring, Indexed>       m_index;
    std::map<std::string, Record>         m_records;
    std::map<std::wstring, std::string>   m_previous;   // the hash each path's record was last saved for
};

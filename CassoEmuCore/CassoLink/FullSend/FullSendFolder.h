#pragma once

#include "Pch.h"

#include "CassoLink/FullSend/FullSendLink.h"
#include "CassoLink/FullSend/FullSendManifest.h"

class IDiskFileIo;





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendImage
//
//  A disk as a Full Send read it: its sectors and what the read found, and
//  its raw capture when it was captured raw.
//
////////////////////////////////////////////////////////////////////////////////

struct FullSendImage
{
    std::vector<Byte>                 sectors;
    std::vector<std::pair<int, int>>  unreadable;
    FullSendReadReport                report;
    std::vector<Byte>                 raw;                      // a raw capture's WOZ, or empty
    std::vector<Byte>                 reads;                    // the raw capture's reads, when they are saved
    std::string                       marks;                    // what the raw capture marked
    bool                              writeProtected = false;
    bool                              isThirteen     = false;   // a 13-sector disk's sectors, saved as a .d13
    bool                              isBlocks       = false;   // a 3.5-inch disk's blocks; unreadable has each bad block, with -1
    bool                              as2mg          = true;    // a 3.5-inch disk's image is a .2mg, or a .po without it
};





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendFolder
//
//  The folder a Full Send writes to: its manifest and its images.
//
////////////////////////////////////////////////////////////////////////////////

class FullSendFolder
{
public:
    using RowMatch = std::function<bool (const FullSendRow & row)>;
    using Renames  = std::vector<std::pair<std::string, std::string>>;

    static constexpr const char *  kRawExtension      = ".woz";     // a raw capture's
    static constexpr const char *  kReadsExtension    = ".reads";   // replaces a raw capture's extension for its reads
    static constexpr const char *  kThirteenExtension = ".d13";     // a 13-sector disk's sectors

    FullSendFolder (IDiskFileIo & fileIo, std::string path, std::string extension);

    HRESULT                    Load            ();
    HRESULT                    Reload          ();
    HRESULT                    WriteManifest   ();
    HRESULT                    WriteImage      (const std::string & title, const FullSendImage & image, bool withRaw, std::string & outFile);
    HRESULT                    FindMovedImages (const RowMatch & matches, Renames & outRenames);
    const FullSendRow        * FindWithImage   (const RowMatch & matches);

    //  Matches the rows of the disk with this fingerprint: each row that has
    //  it, and the image a row that has it and no file is a duplicate of. Made
    //  from the manifest as it is now, so a reload or a rename needs a new one.
    RowMatch                   MakeDiskMatch   (const std::string & fingerprint) const;
    std::string                GetPath         (const std::string & file) const;
    static bool                IsRawCapture    (const std::string & image);
    static std::string         GetReadsName    (const std::string & image);
    static std::string         GetOldReadsName (const std::string & image);
    std::mutex               & GetLock         () const { return GetLock (m_path); }
    const std::string        & GetExtension    () const { return m_extension; }
    FullSendManifest         & GetManifest     ()       { return m_manifest; }
    const FullSendManifest   & GetManifest     () const { return m_manifest; }
    bool                       IsDamaged       () const { return m_damaged; }

    static std::mutex        & GetLock         (const std::string & folder);

private:
    HRESULT             ReadManifest           (const std::string & path);
    HRESULT             BuildImageFile         (const FullSendImage & image, bool withRaw, const std::string & extension, std::vector<Byte> & outBytes);
    HRESULT             WriteBeside            (const std::string & file, const FullSendImage & image, bool withRaw);
    HRESULT             HashUnlisted           ();
    HRESULT             RefreshFingerprints    ();
    bool                CanRefresh             (const FullSendRow & row);
    bool                HasImage               (const FullSendRow & row);
    std::string         FindFreeName           (const std::string & title, const std::string & extension);
    static std::string  FormatUnreadableBlocks (const std::vector<std::pair<int, int>> & unreadable);

    IDiskFileIo                                     & m_fileIo;
    std::string                                       m_path;
    std::string                                       m_extension;
    FullSendManifest                                  m_manifest;
    uint64_t                                          m_commitTag    = 1;
    bool                                              m_damaged      = false;    // the manifest could not be read

    //  The folder's images that the manifest doesn't list, by file name and
    //  hash, read once the first time a row's image is missing.
    std::vector<std::pair<std::string, std::string>>  m_unlisted;
    bool                                              m_unlistedRead = false;
};

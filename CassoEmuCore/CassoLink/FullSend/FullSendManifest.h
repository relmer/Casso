#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendRow
//
//  One disk in a Full Send's manifest. duplicateOf is the file name of the
//  earlier image whose hash this disk's image has. A duplicate an older
//  session listed has an empty file.
//
////////////////////////////////////////////////////////////////////////////////

struct FullSendRow
{
    int          sequence   = 0;
    std::string  file;
    int          drive      = 1;
    std::string  fingerprint;
    std::string  hash;
    std::string  time;
    int          unreadable = 0;
    std::string  status;
    std::string  duplicateOf;
    std::string  verification = "none";
    int          recovered  = 0;
    int          unreliable = 0;

    //  The image's boot result, as BootProbe::GetVerdictName has it, empty
    //  before the boot or for a row from before the check; and what its
    //  raw capture marked, as weak 3, 11; replaced 1.3, empty with nothing
    //  marked.
    std::string  boot;
    std::string  marks;

    //  Whether the disk was write-protected, as its image is.
    bool         writeProtected = false;

    //  The image's file-system verdict: ok, suspect, bad or none, empty
    //  before the check or for a row from before it.
    std::string  fsCheck;

    //  The disk's size in KB, 0 for a row from before the column; and a
    //  3.5-inch disk's unreadable blocks, as 12 340, empty with none.
    int          sizeKb = 0;
    std::string  badBlocks;
};





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendBoot
//
//  An image's boot result and file-system verdict, by its file, as the
//  manifest's columns have them.
//
////////////////////////////////////////////////////////////////////////////////

struct FullSendBoot
{
    std::string  file;
    std::string  boot;
    std::string  fsCheck;
};





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendRemoval
//
//  What deleting an image changed in a manifest: the rows removed, and each
//  changed row as it was before.
//
////////////////////////////////////////////////////////////////////////////////

struct FullSendRemoval
{
    std::vector<FullSendRow>  removed;
    std::vector<FullSendRow>  changed;

    bool  IsEmpty () const { return removed.empty() && changed.empty(); }
};





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendImageRows
//
//  An image's rows in a manifest, for the manifest of a folder it is moved or
//  copied to: its row, and those of its duplicates with no file.
//
////////////////////////////////////////////////////////////////////////////////

struct FullSendImageRows
{
    std::vector<FullSendRow>  rows;
    std::string               fingerprint;
    std::string               hash;

    //  The image's status in a folder without the image it repeats: a
    //  duplicate's is that of the earlier image, as the two are the same.
    std::string               statusAlone;

    //  The fingerprint version of the manifest the rows are from.
    int                       fingerprintVersion = 0;

    bool  IsEmpty () const { return rows.empty(); }
};





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendManifest
//
//  manifest.fullsend in a Full Send's folder, CSV in UTF-8 with one row per
//  disk after # comments: parsed once when a session starts, and formatted again
//  after each disk.
//  Pure: no I/O, no Win32.
//
////////////////////////////////////////////////////////////////////////////////

class FullSendManifest
{
public:
    static constexpr const char *  kFileName        = "manifest.fullsend";
    static constexpr const char *  kLegacyFileName  = "full-send.csv";
    static constexpr const char *  kStatusSent      = "sent";
    static constexpr const char *  kStatusDuplicate = "duplicate";
    static constexpr const char *  kStatusProtected = "likely-copy-protected";
    static constexpr const char *  kStatusRawCapture = "raw-capture";     // likely copy-protected, and its image a raw capture
    static constexpr const char *  kStatusDamaged   = "likely-damaged";
    static constexpr const char *  kStatusUnclear   = "unclear";
    static constexpr const char *  kStatusLegacyProtected = "possibly-protected";
    static constexpr const char *  kVerifyNone      = "none";
    static constexpr const char *  kVerifyFull      = "verified";
    static constexpr const char *  kVerifyPartial   = "partly-verified";
    static constexpr const char *  kBootBooted      = "booted";
    static constexpr const char *  kBootDidNotBoot  = "did-not-boot";
    static constexpr const char *  kBootNotBootable = "not-bootable";
    static constexpr const char *  kBootUnclear     = "unclear";
    static constexpr const char *  kBootNotTested   = "not-tested";
    static constexpr const char *  kCheckOk         = "ok";
    static constexpr const char *  kCheckSuspect    = "suspect";
    static constexpr const char *  kCheckBad        = "bad";
    static constexpr const char *  kCheckNone       = "none";       // no standard file system

    //  Raised when FullSendDisk::ComputeFingerprint changes, so a folder's
    //  older fingerprints are computed again. Version 2 added CP/M's directory
    //  track. A manifest from before the version was written has version 0.
    static constexpr int           kFingerprintVersion = 2;

    //  ERROR_INVALID_DATA for anything but a whole manifest, with no rows then.
    HRESULT            Parse           (std::span<const Byte> bytes);
    std::vector<Byte>  Format          () const;
    void               Add             (const FullSendRow & row) { m_rows.push_back (row); }
    int                GetNextSequence () const;
    bool               HasFingerprint  (const std::string & fingerprint) const;

    const std::vector<FullSendRow> &  GetRows () const { return m_rows; }
    std::vector<FullSendRow>       &  GetRows ()       { return m_rows; }

    //  The row of the image with this hash, or nullptr. A duplicate's row has
    //  no image, so it is passed over.
    const FullSendRow *  FindImageByHash (const std::string & hash) const;

    //  The latest row with this fingerprint, or nullptr.
    const FullSendRow *  FindByFingerprint (const std::string & fingerprint) const;

    //  Whether the rows' fingerprints were computed by this version's formula.
    bool                 HasCurrentFingerprints  () const { return m_fingerprintVersion >= kFingerprintVersion; }
    void                 SetFingerprintsCurrent  ()       { m_fingerprintVersion = kFingerprintVersion; }

    //  The fingerprint of the image's row. False when no row has the image, or
    //  the row has that fingerprint.
    bool                 SetFingerprint    (const std::string & name, const std::string & fingerprint);

    //  An image renamed in the folder: each row's file and duplicateOf with
    //  the old name, compared without case as Windows compares paths, are
    //  set to the new one. False when no row has the old name.
    bool                 RenameImage       (const std::string & oldName, const std::string & newName);

    //  The boot result and file-system verdict of the row with the file.
    //  False when no row has it, or the row has them.
    bool                 SetBoot           (const std::string & name, const std::string & boot, const std::string & fsCheck = std::string());

    //  An image deleted from the folder: its row is removed, and the rows that
    //  repeat it are changed or removed, as in RemoveImage's comment. What was
    //  removed and changed is returned so RestoreRows can put it back.
    FullSendRemoval      RemoveImage       (const std::string & name);

    //  A deletion's rows put back: the changed ones as they were, and the
    //  removed ones in order of their sequence. A row the manifest has
    //  already is left out.
    void                 RestoreRows       (const FullSendRemoval & removal);

    //  An image's rows, for another folder's manifest. Empty when no row has
    //  the image.
    FullSendImageRows    GetImageRows      (const std::string & name) const;
    bool                 HasImageRow       (const std::string & name) const;

    //  Whether a row with the name is for the same disk and image.
    bool                 HasSameImageRow   (const std::string & name, const FullSendImageRows & image) const;

    //  An image's rows added in order of sequence, with the image under
    //  `name`. `original` is the folder's file with the same image, or empty.
    void                 AddImageRows      (const FullSendImageRows & image, const std::string & name, const std::string & original);

private:
    static constexpr size_t  kColumns        = 18;
    static constexpr size_t  kCheckColumns   = 16;     // before the size and the unreadable blocks
    static constexpr size_t  kProtectColumns = 15;     // before the file-system check
    static constexpr size_t  kBootColumns    = 14;     // before write-protect
    static constexpr size_t  kPriorColumns   = 12;     // before the boot result and the capture's marks
    static constexpr size_t  kLegacyColumns  = 9;
    static constexpr size_t  kHashChars      = 64;

    static bool         IsHeader    (std::string_view line);
    static bool         TrySplitRow (std::string_view text, size_t & ioAt, std::vector<std::string> & outCells);
    static bool         TryParseInt (const std::string & text, int & outValue);
    static bool         IsHexHash   (const std::string & text);
    static bool         TryParseRow (const std::vector<std::string> & cells, FullSendRow & outRow);
    static std::string  QuoteCell   (const std::string & cell);

    std::vector<FullSendRow>  m_rows;
    int                       m_fingerprintVersion = kFingerprintVersion;
};

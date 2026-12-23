#pragma once

#include "Pch.h"

#include "CassoLink/FullSend/FullSendFolder.h"
#include "CassoLink/FullSend/FullSendManifest.h"
#include "CassoLink/FullSend/FullSendProtection.h"

class FullSendContext;
class FullSendDriveCheck;
struct FullSendCheckedDisk;





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendDiskSend
//
//  A disk sent from a drive into the folder: read, captured raw when it is
//  likely copy-protected, written and listed in the manifest, then booted
//  on the PC.
//
////////////////////////////////////////////////////////////////////////////////

enum class FullSendSendMode
{
    New,            // a disk the check found new
    Anyway,         // a repeat or a blank, sent on its drive's number
    Again,          // a disk whose image did not boot, read again with verified reads
    RawAgain,       // and one whose first image is the sectors of a disk that may be copy-protected
};

class FullSendDiskSend
{
public:
    using ClockFn = std::function<std::string()>;

    FullSendDiskSend (FullSendContext & context, FullSendDriveCheck & check, ClockFn clock);

    HRESULT  Send          (int drive, const FullSendCheckedDisk & checked, FullSendSendMode mode, const std::string & prefix, bool & outSent);
    void     SetProtection (const FullSendProtectionChoices & choices) { m_protection = choices; }
    bool     HasFileFailed () const                                    { return m_fileFailed; }

    //  Whether a 13-sector read's sectors with no data field, a bit for each in a
    //  word for each track, are only where a DOS 3.2 disk can have them.
    static bool  AreBlanksInFreeSpace (const std::vector<Byte> & sectors, const std::vector<Word> & blanks);

private:
    //  The blocks in each request of a 3.5-inch disk's read, and the reads of
    //  a block that failed in its run, the first and three more.
    static constexpr uint32_t  kBlockRun   = 32;
    static constexpr int       kBlockTries = 4;

    //  One disk as it is sent.
    struct Sending
    {
        int                          drive       = 0;
        FullSendSendMode             mode        = FullSendSendMode::New;
        const FullSendCheckedDisk  * checked     = nullptr;
        std::string                  prefix;
        std::string                  title;
        FullSendImage                image;
        bool                         same        = true;     // the disk didn't change during its read
        bool                         isRawRetry  = false;    // a raw capture of a disk sent as sectors just before
        FullSendRow                  first;                  // and that image's row
        bool                         isLikely    = false;    // likely copy-protected
        bool                         isProtected = false;    // and saved as its sectors
        bool                         hasEarlier  = false;    // a duplicate of an earlier image
        std::string                  earlier;                // and its file
        std::string                  match;                  // an image with the same sectors, sent anyway or not
        FullSendRow                  row;
    };

    HRESULT             Begin            (Sending & disk);
    HRESULT             Read             (Sending & disk);
    HRESULT             ReadBlockDisk    (Sending & disk);
    HRESULT             FindUsedBlocks   (Sending & disk, std::vector<bool> & outUsed, bool & outHasDisk);
    HRESULT             ReadFreeBlocks   (Sending & disk, std::vector<bool> used, bool & outHasDisk);
    HRESULT             ReadBlockRuns    (Sending & disk, const std::vector<bool> & toRead, uint32_t done, bool & outHasDisk);
    HRESULT             ReadOneBlock     (int drive, uint32_t block, std::vector<Byte> & ioImage, bool & outRead, bool & outHasDisk);
    HRESULT             EjectSent        (const Sending & disk);
    HRESULT             ReadWholeDisk    (int drive, const FullSendCheckedDisk & checked, FullSendImage & ioImage, bool & outSame);
    HRESULT             ReadThirteen     (Sending & disk);
    HRESULT             DropChanged      (Sending & disk);
    HRESULT             CaptureProtected (Sending & disk);
    HRESULT             CheckVolume      (Sending & disk);
    HRESULT             Record           (Sending & disk);
    HRESULT             Identify         (Sending & disk);
    void                BuildRow         (Sending & disk, int sequence, const std::string & hash);
    void                Tally            (Sending & disk);
    void                ReportSent       (const Sending & disk);
    HRESULT             AwaitBootCheck   (Sending & disk);
    void                MarkTracks       (int drive, const FullSendImage & image);
    static std::string  GetScreenName    (int sequence, const std::string & catalogTitle);
    static bool         IsAgain          (FullSendSendMode mode) { return mode == FullSendSendMode::Again || mode == FullSendSendMode::RawAgain; }

    FullSendContext                          & m_context;
    FullSendDriveCheck                       & m_check;
    ClockFn                                    m_clock;
    FullSendProtectionChoices                  m_protection;
    std::array<bool, FullSendScreen::kDrives>  m_deckShown  = {};
    bool                                       m_fileFailed = false;
};

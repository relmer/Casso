#pragma once

#include "Pch.h"

#include "CassoLink/CassoLinkHost.h"
#include "CassoLink/FullSend/FullSendLink.h"
#include "CassoLink/FullSend/FullSendScreen.h"
#include "CassoLink/FullSend/FullSendSession.h"
#include "CassoLink/FullSend/FullSendStatus.h"
#include "CassoLink/Session/CassoLinkCapture.h"
#include "CassoLink/Session/CassoLinkSessionTypes.h"

class CassoLinkSession;





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkFullSend
//
//  A Full Send as one operation on the session's thread: FullSendSession over
//  the link. A flag here has Cancel between requests, as the host clears its
//  flag when its next request starts.
//
////////////////////////////////////////////////////////////////////////////////

class CassoLinkFullSend : public IFullSendLink
{
public:
    explicit CassoLinkFullSend (CassoLinkSession & session);

    HRESULT  Run           (LinkOperation & operation);
    void     RequestCancel () { m_canceled = true; }

    bool                        HasDrive         (int drive) override;
    std::vector<FullSendDrive>  GetBlockDrives   () override;
    HRESULT                     ReadBlocks       (int drive, uint32_t first, uint32_t count, std::vector<Byte> & outData, Byte & outError) override;
    void                        SetBlockProgress (uint32_t done, uint32_t total) override { m_blocksDone = done; m_blocksTotal = total; }
    HRESULT                     GetBlockCount    (int drive, uint32_t & outBlocks) override;
    HRESULT                     ReadTrack        (int drive, int track, std::vector<Byte> & ioImage, bool & outHasDisk, bool & outWhole) override;
    HRESULT                     ReadDisk         (int drive, std::vector<Byte> & ioImage, std::span<const int> haveTracks, std::vector<std::pair<int, int>> & outUnreadable, FullSendReadReport & outReport) override;
    HRESULT                     ReadThirteenDisk (int drive, std::vector<Byte> & outSectors, std::vector<Word> & outBlanks, bool & outIsComplete) override;
    void                        SetMeasuring     (bool measuring) override { m_measuring = measuring; }
    HRESULT                     MeasureLayouts   (int drive, int tracks, std::vector<TrackLayout> & outLayouts) override;
    HRESULT                     ShowScreen       (const FullSendScreen & screen) override;
    HRESULT                     WaitForKey       (const std::vector<std::string> & lines, FullSendKey & outKey) override;
    HRESULT                     WaitForAnyKey    (const std::vector<std::string> & lines, Byte & outCode) override;
    HRESULT                     WaitForDiskOrKey (const std::vector<int> & drives, const std::vector<std::string> & lines, FullSendKey & outKey, int & outDrive) override;
    HRESULT                     EjectDisk        (int drive) override;
    bool                        IsVerifying      () override { return m_verifying; }
    void                        ToggleVerify     () override { m_verifying = !m_verifying; }
    bool                        IsBootstrapped   () override;
    HRESULT                     CaptureRaw       (int drive, bool withEarlier, std::vector<Byte> & outWoz, std::vector<Byte> & outReads, std::string & outMarks) override;
    HRESULT                     ProbeRaw         (int drive, const std::vector<Byte> & previous, std::vector<Byte> & outRevolution, bool & outSame) override;
    bool                        NoteImage        (const std::string & path) override;
    HRESULT                     AwaitBoot        (const std::string & file) override;
    bool                        HasBootTones     () override;
    bool                        IsWriteProtected (int drive) override;
    std::string                 GetModelName     () override;
    void                        Report           (const std::string & text) override;

    //  Whether a block device is a Full Send drive: a SmartPort unit of the
    //  3.5-inch type with a 400K or 800K disk.
    static bool  IsDisk35 (const CassoLinkBlockDevice & device);

    //  The time for a manifest's row: UTC, in ISO 8601.
    static std::string  GetUtcTime ();

    //  The Apple's history line for a session that ended for `reason`.
    static std::string  DescribeEnd (FullSendSession::EndReason reason, int sent, int bad, int duplicates);

    //  Waits up to limitMs for an image's boot result in `status`, calling
    //  keepAlive once for each slice of the wait with the slice's length. A
    //  failure from keepAlive ends the wait.
    static constexpr DWORD  s_kBootPollMs = 100;

    static HRESULT  AwaitBootResult (const FullSendStatus & status, const std::string & file, DWORD limitMs, const std::function<HRESULT (DWORD)> & keepAlive);

    //  The clocks a FullSendStatus is made with: seconds for times left,
    //  and the time of day for each activity line.
    static double       GetSeconds   ();
    static std::string  GetClockTime ();

    //  The Full Send window's model of this connection's session.
    const FullSendStatus &  GetStatus () const { return m_status; }
    FullSendStatus       &  GetStatus ()       { return m_status; }

private:
    HRESULT                      CheckStop   ();
    void                         NoteCapture (int drive, const CassoLinkCapture::Progress & where);
    const CassoLinkBlockDevice * FindDevice  (int drive) const;
    static FullSendKey           ToKey       (Byte code);

    HRESULT  ReadTrackOnce (int drive, int track, std::vector<Byte> & ioImage, std::vector<std::pair<int, int>> & outUnreadable);

    static constexpr DWORD  s_kBootWaitMs = 90000;

    CassoLinkSession   & m_session;
    LinkOperation      * m_operation = nullptr;
    std::atomic<bool>    m_canceled  { false };
    bool                 m_verifying = false;
    bool                 m_measuring = false;
    bool                 m_barFull   = false;   // the next request draws the drive's bar full
    FullSendScreen       m_lastScreen;
    FullSendStatus       m_status    { GetSeconds, GetClockTime };

    //  A 3.5-inch disk's read: the blocks before the next request, and in all.
    uint32_t  m_blocksDone  = 0;
    uint32_t  m_blocksTotal = 0;

    //  The 3.5-inch drives, by drive number from FullSendDrive::kFirstBlockDrive.
    std::map<int, CassoLinkBlockDevice>  m_disks35;

    //  The reads of each drive's latest raw capture, for a capture of the
    //  same disk again.
    std::array<std::vector<CassoLinkCapture::Position>, 2>  m_lastReads;
};

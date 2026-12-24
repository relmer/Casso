#include "Pch.h"

#include "CassoLink/Diagnostics/DiskCheckGate.h"
#include "CassoLink/CassoLinkCodec.h"
#include "CassoLink/CassoLinkHost.h"
#include "CassoLink/Diagnostics/IDiskCheckLink.h"
#include "CassoLink/Diagnostics/IDiskCheckPrompt.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DiskCheckGate::DiskCheckGate
//
////////////////////////////////////////////////////////////////////////////////

DiskCheckGate::DiskCheckGate (IDiskCheckLink & link, IDiskCheckPrompt & prompt, ClassifyFn classify, ReadyFn onReady) :
    m_link     (link),
    m_prompt   (prompt),
    m_classify (std::move (classify)),
    m_onReady  (std::move (onReady))
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskCheckGate::Open
//
//  A blocked disk is stopped before a write-protected one, since its message
//  is the more specific. The Apple waits with the motor on until the
//  go-ahead or Cancel, so every outcome but Go sends Cancel first, which
//  turns the motor off, and then displays its message. A check that fails
//  or that the Apple ends sends nothing more: the Apple isn't waiting, or
//  the wait ends at the Apple's time limit.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DiskCheckGate::Open (Byte drive, Byte command, std::span<const Byte> request, bool isConfirmedRun, DiskCheckOutcome & outOutcome, CassoLinkStatus & outStatus)
{
    HRESULT                hr          = S_OK;
    DiskCheckReply         reply;
    DiskCheckResult        result;
    DiskCheckOutcome       decision    = DiskCheckOutcome::Go;
    std::vector<Byte>      go (request.begin(), request.end());
    std::function<void()>  keepWaiting;
    bool                   isWaiting   = false;
    bool                   isReady     = true;



    outOutcome = DiskCheckOutcome::CheckFailed;
    outStatus  = {};

    keepWaiting = [this] ()
    {
        HRESULT  hrKeep = m_link.KeepDiskCheckWaiting();

        IGNORE_RETURN_VALUE (hrKeep, S_OK);
    };

    hr = m_link.RunDiskCheck (drive, reply, outStatus, isWaiting);
    CHR (hr);
    BAIL_OUT_IF (!isWaiting, S_OK);

    result = m_classify (reply);

    if (result.IsBlocked())
    {
        decision = DiskCheckOutcome::Blocked;
    }
    else if (result.isWriteProtected)
    {
        decision = DiskCheckOutcome::WriteProtected;
    }
    else if (ShouldConfirm (result, isConfirmedRun))
    {
        isReady  = m_prompt.ConfirmErase (DiskCheck::GetConfirmationText (result), keepWaiting);
        decision = isReady ? DiskCheckOutcome::Go : DiskCheckOutcome::Declined;
    }

    if (decision == DiskCheckOutcome::Go && m_onReady)
    {
        isReady  = m_onReady (result, command, go, keepWaiting);
        decision = isReady ? DiskCheckOutcome::Go : DiskCheckOutcome::Declined;
    }

    if (decision != DiskCheckOutcome::Go)
    {
        outOutcome = decision;

        hr = m_link.EndDiskCheck (outStatus);
        ShowStop (decision, result);
        CHR (hr);
    }
    else
    {
        hr = m_link.SendDiskCheckGo (command, go);
        CHR (hr);

        outOutcome = DiskCheckOutcome::Go;
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskCheckGate::ShouldConfirm
//
//  Any disk that isn't blocked, except a disk the test wrote: on a confirmed
//  run's later pass, a disk of an unknown format or with no address fields,
//  since a recognized format there is another disk; and a disk with the ID a
//  format and verify writes, whose data is a test pattern or an empty DOS
//  3.3 or ProDOS volume. A disk with the ID and files is confirmed, since it
//  may have been used since. A disk with no address fields is confirmed
//  because a copy-protected disk can read the same as an unformatted one.
//
////////////////////////////////////////////////////////////////////////////////

bool DiskCheckGate::ShouldConfirm (const DiskCheckResult & result, bool isConfirmedRun)
{
    bool  isPattern    = result.HasData() && result.format == DiskCheckFormat::Unknown;
    bool  isEmptyVol   = (result.format == DiskCheckFormat::Dos33 || result.format == DiskCheckFormat::ProDos) && !result.hasFiles;
    bool  isLaterPass  = isConfirmedRun && (isPattern || result.IsBlank());
    bool  isTestDisk   = result.hasDiskId && (isPattern || isEmptyVol);



    return !result.IsBlocked() && !isLaterPass && !isTestDisk;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskCheckGate::ShowStop
//
////////////////////////////////////////////////////////////////////////////////

void DiskCheckGate::ShowStop (DiskCheckOutcome outcome, const DiskCheckResult & result)
{
    if (outcome == DiskCheckOutcome::Blocked)
    {
        m_prompt.ShowBlocked (DiskCheck::GetBlockedMessage (result.blockedDisk));
    }
    else if (outcome == DiskCheckOutcome::WriteProtected)
    {
        m_prompt.ShowWriteProtected (DiskCheck::GetWriteProtectedMessage());
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskCheckGate::AddSectorPage
//
//  The sequence number's high four bits are the track's place in
//  kSectorTracks, and its low four bits the physical sector.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DiskCheckGate::AddSectorPage (std::span<const Byte> payload, DiskCheckReply & ioReply)
{
    HRESULT                  hr         = S_OK;
    size_t                   trackBytes = (size_t) DiskCheckReply::kSectorsPerTrack * DiskCheckReply::kSectorBytes;
    std::span<const Byte>    bytes;
    DiskCheckSectorTrack   * found      = nullptr;
    size_t                   place      = 0;
    int                      sector     = 0;
    int                      track      = 0;
    Word                     crc        = 0;
    bool                     isValid    = false;



    isValid = payload.size() == kPageBytes;
    CBREx (isValid, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    place  = (size_t) (payload[0] >> kSectorBits);
    sector = payload[0] & kSectorMask;
    bytes  = payload.subspan (1, DiskCheckReply::kSectorBytes);
    crc    = (Word) (payload[kPageBytes - 2] | (payload[kPageBytes - 1] << 8));

    isValid = place < kSectorTracks.size() && CassoLinkCodec::ComputeCrc (bytes) == crc;
    CBREx (isValid, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    track = kSectorTracks[place];

    for (DiskCheckSectorTrack & each : ioReply.sectorTracks)
    {
        if (each.track == track)
        {
            found = &each;
        }
    }

    if (found == nullptr)
    {
        ioReply.sectorTracks.push_back ({ track, 0, std::vector<Byte> (trackBytes, 0) });
        found = &ioReply.sectorTracks.back();
    }

    std::copy (bytes.begin(), bytes.end(), found->bytes.begin() + (ptrdiff_t) sector * DiskCheckReply::kSectorBytes);
    found->readMask = (Word) (found->readMask | (1u << sector));

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskCheckGate::ApplyCounts
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DiskCheckGate::ApplyCounts (std::span<const Byte> payload, DiskCheckReply & ioReply)
{
    HRESULT  hr      = S_OK;
    bool     isValid = payload.size() == kCountsBytes;



    CBREx (isValid, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    ioReply.isWriteProtected = (payload[0] & kWriteProtectedFlag) != 0;

    for (size_t track = 0; track < (size_t) DiskCheckReply::kTrackCount; track++)
    {
        ioReply.fields16[track] = payload[1 + 2 * track];
        ioReply.fields13[track] = payload[2 + 2 * track];
    }

Error:
    return hr;
}






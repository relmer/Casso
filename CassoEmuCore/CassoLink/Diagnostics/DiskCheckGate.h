#pragma once

#include "Pch.h"

#include "CassoLink/Diagnostics/DiskCheck.h"

class IDiskCheckLink;
class IDiskCheckPrompt;
struct CassoLinkStatus;





////////////////////////////////////////////////////////////////////////////////
//
//  DiskCheckOutcome
//
//  How a writing test's disk check ended: Go when the go-ahead and the
//  writing command were sent, and every other value when nothing was sent
//  that writes.
//
////////////////////////////////////////////////////////////////////////////////

enum class DiskCheckOutcome
{
    Go,
    Blocked,
    WriteProtected,
    Declined,
    CheckFailed,
};





////////////////////////////////////////////////////////////////////////////////
//
//  DiskCheckGate
//
//  The start of every writing test: the disk check, then the go-ahead with
//  the writing command only when the disk may be written. A blocked disk and
//  a write-protected disk end the check with a message, and a disk with data
//  or with no readable address field ends it unless the user confirms. A check that fails, or that the Apple
//  ends, writes nothing.
//
////////////////////////////////////////////////////////////////////////////////

class DiskCheckGate
{
public:
    using ClassifyFn = std::function<DiskCheckResult (const DiskCheckReply & reply)>;

    //  Called with a disk that may be written, before the go-ahead, and may
    //  change the request, for the disk's ID. False ends the check as
    //  Declined.
    using ReadyFn = std::function<bool (const DiskCheckResult & result, Byte command, std::vector<Byte> & ioRequest, const std::function<void()> & keepWaiting)>;

    //  The tracks the Apple reads as sectors, by the place a page's sequence
    //  number has in its high four bits.
    static constexpr std::array<int, 5>  kSectorTracks       = { 0, 1, 2, 3, 17 };
    static constexpr Byte                kWriteProtectedFlag = 0x01;
    static constexpr size_t              kCountsBytes        = 1 + 2 * (size_t) DiskCheckReply::kTrackCount;
    static constexpr size_t              kPageBytes          = 1 + (size_t) DiskCheckReply::kSectorBytes + 2;
    static constexpr int                 kSectorBits         = 4;
    static constexpr Byte                kSectorMask         = 0x0F;

    DiskCheckGate (IDiskCheckLink & link, IDiskCheckPrompt & prompt, ClassifyFn classify, ReadyFn onReady = nullptr);

    //  The check of `drive`, and with Go, the go-ahead with `command` and
    //  `request`. isConfirmedRun is set for a pass after the first of a run
    //  that went ahead: a disk with data of an unknown format, which is how
    //  the test's pattern reads, or with no address fields, which a bad drive
    //  can write, doesn't get a second confirmation. outStatus is the Status
    //  that ended the check, for any outcome but Go.
    HRESULT  Open (Byte drive, Byte command, std::span<const Byte> request, bool isConfirmedRun, DiskCheckOutcome & outOutcome, CassoLinkStatus & outStatus);

    static bool     ShouldConfirm (const DiskCheckResult & result, bool isConfirmedRun);

    //  A CMDDTPAGE of the check: the sequence number, the sector's 256 bytes
    //  and their CRC, low byte first. A page of the wrong size, a bad CRC or
    //  a place past kSectorTracks is ERROR_INVALID_DATA.
    static HRESULT  AddSectorPage (std::span<const Byte> payload, DiskCheckReply & ioReply);

    //  CMDDTCHECKR: the flags, then each track's 16-sector and 13-sector
    //  counts. Any other size is ERROR_INVALID_DATA.
    static HRESULT  ApplyCounts   (std::span<const Byte> payload, DiskCheckReply & ioReply);

private:
    void  ShowStop (DiskCheckOutcome outcome, const DiskCheckResult & result);

    IDiskCheckLink    & m_link;
    IDiskCheckPrompt  & m_prompt;
    ClassifyFn          m_classify;
    ReadyFn             m_onReady;
};

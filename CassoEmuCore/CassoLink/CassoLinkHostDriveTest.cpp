#include "Pch.h"

#include "CassoLink/CassoLinkHost.h"
#include "CassoLink/CassoLinkCodec.h"
#include "CassoLink/LinkProgram.h"
#include "CassoLink/Diagnostics/DiskCheck.h"
#include "CassoLink/Diagnostics/DiskCheckGate.h"





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkHost::RunDriveTest
//
//  The Apple sends nothing but the test's packets and its Status once it has
//  the request, and takes nothing but Cancel and the speed test's keepalive,
//  so the request is sent once: a lost request is the caller's to send
//  again. Each speed reading is acknowledged with the keepalive until Cancel
//  is requested; the Apple stops about 2 seconds after the last one.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkHost::RunDriveTest (Byte command, std::span<const Byte> request, const DriveTestReplyFn & reply, CassoLinkStatus & outStatus)
{
    HRESULT            hr          = S_OK;
    std::vector<Byte>  module;
    uint32_t           cancelCount = m_cancelCount;



    outStatus = {};

    hr = BuildDiagnosticsModule (command, module);
    CHR (hr);

    hr = EnsureModule (module);
    CHR (hr);

    hr = AwaitDriveTestStart (cancelCount);
    CHR (hr);

    hr = SendPacket (command, request);
    CHR (hr);

    hr = ReadDriveTestReplies (reply, outStatus);
    CHR (hr);

Error:
    EndDriveTest();
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkHost::IsDriveTest
//
//  Whether `command` starts a drive test or continues one after its disk
//  check. The results area is sent at once, so its request isn't one.
//
////////////////////////////////////////////////////////////////////////////////

bool CassoLinkHost::IsDriveTest (Byte command)
{
    return command == CassoLinkCodec::kDriveTestSpeed
        || command == CassoLinkCodec::kDriveTestVerify
        || command == CassoLinkCodec::kDriveTestScan
        || command == CassoLinkCodec::kDriveTestCheck
        || command == CassoLinkCodec::kDriveTestGo
        || command == CassoLinkCodec::kStepTestStep
        || command == CassoLinkCodec::kStepTestAlign
        || command == CassoLinkCodec::kDiskScanRead;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkHost::RunCheckedDriveTest
//
//  The check is in every diagnostics module with a writing command, so the
//  module the writing command is in is loaded first: the drive test module
//  for format and verify, and the step test module for the stepper test. The
//  whole run, the wait for the user's answer included, is
//  one drive test, so no other thread sends a packet to the Apple during
//  the wait for the go-ahead.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkHost::RunCheckedDriveTest (
    Byte                       drive,
    Byte                       command,
    std::span<const Byte>      request,
    IDiskCheckPrompt         & prompt,
    bool                       isConfirmedRun,
    const DriveTestReplyFn   & reply,
    CassoLinkStatus          & outStatus,
    DiskCheckOutcome         & outOutcome)
{
    HRESULT            hr          = S_OK;
    std::vector<Byte>  module;
    DiskCheckGate      gate (*this, prompt, &DiskCheck::Classify, m_diskReady);
    bool               isWriting   = command == CassoLinkCodec::kDriveTestVerify || command == CassoLinkCodec::kStepTestStep;
    uint32_t           cancelCount = m_cancelCount;



    outStatus  = {};
    outOutcome = DiskCheckOutcome::CheckFailed;

    CBRAEx (isWriting, E_INVALIDARG);

    hr = BuildDiagnosticsModule (command, module);
    CHR (hr);

    hr = EnsureModule (module);
    CHR (hr);

    hr = AwaitDriveTestStart (cancelCount);
    CHR (hr);

    hr = gate.Open (drive, command, request, isConfirmedRun, outOutcome, outStatus);
    CHR (hr);
    BAIL_OUT_IF (outOutcome != DiskCheckOutcome::Go, S_OK);

    hr = ReadDriveTestReplies (reply, outStatus);
    CHR (hr);

Error:
    EndDriveTest();
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkHost::RunDiskCheck
//
//  The pages come first, one for each sector that decoded, and CMDDTCHECKR
//  last. A Status in their place is the Apple's end of the check, as for no
//  drive or Cancel.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkHost::RunDiskCheck (Byte drive, DiskCheckReply & outReply, CassoLinkStatus & outStatus, bool & outIsWaiting)
{
    HRESULT          hr          = S_OK;
    CassoLinkPacket  packet;
    const Byte       request[]   = { drive };
    bool             isPage      = false;
    bool             isCounts    = false;



    outReply     = {};
    outStatus    = {};
    outIsWaiting = false;

    hr = SendPacket (CassoLinkCodec::kDriveTestCheck, request);
    CHR (hr);

    for (;;)
    {
        hr = ReadReply (packet);
        CHR (hr);

        if (packet.command == CassoLinkCodec::kStatus)
        {
            hr = ReadStatus (packet, outStatus);
            CHR (hr);
            break;
        }

        isPage   = packet.command == CassoLinkCodec::kDriveTestPage;
        isCounts = packet.command == CassoLinkCodec::kDriveTestCheckReply;
        CBREx (isPage || isCounts, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

        if (isPage)
        {
            hr = DiskCheckGate::AddSectorPage (packet.payload, outReply);
            CHR (hr);
            continue;
        }

        hr = DiskCheckGate::ApplyCounts (packet.payload, outReply);
        CHR (hr);

        outIsWaiting = true;
        break;
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkHost::SendDiskCheckGo
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkHost::SendDiskCheckGo (Byte command, std::span<const Byte> request)
{
    HRESULT            hr = S_OK;
    std::vector<Byte>  payload;



    payload.push_back (command);
    payload.insert (payload.end(), request.begin(), request.end());

    hr = SendPacket (CassoLinkCodec::kDriveTestGo, payload);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkHost::EndDiskCheck
//
//  Cancel ends the Apple's wait at its first byte.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkHost::EndDiskCheck (CassoLinkStatus & outStatus)
{
    HRESULT          hr       = S_OK;
    CassoLinkPacket  packet;
    bool             isStatus = false;



    outStatus = {};

    hr = SendCancel();
    CHR (hr);

    hr = ReadReply (packet);
    CHR (hr);

    isStatus = packet.command == CassoLinkCodec::kStatus;
    CBREx (isStatus, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    hr = ReadStatus (packet, outStatus);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkHost::ReadDriveTestReplies
//
//  A running test's packets until its Status. Each speed reading is
//  acknowledged with the keepalive until Cancel is requested.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkHost::ReadDriveTestReplies (const DriveTestReplyFn & reply, CassoLinkStatus & outStatus)
{
    HRESULT            hr      = S_OK;
    CassoLinkPacket    packet;
    bool               isReply = false;
    bool               isSpeed = false;
    bool               isData  = false;



    for (;;)
    {
        hr = ReadReply (packet);
        CHR (hr);

        if (packet.command == CassoLinkCodec::kStatus)
        {
            hr = ReadStatus (packet, outStatus);
            CHR (hr);
            break;
        }

        isReply = packet.command == CassoLinkCodec::kDriveTestSpeedReading
               || packet.command == CassoLinkCodec::kDriveTestTrack
               || packet.command == CassoLinkCodec::kDriveTestPhase
               || packet.command == CassoLinkCodec::kDriveTestScanReading
               || packet.command == CassoLinkCodec::kStepTestStepReading
               || packet.command == CassoLinkCodec::kStepTestAlignReading
               || packet.command == CassoLinkCodec::kDiskScanTrack
               || packet.command == CassoLinkCodec::kDriveTestPage;
        CBREx (isReply, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

        isSpeed = packet.command == CassoLinkCodec::kDriveTestSpeedReading;
        isData  = packet.command == CassoLinkCodec::kDriveTestPhase && packet.payload.size() >= 3 && packet.payload[1] == kDriveTestPhaseData;

        if (isSpeed && !m_cancelRequested)
        {
            hr = SendDriveTestAck();
            CHR (hr);
        }

        if (isData && m_driveTestData && !m_cancelRequested)
        {
            hr = SendDriveTestData (packet);
            CHR (hr);
        }

        if (reply)
        {
            reply (packet);
        }
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkHost::SendDriveTestData
//
//  The Apple reads the sector as the program's getsector reads it: Sector
//  data with the sector's CRC, or a sector of one value. The track and
//  sector are the request's.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkHost::SendDriveTestData (const CassoLinkPacket & packet)
{
    HRESULT                                        hr      = S_OK;
    std::array<Byte, CassoLinkCodec::kSectorSize>  data    = {};
    std::vector<Byte>                              bytes;
    Byte                                           track   = packet.payload[0];
    Byte                                           sector  = packet.payload[2];
    bool                                           isBlank = false;



    hr = m_driveTestData (track, sector, data);
    CHR (hr);

    isBlank = std::all_of (data.begin(), data.end(), [&data] (Byte value) { return value == data[0]; });

    if (isBlank)
    {
        hr = CassoLinkCodec::EncodeSectorBlank (track, sector, data[0], bytes);
        CHR (hr);
    }
    else
    {
        hr = CassoLinkCodec::EncodeSectorData (track, sector, data, bytes);
        CHR (hr);
    }

    hr = Send (bytes);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkHost::ReadDiskSectors
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkHost::ReadDiskSectors (std::span<const Byte> request, const DiskReplyFn & reply, CassoLinkStatus & outStatus)
{
    return RunDriveTest (CassoLinkCodec::kDiskScanRead, request, reply, outStatus);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkHost::CaptureDiskTrack
//
//  The capture module is loaded first when the program has another. With the
//  build for a language card, the read isn't compared with a stored turn.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkHost::CaptureDiskTrack (Byte drive, Byte position, bool isRecalibrated, std::vector<Byte> & outBytes, CassoLinkStatus & outStatus)
{
    HRESULT            hr     = S_OK;
    Byte               delay  = isRecalibrated ? kRecalibrate : (Byte) 0;
    std::vector<Byte>  module;
    CaptureTiming      timing;



    for (int attempt = 0; attempt < kCaptureAttempts; attempt++)
    {
        if (attempt > 0)
        {
            hr = RecoverLine();
            CHR (hr);
        }

        hr = BuildCaptureModule (module);
        CHR (hr);

        hr = EnsureModule (module);

        if (SUCCEEDED (hr))
        {
            hr = CaptureQuarterTrack (drive, position, delay, kCaptureBarStart, kCaptureBarEnd, kNoSync, {}, outBytes, outStatus, timing);
        }

        if (SUCCEEDED (hr) || hr == HRESULT_FROM_WIN32 (ERROR_CANCELLED))
        {
            break;
        }
    }

    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkHost::ReadDriveTestResults
//
//  Each page arrives as the program's sendpage builds it: its number as the
//  sequence number, 256 bytes and their CRC, low byte first. A page out of
//  order, of the wrong size or with a bad CRC is ERROR_INVALID_DATA.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkHost::ReadDriveTestResults (std::vector<Byte> & outResults, CassoLinkStatus & outStatus)
{
    HRESULT                hr    = S_OK;
    CassoLinkPacket        packet;
    std::span<const Byte>  bytes;
    Word                   crc   = 0;
    bool                   valid = false;



    outResults.clear();
    outStatus = {};

    hr = RequestModule (CassoLinkCodec::kDriveTestResults, {}, packet);
    CHR (hr);

    for (size_t page = 0; page < kDriveTestResultsPages; page++)
    {
        if (page > 0)
        {
            hr = ReadReply (packet);
            CHR (hr);
        }

        valid = packet.command == CassoLinkCodec::kDriveTestPage && packet.payload.size() == 1 + CassoLinkCodec::kPageSize + 2 && packet.payload[0] == (Byte) page;
        CBREx (valid, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

        bytes = std::span<const Byte> (packet.payload).subspan (1, CassoLinkCodec::kPageSize);
        crc   = (Word) (packet.payload[1 + CassoLinkCodec::kPageSize] | (packet.payload[2 + CassoLinkCodec::kPageSize] << 8));
        valid = CassoLinkCodec::ComputeCrc (bytes) == crc;
        CBREx (valid, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

        outResults.insert (outResults.end(), bytes.begin(), bytes.end());
    }

    hr = ReadReply (packet);
    CHR (hr);

    hr = ReadStatus (packet, outStatus);
    CHR (hr);

Error:
    if (FAILED (hr))
    {
        outResults.clear();
    }

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkHost::BuildDriveTestModule
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkHost::BuildDriveTestModule (std::vector<Byte> & outModule) const
{
    return LinkProgram::BuildDriveTestModule (outModule, m_programChip, m_faultProgram);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkHost::BuildDiagnosticsModule
//
//  The module with `command`: the step test module for the quarter-track
//  scan, the stepper test and the alignment reads, the disk scan module for
//  the sector scan, and the drive test module for the rest.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkHost::BuildDiagnosticsModule (Byte command, std::vector<Byte> & outModule) const
{
    HRESULT  hr         = S_OK;
    bool     isStepTest = command == CassoLinkCodec::kDriveTestScan
                       || command == CassoLinkCodec::kStepTestStep
                       || command == CassoLinkCodec::kStepTestAlign;
    bool     isDiskScan = command == CassoLinkCodec::kDiskScanRead;



    if (isStepTest)
    {
        hr = LinkProgram::BuildStepTestModule (outModule, m_programChip, m_faultProgram);
        CHR (hr);
    }
    else if (isDiskScan)
    {
        hr = LinkProgram::BuildDiskScanModule (outModule, m_programChip, m_faultProgram);
        CHR (hr);
    }
    else
    {
        hr = BuildDriveTestModule (outModule);
        CHR (hr);
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkHost::SendDriveTestAck
//
//  The keepalive is one byte outside any packet, which the Apple's 6551 has
//  room for while the test reads the drive. Like Cancel, it is sent past the gate
//  on every other packet during a test, since it goes through Send and not
//  SendPacket.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkHost::SendDriveTestAck()
{
    HRESULT     hr     = S_OK;
    const Byte  ack[]  = { CassoLinkCodec::kDriveTestAck };



    if (m_trace)
    {
        m_trace (true, "Drive test keepalive");
    }

    hr = Send (ack);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkHost::AwaitDriveTestStart
//
//  The client's Ready, then the drive test's start. A Cancel after
//  `cancelCount` was read, sent before the test started, ends the run with
//  ERROR_CANCELLED, and the request isn't sent: the client takes a Cancel while it
//  sends a reply as its first byte alone, and the bytes after it, a request
//  sent next among them, as the rest of a damaged packet, which it drops.
//  A second Ready is read first, sent once the client is idle again past
//  the damaged packet, so the client receives the next request whole.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkHost::AwaitDriveTestStart (uint32_t cancelCount)
{
    HRESULT  hr         = S_OK;
    bool     isCanceled = false;



    hr = AwaitReady();
    CHR (hr);

    isCanceled = m_cancelCount != cancelCount;

    if (isCanceled)
    {
        hr = AwaitReady();
        CHR (hr);
    }

    CBREx (!isCanceled, HRESULT_FROM_WIN32 (ERROR_CANCELLED));

    BeginDriveTest();

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkHost::BeginDriveTest
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkHost::BeginDriveTest()
{
    std::lock_guard<std::mutex>  lock (m_driveTestLock);



    m_driveTestThread  = std::this_thread::get_id();
    m_driveTestRunning = true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkHost::EndDriveTest
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkHost::EndDriveTest()
{
    {
        std::lock_guard<std::mutex>  lock (m_driveTestLock);

        m_driveTestThread  = std::thread::id();
        m_driveTestRunning = false;
    }

    m_driveTestEnded.notify_all();
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkHost::WaitForDriveTest
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkHost::WaitForDriveTest()
{
    std::unique_lock<std::mutex>  lock (m_driveTestLock);
    std::thread::id               self = std::this_thread::get_id();



    m_driveTestEnded.wait (lock, [this, self] () { return !m_driveTestRunning || m_driveTestThread == self; });
}





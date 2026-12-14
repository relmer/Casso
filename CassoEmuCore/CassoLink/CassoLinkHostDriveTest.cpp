#include "Pch.h"

#include "CassoLink/CassoLinkHost.h"
#include "CassoLink/CassoLinkCodec.h"
#include "CassoLink/LinkProgram.h"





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
    HRESULT            hr      = S_OK;
    std::vector<Byte>  module;
    CassoLinkPacket    packet;
    bool               isReply = false;
    bool               isSpeed = false;



    outStatus = {};

    hr = BuildDiagnosticsModule (command, module);
    CHR (hr);

    hr = EnsureModule (module);
    CHR (hr);

    hr = AwaitReady();
    CHR (hr);

    BeginDriveTest();

    hr = SendPacket (command, request);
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

        isReply = packet.command == CassoLinkCodec::kDriveTestSpeedReading
               || packet.command == CassoLinkCodec::kDriveTestTrack
               || packet.command == CassoLinkCodec::kDriveTestScanReading
               || packet.command == CassoLinkCodec::kStepTestStepReading
               || packet.command == CassoLinkCodec::kStepTestAlignReading
               || packet.command == CassoLinkCodec::kDiskScanTrack;
        CBREx (isReply, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

        isSpeed = packet.command == CassoLinkCodec::kDriveTestSpeedReading;

        if (isSpeed && !m_cancelRequested)
        {
            hr = SendDriveTestAck();
            CHR (hr);
        }

        if (reply)
        {
            reply (packet);
        }
    }

Error:
    EndDriveTest();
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





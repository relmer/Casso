#include "Pch.h"

#include "CassoLink/CassoLinkSession.h"
#include "Core/TextEncoding.h"
#include "CassoLink/LinkFault.h"
#include "CassoLink/LinkProgram.h"
#include "CassoLink/Session/LinkImageSource.h"
#include "Devices/Disk/IDiskFileIo.h"
#include "Machines/Apple2/Common/Dos33Skeleton.h"
#include "Machines/Apple2/Common/NibbleFormat.h"
#include "Machines/Apple2/Common/PascalVolume.h"
#include "Machines/Apple2/Common/ProDosSkeleton.h"
#include "Machines/Apple2/Common/SectorInterleave.h"
#include "Seams/IByteStreamFactory.h"





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkSession::CassoLinkSession
//
////////////////////////////////////////////////////////////////////////////////

CassoLinkSession::CassoLinkSession (IByteStreamFactory & factory, ICassoLinkFolder & folder, IDiskFileIo & fileIo, ICassoLinkSessionSink & sink) :
    m_factory       (factory),
    m_folder        (folder),
    m_fileIo        (fileIo),
    m_sink          (sink),
    m_virtualDrives (fileIo)
{
    for (int i = 0; i < kDriveCount; i++)
    {
        m_sources[(size_t) i] = std::make_unique<DriveSource> (*this, i + 1);
        m_disks[(size_t) i]   = std::make_unique<LinkedDisk> (*m_sources[(size_t) i]);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkSession::~CassoLinkSession
//
////////////////////////////////////////////////////////////////////////////////

CassoLinkSession::~CassoLinkSession()
{
    Stop();
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkSession::Start
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkSession::Start (const CassoLinkSettings & settings)
{
    HRESULT  hr      = S_OK;
    Byte     control = 0;
    bool     known   = false;
    bool     idle    = !m_connector.m_thread.joinable();



    CBRAEx (idle, E_UNEXPECTED);

    known = LinkProgram::GetSpeedControl (settings.baud, control) && LinkProgram::GetSpeedControl (settings.bootstrapBaud, control);
    CBREx (known, E_INVALIDARG);

    m_settings           = settings;
    m_connector.m_port   = TextEncoding::NarrowToWide (settings.port);

    m_connector.m_isFastSpeedOff    = false;
    m_connector.m_isFastSpeedProven = false;

    m_virtualDrives.SetImage (1, TextEncoding::WideToNarrow (settings.virtualDrives.drive1));
    m_virtualDrives.SetImage (2, TextEncoding::WideToNarrow (settings.virtualDrives.drive2));
    m_stopping           = false;
    m_runEnded           = false;
    m_connector.m_thread = std::jthread ([this] (std::stop_token stop) { Run (stop); });

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkSession::Stop
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkSession::Stop()
{
    if (m_connector.m_thread.joinable())
    {
        ULONGLONG  deadline = GetTickCount64() + s_kFarewellMs;



        m_stopping = true;
        m_connector.m_thread.request_stop();
        m_connector.m_wake.notify_all();

        //  An idle session ends within a poll and sends its farewell first;
        //  one busy with an operation has its line closed to end it.
        while (!m_runEnded && GetTickCount64() < deadline)
        {
            Sleep (s_kFarewellPollMs);
        }

        {
            std::lock_guard<std::mutex>  lock (m_connector.m_lock);

            if (m_connector.m_stream)
            {
                m_connector.m_stream->Close();
            }
        }

        m_connector.m_thread.join();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkSession::IsLineOpen
//
////////////////////////////////////////////////////////////////////////////////

bool CassoLinkSession::IsLineOpen() const
{
    std::lock_guard<std::mutex>  lock (m_connector.m_lock);



    return m_connector.m_stream && !m_connector.m_stream->IsClosed();
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkSession::Cancel
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkSession::Cancel()
{
    std::lock_guard<std::mutex>  lock (m_connector.m_lock);



    if (m_running && m_host)
    {
        m_canceled = true;
        m_host->Cancel();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkSession::CheckCanceled
//
//  Called between an operation's requests. The host ends a request on a Cancel
//  sent while it runs, and drops one from before the request.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkSession::CheckCanceled() const
{
    HRESULT  hr = S_OK;



    CBREx (!m_canceled, HRESULT_FROM_WIN32 (ERROR_CANCELLED));

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkSession::Enumerate
//
////////////////////////////////////////////////////////////////////////////////

std::shared_ptr<LinkOperation> CassoLinkSession::Enumerate (int drive, const FilePath & directory)
{
    return Queue (LinkOperationKind::Enumerate, drive, directory);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkSession::ReadFile
//
////////////////////////////////////////////////////////////////////////////////

std::shared_ptr<LinkOperation> CassoLinkSession::ReadFile (int drive, const FilePath & path)
{
    return Queue (LinkOperationKind::ReadFile, drive, path);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkSession::WriteFile
//
////////////////////////////////////////////////////////////////////////////////

std::shared_ptr<LinkOperation> CassoLinkSession::WriteFile (int drive, const FilePath & path, const FilePayload & payload)
{
    std::shared_ptr<LinkOperation>  operation = std::make_shared<LinkOperation>();



    operation->payload = payload;

    return Queue (LinkOperationKind::WriteFile, drive, path, operation);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkSession::Delete
//
////////////////////////////////////////////////////////////////////////////////

std::shared_ptr<LinkOperation> CassoLinkSession::Delete (int drive, const FilePath & path)
{
    return Queue (LinkOperationKind::Delete, drive, path);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkSession::Rename
//
////////////////////////////////////////////////////////////////////////////////

std::shared_ptr<LinkOperation> CassoLinkSession::Rename (int drive, const FilePath & path, const std::string & newName)
{
    std::shared_ptr<LinkOperation>  operation = std::make_shared<LinkOperation>();



    operation->newName = newName;

    return Queue (LinkOperationKind::Rename, drive, path, operation);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkSession::SetAttributes
//
////////////////////////////////////////////////////////////////////////////////

std::shared_ptr<LinkOperation> CassoLinkSession::SetAttributes (int drive, const FilePath & path, const FileAttributes & attributes)
{
    std::shared_ptr<LinkOperation>  operation = std::make_shared<LinkOperation>();



    operation->attributes = attributes;

    return Queue (LinkOperationKind::SetAttributes, drive, path, operation);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkSession::MakeDirectory
//
////////////////////////////////////////////////////////////////////////////////

std::shared_ptr<LinkOperation> CassoLinkSession::MakeDirectory (int drive, const FilePath & path)
{
    return Queue (LinkOperationKind::MakeDirectory, drive, path);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkSession::RemoveDirectory
//
////////////////////////////////////////////////////////////////////////////////

std::shared_ptr<LinkOperation> CassoLinkSession::RemoveDirectory (int drive, const FilePath & path)
{
    return Queue (LinkOperationKind::RemoveDirectory, drive, path);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkSession::CheckLinkDisk
//
////////////////////////////////////////////////////////////////////////////////

std::shared_ptr<LinkOperation> CassoLinkSession::CheckLinkDisk (int drive)
{
    return Queue (LinkOperationKind::CheckLinkDisk, drive, FilePath());
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkSession::Krunch
//
////////////////////////////////////////////////////////////////////////////////

std::shared_ptr<LinkOperation> CassoLinkSession::Krunch (int drive)
{
    return Queue (LinkOperationKind::Krunch, drive, FilePath());
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkSession::ListBlockDevices
//
////////////////////////////////////////////////////////////////////////////////

std::shared_ptr<LinkOperation> CassoLinkSession::ListBlockDevices()
{
    return Queue (LinkOperationKind::ListBlockDevices, 0, FilePath());
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkSession::RunSiderReport
//
////////////////////////////////////////////////////////////////////////////////

std::shared_ptr<LinkOperation> CassoLinkSession::RunSiderReport (LinkOperation::HostWorkFn work)
{
    std::shared_ptr<LinkOperation>  operation = std::make_shared<LinkOperation>();



    operation->hostWork = std::move (work);

    return Queue (LinkOperationKind::SiderReport, 0, FilePath(), operation);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkSession::RunDriveTest
//
////////////////////////////////////////////////////////////////////////////////

std::shared_ptr<LinkOperation> CassoLinkSession::RunDriveTest (int drive, LinkOperation::HostWorkFn work)
{
    std::shared_ptr<LinkOperation>  operation = std::make_shared<LinkOperation>();



    operation->hostWork = std::move (work);

    return Queue (LinkOperationKind::DriveTest, drive, FilePath(), operation);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkSession::ReadBlockDevice
//
////////////////////////////////////////////////////////////////////////////////

std::shared_ptr<LinkOperation> CassoLinkSession::ReadBlockDevice (int drive, const std::string & imagePath, bool resume, bool forceVerify)
{
    std::shared_ptr<LinkOperation>  operation = std::make_shared<LinkOperation>();



    operation->imagePath   = imagePath;
    operation->resume      = resume;
    operation->verifyReads = forceVerify || m_verifyReads;

    return Queue (LinkOperationKind::ReadDisk, drive, FilePath(), operation);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkSession::WriteBlockDevice
//
////////////////////////////////////////////////////////////////////////////////

std::shared_ptr<LinkOperation> CassoLinkSession::WriteBlockDevice (int drive, const std::string & imagePath, bool resume, bool forceVerify)
{
    std::shared_ptr<LinkOperation>  operation = std::make_shared<LinkOperation>();



    operation->imagePath    = imagePath;
    operation->source       = std::make_shared<FileImageSource> (m_fileIo, imagePath);
    operation->resume       = resume;
    operation->verifyWrites = forceVerify || m_verifyWrites;

    return Queue (LinkOperationKind::WriteDisk, drive, FilePath(), operation);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkSession::ReadDisk
//
////////////////////////////////////////////////////////////////////////////////

std::shared_ptr<LinkOperation> CassoLinkSession::ReadDisk (int drive, const std::string & imagePath, bool blankUnreadable, bool forceVerify,
                                                          std::optional<FullSendProtectionChoices> automatic)
{
    std::shared_ptr<LinkOperation>  operation = std::make_shared<LinkOperation>();



    operation->imagePath       = imagePath;
    operation->blankUnreadable = blankUnreadable;
    operation->verifyReads     = forceVerify || m_verifyReads;
    operation->autoVerify      = m_autoVerify;
    operation->automatic       = automatic;
    operation->status          = std::make_shared<FullSendStatus> (CassoLinkFullSend::GetSeconds, CassoLinkFullSend::GetClockTime);

    return Queue (LinkOperationKind::ReadDisk, drive, FilePath(), operation);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkSession::CaptureDisk
//
////////////////////////////////////////////////////////////////////////////////

std::shared_ptr<LinkOperation> CassoLinkSession::CaptureDisk (int drive, const std::string & imagePath)
{
    std::shared_ptr<LinkOperation>  operation = std::make_shared<LinkOperation>();



    operation->imagePath = imagePath;
    operation->status    = std::make_shared<FullSendStatus> (CassoLinkFullSend::GetSeconds, CassoLinkFullSend::GetClockTime);

    return Queue (LinkOperationKind::CaptureDisk, drive, FilePath(), operation);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkSession::WriteDisk
//
////////////////////////////////////////////////////////////////////////////////

std::shared_ptr<LinkOperation> CassoLinkSession::WriteDisk (int drive, const std::string & imagePath, const std::string & formatted, bool forceVerify)
{
    return WriteDisk (drive, std::make_shared<FileImageSource> (m_fileIo, imagePath), formatted, forceVerify);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkSession::WriteDisk
//
//  An image in memory has its name as the image path, for the job's lines.
//
////////////////////////////////////////////////////////////////////////////////

std::shared_ptr<LinkOperation> CassoLinkSession::WriteDisk (int drive, std::shared_ptr<ILinkImageSource> source, const std::string & formatted, bool forceVerify)
{
    std::shared_ptr<LinkOperation>  operation = std::make_shared<LinkOperation>();



    operation->imagePath    = source->GetPath().empty() ? source->GetName() : source->GetPath();
    operation->source       = std::move (source);
    operation->formatted    = formatted;
    operation->verifyWrites = forceVerify || m_verifyWrites;
    operation->status       = std::make_shared<FullSendStatus> (CassoLinkFullSend::GetSeconds, CassoLinkFullSend::GetClockTime);

    return Queue (LinkOperationKind::WriteDisk, drive, FilePath(), operation);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkSession::NoteBoot
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkSession::NoteBoot (const std::string & file, const std::string & boot, const std::string & text, const std::string & renamedTo, const std::string & fsCheck)
{
    m_fullSend.GetStatus().SetBoot (file, boot, renamedTo, fsCheck);
    m_fullSend.GetStatus().AddLine (text);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkSession::FullSend
//
////////////////////////////////////////////////////////////////////////////////

std::shared_ptr<LinkOperation> CassoLinkSession::FullSend (const std::string & folder, const std::string & extension, const std::string & prefix)
{
    std::shared_ptr<LinkOperation>  operation = std::make_shared<LinkOperation>();



    operation->imagePath   = folder;
    operation->newName     = extension;
    operation->imagePrefix = prefix;
    operation->verifyReads = m_verifyReads;
    operation->autoVerify  = m_autoVerify;
    operation->protection  = m_sink.GetFullSendProtection();

    return Queue (LinkOperationKind::FullSend, 1, FilePath(), operation);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkSession::GetLinkChip
//
////////////////////////////////////////////////////////////////////////////////

LinkChip CassoLinkSession::GetLinkChip (LinkTransport transport)
{
    return (transport == LinkTransport::Uthernet) ? LinkChip::W5100
         : (transport == LinkTransport::Udp)      ? LinkChip::Network
         : (transport == LinkTransport::Cassette) ? LinkChip::Cassette
                                                  : LinkChip::Acia;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkSession::GetServedClients
//
//  An ADTPro-compatible server connection, on any line, serves only ADTPro's
//  client. An audio cable serves both: its stream decodes both encodings, and a
//  cassette session sends no prompts and sets no speed, so nothing on it
//  depends on which client is at the other end. Every other connection
//  serves only Casso's client.
//
////////////////////////////////////////////////////////////////////////////////

CassoLinkHostTypes::Clients CassoLinkSession::GetServedClients (LinkTransport transport)
{
    return CassoLinkSettings::IsAdtProServer (transport) ? CassoLinkHostTypes::Clients::AdtPro
         : (transport == LinkTransport::Cassette)        ? CassoLinkHostTypes::Clients::Both
                                                         : CassoLinkHostTypes::Clients::Casso;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkSession::GetLogicalSector
//
////////////////////////////////////////////////////////////////////////////////

int CassoLinkSession::GetLogicalSector (int physical)
{
    return SectorInterleave::GetDosFileIndexForPhysicalSector (physical);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkSession::GetPhysicalSector
//
////////////////////////////////////////////////////////////////////////////////

int CassoLinkSession::GetPhysicalSector (int logical)
{
    int  found = 0;



    for (int physical = 0; physical < NibbleFormat::kSectorsPerTrack; physical++)
    {
        if (GetLogicalSector (physical) == logical)
        {
            found = physical;
        }
    }

    return found;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkSession::FromStatusError
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkSession::FromStatusError (Byte error)
{
    HRESULT  hr = S_OK;



    switch (error)
    {
        case CassoLinkHost::kErrorNone:           hr = S_OK;                                         break;
        case CassoLinkHost::kErrorWriteProtected: hr = HRESULT_FROM_WIN32 (ERROR_WRITE_PROTECT);      break;
        case CassoLinkHost::kErrorNotFound:       hr = HRESULT_FROM_WIN32 (ERROR_SECTOR_NOT_FOUND);   break;
        case CassoLinkHost::kErrorData:           hr = HRESULT_FROM_WIN32 (ERROR_CRC);                break;
        case CassoLinkHost::kErrorVerify:         hr = HRESULT_FROM_WIN32 (ERROR_WRITE_FAULT);        break;
        case CassoLinkHost::kErrorLink:           hr = HRESULT_FROM_WIN32 (ERROR_INVALID_DATA);       break;
        case CassoLinkHost::kErrorDrive:          hr = HRESULT_FROM_WIN32 (ERROR_INVALID_DRIVE);      break;
        case CassoLinkHost::kErrorChanged:        hr = HRESULT_FROM_WIN32 (ERROR_MEDIA_CHANGED);      break;
        default:                                  hr = HRESULT_FROM_WIN32 (ERROR_GEN_FAILURE);        break;
    }

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkSessionTypes::DriveSource::ReadSectors
//
//  The sectors are read a track at a time, by their physical numbers, and
//  returned in the order of the list.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkSessionTypes::DriveSource::ReadSectors (std::span<const size_t> sectors, std::vector<Byte> & outData)
{
    HRESULT              hr     = S_OK;
    std::vector<Byte>    physicals;
    std::vector<size_t>  places;
    std::vector<Byte>    data;
    CassoLinkStatus      status;



    outData.assign (sectors.size() * LinkedDisk::kSectorSize, 0);

    for (int track = 0; track < NibbleFormat::kTrackCount; track++)
    {
        physicals.clear();
        places.clear();

        for (size_t i = 0; i < sectors.size(); i++)
        {
            if ((int) (sectors[i] / NibbleFormat::kSectorsPerTrack) == track)
            {
                physicals.push_back ((Byte) CassoLinkSession::GetPhysicalSector ((int) (sectors[i] % NibbleFormat::kSectorsPerTrack)));
                places.push_back (i);
            }
        }

        if (physicals.empty())
        {
            continue;
        }

        hr = m_session.CheckCanceled();
        CHR (hr);

        hr = m_session.m_host->ReadSectors ((Byte) m_drive, (Byte) track, physicals, data, status);
        CHR (hr);

        //  A 13-sector disk has no 16-sector address field to find.
        CBREx (status.error != CassoLinkHost::kErrorNotFound || !status.thirteenSector, CassoLinkSession::kThirteenSectorDisk);

        hr = CassoLinkSession::FromStatusError (status.error);
        CHR (hr);

        for (size_t i = 0; i < places.size(); i++)
        {
            std::copy_n (data.begin() + (ptrdiff_t) (i * LinkedDisk::kSectorSize), LinkedDisk::kSectorSize, outData.begin() + (ptrdiff_t) (places[i] * LinkedDisk::kSectorSize));
        }
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkSessionTypes::DriveSource::WriteSectors
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkSessionTypes::DriveSource::WriteSectors (std::span<const size_t> sectors, std::span<const Byte> data)
{
    HRESULT            hr = S_OK;
    std::vector<Byte>  physicals;
    std::vector<Byte>  trackData;
    CassoLinkStatus    status;



    for (int track = 0; track < NibbleFormat::kTrackCount; track++)
    {
        physicals.clear();
        trackData.clear();

        for (size_t i = 0; i < sectors.size(); i++)
        {
            if ((int) (sectors[i] / NibbleFormat::kSectorsPerTrack) == track)
            {
                physicals.push_back ((Byte) CassoLinkSession::GetPhysicalSector ((int) (sectors[i] % NibbleFormat::kSectorsPerTrack)));
                trackData.insert (trackData.end(), data.begin() + (ptrdiff_t) (i * LinkedDisk::kSectorSize), data.begin() + (ptrdiff_t) ((i + 1) * LinkedDisk::kSectorSize));
            }
        }

        if (physicals.empty())
        {
            continue;
        }

        hr = m_session.CheckCanceled();
        CHR (hr);

        hr = m_session.m_host->WriteSectors ((Byte) m_drive, (Byte) track, physicals, trackData, status);
        CHR (hr);

        hr = CassoLinkSession::FromStatusError (status.error);
        CHR (hr);
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkSession::Queue
//
////////////////////////////////////////////////////////////////////////////////

std::shared_ptr<LinkOperation> CassoLinkSession::Queue (LinkOperationKind kind, int drive, const FilePath & path, std::shared_ptr<LinkOperation> operation)
{
    if (!operation)
    {
        operation = std::make_shared<LinkOperation>();
    }

    operation->kind  = kind;
    operation->drive = drive;
    operation->path  = path;

    {
        std::lock_guard<std::mutex>  lock (m_connector.m_lock);

        operation->id        = m_connector.m_nextId++;
        operation->isBlocked = kind != LinkOperationKind::FullSend && m_running && m_running->kind == LinkOperationKind::FullSend;

        if (!operation->isBlocked)
        {
            m_connector.m_queue.push_back (operation);
        }
    }

    //  A Full Send has the drives until it ends, so nothing else waits behind
    //  it.
    if (operation->isBlocked)
    {
        operation->result  = HRESULT_FROM_WIN32 (ERROR_BUSY);
        operation->message = kFullSendBusy;
        operation->state   = LinkOperationState::Failed;
        m_sink.OnDone (operation);
    }
    else
    {
        m_connector.m_wake.notify_all();
    }

    return operation;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkSession::IsFullSendRunning
//
////////////////////////////////////////////////////////////////////////////////

bool CassoLinkSession::IsFullSendRunning() const
{
    std::lock_guard<std::mutex>  lock (m_connector.m_lock);



    return m_running && m_running->kind == LinkOperationKind::FullSend;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkSession::Run
//
//  The session's thread. A failed connection fails what is queued, so a
//  request made with no Apple on the line ends instead of waiting, and the
//  next request connects again. The thread runs above normal priority, so work
//  elsewhere on a busy machine doesn't delay its reads of the line. Between
//  packets it waits in the driver, so it rarely runs. A cassette link
//  decodes audio on this thread, so it stays at normal priority.
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkSession::Run (std::stop_token stop)
{
    HRESULT                         hr      = S_OK;
    HRESULT                         logged  = S_OK;
    bool                            lost    = false;
    bool                            summary = false;
    bool                            isQuiet = false;
    DWORD                           quietMs = 0;
    std::optional<std::string>      note;
    std::string                     text;
    const char                    * status  = nullptr;
    bool                            server  = m_settings.IsAdtProServer();
    std::shared_ptr<LinkOperation>  operation;
    BOOL                            raised  = FALSE;
    bool                            checked = false;



    if (m_settings.transport != LinkTransport::Cassette)
    {
        raised = SetThreadPriority (GetCurrentThread(), THREAD_PRIORITY_ABOVE_NORMAL);
        IGNORE_RETURN_VALUE (raised, TRUE);
    }

    if (server)
    {
        m_connector.ServeAdtPro (stop);
    }
    else if (m_connector.m_bootstrap)
    {
        hr = (m_settings.transport == LinkTransport::Cassette) ? m_connector.RunCassetteBootstrap (stop, *m_connector.m_bootstrap)
                                                               : m_connector.RunBootstrap (stop, *m_connector.m_bootstrap);
        m_sink.OnDone (m_connector.m_bootstrap);
        m_connector.m_bootstrap.reset();
    }
    else
    {
        hr = m_connector.ConnectOrBootstrap (stop);
    }

    while (!server && !stop.stop_requested())
    {
        if (FAILED (hr) || m_connector.m_state != LinkState::Ready)
        {
            {
                std::unique_lock<std::mutex>  lock (m_connector.m_lock);

                for (const std::shared_ptr<LinkOperation> & queued : m_connector.m_queue)
                {
                    queued->result  = FAILED (hr) ? hr : HRESULT_FROM_WIN32 (ERROR_NOT_CONNECTED);
                    queued->message = "The computer did not answer.";
                    queued->state   = LinkOperationState::Failed;
                    m_sink.OnDone (queued);
                }

                m_connector.m_queue.clear();
            }

            //  Connecting again after a while, or at once when a request
            //  arrives, so a link started before its Apple is ready connects
            //  when it is.
            m_connector.ServeUntilRetry (stop);

            hr      = stop.stop_requested() ? S_OK : m_connector.ConnectOrBootstrap (stop);
            checked = false;
            continue;
        }

        //  Once a connection, before any queued operation reads a disk.
        if (!checked)
        {
            ReadDriveTestResults();
            checked = true;
        }

        {
            std::lock_guard<std::mutex>  lock (m_connector.m_lock);

            operation = nullptr;

            if (!m_connector.m_queue.empty())
            {
                operation = m_connector.m_queue.front();
                m_connector.m_queue.pop_front();
                m_running  = operation;
                m_canceled = false;
            }
        }

        if (!operation)
        {
            hr = m_host->ServeOne (kIdlePollMs);

            if (m_host->TakeFullSendRequest())
            {
                StartFullSendFromApple();
            }

            //  Q with no Full Send running comes from an Apple left on a Full
            //  Send's screen by a PC that closed and connected again before the
            //  Apple counted it gone. The standard screen is drawn again.
            if (SUCCEEDED (hr) && m_host->TakeQuit())
            {
                hr = m_host->SendSessionScreen (false, (Byte) FullSendTone::None, {});
            }

            quietMs = CassoLinkHost::kReplyMs + CassoLinkHost::kMostResyncs * CassoLinkHost::kResyncMs;

            //  An older program sends a Ready each second, so its silence
            //  alone is the test.
            if (SUCCEEDED (hr) && m_host->HasStreamRules())
            {
                hr = m_host->CheckIdleLink (isQuiet);
            }
            else
            {
                quietMs = kSilenceMs;
                isQuiet = m_host->GetSilenceMs() > kSilenceMs;
            }

            m_connector.m_lostReason = FAILED (hr)              ? DescribeLineFailure (hr)
                                     : isQuiet                  ? std::format ("no packet in {} seconds", quietMs / 1000)
                                     : m_connector.IsPeerGone() ? std::string ("DSR went off, the computer's DTR on most cables")
                                                                : std::string();

            if (!m_connector.m_lostReason.empty())
            {
                Disconnect();
                hr = S_OK;
            }

            continue;
        }

        SetState (LinkState::Busy);
        GetLocalTime (&operation->started);
        operation->state = LinkOperationState::Running;
        m_sink.OnProgress (operation);

        m_host->StartThroughput (m_connector.GetLineBaud());
        hr = Execute (*operation);
        m_sink.OnThroughput (std::format ("Throughput: {}: {}", DescribeOperation (*operation), m_host->GetThroughput().Describe()));

        {
            std::lock_guard<std::mutex>  lock (m_connector.m_lock);

            m_running = nullptr;
        }

        operation->result   = hr;
        operation->progress = 100;

        //  A Full Send ended on the Apple, with Q, isn't a failure: its message
        //  has the disks sent.
        if (operation->kind != LinkOperationKind::Enumerate && operation->kind != LinkOperationKind::CheckLinkDisk)
        {
            bool  isCanceled = hr == HRESULT_FROM_WIN32 (ERROR_CANCELLED);
            bool  isEnded    = operation->kind == LinkOperationKind::FullSend && isCanceled && !operation->message.empty();

            m_sink.OnFinished (*operation, SUCCEEDED (hr) ? std::format ("{}: done", DescribeOperation (*operation))
                                         : isEnded        ? operation->message
                                         : isCanceled     ? std::format ("{}: canceled", DescribeOperation (*operation))
                                                          : std::format ("{}: failed (error 0x{:08X}){}{}", DescribeOperation (*operation), (uint32_t) hr,
                                                                         operation->message.empty() ? "" : ": ", operation->message));
        }

        operation->state    = SUCCEEDED (hr)                              ? LinkOperationState::Done
                            : hr == HRESULT_FROM_WIN32 (ERROR_CANCELLED)  ? LinkOperationState::Canceled
                                                                          : LinkOperationState::Failed;
        m_sink.OnDone (operation);

        //  A failure after which the stream is closed, such as an unplugged
        //  USB adapter, is a lost line whatever its code.
        lost = IsLineLost (hr) || (FAILED (hr) && !m_connector.IsLineOpen());
        m_connector.NoteOperation (lost, operation->kind != LinkOperationKind::Enumerate && operation->kind != LinkOperationKind::CheckLinkDisk);

        if (!lost && operation->kind != LinkOperationKind::Enumerate && operation->kind != LinkOperationKind::CheckLinkDisk)
        {
            //  A Full Send's summary fills a history line, so it has no OK.
            status  = (SUCCEEDED (hr) || (operation->kind == LinkOperationKind::FullSend && hr == HRESULT_FROM_WIN32 (ERROR_CANCELLED))) ? "OK " : "ERR";
            summary = operation->kind == LinkOperationKind::FullSend && !operation->fullSendSummary.empty() && status[0] == 'O';
            text    = DescribeOperation (*operation, std::nullopt, SUCCEEDED (hr) || operation->kind == LinkOperationKind::FullSend);

            //  A canceled operation isn't an error: "Canceled testing D1".
            if (status[0] == 'E' && hr == HRESULT_FROM_WIN32 (ERROR_CANCELLED) && !text.empty())
            {
                text[0] = (char) tolower ((unsigned char) text[0]);
                text    = "Canceled " + text;
            }
            else if (!summary)
            {
                text = std::format ("{} {}", status, text);
            }

            logged  = m_connector.LogOnApple (FitToApple (*operation,
                                                          summary ? DescribeOperation (*operation, std::nullopt, true)
                                                                  : text,
                                                          m_host->GetLogLength()));
            IGNORE_RETURN_VALUE (logged, S_OK);

            note = GetDriveNote (*operation, SUCCEEDED (hr));

            if (note.has_value())
            {
                logged = m_host->SendDriveNote ((Byte) operation->drive, *note);
                IGNORE_RETURN_VALUE (logged, S_OK);
            }
        }

        if (!lost)
        {
            logged = m_host->FinishOperation();
            IGNORE_RETURN_VALUE (logged, S_OK);
        }

        if (lost)
        {
            m_connector.m_lostReason = std::format ("{}: {}", DescribeOperation (*operation), DescribeLineFailure (hr));
            Disconnect();
            hr = S_OK;
        }
        else
        {
            SetState (LinkState::Ready);
            hr = S_OK;
        }
    }

    {
        std::lock_guard<std::mutex>  lock (m_connector.m_lock);

        for (const std::shared_ptr<LinkOperation> & queued : m_connector.m_queue)
        {
            queued->result = HRESULT_FROM_WIN32 (ERROR_CANCELLED);
            queued->state  = LinkOperationState::Canceled;
            m_sink.OnDone (queued);
        }

        m_connector.m_queue.clear();
    }

    //  The Apple's history has the PC leaving on purpose; an Apple that stops
    //  hearing from the PC adds its own line.
    if (!server && m_host && m_connector.m_state == LinkState::Ready && m_connector.IsLineOpen())
    {
        logged = m_connector.LogOnApple (s_kFarewell);

        //  The Apple's next Ready follows the line, so the line isn't lost
        //  when the port closes with it still in the port's buffer.
        if (SUCCEEDED (logged))
        {
            logged = m_host->ServeOne (kIdlePollMs);
        }

        IGNORE_RETURN_VALUE (logged, S_OK);
    }

    m_runEnded = true;

    Disconnect();
    SetState (LinkState::Closed);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkSession::StartFullSendFromApple
//
//  With no folder to send to, the reason is a line in the Apple's history.
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkSession::StartFullSendFromApple()
{
    HRESULT      logged = S_OK;
    std::string  folder;
    std::string  extension;



    //  Each session begins with no prefix; one is typed on the Apple.
    if (m_sink.TryGetFullSendTarget (folder, extension))
    {
        m_sink.OnOperationQueued (FullSend (folder, extension, std::string()));
    }
    else
    {
        logged = m_connector.LogOnApple ("ERR Full Send: no folder on the PC");
        IGNORE_RETURN_VALUE (logged, S_OK);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkSession::Disconnect
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkSession::Disconnect()
{
    m_connector.m_peerSeen       = false;
    m_connector.m_peerOffSinceMs = 0;

    {
        std::lock_guard<std::mutex>  lock (m_connector.m_lock);

        if (m_connector.m_stream)
        {
            m_connector.m_stream->Close();
        }

        m_host.reset();
        m_connector.m_stream.reset();
    }

    m_blockDevices.Clear();

    SetState (LinkState::Disconnected);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkSession::SetState
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkSession::SetState (LinkState state)
{
    LinkState  before      = m_connector.m_state;
    bool       isConnected = state == LinkState::Ready && before != LinkState::Ready && before != LinkState::Busy;



    //  Counted before the state changes, so a thread that reads the state as
    //  Ready reads this connection's count after it.
    if (isConnected)
    {
        m_connector.m_connections++;
    }

    m_connector.m_state = state;

    if (before == state)
    {
        return;
    }

    if (isConnected)
    {
        //  A new connection may be to another Apple, with other drives.
        m_diskTransfer.m_revolutionMs          = {};
        m_diskTransfer.m_isTimedOnWrittenTrack = {};

        m_sink.OnActivity (std::format ("Connected to {}", TextEncoding::WideToNarrow (GetModelName().empty() ? std::wstring (L"the computer") : GetModelName())));
    }
    else if (state == LinkState::Disconnected && (before == LinkState::Ready || before == LinkState::Busy))
    {
        m_sink.OnActivity (m_stopping           ? std::string ("Disconnected")
                         : m_connector.m_lostReason.empty() ? std::string ("The computer stopped answering")
                                                : "The computer stopped answering: " + m_connector.m_lostReason);
    }

    //  A line waiting for Casso's program is closed and opened again on each
    //  attempt, while the driver goes on using the drives, so only Stop
    //  ends it.
    if (state == LinkState::Closed)
    {
        m_servingVirtual = false;
    }

    m_connector.m_lostReason.clear();

    m_sink.OnStateChanged (state);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkSession::OnVirtualServed
//
//  The first reply to a virtual drive request on a line is logged, and the
//  connection's page and status bar show the drives in use, and again when
//  a status request identifies another model.
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkSession::OnVirtualServed (const std::wstring & model)
{
    bool  first   = !m_servingVirtual.exchange (true);
    bool  changed = false;



    if (!model.empty())
    {
        std::lock_guard<std::mutex>  lock (m_connector.m_lock);

        changed                 = m_connector.m_modelName != model;
        m_connector.m_modelName = model;
    }

    if (first || changed)
    {
        m_sink.OnActivity (std::format ("{} is using the virtual drives", model.empty() ? std::string ("The computer") : "The " + TextEncoding::WideToNarrow (model)));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkSession::DescribeOperation
//
//  The Label text for an operation, as the program's screen draws it, or
//  with `finished`, in the past tense for the history. A Write disk's label
//  has its image's file name, or for a format, the new volume, and the drive
//  without the old disk's volume, which the write replaces.
//
////////////////////////////////////////////////////////////////////////////////

std::string CassoLinkSession::DescribeOperation (const LinkOperation & operation, const std::optional<VolumeListing> & listing, bool finished)
{
    std::string  path  = operation.path.ToString();
    std::string  drive = DescribeDrive (operation.drive, listing);
    std::string  image = std::filesystem::path (operation.imagePath).filename().string();
    std::string  text;



    switch (operation.kind)
    {
        case LinkOperationKind::Enumerate:       text = path.empty() ? std::format ("{} the catalog of {}", finished ? "Read" : "Reading", drive)
                                                                     : std::format ("{} {}", finished ? "Listed" : "Listing", path);       break;
        case LinkOperationKind::ReadFile:        text = std::format ("{} {} from {}", finished ? "Copied" : "Copying", path, drive);         break;
        case LinkOperationKind::WriteFile:       text = std::format ("{} {} to {}", finished ? "Copied" : "Copying", path, drive);           break;
        case LinkOperationKind::Delete:          text = std::format ("{} {}", finished ? "Deleted" : "Deleting", path);                     break;
        case LinkOperationKind::Rename:          text = std::format ("{} {} to {}", finished ? "Renamed" : "Renaming", path, operation.newName); break;
        case LinkOperationKind::SetAttributes:   text = std::format ("{} {}", finished ? "Changed" : "Changing", path);                     break;
        case LinkOperationKind::MakeDirectory:   text = std::format ("{} folder {}", finished ? "Made" : "Making", path);                   break;
        case LinkOperationKind::RemoveDirectory: text = std::format ("{} folder {}", finished ? "Deleted" : "Deleting", path);              break;
        case LinkOperationKind::ReadDisk:        text = std::format ("{} {} to PC", finished ? "Sent" : "Sending", drive);                  break;
        case LinkOperationKind::WriteDisk:       text = !operation.formatted.empty()
                                                          ? std::format ("{} {} in D{}", finished ? "Formatted" : "Formatting", operation.formatted, operation.drive)
                                                          : std::format ("{} image {} to D{}", finished ? "Wrote" : "Writing", image, operation.drive); break;
        case LinkOperationKind::CheckLinkDisk:   text = std::format ("{} the disk in {}", finished ? "Checked" : "Checking", drive);        break;
        case LinkOperationKind::FullSend:        text = !finished                         ? std::string ("Full Send to PC")
                                                      : operation.fullSendSummary.empty() ? std::string ("Full Send done")
                                                                                          : operation.fullSendSummary; break;
        case LinkOperationKind::Krunch:          text = std::format ("{} {}", finished ? "Krunched" : "Krunching", drive);                 break;
        case LinkOperationKind::CaptureDisk:     text = std::format ("{} {} to PC", finished ? "Captured" : "Capturing", drive);            break;
        case LinkOperationKind::ListBlockDevices: text = !finished                       ? std::string ("Listing the block devices")
                                                       : operation.devicesFound == 0 ? std::string ("Found no block devices")
                                                       : operation.devicesFound == 1 ? std::string ("Found 1 block device")
                                                                                     : std::format ("Found {} block devices", operation.devicesFound); break;
        case LinkOperationKind::SiderReport:     text = finished ? "Wrote a Sider report" : "Writing a Sider report";                     break;
        case LinkOperationKind::DriveTest:       text = std::format ("{} {}", finished ? "Tested" : "Testing", drive);                     break;
        default:                                 text = "Working";                                                                          break;
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkSession::FitToApple
//
////////////////////////////////////////////////////////////////////////////////

std::string CassoLinkSession::FitToApple (const LinkOperation & operation, const std::string & text, size_t limit)
{
    static constexpr std::string_view  s_kCut = "...";
    std::string                        image  = std::filesystem::path (operation.imagePath).filename().string();
    std::string                        name   = !image.empty() && text.find (image) != std::string::npos ? image : operation.path.ToString();
    size_t                             at     = name.empty() ? std::string::npos : text.find (name);
    size_t                             excess = text.size() > limit ? text.size() - limit : 0;
    std::string                        fitted = text;



    if (excess != 0 && at != std::string::npos && name.size() > excess + s_kCut.size())
    {
        fitted = text.substr (0, at) + name.substr (0, name.size() - excess - s_kCut.size()) + std::string (s_kCut) + text.substr (at + name.size());
    }
    else if (excess != 0)
    {
        fitted = text.substr (0, limit - s_kCut.size()) + std::string (s_kCut);
    }

    return fitted;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkSession::GetDriveNote
//
//  A whole disk written with a failure is no longer the image, and a read
//  that failed doesn't change the disk, so its note stays.
//
////////////////////////////////////////////////////////////////////////////////

std::optional<std::string> CassoLinkSession::GetDriveNote (const LinkOperation & operation, bool succeeded)
{
    std::string  name = std::filesystem::path (operation.imagePath).stem().string();



    if (operation.drive < 1 || operation.drive > kDriveCount)
    {
        return std::nullopt;
    }

    switch (operation.kind)
    {
        case LinkOperationKind::ReadDisk:
        case LinkOperationKind::CaptureDisk:
            return succeeded ? std::optional<std::string> (FitToApple (operation, "Read: " + name, CassoLinkCodec::kNoteLength)) : std::nullopt;

        case LinkOperationKind::WriteDisk:
            return succeeded ? FitToApple (operation, "Wrote: " + name, CassoLinkCodec::kNoteLength) : std::string();

        case LinkOperationKind::WriteFile:
        case LinkOperationKind::Delete:
        case LinkOperationKind::Rename:
        case LinkOperationKind::SetAttributes:
        case LinkOperationKind::MakeDirectory:
        case LinkOperationKind::RemoveDirectory:
        case LinkOperationKind::Krunch:
            return succeeded ? std::optional<std::string> (std::string()) : std::nullopt;

        //  The test that ran is the drive's note until it ends.
        case LinkOperationKind::DriveTest:
            return std::string();

        default:
            return std::nullopt;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkSession::DescribeDrive
//
////////////////////////////////////////////////////////////////////////////////

std::string CassoLinkSession::DescribeDrive (int drive, const std::optional<VolumeListing> & listing)
{
    std::string  text = std::format ("D{}", drive);



    if (listing.has_value() && listing->hasVolumeName)
    {
        text += std::format (" (/{})", listing->volumeName);
    }
    else if (listing.has_value() && listing->hasVolumeNumber)
    {
        text += std::format (" (VOL {})", listing->volumeNumber);
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkSession::ArmNextFault
//
//  A Debug build's next PC or Apple fault, for the operation starting.
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkSession::ArmNextFault()
{
    LinkFault  fault;
    HRESULT    hr    = S_OK;



    if (!LinkFaults::TryTake ({ LinkFault::Source::Pc, LinkFault::Source::Apple }, fault))
    {
        return;
    }

    hr = m_host->ArmFault (fault);

    if (FAILED (hr))
    {
        m_sink.OnActivity (std::format ("A fault was not armed (error 0x{:08X}): {}", (uint32_t) hr, LinkFault::Describe (fault)));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkSession::Execute
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkSession::Execute (LinkOperation & operation)
{
    HRESULT       hr      = S_OK;
    size_t        index   = (size_t) operation.drive - 1;
    bool          present = false;
    bool          hasWork = (bool) operation.hostWork;
    LinkedDisk  * disk    = nullptr;



    //  A Sider report's requests are reads alone, made by the report, and a
    //  drive test's are the drive test module's.
    if (operation.kind == LinkOperationKind::SiderReport || operation.kind == LinkOperationKind::DriveTest)
    {
        CBRAEx (hasWork, E_INVALIDARG);

        hr = operation.hostWork (*m_host, operation, [this, &operation] (int percent) { Report (operation, percent); }, [this] () { return m_canceled.load(); });
        CHR (hr);
        BAIL_OUT_IF (true, S_OK);
    }

    //  A block device's operations, and the list of them, are the block
    //  module's.
    if (operation.kind == LinkOperationKind::ListBlockDevices || operation.drive >= CassoLinkBlockDevices::kFirstDrive)
    {
        hr = operation.kind == LinkOperationKind::ListBlockDevices ? m_blockDevices.List (operation) : m_blockDevices.Execute (operation);
        CHR (hr);
        BAIL_OUT_IF (true, S_OK);
    }

    //  A Full Send is queued for drive 1 but sends every drive, so it also
    //  runs on a //c Plus whose drives are all 3.5-inch drives.
    present = operation.drive >= 1 && operation.drive <= kDriveCount && (m_connector.m_driveMap & (1 << index)) != 0;
    present = present || operation.kind == LinkOperationKind::FullSend;
    CBREx (present, HRESULT_FROM_WIN32 (ERROR_INVALID_DRIVE));

    disk = m_disks[index].get();

    if (disk->GetChosenKind() != m_chosenKinds[index].load())
    {
        disk->SetChosenKind (m_chosenKinds[index].load());
        disk->Clear();
        m_listings[index].reset();
    }

    hr = m_host->SendLabel (FitToApple (operation, DescribeOperation (operation, m_listings[index]), CassoLinkCodec::kLabelLength));
    CHR (hr);

    ArmNextFault();

    //  A catalog read and a check of the disk are reported here, in the drive's
    //  listing, so no error is drawn on the Apple for them.
    m_host->SetQuiet (operation.kind == LinkOperationKind::Enumerate || operation.kind == LinkOperationKind::CheckLinkDisk);

    if (operation.kind != LinkOperationKind::ReadDisk && operation.kind != LinkOperationKind::WriteDisk && operation.kind != LinkOperationKind::CheckLinkDisk && operation.kind != LinkOperationKind::FullSend
     && operation.kind != LinkOperationKind::CaptureDisk)
    {
        hr = Revalidate (operation.drive);
        CHR (hr);
    }

    switch (operation.kind)
    {
        case LinkOperationKind::Enumerate:
            hr = disk->Run ([&] (const IVolume & volume) { return volume.EnumerateDirectory (operation.path, operation.listing); });
            operation.volumeKind = disk->GetKind();

            if (SUCCEEDED (hr) && operation.path.IsEmpty())
            {
                m_listings[index] = operation.listing;
            }

            break;

        case LinkOperationKind::ReadFile:
            hr = disk->Run ([&] (const IVolume & volume) { return volume.Read (operation.path, operation.file); });
            break;

        case LinkOperationKind::WriteFile:
            hr = RunWrite (operation, [&] (const IVolume & volume, std::vector<Byte> & outBuffer) { return volume.Write (operation.path, operation.payload, outBuffer); });
            break;

        case LinkOperationKind::Delete:
            hr = RunWrite (operation, [&] (const IVolume & volume, std::vector<Byte> & outBuffer) { return volume.Delete (operation.path, outBuffer); });
            break;

        case LinkOperationKind::Rename:
            hr = RunWrite (operation, [&] (const IVolume & volume, std::vector<Byte> & outBuffer) { return volume.Rename (operation.path, operation.newName, outBuffer); });
            break;

        case LinkOperationKind::SetAttributes:
            hr = RunWrite (operation, [&] (const IVolume & volume, std::vector<Byte> & outBuffer) { return volume.SetAttributes (operation.path, operation.attributes, outBuffer); });
            break;

        case LinkOperationKind::MakeDirectory:
            hr = RunWrite (operation, [&] (const IVolume & volume, std::vector<Byte> & outBuffer) { return volume.CreateDirectory (operation.path, outBuffer); });
            break;

        case LinkOperationKind::RemoveDirectory:
            hr = RunWrite (operation, [&] (const IVolume & volume, std::vector<Byte> & outBuffer)
            {
                DeleteOutcome  outcome;

                return volume.RemoveDirectory (operation.path, true, outBuffer, outcome);
            });
            break;

        case LinkOperationKind::ReadDisk:
            hr = m_diskTransfer.ReadWholeDisk (operation);
            break;

        case LinkOperationKind::CaptureDisk:
            hr = m_diskTransfer.CaptureWholeDisk (operation);
            break;

        case LinkOperationKind::WriteDisk:
            hr = m_diskTransfer.WriteWholeDisk (operation);
            break;

        case LinkOperationKind::CheckLinkDisk:
            hr = m_diskTransfer.ReadBootSector (operation);
            break;

        case LinkOperationKind::FullSend:
            hr = m_fullSend.Run (operation);
            break;

        case LinkOperationKind::Krunch:
            hr = RunKrunch (operation);
            break;

        default:
            hr = HRESULT_FROM_WIN32 (ERROR_NOT_SUPPORTED);
            break;
    }

    m_host->SetProgress (0, 0);
    CHR (hr);

Error:
    if (m_host)
    {
        m_host->SetQuiet (false);
    }

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkSession::Revalidate
//
//  The sectors that identify the volume -- the VTOC, or the volume
//  directory's key block and the bitmap -- are read again; each has the
//  volume's free space, so another disk almost never matches them. When they
//  differ from what is
//  in memory, another disk is in the drive, or this one was written
//  elsewhere, and its sectors are dropped. The drive's listing is not: a
//  write checks the disk against the drive's last listing.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkSession::Revalidate (int drive)
{
    HRESULT              hr      = S_OK;
    size_t               index   = (size_t) drive - 1;
    LinkedDisk         & disk    = *m_disks[index];
    std::vector<size_t>  marks;
    std::vector<Byte>    fresh;
    bool                 same    = true;



    if (disk.GetKind() == VolumeKind::Unknown)
    {
        //  A disk with no recognized file system has the sectors it was
        //  probed with: the VTOC and the volume directory's key block read
        //  again find a disk put in its place, such as a DOS 3.3 disk where
        //  the CassoLink disk was.
        for (size_t mark : { (size_t) Dos33Skeleton::kVtocTrack * NibbleFormat::kSectorsPerTrack,
                             ProDosSkeleton::GetBlockByteOffset (ProDosSkeleton::kDirKeyBlock, 0) / LinkedDisk::kSectorSize,
                             ProDosSkeleton::GetBlockByteOffset (ProDosSkeleton::kDirKeyBlock, LinkedDisk::kSectorSize) / LinkedDisk::kSectorSize })
        {
            if (disk.IsPresent (mark))
            {
                marks.push_back (mark);
            }
        }

        BAIL_OUT_IF (marks.empty(), S_OK);
    }
    else if (disk.GetKind() == VolumeKind::Dos33)
    {
        marks.push_back ((size_t) Dos33Skeleton::kVtocTrack * NibbleFormat::kSectorsPerTrack);
    }
    else if (disk.GetKind() != VolumeKind::ProDos)
    {
        //  With no free map, only the whole directory identifies the volume.
        marks = LinkedDisk::GetCatalogSectors (disk.GetKind());
    }
    else
    {
        for (int block : { ProDosSkeleton::kDirKeyBlock, ProDosSkeleton::kBitmapBlock })
        {
            marks.push_back (ProDosSkeleton::GetBlockByteOffset (block, 0) / LinkedDisk::kSectorSize);
            marks.push_back (ProDosSkeleton::GetBlockByteOffset (block, LinkedDisk::kSectorSize) / LinkedDisk::kSectorSize);
        }
    }

    hr = m_sources[index]->ReadSectors (marks, fresh);
    CHR (hr);

    for (size_t i = 0; i < marks.size(); i++)
    {
        same = same && std::equal (fresh.begin() + (ptrdiff_t) (i * LinkedDisk::kSectorSize),
                                   fresh.begin() + (ptrdiff_t) ((i + 1) * LinkedDisk::kSectorSize),
                                   disk.GetSectors().begin() + (ptrdiff_t) (marks[i] * LinkedDisk::kSectorSize));
    }

    //  A choice was for the disk that was in the drive.
    if (!same)
    {
        disk.Clear();
        disk.SetChosenKind (VolumeKind::Unknown);
        m_chosenKinds[index] = VolumeKind::Unknown;
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkSession::CheckCatalog
//
//  The catalog read from the disk, everything else dropped, against the
//  drive's last listing. While CassoLink runs, the Apple runs nothing else,
//  so the disk changes only when another is put in the drive, and
//  Revalidate, at the start of the operation, drops the sectors in memory
//  when that happens; sectors still in memory are this disk's, and are used
//  as they are.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkSession::CheckCatalog (int drive)
{
    HRESULT        hr    = S_OK;
    size_t         index = (size_t) drive - 1;
    VolumeListing  listing;
    bool           same  = false;



    BAIL_OUT_IF (!m_listings[index].has_value(), S_OK);
    BAIL_OUT_IF (m_disks[index]->GetKind() != VolumeKind::Unknown, S_OK);

    m_disks[index]->Clear();

    hr = m_disks[index]->Run ([&] (const IVolume & volume) { return volume.Enumerate (listing); });
    CHR (hr);

    same = IsSameCatalog (listing, *m_listings[index]);
    CBREx (same, HRESULT_FROM_WIN32 (ERROR_MEDIA_CHANGED));

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkSession::RunWrite
//
//  After the write, the drive's listing is the volume's new catalog, so the
//  next write compares against what this one left.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkSession::RunWrite (LinkOperation & operation, const LinkedDisk::WriteOperation & write)
{
    HRESULT              hr    = S_OK;
    size_t               index = (size_t) operation.drive - 1;
    std::vector<size_t>  sent;
    VolumeListing        listing;



    hr = CheckCatalog (operation.drive);

    if (hr == HRESULT_FROM_WIN32 (ERROR_MEDIA_CHANGED))
    {
        operation.message = std::format ("The disk in drive {} changed since it was listed.", operation.drive);
    }

    CHR (hr);

    hr = m_disks[index]->Write (write, sent);
    CHR (hr);

    hr = m_disks[index]->Run ([&] (const IVolume & volume) { return volume.Enumerate (listing); });
    CHR (hr);

    m_listings[index] = listing;

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkSession::RunKrunch
//
//  The directory is read and checked here, as a krunch of an image checks
//  it, and its CRC is sent with the request, so the program on the Apple
//  moves files only on the disk checked. The drive's sectors in memory are
//  dropped once the request is sent, as any file may have moved, and the
//  catalog is read again after a krunch that finished.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkSession::RunKrunch (LinkOperation & operation)
{
    HRESULT                        hr       = S_OK;
    size_t                         index    = (size_t) operation.drive - 1;
    LinkedDisk                   & disk     = *m_disks[index];
    bool                           isPascal = false;
    Word                           crc      = 0;
    std::vector<PascalKrunchMove>  moves;
    std::vector<Byte>              directory;
    VolumeListing                  listing;
    CassoLinkStatus                status;



    hr = CheckCatalog (operation.drive);

    if (hr == HRESULT_FROM_WIN32 (ERROR_MEDIA_CHANGED))
    {
        operation.message = std::format ("The disk in drive {} changed since it was listed.", operation.drive);
    }

    CHR (hr);

    hr = disk.Run ([&] (const IVolume & volume) { return volume.Enumerate (listing); });
    CHR (hr);

    isPascal = disk.GetKind() == VolumeKind::Pascal;
    CBRFEx (isPascal, HRESULT_FROM_WIN32 (ERROR_NOT_SUPPORTED), operation.message = "Krunch applies to Apple Pascal disks only.");

    hr = PascalVolume (disk.GetSectors()).PlanKrunch (moves, directory, &operation.krunchFiles);

    if (hr == HRESULT_FROM_WIN32 (ERROR_INVALID_DATA))
    {
        operation.message = std::format ("The directory on the disk in drive {} is damaged, so moving files could overwrite one.", operation.drive);
    }

    CHR (hr);

    operation.krunchPlanned = true;

    BAIL_OUT_IF (moves.empty(), S_OK);

    hr = CheckCanceled();
    CHR (hr);

    crc = CassoLinkCodec::ComputeCrc (directory);
    hr  = m_host->Krunch ((Byte) operation.drive, crc, [&] (Byte percent, Byte filesMoved)
    {
        if (operation.krunchTaken)
        {
            operation.krunchParts++;
        }

        operation.krunchTaken = true;
        operation.krunchMoved = filesMoved;
        Report (operation, percent);
    }, status);

    disk.Clear();

    if (IsLineLost (hr))
    {
        operation.message = "The link to the computer was lost during the krunch. The krunch runs on the computer without the link, so it goes on there to its end.";
    }

    CHR (hr);

    hr = FromStatusError (status.error);

    if (hr == HRESULT_FROM_WIN32 (ERROR_MEDIA_CHANGED))
    {
        operation.message = std::format ("The disk in drive {} changed after its directory was checked, so no file was moved.", operation.drive);
    }

    CHR (hr);

    hr = disk.Run ([&] (const IVolume & volume) { return volume.Enumerate (listing); });
    CHR (hr);

    m_listings[index] = listing;

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkSession::Report
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkSession::Report (LinkOperation & operation, int progress)
{
    std::shared_ptr<LinkOperation>  running;



    operation.progress = progress;

    {
        std::lock_guard<std::mutex>  lock (m_connector.m_lock);

        running = m_running;
    }

    if (running)
    {
        m_sink.OnProgress (running);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkSession::ReadDriveTestResults
//
//  The Apple's module is asked for first, as the results are read only from
//  a diagnostics module. A cassette's round trips take seconds, and the
//  Apple /// has no drive test module, so neither is asked. A failure leaves
//  the results as they were; the link goes on.
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkSession::ReadDriveTestResults()
{
    HRESULT            hr       = S_OK;
    Byte               id       = 0;
    Byte               version  = 0;
    std::vector<Byte>  results;
    CassoLinkStatus    status;
    bool               skipped  = m_settings.transport == LinkTransport::Cassette || m_host->GetClient().isSos;
    bool               isModule = false;



    BAIL_OUT_IF (skipped, S_OK);

    hr = m_host->QueryModule (id, version);
    CHR (hr);

    isModule = LinkProgram::IsDiagnosticsModule (id, version);
    BAIL_OUT_IF (!isModule, S_OK);

    hr = m_host->ReadDriveTestResults (results, status);
    CHR (hr);

    {
        std::lock_guard<std::mutex>  lock (m_driveTestLock);

        m_driveTestResults = std::move (results);
    }

    m_sink.OnActivity ("Read the drive test's results from the computer");

Error:
    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkSession::TryGetDriveTestResults
//
////////////////////////////////////////////////////////////////////////////////

bool CassoLinkSession::TryGetDriveTestResults (std::vector<Byte> & outResults) const
{
    std::lock_guard<std::mutex>  lock (m_driveTestLock);



    outResults = m_driveTestResults;
    return !outResults.empty();
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkSession::IsSameCatalog
//
////////////////////////////////////////////////////////////////////////////////

bool CassoLinkSession::IsSameCatalog (const VolumeListing & a, const VolumeListing & b)
{
    bool  same = a.volumeName == b.volumeName && a.volumeNumber == b.volumeNumber && a.entries.size() == b.entries.size();



    for (size_t i = 0; same && i < a.entries.size(); i++)
    {
        const FileEntry  & x = a.entries[i];
        const FileEntry  & y = b.entries[i];

        same = x.name == y.name && x.type == y.type && x.sizeUnits == y.sizeUnits && x.eofBytes == y.eofBytes && x.isLocked == y.isLocked;
    }

    return same;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkSession::IsLineLost
//
////////////////////////////////////////////////////////////////////////////////

bool CassoLinkSession::IsLineLost (HRESULT hr)
{
    return hr == HRESULT_FROM_WIN32 (ERROR_TIMEOUT) || hr == HRESULT_FROM_WIN32 (ERROR_BROKEN_PIPE);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkSession::DescribeLineFailure
//
//  The system's text for an error starts with a capital and ends with a
//  period, so it is fitted into the sentence it ends.
//
////////////////////////////////////////////////////////////////////////////////

std::string CassoLinkSession::DescribeLineFailure (HRESULT hr)
{
    std::string  text;



    if (hr == HRESULT_FROM_WIN32 (ERROR_BROKEN_PIPE) || hr == HRESULT_FROM_WIN32 (WSAECONNRESET) || hr == HRESULT_FROM_WIN32 (ERROR_NETNAME_DELETED))
    {
        text = "the connection closed";
    }
    else if (hr == HRESULT_FROM_WIN32 (ERROR_TIMEOUT))
    {
        text = "no reply";
    }
    else if (hr == ByteStreamSettings::kCtsOff)
    {
        text = "the PC's CTS line is off, so the cable may not connect it; turn off hardware handshake in the connection's settings";
    }
    else
    {
        text = std::system_category().message ((int) hr);

        while (!text.empty() && (text.back() == '.' || text.back() == '\r' || text.back() == '\n' || text.back() == ' '))
        {
            text.pop_back();
        }

        if (!text.empty())
        {
            text[0] = (char) tolower ((unsigned char) text[0]);
        }

        text = text.empty() ? std::format ("the line failed with 0x{:08X}", (uint32_t) hr) : "the line failed: " + text;
    }

    return text;
}

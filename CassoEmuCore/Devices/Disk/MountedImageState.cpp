#include "Pch.h"

#include "MountedImageState.h"





////////////////////////////////////////////////////////////////////////////////
//
//  MountedImageState::Mount
//
////////////////////////////////////////////////////////////////////////////////

void MountedImageState::Mount (const ImageIdentity & identity)
{
    m_identity       = identity;
    m_pending        = PendingChange();
    m_mounted        = true;
    m_watching       = false;
    m_question          = BayQuestion();
    m_isOnlyInMemory    = false;
    m_isFileLost        = false;
    m_isFileNewer       = false;
    m_isHistoryCut      = false;
    m_changeFound       = ChangeFound::WhileRunning;

    ClearPreserved();
    ClearRecovery();

    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MountedImageState::ClearQuestion
//
////////////////////////////////////////////////////////////////////////////////

void MountedImageState::ClearQuestion()
{
    m_pending           = PendingChange();
    m_question          = BayQuestion();
    m_isOnlyInMemory    = false;
    m_isFileLost        = false;
    m_changeFound       = ChangeFound::WhileRunning;

    ClearPreserved();
}





////////////////////////////////////////////////////////////////////////////////
//
//  MountedImageState::Eject
//
//  Everything goes. Nothing recorded about a disk survives it leaving the
//  drive.
//
////////////////////////////////////////////////////////////////////////////////

void MountedImageState::Eject()
{
    m_identity       = ImageIdentity();
    m_pending        = PendingChange();
    m_mounted        = false;
    m_watching       = false;
    m_question          = BayQuestion();
    m_isOnlyInMemory    = false;
    m_isFileLost        = false;
    m_isFileNewer       = false;
    m_isHistoryCut      = false;
    m_changeFound       = ChangeFound::WhileRunning;

    ClearPreserved();
    ClearRecovery();

    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MountedImageState::ClearPreserved
//
//  A DISK INHERITS NOTHING FROM THE ONE BEFORE IT. A preserved name is
//  reserved for the file a question was asked about. The disk that follows is
//  what would otherwise inherit it, and file its copy under the previous
//  disk's name and moment.
//
////////////////////////////////////////////////////////////////////////////////

void MountedImageState::ClearPreserved()
{
    m_preservedPath.clear();
    m_preservedWritten  = false;
    m_preservedIdentity = ImageIdentity();
    m_isCopyUnreported  = false;
    m_copyMemory        = MemoryOnly::No;

    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MountedImageState::ReleaseUnwrittenReservation
//
////////////////////////////////////////////////////////////////////////////////

void MountedImageState::ReleaseUnwrittenReservation()
{
    if (!m_preservedWritten)
    {
        m_preservedPath.clear();
    }

    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MountedImageState::IsRecoveryCurrent
//
////////////////////////////////////////////////////////////////////////////////

bool MountedImageState::IsRecoveryCurrent (uint64_t imageId, const std::vector<uint64_t> & generations) const
{
    return !m_recoveryPath.empty()
        && m_recoveryImageId     == imageId
        && m_recoveryGenerations == generations;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MountedImageState::SetRecovery
//
////////////////////////////////////////////////////////////////////////////////

void MountedImageState::SetRecovery (const std::string &           path,
                                     uint64_t                      imageId,
                                     const std::vector<uint64_t> & generations,
                                     const ImageIdentity &         identity)
{
    m_recoveryPath        = path;
    m_recoveryImageId     = imageId;
    m_recoveryGenerations = generations;
    m_recoveryIdentity    = identity;

    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MountedImageState::ShouldReportSaveFailure
//
////////////////////////////////////////////////////////////////////////////////

bool MountedImageState::ShouldReportSaveFailure (const std::string & recoveryPath) const
{
    bool  isNews = false;



    if (recoveryPath.empty())
    {
        isNews = !m_isPlainFailureReported;
    }
    else
    {
        isNews = m_reportedRecoveryPath.empty() || !IsSamePath (recoveryPath, m_reportedRecoveryPath);
    }

    return isNews;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MountedImageState::MarkSaveFailureReported
//
////////////////////////////////////////////////////////////////////////////////

void MountedImageState::MarkSaveFailureReported (const std::string & recoveryPath)
{
    if (recoveryPath.empty())
    {
        m_isPlainFailureReported = true;
    }
    else
    {
        m_reportedRecoveryPath = recoveryPath;
    }

    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MountedImageState::IsSaveFailureReported
//
////////////////////////////////////////////////////////////////////////////////

bool MountedImageState::IsSaveFailureReported() const
{
    return !m_reportedRecoveryPath.empty() || m_isPlainFailureReported;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MountedImageState::ClearRecovery
//
////////////////////////////////////////////////////////////////////////////////

void MountedImageState::ClearRecovery()
{
    m_recoveryPath.clear();
    m_recoveryIdentity       = ImageIdentity();
    m_recoveryImageId        = 0;
    m_recoveryGenerations.clear();
    m_reportedRecoveryPath.clear();
    m_discardedFor.clear();
    m_isPlainFailureReported = false;

    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MountedImageState::NoteChange
//
//  A change arrived, or another one did.
//
//  THE TIMER RESTARTS RATHER THAN RUNNING ON. Measuring the quiet period from
//  the FIRST change would fire in the middle of a three-command build, which is
//  the case coalescing exists for. Measuring from the last means the build
//  settles once, after it stops writing.
//
//  A CHANGE ARRIVING MID-APPLY IS NOT DROPPED. Nothing here knows or cares
//  whether something is currently acting on an earlier change: the record is
//  refreshed either way, and an apply that has already read the file will find
//  it still pending when it finishes.
//
////////////////////////////////////////////////////////////////////////////////

void MountedImageState::NoteChange (int64_t nowMs, ExternalChangeIntent intent, bool fromCassoExplorer)
{
    m_pending.seen       = true;
    m_pending.lastSeenMs = nowMs;

    //  A stated intent replaces whatever stood before, including replacing a
    //  stated one with Unstated: the last writer is the one whose bytes are on
    //  the disk, and a stale intent describes contents that are gone.
    m_pending.intent            = intent;
    m_pending.fromCassoExplorer = fromCassoExplorer;

    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MountedImageState::IsSettled
//
////////////////////////////////////////////////////////////////////////////////

bool MountedImageState::IsSettled (int64_t nowMs) const
{
    return m_pending.seen
        && (nowMs - m_pending.lastSeenMs) >= kQuietPeriodMs;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MountedImageState::MakeIdentity
//
////////////////////////////////////////////////////////////////////////////////

ImageIdentity MountedImageState::MakeIdentity (const ImageIdentity & read) const
{
    ImageIdentity  identity = read;



    identity.recorded = read.recorded || m_identity.recorded;

    return identity;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MountedImageState::ClearPending
//
////////////////////////////////////////////////////////////////////////////////

void MountedImageState::ClearPending()
{
    m_pending     = PendingChange();
    m_changeFound = ChangeFound::WhileRunning;

    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MountedImageState::IsSamePath
//
//  Whether two spellings name one file.
//
//  A WATCHER REPORTS A PATH THE WAY THE PLATFORM SPELLS IT and a mount recorded
//  the way a user typed it, so the two rarely match as strings. Separators and
//  case are the two that differ in practice on this platform; both are
//  normalized here rather than at each call site, so a bay cannot be matched
//  one way in one place and another way somewhere else.
//
////////////////////////////////////////////////////////////////////////////////

bool MountedImageState::IsSamePath (const std::string & left, const std::string & right)
{
    std::string  a = left;
    std::string  b = right;
    size_t       i = 0;



    for (i = 0; i < a.size(); i++)
    {
        a[i] = (a[i] == '/') ? '\\' : (char) tolower ((unsigned char) a[i]);
    }

    for (i = 0; i < b.size(); i++)
    {
        b[i] = (b[i] == '/') ? '\\' : (char) tolower ((unsigned char) b[i]);
    }

    return a == b;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MountedImageState::GetDirectory
//
//  The directory holding a path.
//
//  A PATH WITH NO SEPARATOR YIELDS AN EMPTY STRING rather than a dot, so a
//  bare name is not watched. A bare name on the command line is made absolute
//  against the working directory before it is mounted, so the image's folder
//  is what comes back here.
//
////////////////////////////////////////////////////////////////////////////////

std::string MountedImageState::GetDirectory (const std::string & path)
{
    size_t       cut       = path.find_last_of ("/\\");
    std::string  directory;



    if (cut != std::string::npos)
    {
        directory = path.substr (0, cut);
    }

    return directory;
}

#include "Pch.h"

#include "DiskLossBench.h"

#include "../EhmTestHelper.h"
#include "Devices/Disk/DiskIoQueue.h"
#include "Devices/Disk/Store/DiskFlusher.h"
#include "Devices/Disk/Store/ExternalChangeActions.h"
#include "Devices/Disk/Store/ExternalChangeMonitor.h"
#include "GuestWriteFixtures.h"
#include "Machines/Apple2/Common/NibbleFormat.h"
#include "Machines/Apple2/Common/NibbleImageCodec.h"
#include "Machines/Apple2/Common/Nibblizer.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  DiskLossBench::DiskLossBench
//
//  The notices a failed save raises go to a function that does nothing. The
//  questions are in the rig.
//
////////////////////////////////////////////////////////////////////////////////

DiskLossBench::DiskLossBench (BenchDisk disk, bool isThreaded) :
    m_history (rig.store, SharedImageRig::kSlot, SharedImageRig::kDrive),
    m_disk    (disk)
{
    HRESULT  hr = S_OK;



    SetNotifyFunction ([] (const wchar_t *) {});

    rig.imagePath = (disk == BenchDisk::Dsk) ? "C:\\work\\Loader.dsk"
                  : (disk == BenchDisk::Nib) ? "C:\\work\\Loader.nib"
                                             : "C:\\work\\Loader.woz";

    rig.files[rig.imagePath] = MakeDisk (disk, kGuestFill);
    rig.files[kOtherPath]    = MakeDisk (BenchDisk::Dsk, kOtherFill);
    rig.rescueChoice         = GetSavePath();
    rig.Stamp (rig.imagePath);
    rig.Stamp (kOtherPath);

    rig.store.SetBayChangeSink ([this] (int slot, int bayDrive, BayChange change)
    {
        UNREFERENCED_PARAMETER (slot);
        UNREFERENCED_PARAMETER (bayDrive);

        m_isWriteOpen = false;
        rig.bayChanges.push_back (change);
        ConnectDrive();
    });

    rig.store.SetDriveWriting ([this] (int slot, int bayDrive)
    {
        return slot == SharedImageRig::kSlot && bayDrive == SharedImageRig::kDrive && drive.IsWriting();
    });

    //  A disk that goes in or out behind live ends the history after it, as in
    //  ReverseController::OnMediaChanged.
    rig.store.SetMediaChangeListener ([this] ()
    {
        if (m_history.IsBehind())
        {
            m_history.GoOn();
        }
    });

    if (isThreaded)
    {
        m_queue = std::make_unique<ThreadedDiskIoQueue>();
        rig.store.SetIoQueue (m_queue.get());
    }

    hr = rig.store.Mount (SharedImageRig::kSlot, SharedImageRig::kDrive, rig.imagePath);
    AssertSucceeded (hr);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskLossBench::~DiskLossBench
//
////////////////////////////////////////////////////////////////////////////////

DiskLossBench::~DiskLossBench()
{
    if (m_queue != nullptr)
    {
        WaitForFileWork();
        rig.store.SetIoQueue (nullptr);
    }

    rig.store.SetMediaChangeListener (nullptr);
    rig.store.SetPositionSource      (nullptr);

    drive.SetDiskImage (nullptr);
    SetNotifyFunction  (nullptr);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskLossBench::RunRows
//
////////////////////////////////////////////////////////////////////////////////

void DiskLossBench::RunRows (const vector<DiskLossRow> & rows, bool isThreaded)
{
    std::wstring  failures;



    for (const DiskLossRow & row : rows)
    {
        failures += RunRow (row, isThreaded);
    }

    Assert::IsTrue (failures.empty(), failures.c_str());
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskLossBench::RunRow
//
//  On the I/O thread, a guest write right after the motor stops is made while
//  the save is in flight. Every other step starts with no file work left, and
//  the checks read the rig's files, so they come after a wait.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DiskLossBench::RunRow (const DiskLossRow & row, bool isThreaded)
{
    DiskLossBench  bench (row.disk, isThreaded);
    std::wstring   problem;
    size_t         i      = 0;
    bool           isLoss = false;



    for (i = 0; i < row.steps.size() && problem.empty(); i++)
    {
        bench.Do (row.steps[i]);

        if (isThreaded && row.steps[i] == BenchStep::MotorStop && i + 1 < row.steps.size() && row.steps[i + 1] <= BenchStep::OpenPartialWrite)
        {
            continue;
        }

        bench.WaitForFileWork();

        if (bench.m_isAnswerMissing)
        {
            Logger::WriteMessage (std::format (L"ROW|not portable|-|{}|the question has no such answer, step {}\n", row.label, i + 1).c_str());
            return std::wstring();
        }

        problem = bench.FindLoss();

        if (!problem.empty())
        {
            problem = std::format (L"{} after step {}", problem, i + 1);
            isLoss  = true;
        }
    }

    if (problem.empty())
    {
        problem = bench.FindDriveMismatch (row.drive);
    }

    if (problem.empty() && bench.rig.questions.size() != row.questions)
    {
        problem = std::format (L"{} questions, not {}", bench.rig.questions.size(), row.questions);
    }

    return JudgeRow (row.label, row.mark, problem, isLoss);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskLossBench::JudgeRow
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DiskLossBench::JudgeRow (const wchar_t * label, RowMark mark, const std::wstring & problem, bool isLoss)
{
    bool             isPass   = problem.empty();
    bool             isMarked = mark != RowMark::None;
    bool             isFailed = isPass ? isMarked : (!isMarked || (mark == RowMark::Owner && isLoss));
    const wchar_t  * result   = isFailed ? L"fail" : isPass ? L"pass" : (mark == RowMark::Owner) ? L"waiting" : L"expected";
    std::wstring     text     = isPass && isMarked ? std::wstring (L"the row passes, so remove its mark") : problem;



    Logger::WriteMessage (std::format (L"ROW|{}|{}|{}|{}\n", result, GetMarkText (mark), label, text).c_str());

    return isFailed ? std::format (L"\n  {}: {}", label, text) : std::wstring();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskLossBench::GetMarkText
//
////////////////////////////////////////////////////////////////////////////////

const wchar_t * DiskLossBench::GetMarkText (RowMark mark)
{
    static constexpr const wchar_t *  kTexts[] =
    {
        L"-", L"owner",
    };



    return kTexts[static_cast<size_t> (mark)];
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskLossBench::WaitForFileWork
//
////////////////////////////////////////////////////////////////////////////////

void DiskLossBench::WaitForFileWork()
{
    constexpr DWORD  kTimeoutMs = 5000;
    HRESULT          hr         = S_OK;



    if (m_queue != nullptr)
    {
        hr = rig.store.GetIoQueue().WaitUntilIdle (kTimeoutMs);
        AssertSucceeded (hr);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskLossBench::Do
//
////////////////////////////////////////////////////////////////////////////////

void DiskLossBench::Do (BenchStep step)
{
    if (step == BenchStep::EndWrite)
    {
        EndWrite();
    }
    else if (step <= BenchStep::OpenPartialWrite)
    {
        DoGuestStep (step);
    }
    else if (step <= BenchStep::SomebodyIsThere)
    {
        DoOutsideStep (step);
    }
    else if (step <= BenchStep::ShutDown)
    {
        DoMachineStep (step);
    }
    else if (step <= BenchStep::PruneHistory)
    {
        DoHistoryStep (step);
    }
    else
    {
        DoAnswer (step);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskLossBench::DoGuestStep
//
////////////////////////////////////////////////////////////////////////////////

void DiskLossBench::DoGuestStep (BenchStep step)
{
    bool  isPartial = step == BenchStep::OpenPartialWrite;
    bool  isOpen    = step == BenchStep::OpenWrite || step == BenchStep::OpenHalfTrackWrite || step == BenchStep::OpenFluxWrite || isPartial;
    bool  isHalf    = step == BenchStep::HalfTrackWrite || step == BenchStep::OpenHalfTrackWrite;



    if (m_disk == BenchDisk::Woz)
    {
        WriteWozCells (isHalf ? GuestWriteFixtures::kWozHalfQt : GuestWriteFixtures::kWozFluxQt, isOpen);
    }
    else
    {
        WriteSector (isHalf, isOpen, isPartial ? kPartialNibbles : SIZE_MAX);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskLossBench::EndWrite
//
////////////////////////////////////////////////////////////////////////////////

void DiskLossBench::EndWrite()
{
    if (!m_partial.empty())
    {
        GuestWriteFixtures::LatchRestOfSector (drive, GuestWriteFixtures::kDos33Write, m_partial, kPartialNibbles);
        m_partial.clear();
    }

    drive.SetWriteMode (false);
    m_isWriteOpen = false;

    Do (BenchStep::Tick);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskLossBench::DoOutsideStep
//
////////////////////////////////////////////////////////////////////////////////

void DiskLossBench::DoOutsideStep (BenchStep step)
{
    switch (step)
    {
        case BenchStep::ChangeFile:
            m_outside                = MakeDisk (m_disk, kOutsideFill);
            rig.files[rig.imagePath] = m_outside;
            rig.Stamp (rig.imagePath);

            for (GuestWrite & write : m_writes)
            {
                write.isInFile   = false;
                write.isReplaced = true;
            }

            break;

        case BenchStep::DeleteFile:
            rig.files.erase (rig.imagePath);
            rig.Stamp       (rig.imagePath);

            for (GuestWrite & write : m_writes)
            {
                write.isReplaced = true;
            }

            break;

        case BenchStep::StateReload:
            rig.store.GetChangeMonitor().NoteExternalChange (rig.imagePath, ExternalChangeIntent::ReloadInPlace);
            break;

        case BenchStep::StateRestart:
            rig.store.GetChangeMonitor().NoteExternalChange (rig.imagePath, ExternalChangeIntent::Restart);
            break;

        case BenchStep::Tick:
            rig.nowMs += MountedImageState::kQuietPeriodMs;
            rig.store.GetWriteEndQueue().RunReady();
            rig.store.GetChangeMonitor().ApplyPendingReload();
            rig.store.DrainIo();
            break;

        case BenchStep::Settle:          rig.FireAndSettle (rig.imagePath); break;
        case BenchStep::SavesFail:       rig.refuseOriginal  = true;        break;
        case BenchStep::SavesWork:       rig.refuseOriginal  = false;       break;
        case BenchStep::CopiesFail:      rig.refusePreserve  = true;        break;
        case BenchStep::CopiesWork:      rig.refusePreserve  = false;       break;
        case BenchStep::NobodyIsThere:   rig.askSinkDelivers = false;       break;
        case BenchStep::SomebodyIsThere: rig.askSinkDelivers = true;        break;
        default:                                                            break;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskLossBench::Remount
//
//  Puts the disk in the drive back from its file, as DiskManager::RemountDisks
//  does for a reset and a power cycle. A drive with a question open is skipped.
//
////////////////////////////////////////////////////////////////////////////////

void DiskLossBench::Remount()
{
    HRESULT              hr      = S_OK;
    std::string          path    = rig.store.GetSourcePath  (SharedImageRig::kSlot, SharedImageRig::kDrive);
    MountedImageState  * state   = rig.store.GetSharedState (SharedImageRig::kSlot, SharedImageRig::kDrive);
    CopyReportDeferral   reports (rig.store.GetFlusher());



    if (!path.empty() && !state->GetQuestion().IsOpen())
    {
        hr = rig.store.Mount (SharedImageRig::kSlot, SharedImageRig::kDrive, path);
        IGNORE_RETURN_VALUE (hr, S_OK);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskLossBench::ConnectDrive
//
//  As MachineStorage::ConnectDiskToController does. The drive has no disk while
//  an eject's save or the copy for a conflict runs.
//
////////////////////////////////////////////////////////////////////////////////

void DiskLossBench::ConnectDrive()
{
    drive.SetDiskImage (rig.store.GetImageInDrive (SharedImageRig::kSlot, SharedImageRig::kDrive));
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskLossBench::DoMachineStep
//
//  Each step makes the store calls the shell makes for it, in the same order.
//  The store's file work runs on its inline queue, so it is over when a call
//  returns.
//
////////////////////////////////////////////////////////////////////////////////

void DiskLossBench::DoMachineStep (BenchStep step)
{
    HRESULT  hr = S_OK;



    switch (step)
    {
        case BenchStep::MotorStop:
            drive.SetMotorOn (false);
            m_isWriteOpen = false;
            rig.store.GetFlusher().SaveAllUnlessHeld();
            rig.store.GetWriteEndQueue().RunReady();
            rig.store.GetChangeMonitor().ApplyPendingReload();
            rig.store.DrainIo();
            break;

        case BenchStep::Eject:
            rig.store.Eject (SharedImageRig::kSlot, SharedImageRig::kDrive);
            break;

        case BenchStep::InsertOther:
            hr = rig.store.Mount (SharedImageRig::kSlot, SharedImageRig::kDrive, kOtherPath);
            break;

        case BenchStep::InsertSame:
            hr = rig.store.Mount (SharedImageRig::kSlot, SharedImageRig::kDrive, rig.imagePath);
            break;

        case BenchStep::Reset:
            Remount();
            rig.store.SoftReset();
            drive.Reset();
            m_isWriteOpen = false;
            break;

        case BenchStep::PowerCycle:
            rig.store.GetFlusher().SaveAllUnlessHeld();
            drive.Reset();
            ConnectDrive();
            m_isWriteOpen = false;
            Remount();
            break;

        case BenchStep::ProtectImage:
            rig.store.GetFlusher().SetImageWriteProtect (SharedImageRig::kSlot, SharedImageRig::kDrive, true, [] (HRESULT) {});
            break;

        case BenchStep::ProtectDrive:
            rig.store.SetUserWriteProtect (SharedImageRig::kSlot, SharedImageRig::kDrive, true, [] (HRESULT) {});
            break;

        case BenchStep::SaveNow:
            hr = rig.store.GetFlusher().Flush (SharedImageRig::kSlot, SharedImageRig::kDrive);
            break;

        case BenchStep::Commit:
            hr = rig.store.CommitHeldWrites();
            break;

        case BenchStep::ShutDown:
            hr = rig.store.GetFlusher().FlushAllForShutdown();
            break;

        default:
            break;
    }

    IGNORE_RETURN_VALUE (hr, S_OK);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskLossBench::DoHistoryStep
//
////////////////////////////////////////////////////////////////////////////////

void DiskLossBench::DoHistoryStep (BenchStep step)
{
    switch (step)
    {
        case BenchStep::SetPoint:
            m_history.SetPoint();
            m_pointWrites = m_writes.size();
            break;

        case BenchStep::GoBack:
            m_history.GoBack();
            NoteWentBack();
            break;

        case BenchStep::GoLive:
        case BenchStep::SwitchBranch:
            if (step == BenchStep::GoLive)
            {
                m_history.GoLive();
            }
            else
            {
                m_history.SwitchBranch();
                NoteSwitch();
            }

            for (GuestWrite & write : m_writes)
            {
                write.isLater = false;
            }

            break;

        case BenchStep::GoOn:
            NoteFork();
            m_history.GoOn();
            break;

        case BenchStep::GoLiveOlder:   m_history.GoLiveOlder();  break;
        case BenchStep::CutHistory:    m_history.Cut();          break;
        case BenchStep::StopHistory:   m_history.Stop();         break;
        case BenchStep::LeaveFails:    m_history.FailToLeave();  break;
        case BenchStep::PruneHistory:  m_history.Prune();        break;
        default:                                                 break;
    }

    ConnectDrive();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskLossBench::NoteWentBack
//
////////////////////////////////////////////////////////////////////////////////

void DiskLossBench::NoteWentBack()
{
    auto    found = rig.files.find (rig.imagePath);
    size_t  i     = 0;



    for (i = 0; i < m_writes.size(); i++)
    {
        m_writes[i].isLater  = i >= m_pointWrites;
        m_writes[i].isInFile = found != rig.files.end() && HasWrite (GetDecoded (found->first, found->second), m_writes[i]);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskLossBench::NoteFork
//
////////////////////////////////////////////////////////////////////////////////

void DiskLossBench::NoteFork()
{
    for (GuestWrite & write : m_writes)
    {
        write.isShared  = !write.isLater;
        write.isOnOther = write.isLater;
        write.isLater   = false;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskLossBench::NoteSwitch
//
////////////////////////////////////////////////////////////////////////////////

void DiskLossBench::NoteSwitch()
{
    for (GuestWrite & write : m_writes)
    {
        write.isOnOther = !write.isShared && !write.isOnOther;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskLossBench::DoAnswer
//
//  With no question there is nothing to answer, and the row fails on its
//  number of questions. An answer goes to the store with its question's file,
//  as the shell sends it. The dialog has only the answers in the question.
//
////////////////////////////////////////////////////////////////////////////////

void DiskLossBench::DoAnswer (BenchStep step)
{
    bool          isLate = step == BenchStep::LateInsert || step == BenchStep::LateDiscard;
    ChangeAction  action = (step == BenchStep::Insert  || step == BenchStep::LateInsert)  ? ChangeAction::ReloadInPlace
                         : (step == BenchStep::Discard || step == BenchStep::LateDiscard) ? ChangeAction::Discard
                         : (step == BenchStep::Keep)                                      ? ChangeAction::KeepHeld
                         : (step == BenchStep::SaveAs)                                    ? ChangeAction::PreserveCopy
                                                                                          : ChangeAction::Ignore;
    std::string   path   = (step == BenchStep::SaveAs) ? GetSavePath() : std::string();
    ChangePrompt  question;



    if (rig.questions.empty())
    {
        return;
    }

    question          = isLate ? rig.questions.front() : rig.questions.back();
    m_isAnswerMissing = std::ranges::none_of (question.answers, [action] (const PromptAnswer & answer) { return answer.action == action; });

    if (m_isAnswerMissing)
    {
        return;
    }

    if (step == BenchStep::Discard)
    {
        m_writes.clear();
    }

    rig.store.GetChangeActions().ResolvePendingChange (SharedImageRig::kSlot, SharedImageRig::kDrive, question.questionId, action, path);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskLossBench::WriteSector
//
//  Each write goes to a different track. A .nib save copies the tracks with
//  no changes from the bytes of the last save, so writes to one track would
//  pass with stale bytes too.
//
////////////////////////////////////////////////////////////////////////////////

void DiskLossBench::WriteSector (bool isHalfTrack, bool isLeftOpen, size_t nibbleCount)
{
    constexpr int           kSpacing = 2;
    DiskImage             * image    = rig.store.GetImage (SharedImageRig::kSlot, SharedImageRig::kDrive);
    int                     track    = GuestWriteFixtures::kDriveTrack + m_writeCount * kSpacing;
    int                     slot     = 0;
    size_t                  start    = 0;
    GuestWrite              write;
    vector<LocatedField>    fields;
    vector<Byte>            sector;



    Assert::IsNotNull (image, L"the guest needs a disk to write to");

    write.quarterTrack = track * DiskImage::kQuarterTracksPerWholeTrack + (isHalfTrack ? DiskImage::kQuarterTracksPerWholeTrack / 2 : 0);
    write.sector       = (Byte) m_writeCount;
    write.fill         = (Byte) (kWriteFill + m_writeCount);
    sector.assign (NibbleFormat::kSectorByteSize, write.fill);
    m_writeCount++;

    slot   = image->ResolveWholeTrack (track);
    fields = GuestWriteFixtures::LocateFields (*image, slot);
    start  = GuestWriteFixtures::GetWriteStart (*image, slot, fields, GuestWriteFixtures::kDos33Write.kind, write.sector);

    drive.SetMotorOn      (true);
    drive.SetWriteMode    (false);
    drive.SetCurrentTrack (write.quarterTrack);

    GuestWriteFixtures::LatchGuestSector (drive, start, GuestWriteFixtures::kDos33Write, sector, nibbleCount);

    drive.SetWriteMode (isLeftOpen);
    m_isWriteOpen = isLeftOpen;
    m_writes.push_back (std::move (write));

    if (nibbleCount != SIZE_MAX)
    {
        m_partial = std::move (sector);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskLossBench::WriteWozCells
//
//  The cells to look for afterward are those the same write makes on a copy
//  of the disk.
//
////////////////////////////////////////////////////////////////////////////////

void DiskLossBench::WriteWozCells (int quarterTrack, bool isLeftOpen)
{
    DiskImage          * image = rig.store.GetImage (SharedImageRig::kSlot, SharedImageRig::kDrive);
    DiskImage            twin;
    Disk2NibbleEngine    twinDrive;
    GuestWrite           write;



    Assert::IsNotNull (image, L"the guest needs a disk to write to");

    twin.LoadFromBytes             (DiskFormat::Woz, image->GetSourceBytes(), "twin.woz");
    GuestWriteFixtures::StartWrite (twinDrive, twin, quarterTrack);
    twinDrive.SetWriteMode         (false);

    write.quarterTrack = quarterTrack;
    write.cells        = GetTrackData (twin, quarterTrack);
    twinDrive.SetDiskImage (nullptr);

    GuestWriteFixtures::StartWrite (drive, *image, quarterTrack);

    drive.SetWriteMode (isLeftOpen);
    m_isWriteOpen = isLeftOpen;
    m_writes.push_back (std::move (write));
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskLossBench::FindLoss
//
//  An open write is in the drive, and is not ended here: it is open for the
//  next step too.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DiskLossBench::FindLoss()
{
    const DiskImage  * image = rig.store.GetImage (SharedImageRig::kSlot, SharedImageRig::kDrive);
    auto               found = rig.files.find (rig.imagePath);
    std::wstring       problem;



    for (const GuestWrite & write : m_writes)
    {
        bool  isSafe = (image != nullptr && (m_isWriteOpen || HasWrite (*image, write))) || (write.isLater && m_history.IsBehind()) || (write.isOnOther && write.isReplaced);



        for (const auto & [path, bytes] : rig.files)
        {
            isSafe = isSafe || (path != kOtherPath && HasWrite (GetDecoded (path, bytes), write));
        }

        if (!isSafe && problem.empty())
        {
            problem = std::format (L"a guest write (fill {:02X}) is in no file and not in the drive", write.fill);
        }
    }

    if (problem.empty() && !m_outside.empty() && found != rig.files.end() && found->second != m_outside)
    {
        problem = L"the other program's version was written over";
    }

    return problem.empty() ? FindOlderFile() : problem;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskLossBench::FindOlderFile
//
//  Whether the disk's file got an older version of the disk.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DiskLossBench::FindOlderFile()
{
    auto          found = rig.files.find (rig.imagePath);
    std::wstring  problem;



    for (const GuestWrite & write : m_writes)
    {
        if (write.isInFile && found != rig.files.end() && !HasWrite (GetDecoded (found->first, found->second), write))
        {
            problem = std::format (L"older contents were written over a newer write (fill {:02X})", write.fill);
        }
    }

    return problem;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskLossBench::FindDriveMismatch
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DiskLossBench::FindDriveMismatch (BenchDrive expected)
{
    DiskImage   * image = rig.store.GetImage (SharedImageRig::kSlot, SharedImageRig::kDrive);
    std::string   path  = rig.store.GetSourcePath (SharedImageRig::kSlot, SharedImageRig::kDrive);
    bool          isOk  = image != nullptr;
    std::wstring  problem;



    if (image != nullptr)
    {
        image->CommitPendingWrite();
    }

    switch (expected)
    {
        case BenchDrive::GuestDisk:
            isOk = isOk && path != kOtherPath;

            for (const GuestWrite & write : m_writes)
            {
                isOk = isOk && (write.isLater || write.isOnOther || HasWrite (*image, write));
            }

            break;

        case BenchDrive::OutsideDisk:  isOk = isOk && image->GetSourceBytes() == m_outside && !image->IsDirty(); break;
        case BenchDrive::OtherDisk:    isOk = isOk && path == kOtherPath;                                        break;
        case BenchDrive::Empty:        isOk = image == nullptr;                                                  break;
    }

    if (!isOk)
    {
        problem = (expected == BenchDrive::GuestDisk)   ? L"the drive must have the guest's disk with every write"
                : (expected == BenchDrive::OutsideDisk) ? L"the drive must have the other program's version"
                : (expected == BenchDrive::OtherDisk)   ? L"the drive must have the other disk"
                                                        : L"the drive must be empty";
    }

    return problem;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskLossBench::CountCopies
//
//  How many times a file with `text` in its path was written.
//
////////////////////////////////////////////////////////////////////////////////

size_t DiskLossBench::CountCopies (const std::string & text) const
{
    size_t  count = 0;



    for (const std::string & path : rig.preserved)
    {
        count += (path.find (text) != std::string::npos) ? 1 : 0;
    }

    return count;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskLossBench::GetSavePath
//
//  The file the user picks for Save as.
//
////////////////////////////////////////////////////////////////////////////////

std::string DiskLossBench::GetSavePath() const
{
    return "C:\\elsewhere\\Saved" + fs::path (rig.imagePath).extension().string();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskLossBench::MakeDisk
//
//  Each disk is made once, since most rows start with the same few.
//
////////////////////////////////////////////////////////////////////////////////

vector<Byte> DiskLossBench::MakeDisk (BenchDisk disk, Byte fill)
{
    static std::map<std::pair<BenchDisk, Byte>, vector<Byte>>  s_made;
    DiskImage     built;
    vector<Byte>  bytes (NibbleFormat::kImageByteSize, fill);
    auto          found = s_made.find ({ disk, fill });
    HRESULT       hr    = S_OK;



    if (found != s_made.end())
    {
        return found->second;
    }

    if (disk == BenchDisk::Woz)
    {
        bytes = GuestWriteFixtures::MakeFluxAndHalfTrackWoz (fill);
    }
    else if (disk == BenchDisk::Nib)
    {
        hr = Nibblizer::NibblizeDsk (bytes, built);
        AssertSucceeded (hr);

        hr = NibbleImageCodec::Serialize (built, vector<Byte>(), bytes);
        AssertSucceeded (hr);
    }

    s_made[{ disk, fill }] = bytes;

    return bytes;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskLossBench::GetFormat
//
////////////////////////////////////////////////////////////////////////////////

DiskFormat DiskLossBench::GetFormat (const std::string & path)
{
    return path.ends_with (".woz") ? DiskFormat::Woz
         : path.ends_with (".nib") ? DiskFormat::Nib
                                   : DiskFormat::Dsk;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskLossBench::GetDecoded
//
//  Decoding is slow in a Debug build, so a file is decoded again only when
//  its bytes change.
//
////////////////////////////////////////////////////////////////////////////////

const DiskImage & DiskLossBench::GetDecoded (const std::string & path, const vector<Byte> & bytes)
{
    DecodedFile &  decoded = m_decoded[path];



    if (decoded.image == nullptr || decoded.bytes != bytes)
    {
        decoded.bytes = bytes;
        decoded.image = make_unique<DiskImage>();
        decoded.image->LoadFromBytes (GetFormat (path), bytes, path);
    }

    return *decoded.image;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskLossBench::GetTrackData
//
//  The transitions of a flux track, or the cells of any other, one to a byte.
//
////////////////////////////////////////////////////////////////////////////////

vector<Byte> DiskLossBench::GetTrackData (const DiskImage & image, int quarterTrack)
{
    int           slot = image.ResolveQuarterTrack (quarterTrack);
    size_t        i    = 0;
    vector<Byte>  data;



    if (slot < 0)
    {
        return data;
    }

    if (image.GetTrackKind (slot) == TrackKind::Flux)
    {
        return image.GetFluxTrack (slot).GetBytes();
    }

    data.resize (image.GetTrackBitCount (slot), 0);

    for (i = 0; i < data.size(); i++)
    {
        data[i] = image.ReadBit (slot, i);
    }

    return data;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskLossBench::GetSectors
//
//  Reading a track's sectors is slow in a Debug build, and most checks are of a
//  track that an earlier check read, so the sectors are found by the track's
//  bits.
//
////////////////////////////////////////////////////////////////////////////////

const std::map<Byte, vector<Byte>> & DiskLossBench::GetSectors (const DiskImage & image, int slot)
{
    static std::map<std::pair<size_t, vector<Byte>>, std::map<Byte, vector<Byte>>>  s_read;
    std::pair<size_t, vector<Byte>>  key   (image.GetTrackBitCount (slot), image.GetTrackBits (slot));
    auto                             found = s_read.find (key);



    if (found == s_read.end())
    {
        found = s_read.emplace (std::move (key), GuestWriteFixtures::ReadTrackSectors (image, slot)).first;
    }

    return found->second;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskLossBench::HasWrite
//
////////////////////////////////////////////////////////////////////////////////

bool DiskLossBench::HasWrite (const DiskImage & image, const GuestWrite & write)
{
    int  slot = image.ResolveQuarterTrack (write.quarterTrack);



    if (slot < 0)
    {
        return false;
    }

    if (!write.cells.empty())
    {
        return GetTrackData (image, write.quarterTrack) == write.cells;
    }

    {
        const std::map<Byte, vector<Byte>>  & sectors = GetSectors (image, slot);
        auto                                  found   = sectors.find (write.sector);



        return found != sectors.end() && found->second == vector<Byte> (NibbleFormat::kSectorByteSize, write.fill);
    }
}






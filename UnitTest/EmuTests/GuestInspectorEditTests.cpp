#include "Pch.h"

#include "../EhmTestHelper.h"
#include "FakeDiskFileIo.h"
#include "GuestRun.h"
#include "GuestSectorRig.h"
#include "TestMachine.h"
#include "CassoExplorer/ExplorerInspectorHost.h"
#include "CassoExplorer/Model/DiskOperations.h"
#include "Core/TextEncoding.h"
#include "Devices/Disk/Inspector/DiskAnalyzer.h"
#include "Devices/Disk/Inspector/DiskComparer.h"
#include "Devices/Disk/Inspector/InspectorImageLoader.h"
#include "Devices/Disk/Store/DiskFlusher.h"
#include "Devices/Disk/Store/ExternalChangeMonitor.h"
#include "Machines/Apple2/Common/Disk2Controller.h"
#include "Machines/Apple2/Common/Dos33Skeleton.h"
#include "Seams/IIntentChannel.h"
#include "Seams/IntentReplyTracker.h"
#include "Seams/Win32IntentChannel.h"
#include "Shell/InspectorRequestQueue.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  GuestInspectorEditTests
//
//  A sector edit from the disk inspector, as read by a running 6502. The edit
//  goes through the request queue the inspector window uses, or through
//  Explorer's inspector and the image file, with the test machine's disk store
//  behind it. The guest is GuestSectorRig's program, so each check is on bytes
//  a 6502 read through the drive.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (GuestInspectorEditTests)
{
public:

    static constexpr int       kSlot           = GuestSectorRig::kSlot;
    static constexpr int       kDrive          = GuestSectorRig::kDrive;
    static constexpr int       kFreeTrack      = 19;
    static constexpr Byte      kFirstSeed      = 0x21;
    static constexpr Byte      kSecondSeed     = 0x5C;
    static constexpr uint64_t  kPassCycles     = 10'000ULL;
    static constexpr uint64_t  kFieldCycles    = 500ULL;
    static constexpr uint64_t  kApplyCap       = 5'000'000ULL;
    static constexpr time_t    kPreservedTime  = 1'000'000'000;

    //  The disk's full path, as Casso mounts a command-line disk.
    static constexpr const char    *  kImagePath     = "C:\\work\\edit.dsk";
    static constexpr const wchar_t *  kImagePathWide = L"C:\\work\\edit.dsk";
    static constexpr const char    *  kHostFile      = "C:\\build\\prog.bin";
    static constexpr const char    *  kPlacedName    = "PROG";
    static constexpr const char    *  kSavedName     = "NEWPROG";



    //  The test machine's slot 6 drive, accessed as Casso's inspector host
    //  accesses it, with each save captured rather than written to a file.
    class StoreSource : public IInspectorDiskSource
    {
    public:
        explicit StoreSource (MachineHost & machine) : m_machine (machine) {}

        const DiskImage * GetImage (int drive, InspectorDiskIdentity & outIdentity) override
        {
            outIdentity.mediaId  = m_machine.GetDiskStore().GetViewerMediaId (kSlot, drive);
            outIdentity.fileName = kImagePath;

            return m_machine.GetDiskStore().GetImage (kSlot, drive);
        }

        DiskImage * GetImageForEdit (int drive) override
        {
            return m_machine.GetDiskStore().GetImage (kSlot, drive);
        }

        InspectorDriveMotion GetMotion (int drive) override
        {
            Disk2Controller *     controller = m_machine.GetRefs().diskController;
            InspectorDriveMotion  motion;



            motion.isTurning    = controller->GetLines().IsMotorOn() && controller->GetLines().GetActiveDrive() == drive;
            motion.isWriting    = motion.isTurning && controller->GetLines().IsQ7();
            motion.slot         = controller->GetDrive (drive).GetEngine().GetSlot();
            motion.angle        = controller->GetDrive (drive).GetEngine().GetAngle();
            motion.writeNibbles = controller->GetDrive (drive).GetEngine().GetWriteNibbles();

            return motion;
        }

        InspectorSaveResult SaveDrive (int drive) override
        {
            InspectorSaveResult  result;



            savedMotion = GetMotion (drive);
            m_machine.GetDiskStore().SetFlushSink ([this] (const std::string &, const std::vector<Byte> & bytes) { saved = bytes; return S_OK; });
            result.hr   = m_machine.GetDiskStore().GetFlusher().Flush (kSlot, drive);
            result.path = kImagePath;

            return result;
        }

        std::vector<Byte>     saved;
        InspectorDriveMotion  savedMotion;

    private:
        MachineHost & m_machine;
    };



    //  Explorer's intent channel, with the test machine's disk store as the
    //  emulator that receives each intent.
    class StoreIntents : public IIntentChannel
    {
    public:
        explicit StoreIntents (MachineHost & machine) : m_machine (machine) {}

        void StateIntent (const std::string & imagePath, ExternalChangeIntent intent) override
        {
            m_machine.GetDiskStore().GetChangeMonitor().NoteExternalChange (imagePath, intent, true);
        }

    private:
        MachineHost & m_machine;
    };



    //  A machine with the disk in its drive and the guest's program in memory.
    struct Guest
    {
        TestMachine                      machine { "Apple2e" };
        std::unique_ptr<GuestSectorRig>  sectors;

        explicit Guest (const std::vector<Byte> & disk)
        {
            machine.PowerCycle();
            AssertSucceeded (machine.GetDiskStore().MountFromBytes (kSlot, kDrive, kImagePath, DiskFormat::Dsk, disk));

            sectors = std::make_unique<GuestSectorRig> (machine);
        }

        DiskImage & GetDrive()
        {
            return *machine.GetDiskStore().GetImage (kSlot, kDrive);
        }

        std::vector<Byte> GetDriveBytes()
        {
            std::vector<Byte>  bytes;



            AssertSucceeded (GetDrive().Serialize (bytes));

            return bytes;
        }
    };



    //  A guest and the folder the disk's file is in. The store reads and
    //  writes the folder, and the action it reports for a changed file is the
    //  input of the reply. While isSaveFailing is set, Casso's saves of the
    //  disk fail, so the guest's writes stay unsaved.
    struct SharedDisk : public Guest
    {
        FakeDiskFileIo  io;
        StoreIntents    intents       { machine };
        int64_t         nowMs         = 0;
        bool            isSaveFailing = false;
        int             decisions     = 0;
        ChangeAction    action        = ChangeAction::Ignore;
        bool            isPreserved   = false;
        std::string     preservedPath;

        explicit SharedDisk (const std::vector<Byte> & bytes) : Guest (bytes)
        {
            DiskImageStore &  store = machine.GetDiskStore();



            io.files[kImagePath]  = bytes;
            io.stamps[kImagePath] = FileStamp { bytes.size(), 100 };
            io.files[kHostFile]   = GuestSectorRig::MakePattern (kSecondSeed);
            io.stamps[kHostFile]  = FileStamp { GuestSectorRig::kOneSectorBinary, 100 };

            store.SetFileIo          (&io);
            store.SetClock           ([this] () { return nowMs; });
            store.SetTimestampSource ([] () { return kPreservedTime; });
            store.SetImageReader     ([this] (const std::string & path, std::vector<Byte> & outBytes) { return io.ReadAllBytes (path, outBytes); });

            store.SetFlushSink ([this] (const std::string & path, const std::vector<Byte> & saved)
            {
                return isSaveFailing ? HRESULT_FROM_WIN32 (ERROR_SHARING_VIOLATION) : io.WriteAllBytes (path, saved);
            });

            store.SetIdentityReader ([this] (const std::string & path)
            {
                ImageIdentity  identity;
                HRESULT        hr = io.Stat (path, identity.stamp);

                identity.recorded = SUCCEEDED (hr);

                return identity;
            });

            store.SetDecisionSink ([this] (const std::string &, ChangeAction newAction, bool preserved, const std::string & savePath)
            {
                decisions++;
                action        = newAction;
                isPreserved   = preserved;
                preservedPath = savePath;
            });
        }

        //  Casso after a change of the file: the quiet period passes, the
        //  reload runs, and the reply is made from the decision as Casso's
        //  window makes it. False when there is no reply.
        bool TryReload (Win32IntentChannel::Reply & outReply)
        {
            isSaveFailing  = false;
            nowMs         += MountedImageState::kQuietPeriodMs;
            machine.GetDiskStore().GetChangeMonitor().ApplyPendingReload();

            return decisions > 0 && IntentReplyTracker::TryMakeReloadReply (action, isPreserved, preservedPath, outReply);
        }
    };



    //  An empty disk with one build of the program put on it.
    static std::vector<Byte> PlaceBuild (Byte seed)
    {
        return GuestSectorRig::AddBinary (GuestSectorRig::MakeEmptyDisk(), kPlacedName, GuestSectorRig::MakePattern (seed));
    }



    static void AssertGuestReads (Guest & guest, Byte seed)
    {
        Assert::IsTrue (guest.sectors->ReadBinary (kPlacedName) == GuestSectorRig::MakePattern (seed), L"the guest reads this build of the program, every byte");
    }



    //  An edit for every sector in which `target` differs from `current`,
    //  found on a copy of the disk by its DOS-order sector index, as the
    //  inspector's editor finds the field it draws. `outSpans`, when given,
    //  gets the turn span of each data field written, as the inspector window
    //  builds it for the safe point test.
    static std::vector<SectorWrite> MakeWrites (const DiskCopy & disk, const std::vector<Byte> & current, const std::vector<Byte> & target, std::vector<EditedFieldSpan> * outSpans = nullptr)
    {
        std::vector<SectorWrite>              writes;
        std::shared_ptr<const TrackAnalysis>  track;



        for (const GuestSectorRig::Address & change : GuestSectorRig::FindChanges (current, target))
        {
            int                slot  = disk.playedSlot[change.track * DiskImage::kQuarterTracksPerWholeTrack];
            std::vector<Byte>  bytes = GuestSectorRig::GetSector (target, change);



            if (track == nullptr || track->slot != slot)
            {
                track = DiskAnalyzer::AnalyzeRecord (disk, slot, DecodeSettings::MakeStandard());
            }

            for (const AnalyzedSector & sector : track->sectors)
            {
                if (sector.dosOrderIndex == change.sector && sector.dataField >= 0)
                {
                    const LocatedField &  field = track->fields[sector.dataField];
                    SectorWrite           write;



                    write.slot          = slot;
                    write.dataFieldCell = static_cast<int> (field.startCell);
                    write.sector        = sector.sector;
                    std::copy (bytes.begin(), bytes.end(), write.bytes.begin());
                    writes.push_back (write);

                    if (outSpans != nullptr)
                    {
                        outSpans->push_back ({ slot, static_cast<double> (field.startCell) / track->framed.cellCount, static_cast<double> (field.endCell) / track->framed.cellCount });
                    }
                }
            }
        }

        Assert::IsFalse (writes.empty(), L"the edit changes some sectors");

        return writes;
    }



    //  An apply of the difference between two disks to the drive.
    static InspectorRequest MakeApply (Guest & guest, ApplyMode mode, const std::vector<Byte> & current, const std::vector<Byte> & target)
    {
        InspectorRequest  request;



        request.kind      = InspectorRequestKind::Apply;
        request.drive     = kDrive;
        request.mediaId   = guest.machine.GetDiskStore().GetViewerMediaId (kSlot, kDrive);
        request.applyKind = ApplyKind::Apply;
        request.applyMode = mode;
        request.writes    = MakeWrites (*DiskCopy::MakeFromImage (guest.GetDrive(), 1, kImagePath, 0, false), current, target, &request.spans);

        for (const SectorWrite & write : request.writes)
        {
            request.expectedCounts.push_back ({ write.slot, guest.GetDrive().GetGuestWriteCount (write.slot) });
        }

        return request;
    }



    //  Runs the guest until the apply that was posted ends, and returns how.
    static ApplyOutcome RunUntilApplied (Guest & guest, InspectorRequestQueue & queue, StoreSource & source)
    {
        vector<InspectorReply>  replies;
        ApplyOutcome            outcome = ApplyOutcome::Waiting;



        GuestRun::RunUntil (guest.machine, [&] ()
        {
            queue.Drain (source);
            queue.TakeReplies (replies);
            outcome = replies.empty() ? outcome : replies.back().applyOutcome;

            return outcome != ApplyOutcome::Waiting;
        }, kApplyCap, L"the apply ends", kPassCycles);

        return outcome;
    }



    static void AssertWaits (InspectorRequestQueue & queue, StoreSource & source)
    {
        vector<InspectorReply>  replies;



        queue.Drain (source);
        queue.TakeReplies (replies);

        Assert::AreEqual (static_cast<size_t> (1), replies.size());
        Assert::IsTrue   (replies[0].applyOutcome == ApplyOutcome::Waiting, L"the apply waits");
        Assert::IsTrue   (source.saved.empty(), L"with nothing saved");
    }



    static bool IsInSpan (const EditedFieldSpan & span, const InspectorDriveMotion & motion)
    {
        double  start = span.startTurn - std::floor (span.startTurn);
        double  end   = start + (span.endTurn - span.startTurn);
        double  angle = motion.angle - std::floor (motion.angle);



        angle += (angle < start) ? 1.0 : 0.0;

        return motion.slot == span.slot && angle >= start && angle <= end;
    }



    //  Explorer's file commands replacing PROG with the second build: a
    //  delete, then a put. With a channel, each command states its intent
    //  after its write.
    static void ReplaceProgram (FakeDiskFileIo & io, IIntentChannel * intents)
    {
        DiskOperations          ops (io);
        DiskOperations::Result  result;



        ops.SetIntentChannel (intents);

        result = ops.Delete (kImagePath, kPlacedName);
        Assert::IsTrue (result.Succeeded(), TextEncoding::NarrowToWide (result.message).c_str());

        result = ops.Put (kImagePath, kHostFile, kPlacedName, "B", true, GuestSectorRig::kLoadAddress, DiskOperations::Encoding::Verbatim);
        Assert::IsTrue (result.Succeeded(), TextEncoding::NarrowToWide (result.message).c_str());
    }



    //  Writes a sector no file uses from the guest, which Casso doesn't save to
    //  the image file. Returns the disk now in the drive.
    static std::vector<Byte> WriteUnsavedSector (SharedDisk & disk, const std::vector<Byte> & file)
    {
        std::vector<Byte>  changed = file;



        changed[Dos33Skeleton::GetSectorOffset (kFreeTrack, 0)] = kFirstSeed;

        disk.isSaveFailing = true;
        (void) disk.sectors->WriteChanges (file, changed);

        Assert::IsTrue (disk.GetDrive().IsDirty(), L"the drive has unsaved guest writes");
        Assert::IsTrue (disk.GetDriveBytes() == changed, L"which are the bytes the guest wrote");
        Assert::IsTrue (disk.io.files[kImagePath] == file, L"and the file is as it was");

        return changed;
    }


    //  Explorer's inspector reads the file and applies the difference between
    //  the two disks to it.
    static void ApplyInExplorer (ExplorerInspectorHost & host, const std::vector<Byte> & current, const std::vector<Byte> & target)
    {
        InspectorRequest        request;
        vector<InspectorReply>  replies;



        (void) host.PostInspectorRequest ({ InspectorRequestKind::CopyDisk, 0, 0, {}, -1 });
        host.TakeInspectorReplies (replies);
        Assert::AreEqual  (static_cast<size_t> (1), replies.size());
        Assert::IsNotNull (replies[0].disk.get());

        request.kind      = InspectorRequestKind::Apply;
        request.mediaId   = replies[0].mediaId;
        request.applyKind = ApplyKind::Apply;
        request.writes    = MakeWrites (*replies[0].disk, current, target);

        for (const SectorWrite & write : request.writes)
        {
            request.expectedCounts.push_back ({ write.slot, 0 });
        }

        replies.clear();
        (void) host.PostInspectorRequest (request);
        host.TakeInspectorReplies (replies);
        Assert::AreEqual (static_cast<size_t> (1), replies.size());
        Assert::IsTrue   (replies[0].applyOutcome == ApplyOutcome::Applied, replies[0].reason.c_str());
    }



    //  An apply from Explorer's inspector on the image a running Casso has,
    //  next to Explorer's file commands writing the same bytes to a second
    //  Casso's image. Both Cassos, their drives and their folders end the
    //  same, and the inspector's note is Casso's reply when the reply is not a
    //  plain reload.
    static void AssertAnApplyEndsAsFileCommandsDo (bool hasGuestWrites)
    {
        std::vector<Byte>          first     = PlaceBuild (kFirstSeed);
        std::vector<Byte>          target;
        std::vector<Byte>          guestDisk;
        std::vector<Byte>          replyBytes;
        SharedDisk                 edited    (first);
        SharedDisk                 commanded (first);
        ExplorerInspectorHost      host      (kImagePathWide, edited.io, &edited.intents);
        Win32IntentChannel::Reply  editedReply;
        Win32IntentChannel::Reply  commandedReply;
        COPYDATASTRUCT             copyData  = {};
        std::wstring               note;



        if (hasGuestWrites)
        {
            guestDisk = WriteUnsavedSector (edited, first);
            (void) WriteUnsavedSector (commanded, first);
        }

        //  Explorer's file commands, on the second Casso's image.
        ReplaceProgram (commanded.io, &commanded.intents);
        target = commanded.io.files[kImagePath];
        Assert::IsFalse (target == first, L"the commands change the file");
        Assert::IsTrue  (commanded.TryReload (commandedReply), L"Casso replies to the file commands");

        //  Explorer's inspector, on the first's.
        ApplyInExplorer (host, first, target);
        Assert::IsTrue (edited.io.files[kImagePath] == target, L"the apply writes the bytes the file commands write");
        Assert::IsTrue (edited.TryReload (editedReply), L"Casso replies to the apply");

        replyBytes      = Win32IntentChannel::EncodeReply (editedReply);
        copyData.dwData = Win32IntentChannel::GetReplyMessageId();
        copyData.cbData = static_cast<DWORD> (replyBytes.size());
        copyData.lpData = replyBytes.data();
        Assert::IsTrue (host.HandleCopyData (copyData), L"the inspector's host takes the reply");
        note = host.TakeHostNote();

        //  Casso.
        Assert::IsTrue   (edited.action == commanded.action, L"the actions match");
        Assert::AreEqual (hasGuestWrites, edited.isPreserved);
        Assert::AreEqual (hasGuestWrites, commanded.isPreserved);
        Assert::AreEqual (commanded.preservedPath, edited.preservedPath);
        Assert::IsTrue   (editedReply.kind == commandedReply.kind, L"and so do the replies");
        Assert::AreEqual (commandedReply.text, editedReply.text);

        //  Its drive.
        Assert::IsTrue  (edited.GetDriveBytes()    == target, L"the drive has the applied disk");
        Assert::IsTrue  (commanded.GetDriveBytes() == target, L"as it has the file commands' disk");
        Assert::IsFalse (edited.GetDrive().IsDirty());
        Assert::IsFalse (commanded.GetDrive().IsDirty());

        //  Its files.
        Assert::IsTrue (edited.io.files == commanded.io.files, L"the two folders have the same files");

        if (hasGuestWrites)
        {
            Assert::IsTrue  (editedReply.kind == Win32IntentChannel::ReplyKind::ReloadConflict);
            Assert::IsTrue  (edited.io.files.at (edited.preservedPath) == guestDisk, L"the guest's disk is in a file beside the image");
            Assert::IsFalse (note.empty(), L"the inspector's note is Casso's reply");
            Assert::IsTrue  (note == ExplorerInspectorHost::DescribeCassoReply (replyBytes.data(), replyBytes.size()), note.c_str());
        }
        else
        {
            Assert::IsTrue (editedReply.kind == Win32IntentChannel::ReplyKind::ReloadDone);
            Assert::IsTrue (note.empty(), note.c_str());
        }

        //  The guest reads the new build on both.
        AssertGuestReads (edited,    kSecondSeed);
        AssertGuestReads (commanded, kSecondSeed);
    }



    TEST_METHOD (AGuestReadsTheBytesAnAppliedEditPutInAFile)
    {
        std::vector<Byte>      first  = PlaceBuild (kFirstSeed);
        std::vector<Byte>      second = PlaceBuild (kSecondSeed);
        Guest                  guest  (first);
        StoreSource            source (guest.machine);
        InspectorRequestQueue  queue;



        AssertGuestReads (guest, kFirstSeed);

        //  The motor runs for a second after the guest turns it off, and the
        //  apply waits for it to stop.
        queue.Post (MakeApply (guest, ApplyMode::WaitForStop, first, second));
        AssertWaits (queue, source);

        Assert::IsTrue (RunUntilApplied (guest, queue, source) == ApplyOutcome::Applied);
        Assert::IsTrue (source.saved == second, L"the saved file is the second build, byte for byte");

        AssertGuestReads (guest, kSecondSeed);
    }



    //  A guest that writes the file in a loop ends the wait, since its writes
    //  go to the very tracks the apply changes; nothing is applied.
    TEST_METHOD (AGuestWritingInALoopEndsAnApplyWait)
    {
        std::vector<Byte>        first  = PlaceBuild (kFirstSeed);
        std::vector<Byte>        second = PlaceBuild (kSecondSeed);
        GuestSectorRig::Address  sector = GuestSectorRig::FindChanges (first, second)[0];
        Guest                    guest  (first);
        StoreSource              source (guest.machine);
        InspectorRequestQueue    queue;
        InspectorRequest         request;



        request = MakeApply (guest, ApplyMode::WaitForStop, first, second);

        guest.sectors->StartWriteLoop (sector, GuestSectorRig::GetSector (first, sector));
        (void) guest.machine.GetRunner().RunCycles (kPassCycles);

        queue.Post (request);
        AssertWaits (queue, source);

        Assert::IsTrue (RunUntilApplied (guest, queue, source) == ApplyOutcome::WaitEnded);
        Assert::IsTrue (source.saved.empty(), L"nothing was saved");

        //  At the end of a write, the guest reads the sector.
        GuestRun::RunUntil (guest.machine, [&] () { return !source.GetMotion (kDrive).isWriting; }, kApplyCap, L"the guest's write ends", kFieldCycles);
        Assert::IsTrue (guest.sectors->Read (sector.track, sector.sector) == GuestSectorRig::GetSector (first, sector), L"and the sector has the guest's bytes");
    }



    //  After the guest saves a file, the disk now and the disk as inserted
    //  differ only on tracks the guest wrote, and the saved file is only on
    //  the first. The guest writes the sectors a DOS SAVE writes: the file, its
    //  track and sector list, its catalog entry and the VTOC.
    TEST_METHOD (ASavedFileIsTheOnlyDifferenceFromTheDiskAsInserted)
    {
        std::vector<Byte>                first     = PlaceBuild (kFirstSeed);
        Guest                            guest     (first);
        std::shared_ptr<const DiskCopy>  now;
        std::shared_ptr<const DiskCopy>  inserted;
        std::wstring                     reason;
        DiskAnalysis                     a;
        DiskAnalysis                     b;
        DiskComparison                   comparison;
        std::set<int>                    written;
        std::set<int>                    differing;
        int                              onlyInA   = 0;
        HRESULT                          hr        = S_OK;



        for (const GuestSectorRig::Address & sector : guest.sectors->WriteChanges (first, GuestSectorRig::AddBinary (first, kSavedName, GuestSectorRig::MakePattern (kSecondSeed))))
        {
            written.insert (sector.track);
        }

        now = DiskCopy::MakeFromImage (guest.GetDrive(), 1, kImagePath, 0, false);
        hr  = InspectorImageLoader::LoadBytes (guest.GetDrive().GetInsertedBytes(), kImagePath, false, inserted, reason);
        Assert::IsTrue (SUCCEEDED (hr), reason.c_str());

        DiskAnalyzer::Analyze (now,      DecodeSettings::MakeStandard(), a);
        DiskAnalyzer::Analyze (inserted, DecodeSettings::MakeStandard(), b);
        comparison = DiskComparer::Compare (a, b);

        for (const TrackComparison & track : comparison.tracks)
        {
            if (track.verdict == TrackVerdict::SectorsDiffer || track.verdict == TrackVerdict::NibblesDiffer ||
                track.verdict == TrackVerdict::OnlyInA       || track.verdict == TrackVerdict::OnlyInB)
            {
                Assert::IsTrue (track.slotA >= 0 && guest.GetDrive().GetGuestWriteCount (track.slotA) > 0, L"a track that differs is one the guest wrote");
                differing.insert (track.slotA);
            }
        }

        for (const FilePair & file : comparison.files)
        {
            if (file.outcome == DifferenceKind::FileOnlyInA)
            {
                onlyInA++;
                Assert::IsTrue (file.path.find (L"NEWPROG") != std::wstring::npos, file.path.c_str());
            }
            else
            {
                Assert::IsTrue (file.isSame, file.path.c_str());
            }
        }

        Assert::IsTrue   (differing == written, L"every track the save wrote differs, and no other");
        Assert::AreEqual (static_cast<size_t> (2), comparison.files.size(), L"both files are compared");
        Assert::AreEqual (1, onlyInA, L"the saved file is the one file only in A");
    }



    //  A guest that reads the edited sector in a loop while "Pause and apply"
    //  runs reads all the old bytes or all the new ones, never a mix and never
    //  a checksum error.
    TEST_METHOD (AGuestReadingInALoopSeesAllOldOrAllNewBytes)
    {
        std::vector<Byte>        first  = PlaceBuild (kFirstSeed);
        std::vector<Byte>        second = PlaceBuild (kSecondSeed);
        GuestSectorRig::Address  sector = GuestSectorRig::FindChanges (first, second)[0];
        Guest                    guest  (first);
        StoreSource              source (guest.machine);
        InspectorRequestQueue    queue;
        InspectorRequest         request;



        request = MakeApply (guest, ApplyMode::PauseAtSafePoint, first, second);
        Assert::AreEqual (static_cast<size_t> (1), request.writes.size(), L"the two builds differ in one sector");

        guest.sectors->StartCompareLoop (sector, GuestSectorRig::GetSector (first, sector), GuestSectorRig::GetSector (second, sector));
        GuestRun::RunUntil (guest.machine, [&] () { return guest.sectors->HasReadOld(); }, kApplyCap, L"the guest reads the old bytes");

        //  Post the apply while the head is inside the edited data field,
        //  which is not a safe point, so the apply waits for the field to pass.
        GuestRun::RunUntil (guest.machine, [&] () { return IsInSpan (request.spans[0], source.GetMotion (kDrive)); }, kApplyCap, L"the head is over the edited field", kFieldCycles);
        Assert::IsTrue (source.GetMotion (kDrive).isTurning, L"while the guest reads");

        queue.Post (request);
        AssertWaits (queue, source);

        Assert::IsTrue  (RunUntilApplied (guest, queue, source) == ApplyOutcome::Applied);
        Assert::IsTrue  (source.savedMotion.isTurning, L"the apply doesn't wait for the drive to stop");
        Assert::IsFalse (IsInSpan (request.spans[0], source.savedMotion), L"and the head is outside the field");

        GuestRun::RunUntil (guest.machine, [&] () { return guest.sectors->HasReadNew(); }, kApplyCap, L"the guest reads the new bytes");

        guest.sectors->AssertNoReadErrors();
        Assert::IsFalse (guest.sectors->HasReadMix(), L"no read returned a mix of old and new bytes");
    }



    TEST_METHOD (AnExplorerApplyEndsAsExplorerFileCommandsDo)
    {
        AssertAnApplyEndsAsFileCommandsDo (false);
    }



    TEST_METHOD (AnExplorerApplyOverUnsavedGuestWritesEndsAsFileCommandsDo)
    {
        AssertAnApplyEndsAsFileCommandsDo (true);
    }
};

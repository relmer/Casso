#include "Pch.h"

#include "../EhmTestHelper.h"
#include "Devices/Disk/Store/BayPolicy.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  BayPolicyTests
//
//  BayPolicy::Decide as a table, and a sweep of every situation for the rules
//  that have no exceptions.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (BayPolicyTests)
{
public:

    using enum BayStep;

    static constexpr BayFile               kSame     = BayFile::Same;
    static constexpr BayFile               kChanged  = BayFile::Changed;
    static constexpr BayFile               kUnusable = BayFile::Unusable;
    static constexpr BayFile               kGone     = BayFile::Gone;
    static constexpr ExternalChangeIntent  kUnstated = ExternalChangeIntent::Unstated;
    static constexpr ExternalChangeIntent  kReload   = ExternalChangeIntent::ReloadInPlace;
    static constexpr ExternalChangeIntent  kRestart  = ExternalChangeIntent::Restart;
    static constexpr SaveResult            kNotTried = SaveResult::NotTried;
    static constexpr SaveResult            kSaved    = SaveResult::Saved;
    static constexpr SaveResult            kFailed   = SaveResult::Failed;
    static constexpr QuestionKind          kNone     = QuestionKind::None;
    static constexpr QuestionKind          kVersion  = QuestionKind::Version;
    static constexpr QuestionKind          kLost     = QuestionKind::LostFile;
    static constexpr QuestionKind          kFailure  = QuestionKind::SaveFailure;
    static constexpr ChangeAction          kInsert   = ChangeAction::ReloadInPlace;
    static constexpr ChangeAction          kRerun    = ChangeAction::Restart;
    static constexpr ChangeAction          kKeep     = ChangeAction::KeepHeld;
    static constexpr ChangeAction          kSaveAs   = ChangeAction::PreserveCopy;
    static constexpr ChangeAction          kDiscard  = ChangeAction::Discard;
    static constexpr ChangeAction          kDismiss  = ChangeAction::Ignore;



    static void Check (const wchar_t * label, const BaySituation & situation, BayStep expected)
    {
        BayStep  actual = BayPolicy::Decide (situation);



        Assert::IsTrue (actual == expected, std::format (L"{}: step {}, not {}", label, (int) actual, (int) expected).c_str());
    }



    TEST_METHOD (AChangeToTheFile)
    {
        struct Row
        {
            const wchar_t         *  label;
            BayFile                  file;
            ExternalChangeIntent     intent;
            bool                     isDirty;
            SaveResult               save;
            BayStep                  step;
        };

        const Row  rows[] =
        {
            { L"no change after all",               kSame,     kReload,   true,  kNotTried, Done           },
            { L"clean, no intent",                  kChanged,  kUnstated, false, kNotTried, AskVersion     },
            { L"clean, reload",                     kChanged,  kReload,   false, kNotTried, BayStep::Reload  },
            { L"clean, restart",                    kChanged,  kRestart,  false, kNotTried, BayStep::Restart },
            { L"dirty, no intent",                  kChanged,  kUnstated, true,  kNotTried, SaveCopy       },
            { L"dirty, reload",                     kChanged,  kReload,   true,  kNotTried, SaveCopy       },
            { L"dirty, restart",                    kChanged,  kRestart,  true,  kNotTried, SaveCopy       },
            { L"saved, no intent",                  kChanged,  kUnstated, false, kSaved,    AskVersion     },
            { L"saved, reload",                     kChanged,  kReload,   false, kSaved,    BayStep::Reload  },
            { L"saved, restart",                    kChanged,  kRestart,  false, kSaved,    BayStep::Restart },
            { L"saved, written since",              kChanged,  kReload,   true,  kSaved,    Wait           },
            { L"copy failed, reload",               kChanged,  kReload,   true,  kFailed,   AskWhereToSave },
            { L"copy failed, no intent",            kChanged,  kUnstated, true,  kFailed,   AskWhereToSave },
            { L"gone",                              kGone,     kUnstated, false, kNotTried, AskLostFile    },
            { L"gone, dirty, reload",               kGone,     kReload,   true,  kNotTried, AskLostFile    },
            { L"not this disk, dirty, restart",     kUnusable, kRestart,  true,  kNotTried, AskLostFile    },
        };



        for (const Row & row : rows)
        {
            BaySituation  situation;

            situation.event   = BayEvent::ChangeFound;
            situation.file    = row.file;
            situation.intent  = row.intent;
            situation.isDirty = row.isDirty;
            situation.save    = row.save;

            Check (row.label, situation, row.step);

            situation.isQuestionOpen = true;

            Check (row.label, situation, Wait);

            situation.isQuestionOpen = false;
            situation.isWriting      = true;

            Check (row.label, situation, Wait);
        }
    }



    //  What puts a settled change off, on 041's paths.
    TEST_METHOD (AChangeThatWaits)
    {
        struct Row
        {
            const wchar_t         *  label;
            bool  BaySituation::  *  flag;
            SaveResult               save;
        };

        const Row  rows[] =
        {
            { L"replay",                       &BaySituation::isReplaying,    kNotTried },
            { L"replay after the copy",        &BaySituation::isReplaying,    kSaved    },
            { L"save in flight",               &BaySituation::isBusy,         kNotTried },
            { L"changed again after the copy", &BaySituation::isBusy,         kSaved    },
            { L"eject after the copy",         &BaySituation::isEjectStarted, kSaved    },
        };



        for (const Row & row : rows)
        {
            BaySituation  situation;



            situation.event    = BayEvent::ChangeFound;
            situation.file     = kChanged;
            situation.intent   = kReload;
            situation.save     = row.save;
            situation.*row.flag = true;

            Check (row.label, situation, Wait);
        }
    }




    //  Behind live a change is acted on. Only the disk's saves are on hold.
    TEST_METHOD (AChangeBehindLive)
    {
        BaySituation  situation;



        situation.event        = BayEvent::ChangeFound;
        situation.file         = kChanged;
        situation.isBehindLive = true;
        situation.isFlushHeld  = true;

        Check (L"no intent", situation, AskVersion);

        situation.intent = kReload;

        Check (L"reload", situation, BayStep::Reload);
    }




    //  Whether there is a save, and to which file, by what the save is for.
    TEST_METHOD (TheStartOfASave)
    {
        const FlushMoment  kRunning = FlushMoment::Running;
        const FlushMoment  kIdle    = FlushMoment::Background;
        const FlushMoment  kLeave   = FlushMoment::GoingBehindLive;
        const FlushMoment  kAll     = FlushMoment::ReplacingAll;
        const FlushMoment  kInState = FlushMoment::ReplacingInState;
        const FlushMoment  kEject   = FlushMoment::Ejecting;
        const FlushMoment  kExit    = FlushMoment::ShuttingDown;
        const FlushMoment  kCopies  = FlushMoment::ClosingWithCopies;
        const FlushMoment  kInPlace = FlushMoment::ClosingInPlace;

        using Change = std::function<void (BaySituation &)>;

        const auto  dirty     = [] (BaySituation & s) { s.isDirty = true; };
        const auto  readOnly  = [] (BaySituation & s) { s.isDirty = true; s.isFileReadOnly = true; };
        const auto  newer     = [] (BaySituation & s) { s.isDirty = true; s.isFileNewer = true; };
        const auto  changed   = [] (BaySituation & s) { s.isDirty = true; s.file = kChanged; };
        const auto  gone      = [] (BaySituation & s) { s.isDirty = true; s.file = kGone; };
        const auto  noPlace   = [] (BaySituation & s) { s.isDirty = true; s.canStore = false; };
        const auto  memory    = [] (BaySituation & s) { s.isOnlyInMemory = true; };
        const auto  copied    = [] (BaySituation & s) { s.hasCopy = true; };
        const auto  recopied  = [] (BaySituation & s) { s.hasCopy = true; s.isDirty = true; s.file = kChanged; };
        const auto  lateCopy  = [] (BaySituation & s) { s.hasCopy = true; s.isBehindLive = true; };
        const auto  isLocked  = [] (BaySituation & s) { s.isDirty = true; s.isProtected = true; };
        const auto  replay    = [] (BaySituation & s) { s.isDirty = true; s.isReplaying = true; };
        const auto  scratch   = [] (BaySituation & s) { s.isDirty = true; s.isScratch = true; };
        const auto  behind    = [] (BaySituation & s) { s.isDirty = true; s.isBehindLive = true; };
        const auto  lateIdle  = [] (BaySituation & s) { s.isDirty = true; s.isBehindLive = true; s.isAutomatic = true; };
        const auto  held      = [] (BaySituation & s) { s.isDirty = true; s.isFlushHeld = true; };
        const auto  discarded = [] (BaySituation & s) { s.isDirty = true; s.isDiscarded = true; };
        const auto  writing   = [] (BaySituation & s) { s.isWriting = true; };
        const auto  midSector = [] (BaySituation & s) { s.isDirty = true; s.isWriting = true; };
        const auto  heldIdle  = [] (BaySituation & s) { s.isDirty = true; s.isFlushHeld = true; s.isAutomatic = true; };

        struct Row
        {
            const wchar_t  *  label;
            FlushMoment       moment;
            Change            change;
            BayStep           step;
        };

        const Row  rows[] =
        {
            { L"clean",                               kIdle,    [] (BaySituation &) {}, Done         },
            { L"dirty",                               kIdle,    dirty,                  BayStep::Save },
            { L"dirty, eject",                        kEject,   dirty,                  BayStep::Save },
            { L"dirty, exit",                         kExit,    dirty,                  BayStep::Save },
            { L"file changed",                        kIdle,    changed,                SaveCopy     },
            { L"file changed, eject",                 kEject,   changed,                SaveCopy     },
            { L"file changed, close with copies",     kCopies,  changed,                SaveCopy     },
            { L"file changed, close in place",        kInPlace, changed,                Fail         },
            { L"file changed, in a saved state",      kInState, changed,                SaveCopy     },
            { L"file gone",                           kIdle,    gone,                   SaveCopy     },
            { L"file gone, in a saved state",         kInState, gone,                   Fail         },
            { L"file read-only",                      kIdle,    readOnly,               SaveCopy     },
            { L"file read-only, close in place",      kInPlace, readOnly,               Fail         },
            { L"file newer",                          kEject,   newer,                  SaveCopy     },
            { L"no place for the writes",             kIdle,    noPlace,                SaveRecovery },
            { L"no place, close in place",            kInPlace, noPlace,                Fail         },
            { L"only in memory",                      kIdle,    memory,                 Done         },
            { L"only in memory, explicit",            kRunning, memory,                 Done         },
            { L"only in memory, behind live next",    kLeave,   memory,                 Done         },
            { L"only in memory, eject",               kEject,   memory,                 BayStep::Save },
            { L"only in memory, machine switch",      kAll,     memory,                 BayStep::Save },
            { L"only in memory, in a saved state",    kInState, memory,                 Done         },
            { L"in a copy",                           kIdle,    copied,                 Done         },
            { L"in a copy, eject",                    kEject,   copied,                 CheckCopy    },
            { L"in a copy, exit",                     kExit,    copied,                 CheckCopy    },
            { L"in a copy, client close in place",    kInPlace, copied,                 CheckCopy    },
            { L"in a copy and a saved state",         kInState, copied,                 Done         },
            { L"in a copy, behind live, eject",       kEject,   lateCopy,               Done         },
            { L"in a copy, written since, eject",     kEject,   recopied,               SaveCopy     },
            { L"discarded for an insert",             kIdle,    discarded,              Done         },
            { L"discarded for an insert, exit",       kExit,    discarded,              BayStep::Save },
            { L"discarded for an insert, explicit",   kRunning, discarded,              BayStep::Save },
            { L"write protected",                     kIdle,    isLocked,               DropWrites   },
            { L"replay",                              kEject,   replay,                 Done         },
            { L"replay, explicit",                    kRunning, replay,                 Done         },
            { L"scratch machine",                     kEject,   scratch,                DropWrites   },
            { L"behind live, explicit",               kRunning, behind,                 Fail         },
            { L"behind live, every disk",             kIdle,    behind,                 Fail         },
            { L"behind live, eject",                  kEject,   behind,                 SaveCopy     },
            { L"behind live, exit",                   kExit,    behind,                 SaveCopy     },
            { L"behind live, client close, copies",   kCopies,  behind,                 SaveCopy     },
            { L"behind live, client close in place",  kInPlace, behind,                 Fail         },
            { L"behind live, machine switch",         kAll,     behind,                 Done         },
            { L"behind live, in a saved state",       kInState, behind,                 Done         },
            { L"behind live, late automatic save",    kIdle,    lateIdle,               Done         },
            { L"flushes on hold, motor stop",         kIdle,    heldIdle,               Done         },
            { L"flushes on hold, all held writes",    kIdle,    held,                   BayStep::Save },
            { L"flushes on hold, explicit",           kRunning, held,                   BayStep::Save },
            { L"flushes on hold, eject",              kEject,   held,                   BayStep::Save },
            { L"in a guest write, explicit",          kRunning, midSector,              Wait         },
            { L"in the first guest write, explicit",  kRunning, writing,                Wait         },
            { L"in a guest write, eject",             kEject,   midSector,              BayStep::Save },
        };



        for (const Row & row : rows)
        {
            BaySituation  situation;



            situation.event  = BayEvent::Save;
            situation.moment = row.moment;
            row.change (situation);

            Check (row.label, situation, row.step);
        }
    }




    TEST_METHOD (TheEndOfASave)
    {
        const FlushMoment  kRunning = FlushMoment::Running;
        const FlushMoment  kIdle    = FlushMoment::Background;
        const FlushMoment  kLeave   = FlushMoment::GoingBehindLive;
        const FlushMoment  kAll     = FlushMoment::ReplacingAll;
        const FlushMoment  kInState = FlushMoment::ReplacingInState;
        const FlushMoment  kReplace = FlushMoment::Replacing;
        const FlushMoment  kEject   = FlushMoment::Ejecting;
        const FlushMoment  kExit    = FlushMoment::ShuttingDown;
        const FlushMoment  kClient  = FlushMoment::EjectingForClient;
        const FlushMoment  kCopies  = FlushMoment::ClosingWithCopies;
        const SaveTarget   kFile    = SaveTarget::File;
        const SaveTarget   kCopy    = SaveTarget::Copy;
        const SaveTarget   kWoz     = SaveTarget::Recovery;

        struct Row
        {
            const wchar_t         *  label;
            FlushMoment              moment;
            BayFile                  file;
            SaveTarget               target;
            SaveResult               save;
            BayStep                  step;

            //  The step with a question open, with nothing that can put one,
            //  and with the failure reported already.
            BayStep                  stepOpen;
            BayStep                  stepNoAsk;
            BayStep                  stepKnown;
        };

        const Row  rows[] =
        {
            { L"saved",                         kIdle,    kSame,    kFile, kSaved,                   Done,           Done,           Done,       Done           },
            { L"copied",                        kIdle,    kChanged, kCopy, kSaved,                   AskVersion,     Done,           MoveToCopy, AskVersion     },
            { L"copied, explicit",              kRunning, kChanged, kCopy, kSaved,                   AskVersion,     Done,           MoveToCopy, AskVersion     },
            { L"copied, file gone",             kIdle,    kGone,    kCopy, kSaved,                   MoveToCopy,     Done,           MoveToCopy, MoveToCopy     },
            { L"copied, behind live next",      kLeave,   kChanged, kCopy, kSaved,                   MoveToCopy,     Done,           MoveToCopy, MoveToCopy     },
            { L"copied, machine switch",        kAll,     kChanged, kCopy, kSaved,                   MoveToCopy,     Done,           MoveToCopy, MoveToCopy     },
            { L"copied, insert",                kReplace, kChanged, kCopy, kSaved,                   MoveToCopy,     Done,           MoveToCopy, MoveToCopy     },
            { L"copied, eject",                 kEject,   kChanged, kCopy, kSaved,                   MoveToCopy,     Done,           MoveToCopy, MoveToCopy     },
            { L"copied, client's close",        kCopies,  kChanged, kCopy, kSaved,                   MoveToCopy,     MoveToCopy,     MoveToCopy, MoveToCopy     },
            { L"copy failed",                   kIdle,    kChanged, kCopy, kFailed,                  AskWhereToSave, Notify,         Notify,     AskWhereToSave },
            { L"copy failed, insert",           kReplace, kChanged, kCopy, kFailed,                  AskWhereToSave, Notify,         Notify,     AskWhereToSave },
            { L"copy failed, eject",            kEject,   kChanged, kCopy, kFailed,                  AskWhereToSave, Notify,         Notify,     AskWhereToSave },
            { L"copy failed, saved state",      kInState, kChanged, kCopy, kFailed,                  Notify,         Notify,         Notify,     Notify         },
            { L"copy failed, behind live next", kLeave,   kChanged, kCopy, kFailed,                  Notify,         Done,           Notify,     Done           },
            { L"copy failed, exit",             kExit,    kChanged, kCopy, kFailed,                  Rescue,         Rescue,         Rescue,     Rescue         },
            { L"copy failed, client's eject",   kClient,  kChanged, kCopy, kFailed,                  Fail,           Fail,           Fail,       Fail           },
            { L"failed",                        kIdle,    kSame,    kFile, kFailed,                  OfferSave,      Notify,         Notify,     Done           },
            { L"failed, explicit",              kRunning, kSame,    kFile, kFailed,                  OfferSave,      Notify,         Notify,     OfferSave      },
            { L"failed, insert",                kReplace, kSame,    kFile, kFailed,                  Done,           Done,           Done,       Done           },
            { L"failed, eject",                 kEject,   kSame,    kFile, kFailed,                  AskWhereToSave, AskWhereToSave, Notify,     AskWhereToSave },
            { L"failed, exit",                  kExit,    kSame,    kFile, kFailed,                  Rescue,         Rescue,         Rescue,     Rescue         },
            { L"failed, client's eject",        kClient,  kSame,    kFile, kFailed,                  Fail,           Fail,           Fail,       Fail           },
            { L"failed, client's close",        kCopies,  kSame,    kFile, kFailed,                  SaveCopy,       SaveCopy,       SaveCopy,   SaveCopy       },
            { L"rescued",                       kExit,    kChanged, kCopy, SaveResult::Rescued,      Done,           Done,           Done,       Done           },
            { L"not rescued",                   kExit,    kChanged, kCopy, SaveResult::RescueFailed, Notify,         Notify,         Notify,     Notify         },
            { L"recovery copy",                 kIdle,    kSame,    kWoz,  kSaved,                   Notify,         Notify,         Notify,     Done           },
            { L"recovery copy, explicit",       kRunning, kSame,    kWoz,  kSaved,                   Notify,         Notify,         Notify,     Notify         },
            { L"recovery copy, insert",         kReplace, kSame,    kWoz,  kSaved,                   Notify,         Notify,         Notify,     Done           },
            { L"recovery copy, eject",          kEject,   kSame,    kWoz,  kSaved,                   Notify,         Notify,         Notify,     Done           },
            { L"no recovery copy, eject",       kEject,   kSame,    kWoz,  kFailed,                  AskWhereToSave, AskWhereToSave, Notify,     AskWhereToSave },
            { L"no recovery copy, exit",        kExit,    kSame,    kWoz,  kFailed,                  Rescue,         Rescue,         Rescue,     Rescue         },
        };



        for (const Row & row : rows)
        {
            BaySituation  situation;
            BaySituation  other;



            situation.event   = BayEvent::Save;
            situation.moment  = row.moment;
            situation.file    = row.file;
            situation.target  = row.target;
            situation.save    = row.save;
            situation.isDirty = true;

            Check (row.label, situation, row.step);

            other                = situation;
            other.isQuestionOpen = true;
            Check (std::format (L"{}, question open", row.label).c_str(), other, row.stepOpen);

            other        = situation;
            other.canAsk = false;
            Check (std::format (L"{}, nothing can ask", row.label).c_str(), other, row.stepNoAsk);

            other        = situation;
            other.isNews = false;
            Check (std::format (L"{}, reported", row.label).c_str(), other, row.stepKnown);
        }
    }




    //  With a stated reload or restart, the monitor's next pass does it. A
    //  save finding the change first makes no difference to that.
    TEST_METHOD (ASavedCopyWithAStatedIntent)
    {
        for (ExternalChangeIntent intent : { kReload, kRestart })
        {
            BaySituation  situation;



            situation.event   = BayEvent::Save;
            situation.moment  = FlushMoment::Background;
            situation.file    = kChanged;
            situation.intent  = intent;
            situation.target  = SaveTarget::Copy;
            situation.save    = kSaved;
            situation.isDirty = true;

            Check (L"running", situation, Done);

            situation.isReportDeferred = true;
            Check (L"on its way out", situation, MoveToCopy);
        }
    }




    TEST_METHOD (ADiskAboutToGo)
    {
        struct Row
        {
            const wchar_t  *  label;
            BayEvent          event;
            bool              isDirty;
            bool              isMemory;
            bool              hasCopy;
            bool              isEjecting;
            bool              isOpen;
            BayStep           step;
        };

        const Row  rows[] =
        {
            { L"eject, saved",                             BayEvent::Eject,  false, false, false, false, false, Release           },
            { L"eject, saved, version open",               BayEvent::Eject,  false, false, false, false, true,  Release           },
            { L"eject, not saved",                         BayEvent::Eject,  true,  false, false, false, false, Fail              },
            { L"eject, question put",                      BayEvent::Eject,  true,  false, false, true,  true,  EjectWhenAnswered },
            { L"eject, only in memory, question put",      BayEvent::Eject,  false, true,  false, true,  true,  EjectWhenAnswered },
            { L"eject, saved with that question open",     BayEvent::Eject,  false, false, false, true,  true,  Release           },
            { L"eject, saved with its answer in progress", BayEvent::Eject,  false, false, false, true,  false, EjectWhenAnswered },
            { L"insert, saved",                            BayEvent::Insert, false, false, false, false, false, Release           },
            { L"insert, saved to a recovery copy",         BayEvent::Insert, true,  false, true,  false, false, Release           },
            { L"insert, not saved",                        BayEvent::Insert, true,  false, false, false, false, Fail              },
            { L"insert, only in memory",                   BayEvent::Insert, false, true,  false, false, true,  Fail              },
        };



        for (const Row & row : rows)
        {
            BaySituation  situation;



            situation.event          = row.event;
            situation.isDirty        = row.isDirty;
            situation.isOnlyInMemory = row.isMemory;
            situation.hasCopy        = row.hasCopy;
            situation.isEjecting     = row.isEjecting;
            situation.isQuestionOpen = row.isOpen;

            Check (row.label, situation, row.step);
        }
    }




    TEST_METHOD (AWriteDuringTheSaveBeforeAnInsert)
    {
        BaySituation  situation;



        situation.event           = BayEvent::Insert;
        situation.isWrittenInSave = true;
        Check (L"nothing left to save", situation, Release);

        situation.isDirty = true;
        Check (L"written", situation, BayStep::Save);

        situation.isSameFile = true;
        Check (L"written, the same file", situation, BayStep::Save);

        situation.isDiscarded = true;
        Check (L"written, changes discarded", situation, Release);

        situation.isDiscarded = false;
        situation.save        = kFailed;
        situation.canAsk      = false;
        Check (L"written, save failed", situation, Fail);
    }



    //  Only an insert of another disk can discard the changes, and only when a
    //  save was tried.
    TEST_METHOD (AnInsertOverADiskThatCannotBeSaved)
    {
        BaySituation  situation;



        situation.event   = BayEvent::Insert;
        situation.save    = kFailed;
        situation.isDirty = true;

        Check (L"another disk", situation, BayStep::OfferSaveOrDiscard);

        situation.isNews = false;
        Check (L"another disk, failure reported", situation, BayStep::OfferSaveOrDiscard);

        situation.isSameFile = true;
        Check (L"the same file, failure reported", situation, Fail);

        situation.isNews = true;
        Check (L"the same file", situation, BayStep::OfferSave);

        situation.canAsk = false;
        Check (L"nothing can ask", situation, Fail);

        situation.isDiscarded = true;
        Check (L"changes discarded", situation, Release);

        situation             = BaySituation();
        situation.event       = BayEvent::Answer;
        situation.question    = kFailure;
        situation.answer      = kDiscard;
        situation.isInserting = true;
        situation.isDirty     = true;
        Check (L"discard for the insert", situation, BayStep::DiscardAndInsert);

        situation.answer = kDismiss;
        Check (L"dismiss", situation, Done);
    }




    TEST_METHOD (AnAnswer)
    {
        struct Row
        {
            const wchar_t  *  label;
            QuestionKind      question;
            ChangeAction      answer;
            BayFile           file;
            bool              isDirty;
            bool              hasCopy;
            SaveResult        save;
            bool              isEjecting;
            BayStep           step;
        };

        const Row  rows[] =
        {
            { L"insert",                            kVersion, kInsert,  kChanged,  false, false, kNotTried, false, BayStep::Reload    },
            { L"insert, dirty",                     kVersion, kInsert,  kChanged,  true,  false, kNotTried, false, SaveCopy           },
            { L"insert, copied",                    kVersion, kInsert,  kChanged,  false, true,  kSaved,    false, BayStep::Reload    },
            { L"insert, written during the copy",   kVersion, kInsert,  kChanged,  true,  true,  kSaved,    false, SaveCopy           },
            { L"insert, copy failed",               kVersion, kInsert,  kChanged,  true,  false, kFailed,   false, AskWhereToSave     },
            { L"restart",                           kVersion, kRerun,   kChanged,  false, false, kNotTried, false, BayStep::Restart   },
            { L"insert, gone",                      kVersion, kInsert,  kGone,     false, false, kNotTried, false, AskLostFile        },
            { L"insert, unreadable",                kVersion, kInsert,  kUnusable, false, false, kNotTried, false, AskLostFile        },
            { L"keep",                              kVersion, kKeep,    kChanged,  false, false, kNotTried, false, SaveCopy           },
            { L"keep, gone",                        kVersion, kKeep,    kGone,     false, false, kNotTried, false, AskLostFile        },
            { L"keep, copy there",                  kVersion, kKeep,    kChanged,  false, true,  kNotTried, false, MoveToCopy         },
            { L"keep, older copy there",            kVersion, kKeep,    kChanged,  true,  true,  kNotTried, false, SaveCopy           },
            { L"keep, copied",                      kVersion, kKeep,    kChanged,  true,  false, kSaved,    false, MoveToCopy         },
            { L"keep, copy failed",                 kVersion, kKeep,    kChanged,  true,  true,  kFailed,   false, AskWhereToSave     },
            { L"version, dismiss",                  kVersion, kDismiss, kChanged,  true,  false, kNotTried, false, Done               },
            { L"version, discard was not offered",  kVersion, kDiscard, kChanged,  true,  false, kNotTried, false, Done               },
            { L"version, save as was not offered",  kVersion, kSaveAs,  kChanged,  true,  false, kNotTried, false, Done               },
            { L"gone, save as",                     kLost,    kSaveAs,  kGone,     false, false, kNotTried, false, SaveCopy           },
            { L"gone, saved",                       kLost,    kSaveAs,  kGone,     false, false, kSaved,    false, MoveToCopy         },
            { L"gone, save as failed",              kLost,    kSaveAs,  kGone,     false, false, kFailed,   false, AskLostFile        },
            { L"gone, discard",                     kLost,    kDiscard, kGone,     true,  false, kNotTried, false, DiscardAndEject    },
            { L"gone, dismiss was not offered",     kLost,    kDismiss, kGone,     false, false, kNotTried, false, Done               },
            { L"gone, insert was not offered",      kLost,    kInsert,  kChanged,  false, false, kNotTried, false, Done               },
            { L"failed save, save as",              kFailure, kSaveAs,  kSame,     true,  false, kNotTried, false, SaveCopy           },
            { L"failed save, saved",                kFailure, kSaveAs,  kSame,     true,  false, kSaved,    false, MoveToCopy         },
            { L"failed save, failed again",         kFailure, kSaveAs,  kSame,     true,  false, kFailed,   false, AskWhereToSave     },
            { L"failed save, dismiss",              kFailure, kDismiss, kSame,     true,  false, kNotTried, false, Done               },
            { L"failed save, no discard offered",   kFailure, kDiscard, kSame,     true,  false, kNotTried, false, Done               },
            { L"eject, save as",                    kFailure, kSaveAs,  kSame,     true,  false, kNotTried, true,  SaveCopy           },
            { L"eject, saved",                      kFailure, kSaveAs,  kSame,     true,  false, kSaved,    true,  MoveToCopyAndEject },
            { L"eject, failed again",               kFailure, kSaveAs,  kSame,     true,  false, kFailed,   true,  AskWhereToSave     },
            { L"eject, discard",                    kFailure, kDiscard, kSame,     true,  false, kNotTried, true,  DiscardAndEject    },
            { L"no question",                       kNone,    kDiscard, kSame,     true,  false, kNotTried, false, Done               },
        };



        for (const Row & row : rows)
        {
            BaySituation  situation;

            situation.event      = BayEvent::Answer;
            situation.question   = row.question;
            situation.answer     = row.answer;
            situation.file       = row.file;
            situation.isDirty    = row.isDirty;
            situation.hasCopy    = row.hasCopy;
            situation.save       = row.save;
            situation.isEjecting = row.isEjecting;

            Check (row.label, situation, row.step);

            situation.isWriting = true;

            Check (row.label, situation, Wait);

            situation.isWriting    = false;
            situation.isBehindLive = true;

            Check (row.label, situation, Wait);
        }
    }



    //  With an eject in progress, the eject's save writes the copy.
    TEST_METHOD (AnInsertThatWaits)
    {
        BaySituation  situation;



        situation.event    = BayEvent::Answer;
        situation.question = kVersion;
        situation.answer   = kInsert;
        situation.file     = kChanged;
        situation.isBusy   = true;

        Check (L"a save in flight", situation, Wait);

        situation.isBusy         = false;
        situation.isDirty        = true;
        situation.isEjectStarted = true;

        Check (L"an eject", situation, Done);

        situation.save = kFailed;

        Check (L"an eject after a failed copy", situation, Done);

        situation.save    = kSaved;
        situation.isDirty = false;

        Check (L"an eject after the copy", situation, Done);
    }




    //  Every combination of the main inputs. A rescue comes only from an exit.
    static vector<BaySituation> MakeAllSituations()
    {
        constexpr int         kMoments  = (int) FlushMoment::ClosingInPlace + 1;
        const ChangeAction    answers[] = { kInsert, kKeep, kSaveAs, kDiscard, kDismiss };
        vector<BaySituation>  all;



        for (int code = 0; code < 4 * 3 * 5 * 3 * 64 * kMoments; code++)
        {
            int           rest      = code;
            BaySituation  situation;
            auto          take      = [&rest] (int count) { int value = rest % count; rest /= count; return value; };



            situation.file           = (BayFile) take (4);
            situation.intent         = (ExternalChangeIntent) take (3);
            situation.save           = (SaveResult) take (5);
            situation.target         = (SaveTarget) take (3);
            situation.isDirty        = take (2) != 0;
            situation.hasCopy        = take (2) != 0;
            situation.isQuestionOpen = take (2) != 0;
            situation.isEjecting     = take (2) != 0;
            situation.isOnlyInMemory = take (2) != 0;
            situation.isBehindLive   = take (2) != 0;
            situation.canAsk         = !situation.isQuestionOpen;
            situation.moment         = (FlushMoment) take (kMoments);

            if (situation.save <= kFailed || situation.moment == FlushMoment::ShuttingDown)
            {
                situation.event = BayEvent::Save;
                all.push_back (situation);
            }

            if (situation.save <= kFailed && situation.moment == FlushMoment::Running && situation.target == SaveTarget::Copy)
            {
                for (BayEvent event : { BayEvent::ChangeFound, BayEvent::Eject, BayEvent::Insert })
                {
                    situation.event = event;
                    all.push_back (situation);
                }

                for (int answer = 0; answer < 5 * 4; answer++)
                {
                    situation.event    = BayEvent::Answer;
                    situation.answer   = answers[answer % 5];
                    situation.question = (QuestionKind) (answer / 5);
                    all.push_back (situation);
                }
            }
        }

        return all;
    }




    //  A fact that MakeAllSituations never sets, and the value it isn't set to.
    static void SetFact (BaySituation & situation, int fact)
    {
        switch (fact)
        {
            case 0:   situation.isProtected      = true;   break;
            case 1:   situation.isFileReadOnly   = true;   break;
            case 2:   situation.isFileNewer      = true;   break;
            case 3:   situation.canStore         = false;  break;
            case 4:   situation.isScratch        = true;   break;
            case 5:   situation.isDiscarded      = true;   break;
            case 6:   situation.isEjectStarted   = true;   break;
            case 7:   situation.isBusy           = true;   break;
            case 8:   situation.isFlushHeld      = true;   break;
            case 9:   situation.isReplaying      = true;   break;
            case 10:  situation.isAutomatic      = true;   break;
            case 11:  situation.isReportDeferred = true;   break;
            case 12:  situation.isNews           = false;  break;
            case 13:  situation.isInserting      = true;   break;
            case 14:  situation.isSameFile       = true;   break;
            case 15:  situation.isWriting        = true;   break;
            case 16:  situation.isWrittenInSave  = true;   break;
            default:                                       break;
        }
    }





    //  How many rules the step breaks.
    static int CountBroken (const BaySituation & situation)
    {
        BayStep  step        = BayPolicy::Decide (situation);
        bool     isAnswer    = situation.event == BayEvent::Answer;
        bool     isSave      = situation.event == BayEvent::Save && situation.save == kNotTried;
        bool     isDiscard   = isAnswer && situation.answer == kDiscard;
        bool     isInMemory  = situation.isDirty || situation.isOnlyInMemory;
        bool     isStorable  = !situation.isFileReadOnly && !situation.isFileNewer && !situation.isBehindLive;
        bool     isOlder     = situation.isBehindLive && (situation.moment == FlushMoment::ReplacingInState || situation.moment == FlushMoment::ReplacingAll);
        bool     isPutOff    = situation.isAutomatic && (situation.isFlushHeld || situation.isBehindLive);
        bool     isSkippable = situation.isReplaying || isOlder || isPutOff || situation.isDiscarded || (situation.isOnlyInMemory && situation.moment == FlushMoment::ReplacingInState);
        int      broken      = 0;



        //  A disk with changes in no file isn't replaced, unless the user
        //  discarded them.
        broken += (step == Release && situation.isDirty && !situation.hasCopy && !situation.isDiscarded) ? 1 : 0;
        broken += ((step == BayStep::Reload || step == BayStep::Restart) && situation.isDirty) ? 1 : 0;

        //  Only the user discards.
        broken += (step == DiscardAndEject && !isDiscard) ? 1 : 0;
        broken += (step == BayStep::DiscardAndInsert && !(isDiscard && situation.isInserting)) ? 1 : 0;

        //  Writes are dropped only when they were never for a file.
        broken += (step == BayStep::DropWrites && !situation.isScratch && !(situation.isProtected && isStorable)) ? 1 : 0;

        //  A save that isn't run has a reason, and one that fails has a disk
        //  that isn't saved.
        broken += (isSave && step == BayStep::Done && situation.isDirty && !isSkippable) ? 1 : 0;
        broken += (isSave && step == BayStep::Fail && !isInMemory) ? 1 : 0;

        //  Another program's version isn't written over, and neither is a file
        //  that can't have this version.
        broken += (step == BayStep::Save && isSave && situation.file != kSame) ? 1 : 0;
        broken += (step == BayStep::Save && isSave && (!isStorable || !situation.canStore)) ? 1 : 0;

        //  The bay moves only onto a file that was written.
        broken += ((step == MoveToCopy || step == MoveToCopyAndEject) && situation.save != kSaved && !situation.hasCopy) ? 1 : 0;

        //  A question doesn't go up on top of one that is open.
        broken += ((step == AskVersion || step == AskLostFile || (step == AskWhereToSave && situation.canAsk)) && situation.isQuestionOpen && !isAnswer) ? 1 : 0;

        //  Neither a changed file nor an answer cuts off a guest write.
        broken += (situation.isWriting && (isAnswer || situation.event == BayEvent::ChangeFound) && step != BayStep::Wait) ? 1 : 0;

        return broken;
    }





    TEST_METHOD (NoSituationLosesADisk)
    {
        int  broken = 0;



        for (const BaySituation & situation : MakeAllSituations())
        {
            broken += CountBroken (situation);
        }

        Assert::AreEqual (0, broken);
    }





    //  Each fact that MakeAllSituations never sets, and each pair of them. When
    //  the two are the same, one fact is set.
    TEST_METHOD (NoOtherFactLosesADisk)
    {
        constexpr int         kFacts  = 17;
        vector<BaySituation>  all     = MakeAllSituations();
        int                   first   = 0;
        int                   second  = 0;



        for (first = 0; first < kFacts; first++)
        {
            for (second = first; second < kFacts; second++)
            {
                int  broken = 0;



                for (BaySituation situation : all)
                {
                    SetFact (situation, first);
                    SetFact (situation, second);
                    broken += CountBroken (situation);
                }

                Assert::AreEqual (0, broken, std::format (L"facts {} and {}", first, second).c_str());
            }
        }
    }





    //  The steps before a final one each come once, so a caller's loop ends.
    TEST_METHOD (NoSaveIsPickedTwice)
    {
        for (BaySituation situation : MakeAllSituations())
        {
            BayStep  step = BayPolicy::Decide (situation);



            if (situation.save == kNotTried && (step == BayStep::Save || step == SaveCopy || step == SaveRecovery))
            {
                situation.target = (step == BayStep::Save) ? SaveTarget::File : (step == SaveCopy) ? SaveTarget::Copy : SaveTarget::Recovery;

                for (SaveResult result : { kSaved, kFailed })
                {
                    situation.save    = result;
                    situation.isDirty = result == kFailed;
                    step              = BayPolicy::Decide (situation);

                    //  A client's close writes a copy after the disk's file
                    //  can't be written.
                    Assert::IsTrue (step != BayStep::Save && step != SaveRecovery);
                    Assert::IsTrue (step != SaveCopy || (situation.moment == FlushMoment::ClosingWithCopies && situation.target == SaveTarget::File));
                }
            }
        }
    }
};

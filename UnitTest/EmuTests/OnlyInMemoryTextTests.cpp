#include "Pch.h"

#include "OpenQuestionAnswer.h"
#include "../EhmTestHelper.h"
#include "Devices/Disk/ChangePrompt.h"
#include "Devices/Disk/DiskImage.h"
#include "Devices/Disk/DiskImageStore.h"
#include "Devices/Disk/MountDiagnosis.h"
#include "Devices/Disk/OnlyInMemoryText.h"
#include "Devices/Disk/Store/DiskFlusher.h"
#include "Devices/Disk/Store/DiskStoreMessages.h"
#include "Devices/Disk/Store/ExternalChangeActions.h"
#include "SharedImageRig.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  OnlyInMemoryTextTests
//
//  The text of every notice, question and report about a disk that is only in
//  memory, at an eject, an insert over it, a machine switch, a state load, and
//  a quit.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (OnlyInMemoryTextTests)
{
public:

    static constexpr int           kSlot      = SharedImageRig::kSlot;
    static constexpr int           kDrive     = SharedImageRig::kDrive;
    static constexpr const char  * kImagePath = SharedImageRig::kImagePath;
    static constexpr const char  * kOtherPath = "C:\\work\\Other.dsk";


    //  The store's notices for the span of a test.
    struct NoticeCapture
    {
        static inline std::vector<std::wstring>  s_notices;

        static void  Capture (const wchar_t * message) { s_notices.push_back ((message != nullptr) ? message : L""); }

        NoticeCapture()  { s_notices.clear(); SetNotifyFunction (Capture); }
        ~NoticeCapture() { SetNotifyFunction (nullptr); }
    };


    static void WriteAsGuest (SharedImageRig & rig)
    {
        rig.store.GetImage (kSlot, kDrive)->GetTrackBitsForWrite (0)[0] = 0x7F;
        rig.store.GetImage (kSlot, kDrive)->SetLoadedForTest (true, true);
    }


    static void DeleteFile (SharedImageRig & rig)
    {
        rig.files.erase      (kImagePath);
        rig.identities.erase (kImagePath);
    }


    //  The file is deleted, and the question about it is on screen.
    static void LoseTheFile (SharedImageRig & rig, bool isWritten)
    {
        rig.WriteImage (kImagePath, 0x11);
        AssertSucceeded (rig.store.Mount (kSlot, kDrive, kImagePath));

        if (isWritten)
        {
            WriteAsGuest (rig);
        }

        DeleteFile (rig);

        rig.FireAndSettle (kImagePath);

        Assert::AreEqual ((size_t) 1, rig.questions.size(), L"the question is on screen");
        Assert::AreEqual (isWritten, rig.store.GetImage (kSlot, kDrive)->IsDirty());
    }


    //  The file has another program's version, and the copy for "Keep your
    //  current version" couldn't be written. That question is dismissed.
    static void KeepWithNoCopy (SharedImageRig & rig, bool isDismissed)
    {
        rig.WriteImage (kImagePath, 0x11);
        AssertSucceeded (rig.store.Mount (kSlot, kDrive, kImagePath));
        rig.WriteImage (kImagePath, 0x22);
        rig.FireAndSettle (kImagePath);

        rig.refusePreserve = true;
        OpenQuestionAnswer::Give (rig.store, kSlot, kDrive, ChangeAction::KeepHeld);
        rig.refusePreserve = false;

        if (isDismissed)
        {
            OpenQuestionAnswer::Give (rig.store, kSlot, kDrive, ChangeAction::Ignore);
        }

        Assert::AreEqual ((size_t) 2, rig.questions.size(), L"the failed copy is a question");
        rig.questions.clear();
        rig.reports.clear();
    }


    static std::wstring GetCopyName (const SharedImageRig & rig)
    {
        Assert::AreEqual ((size_t) 1, rig.PreservedPaths().size(), L"the disk is saved to one new file");

        return ChangePrompt::GetFileName (rig.PreservedPaths()[0]);
    }


    static std::wstring GetCopyPath (const SharedImageRig & rig)
    {
        return L"C:\\work\\" + GetCopyName (rig);
    }


    static std::wstring GetDenied()
    {
        return L"\n\nError: " + ChangePrompt::DescribeError (E_ACCESSDENIED);
    }


    static void AssertOnlyInMemoryQuestion (const std::wstring & message)
    {
        Assert::IsTrue (message.starts_with (L"The disk in drive 1, \"Loader.dsk\", is only in memory and could not be saved to\n\n"), message.c_str());
        Assert::IsTrue (message.ends_with   (L"Save it to another file, or dismiss this message and leave the disk in the drive."), message.c_str());
    }


    static void AssertOneNotice (const std::wstring & expected)
    {
        Assert::AreEqual ((size_t) 1, NoticeCapture::s_notices.size(), L"one notice");
        Assert::AreEqual (expected, NoticeCapture::s_notices[0]);
    }


    ////////////////////////////////////////////////////////////////////////////
    //
    //  Eject
    //
    ////////////////////////////////////////////////////////////////////////////

    TEST_METHOD (Eject_LostFile_NotSaved)
    {
        for (bool isWritten : { false, true })
        {
            NoticeCapture   notices;
            SharedImageRig  rig;



            LoseTheFile (rig, isWritten);
            NoticeCapture::s_notices.clear();
            rig.refusePreserve = true;
            rig.store.Eject (kSlot, kDrive);

            Assert::IsTrue  (rig.store.IsMounted (kSlot, kDrive));
            AssertOneNotice (L"\"Loader.dsk\" is only in memory and couldn't be saved, so the disk wasn't ejected.");
        }
    }


    TEST_METHOD (Eject_KeptVersion_NotSaved)
    {
        NoticeCapture   notices;
        SharedImageRig  rig;



        KeepWithNoCopy (rig, false);
        rig.refusePreserve = true;
        rig.store.Eject (kSlot, kDrive);

        AssertOneNotice (L"Your version of \"Loader.dsk\" is only in memory and couldn't be saved, so the disk wasn't ejected.");
    }


    //  The text about the user's changes is true of this disk.
    TEST_METHOD (Eject_KeptVersionWithGuestWrites_NotSaved_HasTheTextAboutChanges)
    {
        NoticeCapture   notices;
        SharedImageRig  rig;



        KeepWithNoCopy (rig, false);
        WriteAsGuest (rig);
        rig.refusePreserve = true;
        rig.store.Eject (kSlot, kDrive);

        Assert::AreEqual ((size_t) 1, NoticeCapture::s_notices.size());
        Assert::IsTrue   (NoticeCapture::s_notices[0].starts_with (L"Casso could not save your changes to the disk image:"));
    }


    TEST_METHOD (Eject_LostFile_Saved)
    {
        for (bool isWritten : { false, true })
        {
            NoticeCapture   notices;
            SharedImageRig  rig;



            LoseTheFile (rig, isWritten);
            NoticeCapture::s_notices.clear();
            rig.store.Eject (kSlot, kDrive);

            Assert::IsFalse (rig.store.IsMounted (kSlot, kDrive));

            AssertOneNotice (L"\"Loader.dsk\" was only in memory. Casso saved it as \"" + GetCopyName (rig) + L"\" in the same folder.");
        }
    }


    //  A question an eject raises, and the same one after the picked file
    //  can't be written either.
    TEST_METHOD (Eject_KeptVersion_Question)
    {
        NoticeCapture   notices;
        SharedImageRig  rig;
        std::wstring    head = L"The disk in drive 1, \"Loader.dsk\", is only in memory and could not be saved to\n\n";
        std::wstring    tail = L"\n\nSave it to another file before ejecting, or eject the disk and discard it.";



        KeepWithNoCopy (rig, true);
        rig.refusePreserve = true;
        rig.store.Eject (kSlot, kDrive);

        Assert::AreEqual ((size_t) 1, rig.questions.size());
        Assert::AreEqual (std::wstring (L"Error saving to disk"), rig.questions[0].title);
        Assert::IsTrue   (rig.questions[0].message.starts_with (head + L"C:\\work\\Loader."));
        Assert::IsTrue   (rig.questions[0].message.ends_with   (GetDenied() + tail));
        Assert::AreEqual (std::wstring (L"Save as..."),        rig.questions[0].answers[0].label);
        Assert::AreEqual (std::wstring (L"Eject and discard"), rig.questions[0].answers[1].label);
        Assert::AreEqual (size_t (0), NoticeCapture::s_notices.size());

        OpenQuestionAnswer::Give (rig.store, kSlot, kDrive, ChangeAction::PreserveCopy, "D:\\Full.dsk");
        Assert::AreEqual ((size_t) 2, rig.questions.size());
        Assert::AreEqual (head + L"D:\\Full.dsk" + GetDenied() + tail, rig.questions[1].message);

        OpenQuestionAnswer::Give (rig.store, kSlot, kDrive, ChangeAction::Discard);
        Assert::IsFalse (rig.store.IsMounted (kSlot, kDrive), L"a discard empties the drive");
    }


    //  The file was deleted with no notification, so the eject finds it gone.
    TEST_METHOD (Eject_DeletedFileFoundAtTheSave)
    {
        SharedImageRig  rig;



        rig.WriteImage (kImagePath, 0x11);
        AssertSucceeded (rig.store.Mount (kSlot, kDrive, kImagePath));
        WriteAsGuest (rig);
        DeleteFile (rig);

        rig.refusePreserve = true;
        rig.store.Eject (kSlot, kDrive);
        Assert::AreEqual ((size_t) 1, rig.questions.size());
        Assert::IsTrue   (rig.questions[0].message.starts_with (L"The disk in drive 1, \"Loader.dsk\", is only in memory and could not be saved to\n\n"));
    }


    TEST_METHOD (Eject_DeletedFileFoundAtTheSave_Saved)
    {
        SharedImageRig  rig;



        rig.WriteImage (kImagePath, 0x11);
        AssertSucceeded (rig.store.Mount (kSlot, kDrive, kImagePath));
        WriteAsGuest (rig);
        DeleteFile (rig);
        rig.store.Eject (kSlot, kDrive);

        Assert::IsFalse  (rig.store.IsMounted (kSlot, kDrive));
        Assert::AreEqual ((size_t) 1, rig.reports.size());
        Assert::AreEqual (L"\"Loader.dsk\" was only in memory. Your disk has been saved as \"" + GetCopyName (rig) + L"\".", rig.reports[0].message);
    }


    ////////////////////////////////////////////////////////////////////////////
    //
    //  Insert
    //
    ////////////////////////////////////////////////////////////////////////////

    TEST_METHOD (Insert_LostFile_NotSaved)
    {
        for (bool isWritten : { false, true })
        {
            NoticeCapture   notices;
            SharedImageRig  rig;
            MountDiagnosis  diagnosis;
            HRESULT         hr        = S_OK;



            LoseTheFile (rig, isWritten);
            NoticeCapture::s_notices.clear();
            rig.WriteImage (kOtherPath, 0x22);
            rig.refusePreserve = true;

            hr = rig.store.Mount (kSlot, kDrive, kOtherPath, diagnosis);
            AssertFailed (hr);

            AssertOneNotice  (L"\"Loader.dsk\" is only in memory and couldn't be saved.");
            Assert::AreEqual (std::wstring (L"Casso did not insert this disk image:\n\nC:\\work\\Other.dsk"
                                            L"\n\nThe disk already in drive 1 is only in memory and could not be saved:\n\nC:\\work\\Loader.dsk"
                                            L"\n\nThat disk was not removed from the drive."),
                              DiskStoreMessages::FormatMountFailureMessage (kOtherPath, diagnosis));
        }
    }


    TEST_METHOD (Insert_SameFile_NotSaved)
    {
        NoticeCapture   notices;
        SharedImageRig  rig;
        MountDiagnosis  diagnosis;
        HRESULT         hr        = S_OK;



        KeepWithNoCopy (rig, false);
        rig.refusePreserve = true;

        hr = rig.store.Mount (kSlot, kDrive, kImagePath, diagnosis);
        AssertFailed (hr);

        AssertOneNotice  (L"Your version of \"Loader.dsk\" is only in memory and couldn't be saved.");
        Assert::AreEqual (std::wstring (L"Casso could not save the disk in drive 1, which is only in memory:\n\nC:\\work\\Loader.dsk"
                                        L"\n\nThe disk was not removed from the drive, and it was not read from its file again."),
                          DiskStoreMessages::FormatMountFailureMessage (kImagePath, diagnosis));
    }


    TEST_METHOD (Insert_KeptVersion_Question)
    {
        SharedImageRig  rig;
        MountDiagnosis  diagnosis;
        HRESULT         hr        = S_OK;



        KeepWithNoCopy (rig, true);
        rig.WriteImage (kOtherPath, 0x22);
        rig.refusePreserve = true;

        hr = rig.store.Mount (kSlot, kDrive, kOtherPath, diagnosis);
        AssertFailed (hr);

        Assert::AreEqual ((size_t) 1, rig.questions.size());
        Assert::IsTrue   (rig.questions[0].message.starts_with (L"The disk in drive 1, \"Loader.dsk\", is only in memory and could not be saved to\n\n"));
        Assert::IsTrue   (rig.questions[0].message.ends_with   (GetDenied() + L"\n\nSave it to another file, or dismiss this message and leave the disk in the drive."));
        Assert::AreEqual (std::wstring (L"Dismiss"), rig.questions[0].answers[1].label);
    }


    //  A deleted file with no question on screen, and a version the user chose,
    //  with and without its question on screen.
    TEST_METHOD (Insert_Saved)
    {
        for (int which = 0; which < 3; which++)
        {
            SharedImageRig  rig;
            std::wstring    end;



            if (which == 0)
            {
                rig.WriteImage (kImagePath, 0x11);
                AssertSucceeded (rig.store.Mount (kSlot, kDrive, kImagePath));
                WriteAsGuest (rig);
                DeleteFile (rig);
            }
            else
            {
                KeepWithNoCopy (rig, which == 1);
            }

            rig.WriteImage (kOtherPath, 0x22);
            AssertSucceeded (rig.store.Mount (kSlot, kDrive, kOtherPath));

            end = L"\n\n" + GetCopyPath (rig) + L"\n\nand then inserted\n\nC:\\work\\Other.dsk";

            Assert::AreEqual ((size_t) 1, rig.reports.size());
            Assert::AreEqual ((which == 0)
                                  ? L"\"Loader.dsk\" was only in memory. Casso saved it to" + end
                                  : L"Another program changed \"Loader.dsk\" while it was in drive 1. Casso saved your version to" + end
                                    + L"\n\nThe original file has the other program's version.",
                              rig.reports[0].message);
        }
    }


    ////////////////////////////////////////////////////////////////////////////
    //
    //  Machine switch and state load
    //
    ////////////////////////////////////////////////////////////////////////////

    TEST_METHOD (Switch_NotSaved)
    {
        for (bool isWritten : { false, true })
        {
            NoticeCapture   notices;
            SharedImageRig  rig;
            std::string     unsaved;
            HRESULT         hr      = S_OK;



            LoseTheFile (rig, isWritten);
            NoticeCapture::s_notices.clear();
            rig.refusePreserve = true;

            hr = rig.store.GetFlusher().FlushAllForReplace (unsaved);
            AssertFailed (hr);

            AssertOneNotice (L"\"Loader.dsk\" is only in memory and couldn't be saved.");
            Assert::IsTrue  (rig.store.GetFlusher().GetMemoryOnly (unsaved) == MemoryOnly::FileLost);
            Assert::IsTrue  (rig.store.GetFlusher().GetMemoryOnly (std::string (kOtherPath)) == MemoryOnly::No);
        }
    }


    //  The disk is saved to a new file though the automatic state has it. A
    //  lost file, a lost file with guest writes, a file found missing at the
    //  save, and another program's version in the file.
    TEST_METHOD (Switch_WithTheDiskInASavedState_SavesIt)
    {
        for (int which = 0; which < 4; which++)
        {
            for (bool hasRoom : { false, true })
            {
                NoticeCapture   notices;
                SharedImageRig  rig;
                std::string     unsaved;
                std::wstring    label   = std::format (L"case {}, room {}", which, hasRoom);
                HRESULT         hr      = S_OK;



                if (which < 2)
                {
                    LoseTheFile (rig, which == 1);
                }
                else if (which == 2)
                {
                    rig.WriteImage (kImagePath, 0x11);
                    AssertSucceeded (rig.store.Mount (kSlot, kDrive, kImagePath));
                    WriteAsGuest (rig);
                    DeleteFile (rig);
                }
                else
                {
                    KeepWithNoCopy (rig, true);
                }

                NoticeCapture::s_notices.clear();
                rig.questions.clear();
                rig.reports.clear();
                rig.refusePreserve = !hasRoom;

                hr = rig.store.GetFlusher().FlushAllForReplace (unsaved, true);

                Assert::AreEqual (hasRoom, SUCCEEDED (hr), (label + L", result").c_str());
                Assert::AreEqual ((size_t) 0, rig.questions.size(), (label + (rig.questions.empty() ? L"" : L": " + rig.questions[0].message)).c_str());
                Assert::AreEqual ((size_t) (hasRoom ? 1 : 0), rig.PreservedPaths().size(), label.c_str());
                Assert::AreEqual ((size_t) 1, NoticeCapture::s_notices.size() + rig.reports.size(), label.c_str());
            }
        }
    }


    //  Guest writes over another program's version, with no room for a copy.
    //  The machine is replaced before an answer, so there is a notice and no
    //  question.
    TEST_METHOD (Switch_WithTheDiskInASavedState_AFailedCopyIsANotice)
    {
        NoticeCapture   notices;
        SharedImageRig  rig;
        std::string     unsaved;



        rig.WriteImage (kImagePath, 0x11);
        AssertSucceeded (rig.store.Mount (kSlot, kDrive, kImagePath));
        WriteAsGuest (rig);
        rig.WriteImage (kImagePath, 0x22);
        rig.refusePreserve = true;

        AssertFailed     (rig.store.GetFlusher().FlushAllForReplace (unsaved, true));
        Assert::AreEqual ((size_t) 0, rig.questions.size());
        AssertOneNotice  (DiskStoreMessages::FormatExternalChangeMessage (kImagePath));
    }


    ////////////////////////////////////////////////////////////////////////////
    //
    //  The questions after an answer whose save failed
    //
    ////////////////////////////////////////////////////////////////////////////

    //  "Keep your current version" of a disk with no guest writes.
    TEST_METHOD (Keep_NotSaved_NoGuestWrites)
    {
        SharedImageRig  rig;



        rig.WriteImage (kImagePath, 0x11);
        AssertSucceeded (rig.store.Mount (kSlot, kDrive, kImagePath));
        rig.WriteImage (kImagePath, 0x22);
        rig.FireAndSettle (kImagePath);

        rig.refusePreserve = true;
        OpenQuestionAnswer::Give (rig.store, kSlot, kDrive, ChangeAction::KeepHeld);
        Assert::AreEqual ((size_t) 2, rig.questions.size());
        AssertOnlyInMemoryQuestion (rig.questions[1].message);

        OpenQuestionAnswer::Give (rig.store, kSlot, kDrive, ChangeAction::PreserveCopy, "C:\\full\\Saved.dsk");
        Assert::AreEqual ((size_t) 3, rig.questions.size(), L"and again after a file that can't be written");
        AssertOnlyInMemoryQuestion (rig.questions[2].message);
    }


    //  "Save as..." for a lost file. The text about a file that is gone and the
    //  user's changes is true only of a deleted file and a written disk.
    TEST_METHOD (LostFile_SaveAs_NotSaved)
    {
        for (bool isWritten : { false, true })
        {
            for (bool isDeleted : { false, true })
            {
                SharedImageRig  rig;



                if (isDeleted)
                {
                    LoseTheFile (rig, isWritten);
                }
                else
                {
                    rig.WriteImage (kImagePath, 0x11);
                    AssertSucceeded (rig.store.Mount (kSlot, kDrive, kImagePath));

                    if (isWritten)
                    {
                        WriteAsGuest (rig);
                    }

                    rig.WriteImage (kImagePath, 0x22);
                    rig.files[kImagePath].resize (16);
                    rig.FireAndSettle (kImagePath);
                    Assert::AreEqual ((size_t) 1, rig.questions.size(), L"the question about an unusable file is on screen");
                }

                rig.refusePreserve = true;
                OpenQuestionAnswer::Give (rig.store, kSlot, kDrive, ChangeAction::PreserveCopy, "C:\\full\\Saved.dsk");
                Assert::AreEqual ((size_t) 2, rig.questions.size());

                if (isWritten && isDeleted)
                {
                    Assert::IsTrue (rig.questions[1].message.starts_with (L"Loader.dsk is gone. Your changes could not be saved to"));
                }
                else
                {
                    AssertOnlyInMemoryQuestion (rig.questions[1].message);
                }
            }
        }
    }


    //  A client's reply as Casso closes, with the disk's full path.
    TEST_METHOD (Close_ForAClient)
    {
        Assert::AreEqual (std::string ("\"C:\\work\\Loader.dsk\" was only in memory and wasn't saved."),
                          OnlyInMemoryText::FormatDiscardedForClient (kImagePath, MemoryOnly::FileLost));
        Assert::AreEqual (std::string ("Your version of \"C:\\work\\Loader.dsk\" was only in memory and wasn't saved."),
                          OnlyInMemoryText::FormatDiscardedForClient (kImagePath, MemoryOnly::KeptVersion));
        Assert::AreEqual (std::string ("\"C:\\work\\Loader.dsk\" is only in memory and couldn't be saved."),
                          OnlyInMemoryText::FormatNotSavedForClient (kImagePath, MemoryOnly::FileLost));
        Assert::AreEqual (std::string ("Your version of \"C:\\work\\Loader.dsk\" is only in memory and couldn't be saved."),
                          OnlyInMemoryText::FormatNotSavedForClient (kImagePath, MemoryOnly::KeptVersion));
    }


    TEST_METHOD (Switch_DeletedFileFoundAtTheSave_Saved)
    {
        SharedImageRig  rig;
        std::string     unsaved;



        rig.WriteImage (kImagePath, 0x11);
        AssertSucceeded (rig.store.Mount (kSlot, kDrive, kImagePath));
        WriteAsGuest (rig);
        DeleteFile (rig);

        AssertSucceeded  (rig.store.GetFlusher().FlushAllForReplace (unsaved));
        Assert::AreEqual ((size_t) 1, rig.reports.size());
        Assert::AreEqual (L"\"Loader.dsk\" was only in memory. Your disk has been renamed to \"" + GetCopyName (rig) + L"\" and remounted in Drive 1.",
                          rig.reports[0].message);
    }


    ////////////////////////////////////////////////////////////////////////////
    //
    //  Quit
    //
    ////////////////////////////////////////////////////////////////////////////

    TEST_METHOD (Quit_CanceledDialog)
    {
        for (int which = 0; which < 3; which++)
        {
            NoticeCapture   notices;
            SharedImageRig  rig;
            HRESULT         hr      = S_OK;



            if (which == 2)
            {
                KeepWithNoCopy (rig, false);
            }
            else
            {
                LoseTheFile (rig, which == 1);
            }

            NoticeCapture::s_notices.clear();
            rig.refusePreserve = true;

            hr = rig.store.GetFlusher().FlushAllForShutdown();
            AssertFailed (hr);

            Assert::AreEqual (1, rig.rescuesAsked);
            AssertOneNotice  (std::wstring ((which == 2) ? L"Your version of " : L"")
                              + L"\"Loader.dsk\" was only in memory and couldn't be saved. Casso is closing, so it's lost.");
        }
    }


    TEST_METHOD (Quit_LostFile_Saved)
    {
        NoticeCapture   notices;
        SharedImageRig  rig;



        LoseTheFile (rig, false);
        AssertSucceeded (rig.store.GetFlusher().FlushAllForShutdown());

        AssertOneNotice (L"\"Loader.dsk\" was only in memory. Casso saved it as \"" + GetCopyName (rig) + L"\" in the same folder.");
    }


    //  The file dialog opens only when the copy folder can't be written either.
    TEST_METHOD (Quit_LostFile_SavedInTheCopyFolder)
    {
        for (bool hasCopyFolder : { true, false })
        {
            NoticeCapture   notices;
            SharedImageRig  rig;
            HRESULT         hr      = S_OK;



            LoseTheFile (rig, false);
            NoticeCapture::s_notices.clear();

            rig.refuseFolder   = "C:\\work";
            rig.refusePreserve = !hasCopyFolder;
            rig.store.SetCopyFolder ("D:\\Saved Disks");

            hr = rig.store.GetFlusher().FlushAllForShutdown();

            Assert::AreEqual (hasCopyFolder, SUCCEEDED (hr));
            Assert::AreEqual (hasCopyFolder ? 0 : 1, rig.rescuesAsked);

            if (hasCopyFolder)
            {
                AssertOneNotice (L"\"Loader.dsk\" was only in memory. Casso saved it as \"" + GetCopyName (rig) + L"\" in \"D:\\Saved Disks\".");
            }
        }
    }


    //  At a spindown the disk stays in the drive, so the copy is another one.
    TEST_METHOD (Spindown_LostFileWithGuestWrites_HasTheTextAboutAnotherCopy)
    {
        NoticeCapture   notices;
        SharedImageRig  rig;



        LoseTheFile (rig, false);
        WriteAsGuest (rig);
        AssertSucceeded (rig.store.GetFlusher().FlushAll());

        AssertOneNotice (L"Drive 1's disk was also saved to \"" + GetCopyName (rig) + L"\" in the same folder.");
    }
};

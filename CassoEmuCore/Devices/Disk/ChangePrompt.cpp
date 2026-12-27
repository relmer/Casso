#include "Pch.h"

#include "ChangePrompt.h"
#include "MountedImageState.h"
#include "OnlyInMemoryText.h"
#include "Archives/ContainerPath.h"
#include "Core/TextEncoding.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ChangePrompt::FileName
//
//  The file a message is about, without its folder.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring ChangePrompt::GetFileName (const std::string & imagePath)
{
    return fs::path (imagePath).filename().wstring();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ChangePrompt::FormatPlace
//
////////////////////////////////////////////////////////////////////////////////

std::wstring ChangePrompt::FormatPlace (const std::string & imagePath, const std::string & copyPath)
{
    std::wstring  folder = FormatOtherFolder (imagePath, copyPath);



    return folder.empty() ? std::wstring (L"in the same folder") : folder.substr (1);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ChangePrompt::FormatOtherFolder
//
////////////////////////////////////////////////////////////////////////////////

std::wstring ChangePrompt::FormatOtherFolder (const std::string & imagePath, const std::string & copyPath)
{
    fs::path  imageFolder = fs::path (imagePath.substr (0, imagePath.find (ContainerPath::kPathSeparator))).lexically_normal().parent_path();
    fs::path  copyFolder  = fs::path (copyPath).lexically_normal().parent_path();
    bool      isSame      = MountedImageState::IsSamePath (imageFolder.string(), copyFolder.string());



    return isSame ? std::wstring() : std::format (L" in \"{}\"", copyFolder.wstring());
}





////////////////////////////////////////////////////////////////////////////////
//
//  ChangePrompt::DriveLabel
//
//  Which drive, in the numbering printed on the machine.
//
//  THE CONVERSION HAPPENS ONCE, AT THE EDGE, because the number on the drive is
//  the number the user is looking at while they read this.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring ChangePrompt::DriveLabel (int drive)
{
    return L"Drive " + std::to_wstring (drive + 1);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ChangePrompt::DescribeError
//
//  The code, and the system's own words for it when it has any.
//
//  THE CODE IS ALWAYS PRINTED, even when the text is good. Text alone cannot be
//  searched for reliably -- it is translated -- and a bug report that quotes
//  only "access is denied" has thrown away the one part that identifies which
//  failure it was.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring ChangePrompt::DescribeError (HRESULT reason)
{
    wchar_t        code[16] = {};
    wchar_t *      text     = nullptr;
    DWORD          length   = 0;
    std::wstring   described;



    swprintf_s (code, L"0x%08X", (unsigned int) reason);

    described = code;

    length = FormatMessageW (FORMAT_MESSAGE_ALLOCATE_BUFFER
                                 | FORMAT_MESSAGE_FROM_SYSTEM
                                 | FORMAT_MESSAGE_IGNORE_INSERTS,
                             nullptr,
                             (DWORD) reason,
                             MAKELANGID (LANG_NEUTRAL, SUBLANG_DEFAULT),
                             (LPWSTR) &text,
                             0,
                             nullptr);

    if (length > 0 && text != nullptr)
    {
        std::wstring  words (text, length);

        //  FormatMessage ends its sentences with a line break, which would put
        //  the rest of the notice on a line of its own.
        while (!words.empty()
            && (words.back() == L'\r' || words.back() == L'\n' || words.back() == L' '))
        {
            words.pop_back();
        }

        if (!words.empty())
        {
            described += L" ";
            described += words;
        }
    }

    if (text != nullptr)
    {
        LocalFree (text);
    }

    return described;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ChangePrompt::DescribeErrorAsSentence
//
//  DescribeError with a closing period. The system's text usually ends with
//  one, and a code with no text has none.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring ChangePrompt::DescribeErrorAsSentence (HRESULT reason)
{
    std::wstring  described = DescribeError (reason);



    if (!described.ends_with (L"."))
    {
        described += L".";
    }

    return described;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ChangePrompt::ComposeQuestion
//
//  A disk already saved to a new file has the copy in a separate paragraph.
//  One that isn't has it in the sentence about keeping the disk, with the new
//  file's name when that is known.
//
//  The second button writes nothing to the changed file, so it is the
//  safe answer.
//
////////////////////////////////////////////////////////////////////////////////

ChangePrompt ChangePrompt::ComposeQuestion (const std::wstring & file, const std::wstring & drive,
                                            bool isHardDisk,
                                            const std::wstring & copyFile, bool isCopyWritten,
                                            ChangeFound found)
{
    ChangePrompt  prompt;
    bool          isCopied = isCopyWritten && !copyFile.empty();



    prompt.title    = L"Disk modified outside Casso";
    prompt.message  = (found == ChangeFound::OnStateLoad)
                          ? L"This disk's file changed after the state was saved."
                          : L"Another program modified this disk while it was mounted in Casso:";
    prompt.message += L"\n\n" + file + L" (" + drive + L")";

    if (isCopied)
    {
        prompt.message += L"\n\nYour disk was saved as \"" + copyFile + L"\".";
    }

    prompt.message += L"\n\nInsert the modified disk to use the other program's version.";

    if (isHardDisk)
    {
        prompt.message += L" This restarts the machine.";
    }

    prompt.message += L"\n\nKeep your current version to continue using the disk as it is.";

    if (!isCopied && !copyFile.empty())
    {
        prompt.message += L" It will be saved as \"" + copyFile
                        + L"\" so that it doesn't conflict with the modified file.";
    }
    else if (!isCopied)
    {
        prompt.message += L" It will be saved to a new file so that it doesn't conflict with the modified file.";
    }

    prompt.safeAnswer = 1;
    prompt.answers.push_back (PromptAnswer { L"Insert the modified disk",  ChangeAction::ReloadInPlace });
    prompt.answers.push_back (PromptAnswer { L"Keep your current version", ChangeAction::KeepHeld });

    return prompt;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ChangePrompt::FormatNotChanged
//
////////////////////////////////////////////////////////////////////////////////

std::wstring ChangePrompt::FormatNotChanged (const std::string & path)
{
    return std::format (L"\"{}\" has changes that couldn't be saved, so the disk wasn't changed.", std::filesystem::path (TextEncoding::Utf8ToWide (path)).filename().wstring());
}





////////////////////////////////////////////////////////////////////////////////
//
//  ChangePrompt::FormatUnsaved
//
////////////////////////////////////////////////////////////////////////////////

std::wstring ChangePrompt::FormatUnsaved (const std::string & path)
{
    return std::format (L"\"{}\" has changes that couldn't be saved.", std::filesystem::path (TextEncoding::Utf8ToWide (path)).filename().wstring());
}





////////////////////////////////////////////////////////////////////////////////
//
//  ChangePrompt::FormatNotSaved
//
////////////////////////////////////////////////////////////////////////////////

std::wstring ChangePrompt::FormatNotSaved (const std::filesystem::path & path)
{
    return std::format (L"\"{}\" couldn't be saved.", path.filename().wstring());
}





////////////////////////////////////////////////////////////////////////////////
//
//  ChangePrompt::FormatNotEjected
//
////////////////////////////////////////////////////////////////////////////////

std::wstring ChangePrompt::FormatNotEjected (const std::string & path)
{
    return std::format (L"\"{}\" has changes that couldn't be saved, so the disk wasn't ejected.", std::filesystem::path (TextEncoding::Utf8ToWide (path)).filename().wstring());
}





////////////////////////////////////////////////////////////////////////////////
//
//  ChangePrompt::AddMixedWarning
//
////////////////////////////////////////////////////////////////////////////////

void ChangePrompt::AddMixedWarning()
{
    message += L"\n\nSome of this disk couldn't be read before the change, so your current version can have parts of the modified file.";
}





////////////////////////////////////////////////////////////////////////////////
//
//  ChangePrompt::Compose
//
//  The question put when something else changed a mounted file.
//
//  THE BUTTONS SAY WHAT THEY DO. They were "Accept the changes" and "Ignore the
//  changes", which described the external edit twice and said nothing about
//  the disk in the drive; a reader could reasonably take "ignore" for "throw
//  the new file away". Each label states the action, and the body states its
//  consequence.
//
//  THE FILE AND THE DRIVE APPEAR ONCE, ON A LINE OF THEIR OWN. Every
//  sentence used to carry both, so a name of any length appeared six times in
//  one dialog and the sentences around it were unreadable. Hoisting them to a
//  line of their own lets the rest say "this disk" and "it", which is how
//  anyone would say it out loud. The drive follows the file in parentheses,
//  because the file is the thing the reader is scanning for. The copy's name
//  is the one other filename here, printed once, in the sentence about
//  the save.
//
//  KEEPING IS A SAVE-AS, NOT A SWAP. The disk in the drive does not move, so
//  the sentence about it is a save and not an insertion. That is also what
//  the store does: it writes the copy and points the bay at it.
//
////////////////////////////////////////////////////////////////////////////////

ChangePrompt ChangePrompt::Compose (const std::string & imagePath, int drive,
                                    ChangeAction action,
                                    const std::string & copyPath,
                                    bool copyAlreadyWritten,
                                    ChangeFound found)
{
    ChangePrompt  prompt;



    switch (action)
    {
    case ChangeAction::Ask:
        prompt = ComposeQuestion (GetFileName (imagePath), DriveLabel (drive), false,
                                  GetFileName (copyPath), copyAlreadyWritten, found);
        break;

    case ChangeAction::Unusable:
    case ChangeAction::Deleted:
        prompt = ComposeLostFile (imagePath, drive, action, copyPath, copyAlreadyWritten);
        break;

    default:
        //  Not a question. Deliberately composes nothing rather than a blank
        //  dialog.
        break;
    }

    prompt.imagePath = imagePath;
    prompt.found     = found;

    return prompt;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ChangePrompt::ComposeReloadReport
//
//  What is shown after contents went in without a question.
//
//  IT CARRIES NO REBOOT BUTTON AND NO WARNING ABOUT ONE. The toolbar already
//  has a reboot, and the audience for this feature knows what a swapped disk
//  does to a running program; a paragraph explaining it read as alarming for
//  something that is working exactly as asked.
//
//  THE ONE ACTION IT DOES CARRY IS ITS OWN DISMISSAL, which every standing
//  notice needs.
//
//  THE SAVE IS REPORTED ONLY WHEN ONE HAPPENED. The path alone used to be the
//  test, and it is not one: a bay reserves the name while the question is on
//  screen and keeps holding it after a write that failed, both of which left
//  this notice telling the user their disk was saved to a file nothing
//  created.
//
//  THE WRITE IS ATTRIBUTED ONLY WHEN SOMETHING SAID WHO MADE IT. Every sentence
//  here used to open with CassoCli, which is right for a write that stated its
//  intent and wrong for the other route in: the user answering the question
//  gets here too, and there the writer is unknown and the insertion is theirs.
//  Naming the wrong program sends them to look at a build that never ran.
//
////////////////////////////////////////////////////////////////////////////////

ChangePrompt ChangePrompt::ComposeReloadReport (const std::string & imagePath, int drive,
                                                bool machineRebooted,
                                                const std::string & machineName,
                                                ChangeAuthor author,
                                                const std::string & copyPath,
                                                bool copyAlreadyWritten)
{
    ChangePrompt  prompt;
    std::wstring  file    = GetFileName (imagePath);
    std::wstring  where   = DriveLabel (drive);
    std::wstring  copy    = GetFileName (copyPath);
    std::wstring  machine = fs::path (machineName).wstring();
    std::wstring  reboot  = machine.empty() ? std::wstring (L"the machine")
                                            : (L"the " + machine);



    prompt.title = L"Disk modified outside Casso";

    //  THE TWO READ DIFFERENTLY BECAUSE THEY DESCRIBE DIFFERENT EVENTS. One
    //  program did all of it; in the other the program did the modifying and
    //  the user did the inserting, so claiming the insertion for the writer
    //  would tell them somebody else pressed the button they just pressed.
    if (author != ChangeAuthor::AnotherProgram)
    {
        std::wstring  writer = (author == ChangeAuthor::CassoExplorer) ? L"Casso Explorer" : L"CassoCli";

        if (machineRebooted)
        {
            prompt.message = writer + L" modified " + file + L", inserted it into " + where
                           + L", and rebooted " + reboot + L".";
        }
        else
        {
            prompt.message = writer + L" modified " + file + L" and inserted it into " + where
                           + L".";
        }
    }
    else if (machineRebooted)
    {
        prompt.message = L"Another program modified " + file + L", " + where
                       + L" now has the modified version, and " + reboot + L" was rebooted.";
    }
    else
    {
        prompt.message = L"Another program modified " + file + L", and " + where
                       + L" now has the modified version.";
    }

    //  THE SAME SENTENCE THE QUESTION USES. What became of the disk that was
    //  in the drive is one fact, and it reads the same way wherever it is
    //  reported: it was saved, and here is the file.
    if (copyAlreadyWritten && !copy.empty())
    {
        prompt.message += L" Your disk was saved as \"" + copy + L"\".";
    }

    prompt.answers.push_back (PromptAnswer { L"Dismiss", ChangeAction::Ignore });

    //  This was asked for -- by a switch on the write, or by answering the
    //  question -- so the notice does not need dismissing.
    prompt.selfDismisses = true;

    prompt.imagePath = imagePath;

    return prompt;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ChangePrompt::ComposeConflictReport
//
//  What is shown when a flush found the file changed and moved out of its way.
//
//  THE FILE STAYED WITH WHOEVER CHANGED IT. That is the rule in both
//  directions, so this says where the guest's version went rather than which
//  version won.
//
//  IT FLOWS, WHERE THE QUESTION BREAKS INTO PARAGRAPHS. This one is not a
//  dialog: the report sink puts it in the message bar across the machine, and
//  a strip that thin reads better as two or three sentences than as a stack
//  of one-line paragraphs. The question can afford the layout because it has
//  a dialog to itself.
//
////////////////////////////////////////////////////////////////////////////////

ChangePrompt ChangePrompt::ComposeConflictReport (const std::string & imagePath, int drive,
                                                  const std::string & copyPath,
                                                  bool isRemounted,
                                                  MemoryOnly memory)
{
    ChangePrompt  prompt;
    std::wstring  file    = GetFileName (imagePath);
    std::wstring  where   = DriveLabel (drive);
    std::wstring  copy    = GetFileName (copyPath);
    std::wstring  folder  = FormatOtherFolder (imagePath, copyPath);
    std::wstring  outcome = isRemounted ? L"was saved as \"" + copy + L"\"" + folder + L" and remounted in " + where
                                        : L"has been saved as " + copy + folder;



    prompt.title   = L"Disk modified outside Casso";

    prompt.message = L"Another program modified " + file + L" while it was mounted in "
                   + where + L". Your disk " + outcome
                   + L". No changes were made to the other program's modified version "
                     L"of " + file + L".";

    if (memory == MemoryOnly::FileLost)
    {
        prompt.message = OnlyInMemoryText::FormatMoved (imagePath, drive, copyPath, isRemounted);
    }

    prompt.answers.push_back (PromptAnswer { L"Dismiss", ChangeAction::Ignore });

    prompt.imagePath = imagePath;

    return prompt;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ChangePrompt::ComposeReplacedReport
//
////////////////////////////////////////////////////////////////////////////////

ChangePrompt ChangePrompt::ComposeReplacedReport (const std::string & imagePath, int drive,
                                                  const std::string & copyPath,
                                                  const std::string & insertedPath,
                                                  MemoryOnly memory)
{
    ChangePrompt  prompt;
    std::wstring  file     = GetFileName (imagePath);
    std::wstring  copy     = fs::path (copyPath).wstring();
    std::wstring  inserted = fs::path (insertedPath).wstring();



    prompt.title   = L"Disk modified outside Casso";

    prompt.message = L"Another program changed " + file + L" while drive " + std::to_wstring (drive + 1)
                   + L" had unsaved changes to it. Casso saved your version to\n\n" + copy
                   + L"\n\nand then inserted\n\n" + inserted
                   + L"\n\nThe original file keeps the other program's version.";

    if (memory != MemoryOnly::No)
    {
        prompt.message = OnlyInMemoryText::FormatReplaced (imagePath, drive, copyPath, insertedPath, memory);
    }

    prompt.answers.push_back (PromptAnswer { L"Dismiss", ChangeAction::Ignore });

    prompt.imagePath = imagePath;

    return prompt;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ChangePrompt::ComposeReadOnlyReport
//
////////////////////////////////////////////////////////////////////////////////

ChangePrompt ChangePrompt::ComposeReadOnlyReport (const std::string & imagePath, int drive,
                                                  const std::string & copyPath)
{
    ChangePrompt  prompt;



    prompt.title   = L"Disk is read-only";
    prompt.message = GetFileName (imagePath) + L" is read-only. Your disk has been saved as "
                   + GetFileName (copyPath) + FormatOtherFolder (imagePath, copyPath) + L" and remounted in " + DriveLabel (drive) + L".";

    prompt.answers.push_back (PromptAnswer { L"Dismiss", ChangeAction::Ignore });

    return prompt;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ChangePrompt::ComposeNewerFileReport
//
////////////////////////////////////////////////////////////////////////////////

ChangePrompt ChangePrompt::ComposeNewerFileReport (const std::string & imagePath, int drive,
                                                   const std::string & copyPath, bool isHistoryCut)
{
    ChangePrompt  prompt;



    prompt.title       = L"Disk saved to a new file";
    prompt.movedNotice = FormatNewerFile (imagePath, copyPath, isHistoryCut);
    prompt.message     = prompt.movedNotice + L" The new file is in " + DriveLabel (drive) + L".";

    prompt.answers.push_back (PromptAnswer { L"Dismiss", ChangeAction::Ignore });

    return prompt;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ChangePrompt::FormatNewerFile
//
////////////////////////////////////////////////////////////////////////////////

std::wstring ChangePrompt::FormatNewerFile (const std::string & path, const std::string & copyPath, bool isHistoryCut)
{
    std::wstring  file  = GetFileName (path);
    std::wstring  cause = isHistoryCut ? L"The Wayback Machine couldn't replay part of its history, and " : L"";



    return cause + std::format (L"\"{}\" has later changes than the disk in the drive. The disk in the drive was saved as \"{}\" {}, and no changes were made to \"{}\".", file, GetFileName (copyPath), FormatPlace (path, copyPath), file);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ChangePrompt::FormatNewerInMemory
//
//  A hard disk or 3.5-inch disk that is older than its file.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring ChangePrompt::FormatNewerInMemory (const std::string & path, bool isHistoryCut)
{
    std::wstring  cause = isHistoryCut ? L"The Wayback Machine couldn't replay part of its history, and " : L"";



    return cause + std::format (L"\"{}\" has later changes than the disk in the drive. The disk in the drive is in memory only. Save the disk to a new file to keep it.", GetFileName (path));
}





////////////////////////////////////////////////////////////////////////////////
//
//  ChangePrompt::ComposeSaveFailure
//
//  A copy that could not be written.
//
//  NOTHING PROCEEDED, and the message says so, because the action this was
//  protecting is the one that would have destroyed the version being copied.
//
////////////////////////////////////////////////////////////////////////////////

ChangePrompt ChangePrompt::ComposeSaveFailure (const std::string & imagePath, int drive,
                                               const std::string & attemptedPath,
                                               HRESULT             reason,
                                               SaveFailureCause    cause)
{
    ChangePrompt  prompt;
    std::wstring  file           = GetFileName (imagePath);
    std::wstring  where          = DriveLabel (drive);
    std::wstring  full           = fs::path (attemptedPath).wstring();
    bool          isOnlyInMemory = cause == SaveFailureCause::OnlyInMemory || cause == SaveFailureCause::OnlyInMemoryEjecting;
    bool          isEjecting     = cause == SaveFailureCause::Ejecting     || cause == SaveFailureCause::OnlyInMemoryEjecting;



    if (cause == SaveFailureCause::Unwritable || cause == SaveFailureCause::Unserializable)
    {
        prompt = ComposeEjectSaveFailure (imagePath, drive, attemptedPath, reason, cause);
    }
    else
    {
        prompt.title = L"Error saving to disk";

        prompt.message = (cause == SaveFailureCause::FileLost)
                             ? (file + L" is gone. Your changes could not be saved to")
                             : (L"Another program modified " + file
                                + L". Your changes could not be saved to");

        prompt.message += L"\n\n" + full + L"\n\nError: " + DescribeError (reason) + L"\n\n";

        if (cause == SaveFailureCause::FileLost)
        {
            prompt.message += L"Your disk is still in " + where + L".";
        }
        else if (cause == SaveFailureCause::Ejecting)
        {
            prompt.message += L"Your changes are only in " + where + L", which is about to "
                              L"be emptied. Save them somewhere, or let them go.";
        }
        else
        {
            prompt.message += L"Your changes are still in " + where + L", and the modified "
                            + file + L" hasn't been inserted.";
        }

        if (isOnlyInMemory)
        {
            prompt.message = OnlyInMemoryText::FormatQuestion (imagePath, drive, attemptedPath, reason, isEjecting);
        }

        if (isEjecting)
        {
            //  THE DISK COMES OUT EITHER WAY, and the labels say which of the two
            //  ways. There is no answer here that costs nothing: the nearest is
            //  the one that keeps the disk, so that is what Enter and the close
            //  box take.
            prompt.safeAnswer = 0;

            prompt.answers.push_back (PromptAnswer { L"Save as...",       ChangeAction::PreserveCopy });
            prompt.answers.push_back (PromptAnswer { L"Eject and discard", ChangeAction::Discard });
        }
        else
        {
            //  Dismissing leaves the copy unwritten and the drive as it was.
            prompt.safeAnswer = 1;

            prompt.answers.push_back (PromptAnswer { L"Save as...", ChangeAction::PreserveCopy });
            prompt.answers.push_back (PromptAnswer { L"Dismiss",    ChangeAction::Ignore });
        }

        prompt.imagePath = imagePath;
    }

    return prompt;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ChangePrompt::ComposeEjectSaveFailure
//
//  The question an eject raises when its save to the disk's file failed and
//  there is no current recovery copy. Either answer finishes the eject, and
//  the safe answer is Save as.
//
////////////////////////////////////////////////////////////////////////////////

ChangePrompt ChangePrompt::ComposeEjectSaveFailure (const std::string & imagePath, int drive,
                                                    const std::string & attemptedPath,
                                                    HRESULT             reason,
                                                    SaveFailureCause    cause)
{
    ChangePrompt  prompt;
    std::wstring  file  = GetFileName (imagePath);
    std::wstring  where = L"drive " + std::to_wstring (drive + 1);



    prompt.title = L"Disk not saved";

    if (cause == SaveFailureCause::Unserializable)
    {
        prompt.message = L"Your changes to " + file + L" cannot be stored as a "
                       + fs::path (imagePath).extension().wstring() + L" image. Casso tried to save them to "
                       + fs::path (attemptedPath).filename().wstring() + L" instead, but failed: "
                       + DescribeErrorAsSentence (reason)
                       + L"\n\nThe disk is still in " + where + L". Save a WOZ copy to another file before "
                         L"ejecting, or eject the disk and discard the changes.";
    }
    else
    {
        prompt.message = L"Your changes to " + file + L" could not be saved to\n\n"
                       + fs::path (attemptedPath).wstring() + L"\n\nError: " + DescribeError (reason)
                       + L"\n\nThe disk is still in " + where + L". Save the changes to another file before "
                         L"ejecting, or eject the disk and discard them.";
    }

    prompt.safeAnswer = 0;

    prompt.answers.push_back (PromptAnswer { L"Save as...",        ChangeAction::PreserveCopy });
    prompt.answers.push_back (PromptAnswer { L"Eject and discard", ChangeAction::Discard });

    prompt.imagePath = imagePath;

    return prompt;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ChangePrompt::ComposeUnsaved
//
//  The infobar's close box is the safe answer. The disk stays in the drive
//  with its changes.
//
////////////////////////////////////////////////////////////////////////////////

ChangePrompt ChangePrompt::ComposeUnsaved (const std::string & imagePath, HRESULT reason, const std::string & insertPath)
{
    ChangePrompt  prompt;
    std::wstring  file     = GetFileName (imagePath);
    std::wstring  inserted = GetFileName (insertPath);
    std::wstring  error    = DescribeErrorAsSentence (reason);



    prompt.title     = L"Disk not saved";
    prompt.isInfobar = true;
    prompt.imagePath = imagePath;

    prompt.answers.push_back (PromptAnswer { L"Save as...", ChangeAction::PreserveCopy });

    if (insertPath.empty())
    {
        prompt.message = std::format (L"Changes to \"{}\" couldn't be saved: {} They are in memory only. Save the disk to a new file to keep them.", file, error);
    }
    else
    {
        prompt.message = std::format (L"\"{}\" wasn't inserted, since changes to \"{}\" couldn't be saved: {} Save that disk to a new file, or discard its changes to insert \"{}\".", inserted, file, error, inserted);

        prompt.answers.push_back (PromptAnswer { L"Discard changes", ChangeAction::Discard });
    }

    prompt.safeAnswer = prompt.answers.size();
    prompt.answers.push_back (PromptAnswer { L"Dismiss", ChangeAction::Ignore });

    return prompt;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ChangePrompt::ComposeLostFile
//
//  The file behind a mounted disk has gone, or stopped being readable.
//
//  THE PATH LEADS, ON A LINE OF ITS OWN. The title says what happened and the
//  first line says to which file, in full, because which file is the one thing
//  the reader has to check. It is the one notice besides the save failure that
//  prints a whole path, and it does so on its own line rather than buried in a
//  sentence. What follows is only what the screen will not show for itself:
//  the disk is still in memory, and the two things that can be done with it.
//  "Discard" needs no gloss; people know what it means.
//
////////////////////////////////////////////////////////////////////////////////

ChangePrompt ChangePrompt::ComposeLostFile (const std::string & imagePath, int drive,
                                            ChangeAction action,
                                            const std::string & copyPath,
                                            bool copyAlreadyWritten)
{
    ChangePrompt  prompt;
    std::wstring  full  = fs::path (imagePath).wstring();
    std::wstring  where = DriveLabel (drive);



    prompt.title = (action == ChangeAction::Deleted) ? L"Mounted disk has been removed"
                                                     : L"Mounted disk can't be read";

    //  A COPY ALREADY WRITTEN IS STATED. A save that found the file gone
    //  wrote the guest's version beside it, under the name a question
    //  reserved, and without this sentence the question read as though the
    //  disk existed only in memory.
    if (copyAlreadyWritten && !copyPath.empty())
    {
        prompt.message = full + L"\n\n" + where
                       + L" has the disk's contents in memory; they are also saved in "
                       + GetFileName (copyPath) + L" " + FormatPlace (imagePath, copyPath) + L". "
                         L"You can save them to another file or discard them.";
    }
    else
    {
        prompt.message = full + L"\n\n" + where
                       + L" still has the disk's contents in memory. "
                         L"You can save it to a new file or discard it.";
    }

    //  THIS ONE IS DELIBERATELY STICKY, and it is the only prompt that is.
    //  The disk in the drive exists in memory and nowhere else, so there is no
    //  answer here that costs nothing -- the nearest thing is the one that
    //  keeps it. Enter and the close box both open the picker; backing out of
    //  the picker returns to this question. The only ways past it are a
    //  completed save and an explicit click on Discard.
    prompt.safeAnswer = 0;

    prompt.answers.push_back (PromptAnswer { L"Save as...", ChangeAction::PreserveCopy });
    prompt.answers.push_back (PromptAnswer { L"Discard",    ChangeAction::Discard });

    prompt.imagePath = imagePath;

    return prompt;
}

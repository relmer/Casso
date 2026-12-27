#include "Pch.h"

#include "OnlyInMemoryText.h"
#include "ChangePrompt.h"





////////////////////////////////////////////////////////////////////////////////
//
//  OnlyInMemoryText::FormatSubject
//
//  The disk as the subject of a sentence. A file with another program's version
//  is there too, so the disk in the drive is "your version".
//
////////////////////////////////////////////////////////////////////////////////

std::wstring OnlyInMemoryText::FormatSubject (const std::string & path, MemoryOnly memory)
{
    std::wstring  file = ChangePrompt::GetFileName (path);



    return (memory == MemoryOnly::KeptVersion) ? std::format (L"Your version of \"{}\"", file)
                                               : std::format (L"\"{}\"", file);
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnlyInMemoryText::FormatError
//
////////////////////////////////////////////////////////////////////////////////

std::wstring OnlyInMemoryText::FormatError (HRESULT reason)
{
    return FAILED (reason) ? L"\n\nError: " + ChangePrompt::DescribeError (reason) : std::wstring();
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnlyInMemoryText::FormatNotSaved
//
////////////////////////////////////////////////////////////////////////////////

std::wstring OnlyInMemoryText::FormatNotSaved (const std::string & path, MemoryOnly memory)
{
    return FormatSubject (path, memory) + L" is only in memory and couldn't be saved.";
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnlyInMemoryText::FormatNotEjected
//
////////////////////////////////////////////////////////////////////////////////

std::wstring OnlyInMemoryText::FormatNotEjected (const std::string & path, MemoryOnly memory)
{
    return FormatSubject (path, memory) + L" is only in memory and couldn't be saved, so the disk wasn't ejected.";
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnlyInMemoryText::FormatMachineNotChanged
//
////////////////////////////////////////////////////////////////////////////////

std::wstring OnlyInMemoryText::FormatMachineNotChanged (const std::string & path, MemoryOnly memory)
{
    return FormatSubject (path, memory) + L" is only in memory and couldn't be saved, so the machine wasn't changed.";
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnlyInMemoryText::FormatNotLoaded
//
////////////////////////////////////////////////////////////////////////////////

std::wstring OnlyInMemoryText::FormatNotLoaded (const std::string & path, MemoryOnly memory)
{
    return FormatSubject (path, memory) + L" is only in memory and couldn't be saved, so nothing was loaded.";
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnlyInMemoryText::FormatLost
//
////////////////////////////////////////////////////////////////////////////////

std::wstring OnlyInMemoryText::FormatLost (const std::string & path, MemoryOnly memory)
{
    return FormatSubject (path, memory) + L" was only in memory and couldn't be saved. Casso is closing, so it's lost.";
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnlyInMemoryText::FormatClientSubject
//
//  FormatSubject with the disk's full path, for a debugger client.
//
////////////////////////////////////////////////////////////////////////////////

std::string OnlyInMemoryText::FormatClientSubject (const std::string & path, MemoryOnly memory)
{
    return (memory == MemoryOnly::KeptVersion) ? std::format ("Your version of \"{}\"", path)
                                               : std::format ("\"{}\"", path);
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnlyInMemoryText::FormatDiscardedForClient
//
////////////////////////////////////////////////////////////////////////////////

std::string OnlyInMemoryText::FormatDiscardedForClient (const std::string & path, MemoryOnly memory)
{
    return FormatClientSubject (path, memory) + " was only in memory and wasn't saved.";
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnlyInMemoryText::FormatNotSavedForClient
//
////////////////////////////////////////////////////////////////////////////////

std::string OnlyInMemoryText::FormatNotSavedForClient (const std::string & path, MemoryOnly memory)
{
    return FormatClientSubject (path, memory) + " is only in memory and couldn't be saved.";
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnlyInMemoryText::FormatQuestion
//
////////////////////////////////////////////////////////////////////////////////

std::wstring OnlyInMemoryText::FormatQuestion (
    const std::string  & path,
    int                  drive,
    const std::string  & attemptedPath,
    HRESULT              reason,
    bool                 isEjecting)
{
    std::wstring  message = std::format (L"The disk in drive {}, \"{}\", is only in memory and could not be saved to\n\n{}",
                                         drive + 1, ChangePrompt::GetFileName (path), fs::path (attemptedPath).wstring());



    message += FormatError (reason);
    message += isEjecting ? L"\n\nSave it to another file before ejecting, or eject the disk and discard it."
                          : L"\n\nSave it to another file, or dismiss this message and leave the disk in the drive.";

    return message;
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnlyInMemoryText::FormatNotInserted
//
////////////////////////////////////////////////////////////////////////////////

std::wstring OnlyInMemoryText::FormatNotInserted (
    const std::string  & newPath,
    const std::string  & path,
    int                  drive,
    HRESULT              reason)
{
    return std::format (L"Casso did not insert this disk image:\n\n{}"
                        L"\n\nThe disk already in drive {} is only in memory and could not be saved:\n\n{}{}"
                        L"\n\nThat disk was not removed from the drive.",
                        fs::path (newPath).wstring(), drive + 1, fs::path (path).wstring(), FormatError (reason));
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnlyInMemoryText::FormatNotReadAgain
//
//  For an insert of the file the disk in the drive was read from.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring OnlyInMemoryText::FormatNotReadAgain (
    const std::string  & path,
    int                  drive,
    HRESULT              reason)
{
    return std::format (L"Casso could not save the disk in drive {}, which is only in memory:\n\n{}{}"
                        L"\n\nThe disk was not removed from the drive, and it was not read from its file again.",
                        drive + 1, fs::path (path).wstring(), FormatError (reason));
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnlyInMemoryText::FormatSaved
//
////////////////////////////////////////////////////////////////////////////////

std::wstring OnlyInMemoryText::FormatSaved (const std::string & path, const std::string & copyPath)
{
    return std::format (L"\"{}\" was only in memory. Casso saved it as \"{}\" {}.",
                        ChangePrompt::GetFileName (path), ChangePrompt::GetFileName (copyPath), ChangePrompt::FormatPlace (path, copyPath));
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnlyInMemoryText::FormatMoved
//
////////////////////////////////////////////////////////////////////////////////

std::wstring OnlyInMemoryText::FormatMoved (
    const std::string  & path,
    int                  drive,
    const std::string  & copyPath,
    bool                 isRemounted)
{
    std::wstring  copy    = std::format (L"\"{}\"{}", ChangePrompt::GetFileName (copyPath), ChangePrompt::FormatOtherFolder (path, copyPath));
    std::wstring  outcome = isRemounted ? std::format (L"renamed to {} and remounted in {}", copy, ChangePrompt::DriveLabel (drive))
                                        : std::format (L"saved as {}", copy);



    return std::format (L"\"{}\" was only in memory. Your disk has been {}.", ChangePrompt::GetFileName (path), outcome);
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnlyInMemoryText::FormatReplaced
//
////////////////////////////////////////////////////////////////////////////////

std::wstring OnlyInMemoryText::FormatReplaced (
    const std::string  & path,
    int                  drive,
    const std::string  & copyPath,
    const std::string  & insertedPath,
    MemoryOnly           memory)
{
    std::wstring  file    = ChangePrompt::GetFileName (path);
    std::wstring  message;



    message = (memory == MemoryOnly::KeptVersion)
                  ? std::format (L"Another program changed \"{}\" while it was in drive {}. Casso saved your version to", file, drive + 1)
                  : std::format (L"\"{}\" was only in memory. Casso saved it to", file);

    message += L"\n\n" + fs::path (copyPath).wstring() + L"\n\nand then inserted\n\n" + fs::path (insertedPath).wstring();

    if (memory == MemoryOnly::KeptVersion)
    {
        message += L"\n\nThe original file has the other program's version.";
    }

    return message;
}

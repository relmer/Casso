#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryOnly
//
//  Whether a mounted disk is only in memory, and what is at its file's path.
//
////////////////////////////////////////////////////////////////////////////////

enum class MemoryOnly
{
    //  The disk is in a file, or its guest writes are the only part that isn't.
    No,

    //  The file is gone or can't be read as a disk.
    FileLost,

    //  The file has another program's version, and the guest wrote nothing to
    //  the version in the drive.
    KeptVersion,
};





////////////////////////////////////////////////////////////////////////////////
//
//  OnlyInMemoryText
//
//  Every text for a 5.25-inch disk that is only in memory, at an eject, an
//  insert over it, a machine switch, a state load, or a quit. Pure, with no
//  filesystem access.
//
////////////////////////////////////////////////////////////////////////////////

class OnlyInMemoryText
{
public:
    //  The notices after a save that failed.
    static std::wstring  FormatNotSaved          (const std::string & path, MemoryOnly memory);
    static std::wstring  FormatNotEjected        (const std::string & path, MemoryOnly memory);
    static std::wstring  FormatMachineNotChanged (const std::string & path, MemoryOnly memory);
    static std::wstring  FormatNotLoaded         (const std::string & path, MemoryOnly memory);
    static std::wstring  FormatLost              (const std::string & path, MemoryOnly memory);

    //  The same for a debugger client's reply as Casso closes, with the disk's
    //  full path. The first is for a client that chose not to save the disk.
    static std::string   FormatDiscardedForClient (const std::string & path, MemoryOnly memory);
    static std::string   FormatNotSavedForClient  (const std::string & path, MemoryOnly memory);

    //  The message of the question with "Save as..." after a save that failed.
    static std::wstring  FormatQuestion          (const std::string & path, int drive, const std::string & attemptedPath,
                                                  HRESULT reason, bool isEjecting);

    //  The report of an insert that was declined. `newPath` is the disk that
    //  wasn't inserted, and `reason` is S_OK when there is no error to report.
    static std::wstring  FormatNotInserted       (const std::string & newPath, const std::string & path, int drive, HRESULT reason);
    static std::wstring  FormatNotReadAgain      (const std::string & path, int drive, HRESULT reason);

    //  The notice and the reports after a save to a new file.
    static std::wstring  FormatSaved             (const std::string & path, const std::string & copyPath);
    static std::wstring  FormatMoved             (const std::string & path, int drive, const std::string & copyPath, bool isRemounted);
    static std::wstring  FormatReplaced          (const std::string & path, int drive, const std::string & copyPath,
                                                  const std::string & insertedPath, MemoryOnly memory);

private:
    static std::wstring  FormatSubject           (const std::string & path, MemoryOnly memory);
    static std::string   FormatClientSubject     (const std::string & path, MemoryOnly memory);
    static std::wstring  FormatError             (HRESULT reason);
};

#pragma once

#include "Pch.h"

#include "Config/IFileSystem.h"
#include "Core/JsonValue.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DiagnosticStatus
//
//  The status byte of a module's results header. Failed is not sent by an
//  Apple: the PC ends a run with it when the run could not finish, as when the
//  link failed.
//
////////////////////////////////////////////////////////////////////////////////

enum class DiagnosticStatus : Byte
{
    Running        = 0,
    Complete       = 1,
    Canceled       = 2,
    WriteProtected = 3,
    NoDisk         = 4,
    NoDrive        = 5,
    Failed         = 6
};





////////////////////////////////////////////////////////////////////////////////
//
//  DriveController, DriveMedium
//
////////////////////////////////////////////////////////////////////////////////

enum class DriveController : Byte
{
    DiskII,
    Iwm
};



enum class DriveMedium : Byte
{
    Disk525
};





////////////////////////////////////////////////////////////////////////////////
//
//  DriveUnderTest
//
//  The drive a test ran on, from the drive map in the Apple's Ready reply.
//
////////////////////////////////////////////////////////////////////////////////

struct DriveUnderTest
{
    static constexpr Byte  kMinSlot  = 1;
    static constexpr Byte  kMaxSlot  = 7;
    static constexpr Byte  kMinDrive = 1;
    static constexpr Byte  kMaxDrive = 2;

    Byte             slot       = kMinSlot;
    Byte             drive      = kMinDrive;
    DriveController  controller = DriveController::DiskII;
    DriveMedium      medium     = DriveMedium::Disk525;

    HRESULT  Validate () const;

    static const char  * GetControllerName  (DriveController controller);
    static const char  * GetMediumName      (DriveMedium medium);
    static bool          TryParseController (const std::string & name, DriveController & outController);
    static bool          TryParseMedium     (const std::string & name, DriveMedium & outMedium);
};





////////////////////////////////////////////////////////////////////////////////
//
//  DiagnosticReport
//
//  What one run of a diagnostic produced. The test's own data is the raw
//  bytes after the results header, which the test's decoder interprets.
//  Saved as JSON in a file with the .cassodiag extension.
//
////////////////////////////////////////////////////////////////////////////////

class DiagnosticReport
{
public:
    static constexpr int            kVersion   = 1;
    static constexpr const char *   kExtension = ".cassodiag";

    Byte                testId    = 0;
    std::string         timestamp;                   // ISO 8601 UTC, YYYY-MM-DDTHH:MM:SSZ
    DriveUnderTest      drive;
    DiagnosticStatus    status    = DiagnosticStatus::Running;
    std::string         summary;
    std::vector<Byte>   results;

    HRESULT  Validate () const;
    HRESULT  ToText   (std::string & outText) const;
    HRESULT  FromText (const std::string & text);
    HRESULT  Save     (IFileSystem & fs, const std::wstring & path) const;
    HRESULT  Load     (IFileSystem & fs, const std::wstring & path);

    static bool  IsValidTimestamp (const std::string & text);

private:
    static constexpr HRESULT  kBadFile = HRESULT_FROM_WIN32 (ERROR_INVALID_DATA);

    static std::string  ToHex      (const std::vector<Byte> & bytes);
    static bool         TryFromHex (const std::string & text, std::vector<Byte> & outBytes);
    static bool         TryGetByte (const JsonValue & object, const std::string & key, Byte & outValue);
};

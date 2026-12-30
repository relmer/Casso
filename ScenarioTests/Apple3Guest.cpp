#include "Pch.h"

#include "Apple3Guest.h"

#include "Core/StateReader.h"
#include "Core/StateWriter.h"
#include "Core/TextEncoding.h"
#include "Devices/Disk/FilePath.h"
#include "EmuTests/GuestSession.h"
#include "HResultAssert.h"
#include "Machines/Apple2/Common/Denibblizer.h"
#include "Machines/Apple2/Common/ProDosSkeleton.h"
#include "Machines/Apple2/Common/ProDosVolume.h"
#include "Machines/Apple3/Apple3System.h"
#include "Machines/Apple3/Apple3TextCells.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  Apple3Guest::GetScreenText
//
//  The screen as text: 80 columns when the 80-column switch is set, 40
//  otherwise, one line per row, with control codes as spaces.
//
////////////////////////////////////////////////////////////////////////////////

std::string Apple3Guest::GetScreenText (TestMachine & machine)
{
    Apple3System  & system  = *machine.GetApple3();
    bool            is80    = system.GetVideo().Is80Columns();
    int             columns = is80 ? Apple3TextCells::kColumns * 2 : Apple3TextCells::kColumns;
    std::string     text;



    for (int row = 0; row < Apple3TextCells::kRows; row++)
    {
        for (int column = 0; column < columns; column++)
        {
            Word  page = (!is80 || column % 2 == 0) ? Apple3TextCells::kPage1 : Apple3TextCells::kPage2;
            Word  cell = (Word) (Apple3TextCells::GetRowAddress (row, page) + (is80 ? column / 2 : column));
            Byte  c    = (Byte) (system.GetMmu().PeekSystem (cell) & 0x7F);



            text += (c >= 0x20 && c < 0x7F) ? (char) c : ' ';
        }

        text += '\n';
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Apple3Guest::GetScreenLine
//
//  The screen on one line, and with each run of spaces as one, so a failure
//  message has the whole screen.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring Apple3Guest::GetScreenLine (TestMachine & machine)
{
    std::string  text = GetScreenText (machine);



    text = std::regex_replace (text, std::regex (" +"), " ");
    std::replace (text.begin(), text.end(), '\n', '|');

    return TextEncoding::Utf8ToWide (text);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Apple3Guest::RunUntilScreenHas
//
//  Runs a tenth of a second at a time until the text is on the screen.
//
////////////////////////////////////////////////////////////////////////////////

bool Apple3Guest::RunUntilScreenHas (TestMachine & machine, const std::string & text, int seconds)
{
    constexpr int  kPollsPerSecond = 10;
    bool           isFound         = false;



    for (int poll = 0; poll < seconds * kPollsPerSecond && !isFound; poll++)
    {
        machine.GetRunner().RunCycles (kTicksPerSecond / kPollsPerSecond);
        isFound = GetScreenText (machine).find (text) != std::string::npos;
    }

    return isFound;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Apple3Guest::RequireScreen
//
//  As above, and the test fails with the whole screen when the text doesn't
//  appear.
//
////////////////////////////////////////////////////////////////////////////////

void Apple3Guest::RequireScreen (TestMachine & machine, const std::string & text, int seconds)
{
    bool  isFound = RunUntilScreenHas (machine, text, seconds);



    Assert::IsTrue (isFound, (TextEncoding::Utf8ToWide ("\"" + text + "\" is not on the screen: ") + GetScreenLine (machine)).c_str());
}





////////////////////////////////////////////////////////////////////////////////
//
//  Apple3Guest::RequireRowIsUsed
//
//  Runs until a row of the screen has text, as a prompt's default answer.
//
////////////////////////////////////////////////////////////////////////////////

void Apple3Guest::RequireRowIsUsed (TestMachine & machine, int row, int seconds)
{
    constexpr int  kPollsPerSecond = 10;
    bool           isUsed          = false;



    for (int poll = 0; poll < seconds * kPollsPerSecond && !isUsed; poll++)
    {
        std::string  screen;
        size_t       length = 0;



        machine.GetRunner().RunCycles (kTicksPerSecond / kPollsPerSecond);

        screen = GetScreenText (machine);
        length = screen.find ('\n');
        isUsed = screen.substr (row * (length + 1), length).find_first_not_of (' ') != std::string::npos;
    }

    Assert::IsTrue (isUsed, GetScreenLine (machine).c_str());
}





////////////////////////////////////////////////////////////////////////////////
//
//  Apple3Guest::Type
//
//  Types each character once the program has taken the one before.
//
////////////////////////////////////////////////////////////////////////////////

void Apple3Guest::Type (TestMachine & machine, const std::string & text)
{
    Apple3Keyboard  & keyboard = machine.GetApple3()->GetKeyboard();



    for (char c : text)
    {
        for (int wait = 0; wait < 100 && !keyboard.IsStrobeClear(); wait++)
        {
            machine.GetRunner().RunCycles (kTicksPerSecond / 100);
        }

        keyboard.PressKey ((Byte) c);
        machine.GetRunner().RunCycles (kTicksPerSecond / 50);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Apple3Guest::PressSpecial
//
////////////////////////////////////////////////////////////////////////////////

void Apple3Guest::PressSpecial (TestMachine & machine, AppleSpecialKey key)
{
    machine.GetApple3()->GetKeyboard().PressSpecialKey (key);
    machine.GetRunner().RunCycles (kTicksPerSecond / 2);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Apple3Guest::RunCommand
//
//  Types a command and runs until Business BASIC's prompt is back on the
//  last line that has text.
//
////////////////////////////////////////////////////////////////////////////////

void Apple3Guest::RunCommand (TestMachine & machine, const std::string & command, int seconds)
{
    bool  isBack = false;



    Type (machine, command + "\r");

    for (int tenth = 0; tenth < seconds * 10 && !isBack; tenth++)
    {
        std::string  screen = GetScreenText (machine);
        size_t       last   = screen.find_last_not_of (" \n");
        size_t       start  = (last == std::string::npos) ? 0 : screen.rfind ('\n', last);



        machine.GetRunner().RunCycles (kTicksPerSecond / 10);
        isBack = last != std::string::npos && screen.substr (start + 1, last - start) == ")";
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Apple3Guest::MountBytes
//
//  A disk the guest changes is written nowhere: its name is a relative path,
//  which would be a file in the test host's folder.
//
////////////////////////////////////////////////////////////////////////////////

void Apple3Guest::MountBytes (
    TestMachine              & machine,
    int                        drive,
    const std::string        & name,
    DiskFormat                 format,
    const std::vector<Byte>  & bytes)
{
    HRESULT  hr = S_OK;



    machine.GetDiskStore().SetFlushSink ([] (const std::string &, const std::vector<Byte> &) { return S_OK; });

    hr = machine.GetDiskStore().MountFromBytes (kDiskSlot, drive, name, format, bytes);
    AssertSucceeded (hr, L"the disk mounts");
    machine.GetStorage().ConnectDiskToController (kDiskSlot, drive);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Apple3Guest::GetDiskBytes
//
//  The disk in a drive as the 140K sector image.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<Byte> Apple3Guest::GetDiskBytes (TestMachine & machine, int drive)
{
    std::vector<Byte>  bytes;
    HRESULT            hr    = Denibblizer::Denibblize (*machine.GetDiskStore().GetImage (kDiskSlot, drive), DiskFormat::Dsk, bytes);



    AssertSucceeded (hr, L"the disk's sectors are read");
    return bytes;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Apple3Guest::MakeBlankVolume
//
//  A blank SOS volume, which has the ProDOS volume format.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<Byte> Apple3Guest::MakeBlankVolume (const std::string & name)
{
    std::vector<Byte>  bytes (kDiskBytes);
    HRESULT            hr = ProDosSkeleton::Write (bytes, name);



    AssertSucceeded (hr, L"the blank volume is built");
    return bytes;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Apple3Guest::MakeBasicWithNoStartup
//
//  The Business BASIC disk without HELLO, its startup program, which takes
//  as long to list the disk as SOS and BASIC take to load.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<Byte> Apple3Guest::MakeBasicWithNoStartup()
{
    return RemoveFile (GuestSession::RequireRepoImage (kpszBusinessBasic), "HELLO");
}





////////////////////////////////////////////////////////////////////////////////
//
//  Apple3Guest::RemoveFile
//
//  The disk without one of its files, which can be locked.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<Byte> Apple3Guest::RemoveFile (const std::vector<Byte> & disk, const std::string & name)
{
    constexpr Byte     kUnlocked = 0xC3;
    std::vector<Byte>  unlocked;
    std::vector<Byte>  deleted;
    FilePath           path      = FilePath::Parse (name);
    FileAttributes     attributes;
    HRESULT            hr        = S_OK;



    attributes.access    = kUnlocked;
    attributes.hasAccess = true;

    hr = ProDosVolume (disk).SetAttributes (path, attributes, unlocked);
    AssertSucceeded (hr, L"the file is unlocked");

    hr = ProDosVolume (unlocked).Delete (path, deleted);
    AssertSucceeded (hr, L"the file is deleted");

    return deleted;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Apple3Guest::MakeBoot
//
//  Starts a machine from the disk and runs it until its prompt is on the
//  screen.
//
////////////////////////////////////////////////////////////////////////////////

Apple3Guest::Boot Apple3Guest::MakeBoot (
    const Configure          & configure,
    const std::vector<Byte>  & disk,
    const std::string        & prompt)
{
    TestMachine  machine ("Apple3", TestMachine::Video::Timed, configure);
    StateWriter  writer;
    HRESULT      hr = S_OK;



    MountBytes    (machine, kDrive1, "boot.dsk", DiskFormat::Dsk, disk);
    RequireScreen (machine, prompt);

    hr = machine.GetStateStream().SaveState (writer);
    AssertSucceeded (hr, L"the booted machine's state is saved");

    return Boot { disk, writer.GetBytes() };
}





////////////////////////////////////////////////////////////////////////////////
//
//  Apple3Guest::LoadBoot
//
//  Brings a new machine to the prompt. It has video timing and the
//  configuration that was passed to MakeBoot. Disks for the other drives are
//  mounted afterward.
//
////////////////////////////////////////////////////////////////////////////////

void Apple3Guest::LoadBoot (TestMachine & machine, const Boot & boot)
{
    StateReader  reader (boot.state);
    HRESULT      hr = S_OK;



    MountBytes (machine, kDrive1, "boot.dsk", DiskFormat::Dsk, boot.disk);

    hr = machine.GetStateStream().LoadStateOverMountedMedia (reader);
    AssertSucceeded (hr, L"the booted machine's state is loaded");
}

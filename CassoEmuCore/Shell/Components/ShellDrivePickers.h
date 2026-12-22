#pragma once

#include "Pch.h"

#include "CassoExplorer/Picker/PickerShellRoots.h"
#include "Shell/DrivePickers.h"
#include "Ui/Scene/DeskDrivePlan.h"

class EmulatorShell;





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDrivePickers
//
//  The emulator's drive pickers: Casso Explorer windows in picker mode,
//  one for each drive that was clicked, run by the emulator's message loop.
//  A pick is inserted in the drive the picker was opened for: mounted in a
//  floppy drive, loaded in the recorder, or staged for a hard disk.
//
//  The pickers close on a machine switch and when the emulator's window
//  closes, since their drives may be gone after either.
//
////////////////////////////////////////////////////////////////////////////////

class ShellDrivePickers : public IDrivePickerFactory
{
public:
    explicit ShellDrivePickers (EmulatorShell & shell);
    ~ShellDrivePickers() override;

    //  A Disk II drive in slot 6, by its index.
    void  OpenForDiskII    (int drive);
    void  OpenForDeskDrive (const DeskDrive & drive);
    void  OpenForRecorder  ();

    void  CloseAll         ()                             { m_pickers.CloseAll(); }
    void  Close            (const DriveAddress & address) { m_pickers.Close (address); }

    //  Called by the message loop between messages.
    void  ReleaseClosed    ()                             { m_pickers.ReleaseClosed(); }

    //  Whether a message is for a picker, which the emulator's accelerators
    //  are not applied to.
    bool  IsPickerWindow   (HWND hwnd) const              { return m_pickers.IsPickerWindow (hwnd); }

    DrivePickers &  GetPickers () { return m_pickers; }

    //  Reads the shell's roots for the first picker's tree, in the
    //  background, once the emulator's window is up.
    void  ReadShellRootsAhead ()                          { m_shellRoots.Refresh(); }

    //  A modal picker over owner for a caller that waits for a path. The
    //  emulator's frames are drawn while it is open.
    HRESULT  RunModal (HWND owner, PickerRequest request, PickerOutcome & outOutcome);

    //  IDrivePickerFactory
    std::unique_ptr<IDrivePicker>  OpenPicker (PickerRequest request, bool cascade, std::function<void ()> onClosed) override;

    static constexpr const wchar_t *  kRecorderLabel = L"Cassette recorder";

    //  The segments of a new Sider image's Partitions choice.
    static constexpr int  kDefaultPartitions = 0;
    static constexpr int  kCustomPartitions  = 1;

private:
    DrivePickers::Hooks  MakeHooks           ();
    bool                 Insert              (const PickerDrive & drive, const std::wstring & path, std::wstring & outError);
    std::string          GetHardDiskDevice   (const DriveAddress & address) const;
    bool                 CreateBlankSider    (const PickerDrive & drive, const std::string & device, std::wstring & outPath);
    bool                 StartSiderInstaller (const PickerDrive & drive, const std::string & device, const std::wstring & imagePath);
    HRESULT              BuildDefaultSider   (const std::string & device, std::vector<Byte> & outImage, std::wstring & outError);

    std::unique_ptr<class ExplorerPickerHost>  MakeHost (PickerRequest request, HWND owner, bool cascade);

    EmulatorShell     & m_shell;
    PickerShellRoots    m_shellRoots;
    DrivePickers        m_pickers;
};

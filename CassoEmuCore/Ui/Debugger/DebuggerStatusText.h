#pragma once

#include "Pch.h"
#include "Debugger/Reverse/HistoryStatus.h"
#include "Ui/Debugger/DebuggerViewState.h"
#include "Ui/UiCommandTypes.h"

struct ReplayControl;
struct ReplayProgress;





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerStatusText
//
//  What the debugger window's status bar shows, worked out from the history
//  status the CPU thread published and the window's own text zoom: the zoom
//  as a percentage, when history began and how much of its budget is left,
//  with the color its bar takes, or once full, where history begins, and a
//  note while a replay is running to reach a point in history.
//
////////////////////////////////////////////////////////////////////////////////

class DebuggerStatusText
{
public:
    //  The meter's colors while empty and while full. They are fixed rather
    //  than the theme's: a full budget is not a fault, since history simply
    //  reuses its oldest snapshots, so the meter never turns a warning color.
    static constexpr uint32_t  kEmptyArgb       = 0xFF3FB950u;
    static constexpr uint32_t  kFullArgb        = 0xFF388BFDu;
    static constexpr double    kCyclesPerSecond = HistoryStatus::kCyclesPerSecond;
    static constexpr float     kPercent         = 100.0f;

    //  How long a replay runs before the note adds its progress.
    static constexpr uint64_t  kProgressDelayMs = 200;

    static std::wstring  GetZoomText     (float zoom);

    //  The source cursor's line and column, empty with none.
    static std::wstring  GetCursorText   (std::optional<std::pair<int, int>> cursor);
    static std::wstring  GetZoomResetTip ();

    //  What a step goes by, on the status bar and on the Debug menu.
    static std::wstring     GetStepText     (StepUnit unit);
    static const wchar_t  * GetStepUnitName (StepUnit unit);

    //  The emulator's speed as its menu writes it: 1x, 2x or Maximum.
    static std::wstring  GetSpeedText    (SpeedMode speed);

    //  Where the beam is: "Scanline:cycle 192:1 ($0C0:01)", the place in
    //  decimal and then in hex as VIDEOINFO gives it, or empty with no beam.
    static std::wstring  GetBeamText     (const std::optional<DebuggerViewSnapshot::BeamState> & beam, bool isPaused);

    //  The current processor, "Z80", empty on a machine with no Z80. The tip
    //  adds the processor that runs next, where that is the other one.
    static std::wstring  GetProcessorText (const DebuggerViewSnapshot & snapshot);
    static std::wstring  GetProcessorTip  (const DebuggerViewSnapshot & snapshot);

    //  How far the history section fills: the fraction of the budget history
    //  holds, or -1 for no fill while not recording or once the oldest
    //  history is being dropped.
    static float         GetHistoryFill  (const HistoryStatus & status);

    //  The fill's color at a fraction: kEmptyArgb while empty, blending
    //  evenly to kFullArgb when full.
    static uint32_t      GetBudgetColor  (float fill);

    //  "History off" while not recording; "Wayback Machine starts at 10:12:43 AM, buffer
    //  remaining 37%" while the budget fills; once full, where history
    //  begins: "History begins at 7:15:33 AM (Power + 6:48.1, cycle
    //  416,512,334)".
    static std::wstring  GetHistoryText  (const HistoryStatus & status) { return GetHistoryText (status, LOCALE_NAME_USER_DEFAULT); }
    static std::wstring  GetHistoryText  (const HistoryStatus & status, LPCWSTR locale);
    //  Every text the history item can show at its longest, in the locale:
    //  the widest of them is the width the item needs.
    static std::vector<std::wstring>  GetHistoryFitTexts (LPCWSTR locale);

    static std::wstring  GetReplayText   (bool isReplaying);
    static std::wstring  GetReplayText   (const ReplayProgress & progress);

    //  The same, or the run's notice while nothing is replaying, else why
    //  the machine stopped.
    static std::wstring  GetReplayText   (const ReplayProgress & progress, const std::string & runNotice);
    static std::wstring  GetReplayText   (const ReplayProgress & progress, const std::string & runNotice, const std::wstring & stopText);

    //  Why the machine stopped, as "Stopped: Breakpoint #1 at $228F" or
    //  "Paused at $0300", for a stop the user didn't ask for one instruction
    //  at a time; empty after a step, a run to a line, or a budget.
    static std::wstring  GetStopText     (StopReason reason, const std::string & describe);

    //  Emulated time for a cycle count: seconds to a tenth under a minute,
    //  then minutes and seconds, then hours, minutes and seconds, with the
    //  locale's decimal separator.
    static std::wstring  FormatTime      (uint64_t cycles) { return FormatTime (cycles, LOCALE_NAME_USER_DEFAULT); }
    static std::wstring  FormatTime      (uint64_t cycles, LPCWSTR locale);

    //  A local time of day in the locale's own time format, with seconds.
    static std::wstring  FormatClock     (const SYSTEMTIME & localTime, LPCWSTR locale);

    //  A host time, a UTC FILETIME, as the locale's local time of day; empty
    //  for 0.
    static std::wstring  FormatWallClock (uint64_t wallTime, LPCWSTR locale);

    //  "(Power + 6:48.1)": the emulated time since power-on.
    static std::wstring  GetPowerText    (uint64_t cycle, LPCWSTR locale);

    //  " [Replaying @ 7:15:33 AM]" for the main window's caption, or the
    //  emulated time without a host time.
    static std::wstring  GetReplayCaption (uint64_t wallTime, uint64_t cycle, LPCWSTR locale);

    //  A count with the locale's digit grouping and no decimals; with no
    //  locale, the user's.
    static std::wstring  FormatCount     (uint64_t count, LPCWSTR locale);
    static std::wstring  FormatCount     (uint64_t count) { return FormatCount (count, LOCALE_NAME_USER_DEFAULT); }

private:
    static constexpr size_t  kMaxFormattedChars = 80;
    static constexpr size_t  kMaxSeparator      = 8;

    static std::wstring  FormatTenths    (uint64_t whole, uint64_t tenth, LPCWSTR locale);
    static std::wstring  GetBeginClock   (const HistoryStatus & status, LPCWSTR locale);
};

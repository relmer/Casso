#include "Pch.h"

#include "Shell/ShellDebuggerPrefs.h"

#include "Config/WindowPlacementProfile.h"
#include "Core/WalkthroughOptOut.h"
#include "Debugger/Source/SourcePathList.h"
#include "Debugger/Source/SourceService.h"
#include "resource.h"
#include "Shell/CpuCommandDispatcher.h"
#include "Shell/CpuManager.h"
#include "Shell/IDebuggerHost.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDebuggerPrefs::GetDebuggerKeyScheme
//
////////////////////////////////////////////////////////////////////////////////

std::string ShellDebuggerPrefs::GetDebuggerKeyScheme()
{
    return m_settings.keyScheme;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDebuggerPrefs::SetDebuggerKeyScheme
//
////////////////////////////////////////////////////////////////////////////////

void ShellDebuggerPrefs::SetDebuggerKeyScheme (const std::string & name)
{
    m_settings.keyScheme = name;
    m_host.SaveSettings();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDebuggerPrefs::GetDebuggerTheme
//
////////////////////////////////////////////////////////////////////////////////

std::string ShellDebuggerPrefs::GetDebuggerTheme()
{
    return m_settings.theme;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDebuggerPrefs::SetDebuggerTheme
//
////////////////////////////////////////////////////////////////////////////////

void ShellDebuggerPrefs::SetDebuggerTheme (const std::string & name)
{
    m_settings.theme = name;
    m_host.SaveSettings();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDebuggerPrefs::GetReverseOptions
//
////////////////////////////////////////////////////////////////////////////////

ReverseOptions ShellDebuggerPrefs::GetReverseOptions()
{
    ReverseOptions  options;



    options.isRecording = m_settings.reverseRecording;
    options.budgetMb    = m_settings.reverseBudgetMb;
    return options;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDebuggerPrefs::SetReverseOptions
//
//  Saved, and posted to the CPU thread, which owns the reverse host and
//  applies them at once.
//
////////////////////////////////////////////////////////////////////////////////

void ShellDebuggerPrefs::SetReverseOptions (const ReverseOptions & options)
{
    m_settings.reverseRecording = options.isRecording;
    m_settings.reverseBudgetMb  = options.budgetMb;
    m_host.SaveSettings();

    m_cpuManager.PostCommand (IDM_DEBUG_REVERSE_OPTIONS, [options] (IDebugCommandTarget & target) { target.ApplyReverseOptions (options.isRecording, options.budgetMb); });
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDebuggerPrefs::GetDebuggerLayout
//
////////////////////////////////////////////////////////////////////////////////

std::string ShellDebuggerPrefs::GetDebuggerLayout()
{
    return m_settings.layout;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDebuggerPrefs::SetDebuggerLayout
//
////////////////////////////////////////////////////////////////////////////////

void ShellDebuggerPrefs::SetDebuggerLayout (const std::string & text)
{
    if (m_settings.layout == text)
    {
        return;
    }

    {
        std::lock_guard<std::mutex>  lock (m_projectMutex);



        m_settings.layout = text;
    }

    m_host.SaveSettings();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDebuggerPrefs::GetDebuggerClosedPanes
//
////////////////////////////////////////////////////////////////////////////////

std::string ShellDebuggerPrefs::GetDebuggerClosedPanes()
{
    return m_settings.closedPanes;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDebuggerPrefs::SetDebuggerClosedPanes
//
////////////////////////////////////////////////////////////////////////////////

void ShellDebuggerPrefs::SetDebuggerClosedPanes (const std::string & text)
{
    if (m_settings.closedPanes == text)
    {
        return;
    }

    {
        std::lock_guard<std::mutex>  lock (m_projectMutex);



        m_settings.closedPanes = text;
    }

    m_host.SaveSettings();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDebuggerPrefs::GetDebuggerCommandBarDock
//
////////////////////////////////////////////////////////////////////////////////

std::string ShellDebuggerPrefs::GetDebuggerCommandBarDock()
{
    return m_settings.commandBarDock;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDebuggerPrefs::SetDebuggerCommandBarDock
//
////////////////////////////////////////////////////////////////////////////////

void ShellDebuggerPrefs::SetDebuggerCommandBarDock (const std::string & text)
{
    if (m_settings.commandBarDock == text)
    {
        return;
    }

    {
        std::lock_guard<std::mutex>  lock (m_projectMutex);



        m_settings.commandBarDock = text;
    }

    m_host.SaveSettings();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDebuggerPrefs::GetDebuggerTimelineDock
//
////////////////////////////////////////////////////////////////////////////////

std::string ShellDebuggerPrefs::GetDebuggerTimelineDock()
{
    return m_settings.timelineDock;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDebuggerPrefs::SetDebuggerTimelineDock
//
////////////////////////////////////////////////////////////////////////////////

void ShellDebuggerPrefs::SetDebuggerTimelineDock (const std::string & text)
{
    if (m_settings.timelineDock == text)
    {
        return;
    }

    {
        std::lock_guard<std::mutex>  lock (m_projectMutex);



        m_settings.timelineDock = text;
    }

    m_host.SaveSettings();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDebuggerPrefs::GetDebuggerFocusedPane
//
////////////////////////////////////////////////////////////////////////////////

std::string ShellDebuggerPrefs::GetDebuggerFocusedPane()
{
    return m_settings.focusedPane;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDebuggerPrefs::SetDebuggerFocusedPane
//
////////////////////////////////////////////////////////////////////////////////

void ShellDebuggerPrefs::SetDebuggerFocusedPane (const std::string & text)
{
    if (m_settings.focusedPane == text)
    {
        return;
    }

    {
        std::lock_guard<std::mutex>  lock (m_projectMutex);



        m_settings.focusedPane = text;
    }

    m_host.SaveSettings();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDebuggerPrefs::IsDebuggerEchoingActions
//
////////////////////////////////////////////////////////////////////////////////

bool ShellDebuggerPrefs::IsDebuggerEchoingActions()
{
    return m_settings.echoActions;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDebuggerPrefs::SetDebuggerEchoingActions
//
////////////////////////////////////////////////////////////////////////////////

void ShellDebuggerPrefs::SetDebuggerEchoingActions (bool isEchoing)
{
    if (m_settings.echoActions == isEchoing)
    {
        return;
    }

    {
        std::lock_guard<std::mutex>  lock (m_projectMutex);

        m_settings.echoActions = isEchoing;
    }

    m_host.SaveSettings();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDebuggerPrefs::IsDebuggerLinkingToFileExplorer
//
////////////////////////////////////////////////////////////////////////////////

bool ShellDebuggerPrefs::IsDebuggerLinkingToFileExplorer()
{
    return m_settings.linksInFileExplorer;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDebuggerPrefs::SetDebuggerLinkingToFileExplorer
//
////////////////////////////////////////////////////////////////////////////////

void ShellDebuggerPrefs::SetDebuggerLinkingToFileExplorer (bool isFileExplorer)
{
    if (m_settings.linksInFileExplorer == isFileExplorer)
    {
        return;
    }

    {
        std::lock_guard<std::mutex>  lock (m_projectMutex);

        m_settings.linksInFileExplorer = isFileExplorer;
    }

    m_host.SaveSettings();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDebuggerPrefs::IsDebuggerSkipNoticeShown
//
////////////////////////////////////////////////////////////////////////////////

bool ShellDebuggerPrefs::IsDebuggerSkipNoticeShown()
{
    return m_settings.skipNoticeShown;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDebuggerPrefs::SetDebuggerSkipNoticeShown
//
////////////////////////////////////////////////////////////////////////////////

void ShellDebuggerPrefs::SetDebuggerSkipNoticeShown (bool isShown)
{
    if (m_settings.skipNoticeShown == isShown)
    {
        return;
    }

    m_settings.skipNoticeShown = isShown;
    m_host.SaveSettings();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDebuggerPrefs::IsCc65NoticeHidden
//
////////////////////////////////////////////////////////////////////////////////

bool ShellDebuggerPrefs::IsCc65NoticeHidden()
{
    return m_settings.isCc65NoticeHidden;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDebuggerPrefs::SetCc65NoticeHidden
//
////////////////////////////////////////////////////////////////////////////////

void ShellDebuggerPrefs::SetCc65NoticeHidden (bool isHidden)
{
    if (m_settings.isCc65NoticeHidden == isHidden)
    {
        return;
    }

    m_settings.isCc65NoticeHidden = isHidden;
    m_host.SaveSettings();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDebuggerPrefs::HasCc65NoticeBeenShown
//
////////////////////////////////////////////////////////////////////////////////

bool ShellDebuggerPrefs::HasCc65NoticeBeenShown (const std::string & fullPath)
{
    return std::ranges::find (m_settings.cc65NoticeShownPaths, fullPath) != m_settings.cc65NoticeShownPaths.end();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDebuggerPrefs::AddCc65NoticeShownPath
//
////////////////////////////////////////////////////////////////////////////////

void ShellDebuggerPrefs::AddCc65NoticeShownPath (const std::string & fullPath)
{
    if (HasCc65NoticeBeenShown (fullPath))
    {
        return;
    }

    m_settings.cc65NoticeShownPaths.push_back (fullPath);
    m_host.SaveSettings();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDebuggerPrefs::ClearCc65NoticeShownPaths
//
////////////////////////////////////////////////////////////////////////////////

void ShellDebuggerPrefs::ClearCc65NoticeShownPaths()
{
    if (m_settings.cc65NoticeShownPaths.empty())
    {
        return;
    }

    m_settings.cc65NoticeShownPaths.clear();
    m_host.SaveSettings();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDebuggerPrefs::AreWalkthroughsOff
//
////////////////////////////////////////////////////////////////////////////////

bool ShellDebuggerPrefs::AreWalkthroughsOff()
{
    return WalkthroughOptOut::IsSet();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDebuggerPrefs::IsAutoWalkthroughs
//
////////////////////////////////////////////////////////////////////////////////

bool ShellDebuggerPrefs::IsAutoWalkthroughs()
{
    return m_settings.autoWalkthroughs;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDebuggerPrefs::SetAutoWalkthroughs
//
////////////////////////////////////////////////////////////////////////////////

void ShellDebuggerPrefs::SetAutoWalkthroughs (bool isAuto)
{
    if (m_settings.autoWalkthroughs == isAuto)
    {
        return;
    }

    m_settings.autoWalkthroughs = isAuto;
    m_host.SaveSettings();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDebuggerPrefs::IsWalkthroughSeen
//
////////////////////////////////////////////////////////////////////////////////

bool ShellDebuggerPrefs::IsWalkthroughSeen (const std::string & key)
{
    return std::ranges::find (m_settings.walkthroughsSeen, key) != m_settings.walkthroughsSeen.end();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDebuggerPrefs::MarkWalkthroughSeen
//
////////////////////////////////////////////////////////////////////////////////

void ShellDebuggerPrefs::MarkWalkthroughSeen (const std::string & key)
{
    if (IsWalkthroughSeen (key))
    {
        return;
    }

    m_settings.walkthroughsSeen.push_back (key);
    m_host.SaveSettings();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDebuggerPrefs::ClearWalkthroughsSeen
//
////////////////////////////////////////////////////////////////////////////////

void ShellDebuggerPrefs::ClearWalkthroughsSeen()
{
    if (m_settings.walkthroughsSeen.empty())
    {
        return;
    }

    m_settings.walkthroughsSeen.clear();
    m_host.SaveSettings();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDebuggerPrefs::GetDebuggerTextZoomPercent
//
////////////////////////////////////////////////////////////////////////////////

int ShellDebuggerPrefs::GetDebuggerTextZoomPercent()
{
    return m_settings.textZoomPercent;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDebuggerPrefs::SetDebuggerTextZoomPercent
//
////////////////////////////////////////////////////////////////////////////////

void ShellDebuggerPrefs::SetDebuggerTextZoomPercent (int percent)
{
    if (m_settings.textZoomPercent == percent)
    {
        return;
    }

    m_settings.textZoomPercent = percent;
    m_host.SaveSettings();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDebuggerPrefs::GetDebuggerSoftRegisterView
//
////////////////////////////////////////////////////////////////////////////////

int ShellDebuggerPrefs::GetDebuggerSoftRegisterView()
{
    return m_settings.softRegisterView;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDebuggerPrefs::SetDebuggerSoftRegisterView
//
////////////////////////////////////////////////////////////////////////////////

void ShellDebuggerPrefs::SetDebuggerSoftRegisterView (int view)
{
    if (m_settings.softRegisterView == view)
    {
        return;
    }

    m_settings.softRegisterView = view;
    m_host.SaveSettings();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDebuggerPrefs::GetDebuggerDisassemblyOptions
//
////////////////////////////////////////////////////////////////////////////////

std::string ShellDebuggerPrefs::GetDebuggerDisassemblyOptions()
{
    return m_settings.disassemblyOptions;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDebuggerPrefs::SetDebuggerDisassemblyOptions
//
////////////////////////////////////////////////////////////////////////////////

void ShellDebuggerPrefs::SetDebuggerDisassemblyOptions (const std::string & text)
{
    if (m_settings.disassemblyOptions == text)
    {
        return;
    }

    {
        std::lock_guard<std::mutex>  lock (m_projectMutex);



        m_settings.disassemblyOptions = text;
    }

    m_host.SaveSettings();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDebuggerPrefs::GetDebuggerPCodeOptions
//
////////////////////////////////////////////////////////////////////////////////

std::string ShellDebuggerPrefs::GetDebuggerPCodeOptions()
{
    return m_settings.pcodeOptions;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDebuggerPrefs::SetDebuggerPCodeOptions
//
////////////////////////////////////////////////////////////////////////////////

void ShellDebuggerPrefs::SetDebuggerPCodeOptions (const std::string & text)
{
    if (m_settings.pcodeOptions == text)
    {
        return;
    }

    {
        std::lock_guard<std::mutex>  lock (m_projectMutex);



        m_settings.pcodeOptions = text;
    }

    m_host.SaveSettings();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDebuggerPrefs::GetDebuggerHeatMapOptions
//
////////////////////////////////////////////////////////////////////////////////

std::string ShellDebuggerPrefs::GetDebuggerHeatMapOptions()
{
    return m_settings.heatMapOptions;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDebuggerPrefs::SetDebuggerHeatMapOptions
//
//  UI thread. The CPU thread is told every time, since the window sends its
//  options as it opens, when the machine has only the defaults; the setting
//  is saved only when it changed.
//
////////////////////////////////////////////////////////////////////////////////

void ShellDebuggerPrefs::SetDebuggerHeatMapOptions (const HeatMapOptions & options)
{
    std::string  text = options.ToText();



    m_cpuManager.PostCommand (IDM_DEBUG_VIEW, [options] (IDebugCommandTarget & target) { target.SetDebugHeatMapOptions (options); });

    if (m_settings.heatMapOptions == text)
    {
        return;
    }

    {
        std::lock_guard<std::mutex>  lock (m_projectMutex);



        m_settings.heatMapOptions = text;
    }

    m_host.SaveSettings();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDebuggerPrefs::GetDebuggerDiskDrives
//
////////////////////////////////////////////////////////////////////////////////

std::string ShellDebuggerPrefs::GetDebuggerDiskDrives()
{
    return m_settings.diskDrives;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDebuggerPrefs::SetDebuggerDiskDrives
//
//  UI thread; saved only when it changed.
//
////////////////////////////////////////////////////////////////////////////////

void ShellDebuggerPrefs::SetDebuggerDiskDrives (const std::string & text)
{
    if (m_settings.diskDrives == text)
    {
        return;
    }

    {
        std::lock_guard<std::mutex>  lock (m_projectMutex);



        m_settings.diskDrives = text;
    }

    m_host.SaveSettings();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDebuggerPrefs::GetDebuggerProfilerPeriod
//
////////////////////////////////////////////////////////////////////////////////

std::string ShellDebuggerPrefs::GetDebuggerProfilerPeriod()
{
    return m_settings.profilerPeriod;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDebuggerPrefs::SetDebuggerProfilerPeriod
//
//  UI thread; saved only when it changed.
//
////////////////////////////////////////////////////////////////////////////////

void ShellDebuggerPrefs::SetDebuggerProfilerPeriod (const std::string & text)
{
    if (m_settings.profilerPeriod == text)
    {
        return;
    }

    {
        std::lock_guard<std::mutex>  lock (m_projectMutex);



        m_settings.profilerPeriod = text;
    }

    m_host.SaveSettings();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDebuggerPrefs::GetDebuggerHeatMapRanges
//
////////////////////////////////////////////////////////////////////////////////

std::string ShellDebuggerPrefs::GetDebuggerHeatMapRanges()
{
    return m_settings.heatMapRanges;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDebuggerPrefs::SetDebuggerHeatMapRanges
//
//  UI thread. The ranges are the window's alone, read against the symbols
//  each snapshot carries, so the CPU thread is told nothing.
//
////////////////////////////////////////////////////////////////////////////////

void ShellDebuggerPrefs::SetDebuggerHeatMapRanges (const std::string & text)
{
    if (m_settings.heatMapRanges == text)
    {
        return;
    }

    {
        std::lock_guard<std::mutex>  lock (m_projectMutex);



        m_settings.heatMapRanges = text;
    }

    m_host.SaveSettings();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDebuggerPrefs::GetDebuggerOpenViews
//
////////////////////////////////////////////////////////////////////////////////

std::string ShellDebuggerPrefs::GetDebuggerOpenViews()
{
    return m_settings.openViews;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDebuggerPrefs::SetDebuggerOpenViews
//
////////////////////////////////////////////////////////////////////////////////

void ShellDebuggerPrefs::SetDebuggerOpenViews (const std::string & text)
{
    if (m_settings.openViews == text)
    {
        return;
    }

    {
        std::lock_guard<std::mutex>  lock (m_projectMutex);



        m_settings.openViews = text;
    }

    m_host.SaveSettings();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDebuggerPrefs::GetDebuggerPlacementKey
//
//  Saving and restoring must agree on the key. The topology key names the
//  monitor arrangement and nothing else, so the debugger window carries its
//  placement with it across screens.
//
////////////////////////////////////////////////////////////////////////////////

std::string ShellDebuggerPrefs::GetDebuggerPlacementKey() const
{
    return WindowPlacementProfile::BuildTopologyKey();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDebuggerPrefs::TryGetDebuggerPlacement
//
//  Where the debugger window was left on this monitor arrangement. A
//  placement that no longer lands on any monitor is declined, so a window
//  saved on a screen since removed opens at its default place.
//
////////////////////////////////////////////////////////////////////////////////

bool ShellDebuggerPrefs::TryGetDebuggerPlacement (RECT & rectPx)
{
    WindowPlacementProfile::Bounds  bounds;
    WindowPlacementProfile          profile  = m_host.GetWindowPlacements();
    std::string                     key      = GetDebuggerPlacementKey();
    RECT                            saved    = {};



    WindowTrace::Log ("restore.lookup", "debugger", "key=" + key);

    //  THE KEY STANDS FOR THE MONITOR ARRANGEMENT, and an arrangement
    //  differing by a screen not yet attached at startup is a different key
    //  with nothing under it. Rather than open at a default the user never chose,
    //  any placement they made under another arrangement is taken, so long as
    //  it still lands on a screen.
    if (!profile.TryLoad (key, bounds, WindowPlacementProfile::Target::Debugger))
    {
        for (const auto & [otherKey, other] : profile.GetAll (WindowPlacementProfile::Target::Debugger))
        {
            RECT  candidate = RECT { other.x, other.y, other.x + other.w, other.y + other.h };

            if (other.w > 0 && other.h > 0 && DxuiDisplay::Get().MonitorFromRect (&candidate, MONITOR_DEFAULTTONULL) != nullptr)
            {
                WindowTrace::LogRect ("restore.other", "debugger", candidate, "saved under key=" + otherKey);
                rectPx = candidate;
                return true;
            }
        }

        return false;
    }

    saved = RECT { bounds.x, bounds.y, bounds.x + bounds.w, bounds.y + bounds.h };

    if (DxuiDisplay::Get().MonitorFromRect (&saved, MONITOR_DEFAULTTONULL) == nullptr)
    {
        return false;
    }

    rectPx = saved;
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDebuggerPrefs::SetDebuggerPlacement
//
////////////////////////////////////////////////////////////////////////////////

void ShellDebuggerPrefs::SetDebuggerPlacement (const RECT & rectPx)
{
    WindowPlacementProfile          profile = m_host.GetWindowPlacements();
    WindowPlacementProfile::Bounds  bounds;
    std::string                     key     = GetDebuggerPlacementKey();



    bounds.x = rectPx.left;
    bounds.y = rectPx.top;
    bounds.w = (int) (rectPx.right - rectPx.left);
    bounds.h = (int) (rectPx.bottom - rectPx.top);

    WindowTrace::LogRect ("save.prefs", "debugger", rectPx, "key=" + key);
    profile.Save (key, bounds, WindowPlacementProfile::Target::Debugger);
    m_host.SaveSettings();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDebuggerPrefs::FindDebuggerSource
//
//  A folder where a file was found goes into the preferences, so they are
//  saved; the next search, in this session or another, looks there first.
//
////////////////////////////////////////////////////////////////////////////////

SourceLookup ShellDebuggerPrefs::FindDebuggerSource (const DebugSourceFile & record, const std::wstring & debugFilePath,
                                                const std::string & programKey)
{
    SourcePathList  paths   (m_settings);
    SourceService   service (m_host.GetUiFileSystem(), paths);
    SourceLookup    lookup  = service.Find (record, debugFilePath, programKey);



    if (lookup.match == SourceMatch::Exact || lookup.match == SourceMatch::Unverified)
    {
        m_host.SaveSettings();
    }

    return lookup;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDebuggerPrefs::MatchDroppedDebuggerSource
//
////////////////////////////////////////////////////////////////////////////////

SourceLookup ShellDebuggerPrefs::MatchDroppedDebuggerSource (const std::vector<DebugSourceFile> & files, const std::wstring & path,
                                                        const std::string & programKey, int & recordIndex)
{
    SourcePathList  paths   (m_settings);
    SourceService   service (m_host.GetUiFileSystem(), paths);
    SourceLookup    lookup  = service.MatchDropped (files, path, programKey, recordIndex);



    if (recordIndex >= 0)
    {
        m_host.SaveSettings();
    }

    return lookup;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDebuggerPrefs::GetDebuggerEventLogOptions
//
////////////////////////////////////////////////////////////////////////////////

std::string ShellDebuggerPrefs::GetDebuggerEventLogOptions (DebugLogKind kind)
{
    const std::string  * options = m_settings.GetLogOptions ((int) kind);



    return (options != nullptr) ? *options : std::string();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDebuggerPrefs::SetDebuggerEventLogOptions
//
//  Saved only when it changed.
//
////////////////////////////////////////////////////////////////////////////////

void ShellDebuggerPrefs::SetDebuggerEventLogOptions (
    DebugLogKind          kind,
    const std::string   & text)
{
    std::string  * options = m_settings.GetLogOptions ((int) kind);



    if (options == nullptr || *options == text)
    {
        return;
    }

    {
        std::lock_guard<std::mutex>  lock (m_projectMutex);



        *options = text;
    }

    m_host.SaveSettings();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDebuggerPrefs::GetDebuggerWindowState
//
////////////////////////////////////////////////////////////////////////////////

std::string ShellDebuggerPrefs::GetDebuggerWindowState (const std::string & name)
{
    auto  found = m_settings.windowState.find (name);



    return (found != m_settings.windowState.end()) ? found->second : std::string();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellDebuggerPrefs::SetDebuggerWindowState
//
//  Saved only when it changed.
//
////////////////////////////////////////////////////////////////////////////////

void ShellDebuggerPrefs::SetDebuggerWindowState (const std::string & name, const std::string & text)
{
    if (GetDebuggerWindowState (name) == text)
    {
        return;
    }

    {
        std::lock_guard<std::mutex>  lock (m_projectMutex);



        m_settings.windowState[name] = text;
    }

    m_host.SaveSettings();
}

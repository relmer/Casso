#pragma once

#include "Pch.h"

#include "Devices/Disk/Inspector/InspectorSearch.h"
#include "Devices/Disk/Inspector/Repair/DiskRepair.h"
#include "Seams/Win32Clipboard.h"
#include "Ui/Chrome/CassoTheme.h"
#include "Ui/DiskInspector/AnalysisScheduler.h"
#include "Ui/DiskInspector/ComparisonSession.h"
#include "Ui/DiskInspector/FindSession.h"
#include "Ui/DiskInspector/IDiskInspectorHost.h"
#include "Ui/DiskInspector/InspectorView.h"
#include "Ui/DiskInspector/InspectorViewModel.h"
#include "Ui/DiskInspector/PlatterRenderer.h"





class DifferencesView;
class IHostDialogs;
class FilesView;
class FluxView;
class InspectorTableView;
class IssuesView;
class NibblesView;
class PlatterView;
class SectorRowView;
class SectorsView;
class TrackHeaderView;
class TrackStripView;





//  The views the window creates, for the components that act on them.
struct InspectorViews
{
    PlatterView         * platter     = nullptr;
    PlatterView         * platterB    = nullptr;    // the second image's, while comparing
    TrackHeaderView     * header      = nullptr;
    SectorRowView       * sectorRow   = nullptr;
    TrackStripView      * strip       = nullptr;
    TrackStripView      * stripB      = nullptr;
    SectorsView         * sectors     = nullptr;
    NibblesView         * nibbles     = nullptr;
    FluxView            * flux        = nullptr;
    InspectorTableView  * tracks      = nullptr;
    IssuesView          * issues      = nullptr;
    InspectorTableView  * image       = nullptr;
    DifferencesView     * diffs       = nullptr;
    InspectorTableView  * findResults = nullptr;
    FilesView           * files       = nullptr;
};

//  Where the window laid out its areas, in pixels.
struct InspectorLayout
{
    RECT  toolbar       = {};
    RECT  platterArea   = {};
    RECT  platterColumn = {};
    RECT  trackArea     = {};
    RECT  diskContent   = {};
    RECT  stripArea     = {};
};


//  Which view the keys act on: the one pressed last (FR-029, FR-034, FR-043).
enum class KeyTarget
{
    Platter,
    Strip,
    SectorRow,
    SectorData,
    Nibbles,
    FluxTiming,
    Tracks,
    Findings,
    Image,
    FileList,
    Differences,
    FindBar,
    FindResults,
};


//  The track tabs, then the disk tabs, in the tab strip's order.
enum TrackTab
{
    kTabSectorData,
    kTabNibbles,
    kTabFields,
    kTabFluxTiming,
    kTrackTabCount,
};


enum DiskTab
{
    kTabTracks,
    kTabFindings,
    kTabFileMap,
    kTabImage,
    kTabDifferences,
    kTabFindResults,
    kDiskTabCount,
};





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorSession
//
//  The inspector's state that more than one of its components uses: the
//  disk's analysis, the selection and view context, the analysis scheduler,
//  the comparison, find and pending edits, the host and the drive. The
//  window has one, and each component accesses it by reference (FR-162).
//
////////////////////////////////////////////////////////////////////////////////

class InspectorSession
{
public:
    InspectorSession  ();
    InspectorSession  (const InspectorSession &)             = delete;
    InspectorSession & operator= (const InspectorSession &)  = delete;

    std::wstring     GetFileName      () const;
    bool             IsWindowDiskA    () const;

    //  The main platter and its view model: the second image's while it is
    //  the active disk, and otherwise the first image's.
    PlatterView               * GetActivePlatter () const { return (activeDisk == 1 && views.platterB != nullptr) ? views.platterB : views.platter; }
    InspectorViewModel        & GetActiveModel   ()       { return (activeDisk == 1) ? modelB : model; }
    const InspectorViewModel  & GetActiveModel   () const { return (activeDisk == 1) ? modelB : model; }

    bool             IsWriteProtected () const { return context.drive != nullptr && context.drive->writeProtect.Any(); }
    const FileMap  * GetFileMap       () const;
    bool             IsSectorImage    () const;

    using Levels = std::array<std::shared_ptr<const PlatterRenderer::Levels>, DiskImage::kQuarterTrackCount>;

    const DxuiTheme                        * theme             = nullptr;
    IDiskInspectorHost                     * host              = nullptr;
    IHostDialogs                           * dialogs           = nullptr;   // the app's, with Casso's disk image picker, or null for Windows'
    NullDiskInspectorHost                    nullHost;
    int                                      drive             = 0;
    uint64_t                                 pendingRequest    = 0;
    uint64_t                                 requestedMediaId  = UINT64_MAX;
    DiskAnalysis                             analysis;
    InspectorViewModel                       model;
    InspectorViewContext                     context;
    std::unique_ptr<AnalysisScheduler>       scheduler;
    ComparisonSession                        comparison;
    ComparisonSource                         sourceA;
    InspectorViewModel                       modelB;
    InspectorViewContext                     contextB;
    vector<int>                              diffCells;
    Levels                                   levels;
    Levels                                   timingLevels;
    Levels                                   edgeLevels;
    std::set<int>                            changedSlots;
    DxuiDpiScaler                            scaler;
    DxuiDpiScaler                            hostScaler;
    std::shared_ptr<const DriveHeadState>    headState;
    vector<uint64_t>                         writeCounts;
    std::set<int>                            writtenSlots;
    KeyTarget                                keyTarget         = KeyTarget::Platter;
    bool                                     isSteppingHistory = false;
    std::function<void (int)>                activateDisk;              // switches the main platter to an image while comparing, 0 for the first
    InspectorViewModel::View                 pendingView;               // the view Back or Forward puts the active platter at, once the second image follows
    bool                                     hasPendingView    = false;
    Win32Clipboard                           clipboard;
    FindSession                              find;
    FindMarks                                findMarks;
    bool                                     isFindOpen        = false;
    int                                      findImage         = 0;     // the images searched: 0 the first, 1 the second, 2 both
    int                                      activeDisk        = 0;     // the image the main platter shows, 1 for the second while comparing
    uint64_t                                 findImageMedia    = 0;     // the second image's disk when it was searched
    EditController                           edits;
    std::set<int>                            appliedSlots;
    std::wstring                             editNote;
    uint64_t                                 editsBMedia       = 0;   // B's disk when its first pending edit began
    std::wstring                             statusNote;
    bool                                     isDiskGroup       = false;
    int                                      trackTab          = 0;
    int                                      diskTab           = 0;
    bool                                     isTablesDirty     = true;
    bool                                     isLayoutStale     = false;
    int                                      mapIndex          = 0;
    int                                      mapFile           = -1;
    int                                      goToFile          = -1;
    bool                                     is35              = false;
    std::wstring                             openError;
    InspectorViews                           views;
    RepairPlan                               repairPlan;
    InspectorLayout                          layout;
};

#pragma once

#include "Pch.h"

#include "CassoExplorer/CassoExplorerActions.h"
#include "CassoExplorer/Model/FolderWatchPause.h"
#include "Seams/IShellItemVerbs.h"

struct ExplorerContext;





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerClipboard
//
//  The clipboard: cut, copy and paste, on the PC and in disk images and on
//  Apple drives, and copying the selection's paths.
//
////////////////////////////////////////////////////////////////////////////////

class ExplorerClipboard
{
public:
    explicit ExplorerClipboard (ExplorerContext & context);

    void                               PasteHere                  (const std::wstring & folder);
    void                               PasteIntoVolume            ();
    std::wstring                       GetPasteFolder             () const;
    void                               CopyEntriesToClipboard     (HostFileNaming::Style style, bool raw = false);

    //  Cut on an image's or an Apple drive's entries: they go on the
    //  clipboard as Copy puts them, and are deleted once a target reports
    //  the paste, in FinishCut.
    void                               CutEntriesToClipboard      (HostFileNaming::Style style);
    void                               FinishCut                  ();
    void                               CopySelectedPaths          ();

    //  A paste into a PC folder. Its copy runs on a separate thread, so the
    //  window is not blocked, and FinishPaste runs once the copy ends.
    struct PendingPaste
    {
        std::wstring                  folder;
        FolderWatchPause              pause;              // a cut folder can't be moved while a folder inside it is watched
        IShellItemVerbs::PasteResult  pasted;
        HRESULT                       hr     = S_OK;
    };

    void                               FinishPaste                (std::unique_ptr<PendingPaste> pending);

private:
    //  What the last cut takes away once it is pasted, read when it was cut.
    struct CutSource
    {
        bool                              valid   = false;
        bool                              onDrive = false;
        std::string                       image;
        std::vector<std::string>          catalogPaths;
        ActionsAppleDrive::DriveDeletion  drive;
    };

    void         ReportPasted (IDataObject * data, const CassoExplorerActions::Outcome & outcome);
    static bool  IsCut        (IDataObject * data);
    bool         IsCutFrom    (const std::string & inner) const;

    ExplorerContext  & m_context;
    CutSource          m_cut;
};
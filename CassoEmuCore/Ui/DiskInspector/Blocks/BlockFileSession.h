#pragma once

#include "Pch.h"

#include "Ui/DiskInspector/Blocks/BlockInspectorInterfaces.h"

class BlockInspectorModel;





////////////////////////////////////////////////////////////////////////////////
//
//  BlockFileSession
//
//  The image file block mode opened: opening it, reading it again after it
//  changes outside the window, comparing it with another image, and the
//  window's title with its notes.
//
////////////////////////////////////////////////////////////////////////////////

class BlockFileSession : public IBlockFileInfo, public IBlockFileSession
{
public:
    BlockFileSession (BlockInspectorModel & model, IBlockDialogs & dialogs, IBlockFrame & frame);

    void  SetFile          (IDiskFileIo & fileIo, const std::wstring & path);
    void  SetDisplayName   (const std::wstring & name) { m_displayName = name; }
    void  Attach           (IBlockJobs & jobs, IBlockView & view);
    void  Open             ();
    void  RunPendingReload ();
    void  NoteFileGone     ();
    void  CompareWithFile  (const std::wstring & path);
    void  UpdateTitle      ();

    //  Called when a comparison starts or ends, with whether one is open.
    void  SetOnComparing   (std::function<void (bool)> fn) { m_onComparing = std::move (fn); }

    void  Reload            () override;
    void  CompareWithPicked () override;
    void  EndComparison     () override;

    const std::wstring  & GetPath         () const override { return m_path; }
    std::wstring          GetFileName     () const override;
    std::wstring          GetHostFileName () const override;
    bool                  IsOnCard        () const override;
    IDiskFileIo         & GetFileIo       () const override { return *m_fileIo; }

private:
    static constexpr const wchar_t *  kpszFileChangedNote = L" (the file changed; save or discard to read it again)";

    BlockInspectorModel  & m_model;
    IBlockDialogs        & m_dialogs;
    IBlockFrame          & m_frame;
    IBlockJobs           * m_jobs            = nullptr;
    IBlockView           * m_view            = nullptr;
    IDiskFileIo          * m_fileIo          = nullptr;
    std::wstring           m_path;
    std::wstring           m_displayName;
    std::wstring           m_titleNote;                  // at the end of the title, such as that the file can't be read
    std::wstring           m_otherName;                  // the image compared with, for the title
    std::wstring           m_title;
    vector<size_t>         m_titleMarks;
    bool                   m_isReloadPending = false;
    std::function<void (bool)>  m_onComparing;
};

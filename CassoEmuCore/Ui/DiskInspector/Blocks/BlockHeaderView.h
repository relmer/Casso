#pragma once

#include "Pch.h"

#include "Ui/DiskInspector/Blocks/BlockHeaderText.h"

class BlockJobQueue;





////////////////////////////////////////////////////////////////////////////////
//
//  BlockEditState
//
//  What the block pane's edit controls have for the current block: whether
//  it can be edited and is, the bytes changed in it, and the last save's
//  result.
//
////////////////////////////////////////////////////////////////////////////////

struct BlockEditState
{
    bool          canEdit     = false;
    bool          isEditing   = false;
    int           blockBytes  = 0;
    bool          canUndo     = false;
    bool          canImport   = false;   // the image has no unsaved edits, so blocks can be imported over it
    std::wstring  note;

    bool operator== (const BlockEditState & other) const = default;
};





////////////////////////////////////////////////////////////////////////////////
//
//  BlockHeaderView
//
//  The header over block mode's hex view: the previous and next block
//  buttons, "Block 2" and its capsules, Edit, Copy block, Export and Import
//  in the title row, and under it a row of the same height for the block's edit
//  controls, the field line and the last save's result, or a long job's
//  progress and Cancel. The second row is there whether or not the block is
//  being edited, so the hex view doesn't move. The controls are children of
//  the panel that creates the header.
//
////////////////////////////////////////////////////////////////////////////////

class BlockHeaderView
{
public:
    static constexpr float  kPadDip    = 8.0f;
    static constexpr float  kRowDip    = 28.0f;
    static constexpr float  kTitleDip  = 16.0f;
    static constexpr float  kFontDip   = 12.0f;
    static constexpr float  kBarDip    = 240.0f;
    static constexpr float  kButtonDip = 110.0f;
    static constexpr float  kEditDip   = 72.0f;
    static constexpr float  kUndoDip   = 150.0f;
    static constexpr float  kPortDip   = 72.0f;     // Export and Import

    static constexpr size_t  kMaxPathLinks = 8;
    static constexpr float   kLinkFontDip  = 13.0f;     // a link button's label

    using StepFn   = std::function<void (int64_t delta)>;
    using ActionFn = std::function<void ()>;
    using LinkFn   = std::function<void (size_t index)>;

    //  The controls created on `parent`. Previous and Next call `step`, Copy
    //  block calls `copy`, and Cancel calls `cancel`. `text` measures the
    //  path's links; with none, the links are hidden.
    void  Create (DxuiPanel & parent, StepFn step, ActionFn copy, ActionFn cancel, IDxuiTextRenderer * text = nullptr);

    //  The path of what the block is part of, from the top, after the
    //  block's number. Each part is a link that calls the link function
    //  with its index. Of a long path, the last kMaxPathLinks parts are links.
    void  SetPath       (vector<std::wstring> path);
    void  SetOnPathLink (LinkFn fn) { m_onPathLink = std::move (fn); }

    const vector<std::wstring> &  GetPath     () const { return m_path; }
    DxuiButton                 &  GetPathLink (size_t index) const { return *m_links[index]; }

    //  Edit or Done, and Undo block changes.
    void  SetOnEdit (ActionFn fn) { m_onEdit = std::move (fn); }
    void  SetOnUndo (ActionFn fn) { m_onUndo = std::move (fn); }

    //  Export and Import, which save the blocks to a file and overwrite them
    //  from one, as File > Export blocks and Import blocks do. Each button is
    //  visible once its function is set.
    void  SetOnExport (ActionFn fn);
    void  SetOnImport (ActionFn fn);

    //  Lays the header out across `column` from `top`, with the progress in
    //  the second row during a long job. Returns the y under the header,
    //  which is the same whatever the edit controls are.
    int  Layout (const RECT & column, int top, bool isLongJob, const DxuiDpiScaler & scaler);

    //  The height Layout takes: the two rows, each with the gap under it.
    static int  GetHeightPx (const DxuiDpiScaler & scaler) { return 2 * (scaler.ToPx ((int) kRowDip) + scaler.ToPx ((int) kPadDip)); }

    //  The block's title, in titleArgb or the text color for 0, and its
    //  capsules, the field line, and whether there is a block before and
    //  after it.
    void  ShowBlock    (const std::wstring & title, vector<BlockCapsule> capsules, uint32_t titleArgb = 0);
    void  SetFieldLine (std::wstring line)            { m_fieldLine = std::move (line); }
    void  SetSteps     (bool hasPrevious, bool hasNext);

    //  Copy block and the edit controls are disabled during a long job.
    //  Cancel is visible for a long job that can be canceled.
    void  SetBusy (bool isLongJob, bool canCancel);

    //  The edit controls. True when the controls in the second row change,
    //  so the panel lays the header out again.
    bool  SetEditState (const BlockEditState & state);

    //  Why Import is disabled, over it while the image has unsaved edits.
    bool  GetTooltip (POINT pointPx, std::wstring & outText, RECT & outAnchorPx) const;

    //  "3 bytes changed in this block", or empty with none.
    static std::wstring  FormatBlockCount (int bytes);

    DxuiButton  & GetCancel () const { return *m_cancel; }
    DxuiButton  & GetEdit   () const { return *m_edit; }
    DxuiButton  & GetUndo   () const { return *m_undo; }
    DxuiButton  & GetExport () const { return *m_export; }
    DxuiButton  & GetImport () const { return *m_import; }

    //  The title row and the second row for a block of an open image, and
    //  the progress during a long job.
    void  Paint (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme, const DxuiDpiScaler & scaler, const BlockJobQueue & jobs, bool isOpen) const;

private:
    void  LayoutPath    (int top, int row, const DxuiDpiScaler & scaler);
    void  PaintTitle    (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme, const DxuiDpiScaler & scaler) const;
    void  PaintInfo     (IDxuiTextRenderer & text, const IDxuiTheme & theme, const DxuiDpiScaler & scaler) const;
    void  PaintProgress (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme, const DxuiDpiScaler & scaler, const BlockJobQueue & jobs) const;

    static constexpr const wchar_t *  s_kpszFont       = L"Segoe UI";
    static constexpr const wchar_t *  s_kpszGlyphPrev  = L"\xE76B";
    static constexpr const wchar_t *  s_kpszGlyphNext  = L"\xE76C";
    static constexpr const wchar_t *  kpszSeparator  = L" / ";

    IDxuiTextRenderer                         * m_text        = nullptr;
    std::array<DxuiButton *, kMaxPathLinks>     m_links       = {};
    vector<std::wstring>                        m_path;
    size_t                                      m_pathOffset  = 0;      // the path's index of the first link on screen
    LinkFn                                      m_onPathLink;
    vector<float>                               m_separators;           // where each " / " between the links is drawn
    float                                       m_capsuleLeft = 0.0f;

    DxuiIconButton        * m_previous   = nullptr;
    DxuiIconButton        * m_next       = nullptr;
    DxuiButton            * m_edit       = nullptr;
    DxuiButton            * m_copy       = nullptr;
    DxuiButton            * m_undo       = nullptr;
    DxuiButton            * m_cancel     = nullptr;
    DxuiButton            * m_export     = nullptr;
    DxuiButton            * m_import     = nullptr;
    ActionFn                m_onEdit;
    ActionFn                m_onExport;
    ActionFn                m_onImport;
    ActionFn                m_onUndo;
    BlockEditState          m_state;
    bool                    m_isLongJob  = false;
    std::wstring            m_title;
    uint32_t                m_titleArgb  = 0;   // the title's color, or 0 for the text color
    vector<BlockCapsule>    m_capsules;
    std::wstring            m_fieldLine;
    RECT                    m_titleRect  = {};
    RECT                    m_rowRect    = {};
    RECT                    m_infoRect   = {};
};

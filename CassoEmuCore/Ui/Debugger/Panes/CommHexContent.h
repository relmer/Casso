#pragma once

#include "Pch.h"

#include "Ui/Debugger/Panes/CommHexSource.h"
#include "Ui/Debugger/Panes/TransferFrame.h"

class CommLogPane;
class DebuggerPaneLook;





////////////////////////////////////////////////////////////////////////////////
//
//  CommHexContent
//
//  What the hex view under the serial or network log's list displays: the
//  bytes of the list's selected rows, joined in the list's order, or
//  everything the row's port or socket sent and received, with the selected
//  rows' bytes highlighted. Bytes sent and received are in the colors of
//  their lines in the serial graph, and a byte the port lost is dimmed. Each
//  field of a file transfer's block is in a labeled box.
//
//  UI thread only.
//
////////////////////////////////////////////////////////////////////////////////

class CommHexContent
{
public:
    using ByteFn = std::function<void (size_t row)>;

    CommHexContent (DxuiHexView & view, CommLogPane & model, const DebuggerPaneLook & look);

    void                   Configure       (HWND owner);

    //  A click on a byte, or the caret moved to it, with the index of the
    //  log's row it is from.
    void                   SetOnByteChosen (ByteFn onByte) { m_onByte = std::move (onByte); }

    void                   SetWhole        (bool isWhole);
    bool                   IsWhole         () const { return m_isWhole; }

    //  Displays the bytes of `chosen`, indexes of the log's rows. They are the
    //  user's selection, or the newest row's when isSelection is off.
    //  `isByteChoice` is for a selection made from the hex view, which stays
    //  where it is scrolled to. True when the view has to be drawn again.
    bool                   Update          (const std::vector<size_t> & chosen, bool isSelection, bool isByteChoice);

    const CommHexSource  & GetSource       () const { return m_source; }

    //  The part of a file transfer's block that a byte is.
    ITransferFrame::Part   GetPart         (uint64_t offset) const;

    //  The color of a modem's commands and replies in the list.
    uint32_t               GetModemColor   () const;

private:
    //  A block's rows, in order, and the part each is.
    struct FrameParts
    {
        std::vector<size_t>                rows;
        std::vector<ITransferFrame::Part>  parts;
    };

    ITransferFrame::Part   GetPartOfRow    (size_t row) const;
    //  A field's label in the hex view, no longer than a byte's cell for a
    //  field of one byte, its full name in a tip, and its color's index.
    struct PartLook
    {
        const wchar_t  * label = L"";
        const wchar_t  * name  = L"";
        size_t           color = 0;
    };

    static PartLook        GetPartLook     (ITransferFrame::Part part);
    bool                   TryGetPartStyle (ITransferFrame::Part part, uint32_t & outArgb, std::wstring & outLabel) const;

    void      BuildChosen  (const std::vector<size_t> & chosen, bool isNew);
    void      BuildWhole   (Byte channel, bool isNew);
    uint32_t  GetMarkColor (uint8_t mark) const;
    uint32_t  GetByteFill  (uint64_t offset) const;

    DxuiHexView             & m_view;
    CommLogPane             & m_model;
    const DebuggerPaneLook  & m_look;
    CommHexSource             m_source;
    ByteFn                    m_onByte;
    bool                      m_isWhole    = false;
    bool                      m_isDue      = true;   // the source is built again at the next update
    bool                      m_isMoving   = false;  // an update moves the view's caret, not the user
    std::vector<size_t>       m_chosen;
    std::vector<size_t>       m_lit;                 // the selected rows, in order, to highlight
    Byte                      m_channel    = 0;

    //  By the row the block is listed at, until the next update.
    mutable std::map<size_t, FrameParts>  m_parts;

    size_t                    m_buildCount = 0;      // the model's, when the source was built
    size_t                    m_rowCount   = 0;      // its rows then
    size_t                    m_settled    = 0;      // and those before the first run that newer bytes could extend
};

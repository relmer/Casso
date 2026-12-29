#pragma once

#include "Pch.h"

#include "Ui/Debugger/Panes/LogGraphPart.h"

class VideoFrameView;





////////////////////////////////////////////////////////////////////////////////
//
//  VideoGraphPart
//
//  The video log's graph, with a lane for each display switch, and beside it a
//  picture of one frame's modes. The picture is of the frame at the pointer
//  while it is on the graph, and otherwise of the selected row's frame, or with
//  no row selected of the last whole frame before the newest row, if it has one.
//
//  UI thread only.
//
////////////////////////////////////////////////////////////////////////////////

class VideoGraphPart : public LogGraphPart
{
public:
    explicit VideoGraphPart (const DebuggerPaneParts & parts);

    VideoFrameView  & GetFrameView () const { return *m_picture; }

    //  A lane with a line at each read a program times itself by.
    void              ShowReads    (bool isShown);
    static CommLane   BuildReads   (const Rows & rows, uint64_t before, uint64_t first, uint64_t last);

    //  The lanes over [first, last), from the rows near `anchor`.
    static void       BuildLanes   (const Rows & rows, size_t anchor, uint64_t before, uint64_t first, uint64_t last, std::vector<CommLane> & outLanes);

protected:
    bool              IsGraphRow   (const IoLogRow & row) const override;
    void              AddLanes     (const Rows & rows, size_t anchor, uint64_t before, uint64_t first, uint64_t last,
                                    std::vector<CommLane> & outLanes, std::vector<bool> & outShown) override;
    void              CreateBeside (DxuiWindow & window, CommGraphSplit & split) override;
    IDxuiControl    * GetBeside    () const override;
    void              UpdateBeside (const Rows * rows, std::optional<size_t> selected, std::optional<size_t> newest, uint64_t before) override;
    void              PointBeside  (const Rows & rows, uint64_t cycle, uint64_t before) override;

private:
    static std::optional<size_t>  FindWholeFrame (const Rows & rows, std::optional<size_t> newest);
    static std::wstring           FormatStart    (const Rows & rows, size_t row, uint64_t start);

    bool                          TryGetFrameTip (POINT clientPx, DxuiTip & tip) const;

    VideoFrameView  * m_picture      = nullptr;
    bool              m_isReadsShown = false;
};

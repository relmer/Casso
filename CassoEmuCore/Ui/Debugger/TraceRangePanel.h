#pragma once





////////////////////////////////////////////////////////////////////////////////
//
//  TraceRangePanel
//
//  A column of radio buttons, one per row, each with a sentence that can have
//  a field in the middle of it: the option's label, the field, then the rest
//  of the sentence. A click on a row's field or a change to it selects the
//  row.
//
////////////////////////////////////////////////////////////////////////////////

class TraceRangePanel : public DxuiPanel
{
public:
    static constexpr int  kRowDip = 30;

    struct Row
    {
        DxuiRadioOption   option;
        IDxuiControl    * field    = nullptr;
        int               fieldDip = 0;
        DxuiLabel       * after    = nullptr;

        //  Text after the rest of the sentence, each piece directly after
        //  the one before, so a piece can have its own color.
        std::vector<DxuiLabel *>               trail;

        //  Lines under the label, each piece a column lined up with the
        //  same piece of the other lines.
        std::vector<std::vector<DxuiLabel *>>  lines;
    };

    //  The panel adopts the rows' fields and labels; `text` measures the
    //  option labels and must outlive the panel.
    void  Build  (std::vector<Row> rows, IDxuiTextRenderer * text);
    void  Select (int row);

    DxuiRadioGroup &  GetRadios () { return m_radios; }

    void  Layout  (const RECT & boundsDip, const DxuiDpiScaler & scaler) override;
    bool  OnMouse (const DxuiMouseEvent & ev) override;

private:
    static constexpr int  kGapDip    = 6;
    static constexpr int  kColumnDip = 16;
    static constexpr int  kLineDip   = 20;

    int   MeasurePx   (const DxuiLabel & label, const DxuiDpiScaler & scaler) const;
    void  LayoutLines (const Row & entry, int left, int top, const DxuiDpiScaler & scaler);

    DxuiRadioGroup       m_radios;
    std::vector<Row>     m_rows;
    IDxuiTextRenderer  * m_text   = nullptr;
};

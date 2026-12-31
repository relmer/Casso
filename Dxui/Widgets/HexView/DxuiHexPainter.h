#pragma once

#include "Pch.h"

#include "Widgets/HexView/DxuiHexViewTypes.h"

class DxuiHexView;





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiHexPainter
//
//  Drawing the rows: each row's bytes read and drawn as hex, values and
//  text in the encoding chosen, a line's row, the cells and their colors.
//
////////////////////////////////////////////////////////////////////////////////

class DxuiHexPainter
{
public:
    explicit DxuiHexPainter (DxuiHexView & view);

    std::wstring  GetTextFor (uint64_t offset, uint64_t count) const;
    std::wstring  GetHexFor  (uint64_t offset, uint64_t count) const;

    //  One row's bytes and marks, read straight from the source into the
    //  buffers the view reuses frame after frame.
    int   ReadRow         (uint64_t row);
    void  PaintRow        (IDxuiTextRenderer & text, const IDxuiTheme & theme, uint64_t row, int count);
    void  PutRunCells     (int firstCell, int cellX, std::wstring_view chars, uint32_t argb);
    void  QueueStyledText (int firstCell, int cellX, const RECT & rect, std::wstring_view chars, uint32_t argb, bool isBold);
    void  DrawRuns        (IDxuiTextRenderer & text, int firstCell, uint64_t row, const DxuiFontHandle & font);
    void  EnsureCellSize  (IDxuiTextRenderer & text, const IDxuiTheme & theme);
    void  DrawOutlines    (IDxuiTextRenderer & text, LONG top, LONG bottom);

    //  One cell run of the fixed-width face, and the fill behind it.
    static void  DrawCell        (IDxuiTextRenderer & text, const RECT & rect, const wchar_t * chars, uint32_t argb, const DxuiFontHandle & font, DxuiFontWeight weight = DxuiFontWeight::Normal);
    void         DrawStyledCells (IDxuiTextRenderer & text, const RECT & rect, const wchar_t * chars, uint32_t argb, const DxuiFontHandle & font, bool isBold) const;

    //  The addresses' strength as a fraction of the bytes'.
    static constexpr float  s_kAddressStrength  = 0.55f;

    //  The width of the box around an outlined mark on a fill.
    static constexpr LONG   s_kOutlinePx        = 2;
    std::wstring  FormatValue  (uint64_t value, int present) const;
    uint32_t      GetByteColor (const IDxuiTheme & theme, uint8_t mark) const;
    void          PaintLineRow (IDxuiTextRenderer & text, const IDxuiTheme & theme, uint64_t row);
    static void   FillCell     (IDxuiTextRenderer & text, const RECT & rect, uint32_t argb);
    void          FillStyled   (const RECT & rect, const DxuiHexViewTypes::ByteStyle & style);
    void          QueueFill    (const RECT & rect, uint32_t argb);
    bool          QueueOutline (const RECT & rect, uint8_t mark, uint64_t offset, int step, int index);
    bool          IsOutlinedAt (uint64_t offset) const;
    void          QueueEdge    (const RECT & rect, uint32_t argb);
    void          DrawQueued   (IDxuiTextRenderer & text, const DxuiFontHandle & font);
    bool          IsKeysColumn (DxuiHexViewTypes::Column column) const;
    bool          GetByteStyle (const IDxuiTheme & theme, uint64_t offset, uint8_t mark, bool isSelected, DxuiHexViewTypes::Column column, DxuiHexViewTypes::ByteStyle & outStyle) const;

    //  The face the row addresses are drawn in: `grid`, or the proportional
    //  face at its size.
    DxuiFontHandle  GetOffsetFont (const DxuiFontHandle & grid) const;

    static wchar_t  GetHexDigit      (int value);
    wchar_t         GetCharFor       (uint8_t byte) const;
    static wchar_t  GetCodePageChar  (UINT codePage, DWORD flags, uint8_t byte);

    static constexpr UINT     s_kDosCodePage     = 437;
    static constexpr UINT     s_kWindowsCodePage = 1252;
    static constexpr uint8_t  s_kFormFeed        = 0x0C;

private:
    friend class DxuiHexView;
    friend class DxuiHexRegions;

    DxuiHexView  & m_view;

    float                          m_zoom         = 1.0f;
    float                          m_textStrength = 1.0f;
    float                          m_cellFontPx   = 0.0f;   // the font size the cell was measured at, 0 when set by the caller
    std::wstring                   m_cellFontFace;
    DxuiHexViewTypes::MarkColorFn  m_markColor;
    uint8_t                        m_outlinedMark = 0;
    DxuiHexViewTypes::ByteStyleFn  m_byteStyle;
    DxuiHexViewTypes::ByteFillFn   m_byteFill;
    DxuiHexViewTypes::ByteFillFn   m_matchFill;
    std::vector<uint8_t>           m_rowBytes;
    std::vector<uint8_t>           m_rowMarks;

    //  The row PaintRow is drawing, as a line of cells from the value column's
    //  first: each cell's character and color, zero where nothing is drawn.
    std::wstring                   m_runChars;
    std::vector<uint32_t>          m_runInks;
    std::wstring                   m_runText;

    //  The row's fills and styled bytes, drawn after the row is read: fills
    //  first, a fill that continues the one before it in the same color
    //  merged into it, then the styled bytes over them.
    struct QueuedText
    {
        RECT          rect   = {};
        std::wstring  chars;
        uint32_t      argb   = 0;
        bool          isBold = false;
    };

    std::vector<std::pair<RECT, uint32_t>>  m_rowFills;
    std::vector<QueuedText>                 m_rowTexts;
    std::vector<std::pair<RECT, uint32_t>>  m_outlines;      // every row's box edges, drawn last
};

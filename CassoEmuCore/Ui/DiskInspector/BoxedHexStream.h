#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  BoxedHexStream
//
//  A hex view's bytes as one stream of fixed-size boxes, such as a volume's
//  blocks in order, each outlined with a label on its top edge. Each box
//  starts a row: its slot is a whole number of the view's rows, and the
//  bytes after its last one, to the end of its last row, are absent. Only
//  the boxes copied in are read; the rest of the stream is absent until
//  then, so painting never reads a disk. Region ids repeat every
//  kRegionSpan boxes and resolve to the box nearest the last one read,
//  which is enough for any box in view.
//
////////////////////////////////////////////////////////////////////////////////

class BoxedHexStream : public IDxuiHexSource
{
public:
    static constexpr uint32_t  kRegionSpan = 0xFFFE;

    struct BoxStyle
    {
        uint32_t  argb      = 0;
        bool      isRaised  = false;
        uint32_t  labelArgb = 0;     // 0 for the outline's color
    };

    using LabelFn = std::function<std::wstring (uint32_t box)>;
    using StyleFn = std::function<BoxStyle (uint32_t box)>;

    void  SetLayout     (uint32_t boxCount, uint32_t boxBytes);

    //  The bytes across the view's rows, so each box starts a row.
    void      SetRowBytes   (uint32_t rowBytes);
    uint32_t  GetRowBytes   () const { return m_rowBytes; }
    void      SetLabel      (LabelFn fn)    { m_label = std::move (fn); }
    void      SetShortLabel (LabelFn fn)    { m_shortLabel = std::move (fn); }   // empty for a box with no shorter label
    void      SetStyle      (StyleFn fn)    { m_style = std::move (fn); }
    void      SetAbsentMark (uint8_t mark)  { m_absentMark = mark; }

    //  A box's bytes and their marks, copied in. Marks may be empty.
    void  SetBox        (uint32_t box, std::span<const Byte> bytes, std::span<const uint8_t> marks);
    void  ClearBoxes    ()               { m_boxes.clear(); m_foundEntry = nullptr; }
    bool  HasBox        (uint32_t box) const { return m_boxes.contains (box); }

    uint32_t  GetBoxCount  () const { return m_boxCount; }
    uint32_t  GetBoxBytes  () const { return m_boxBytes; }
    uint32_t  GetSlotBytes () const { return m_slotBytes; }
    uint32_t  GetBoxAt     (uint64_t offset) const;
    uint64_t  GetBoxStart  (uint32_t box) const { return (uint64_t) box * m_slotBytes; }

    //  The box and the offset in it of a byte of the stream. False for a
    //  byte past a box's last one, or past the last box.
    bool  TryGetBoxOffset (uint64_t offset, uint32_t & outBox, uint32_t & outAt) const;

    static uint16_t  ToRegion (uint32_t box) { return (uint16_t) (box % kRegionSpan + 1); }
    uint32_t         FindBox  (uint16_t region) const;

    uint64_t  GetByteCount           () const override { return (uint64_t) m_boxCount * m_slotBytes; }
    void      ReadBytes              (uint64_t offset, std::span<uint8_t> out) const override;
    void      ReadMarks              (uint64_t offset, std::span<uint8_t> out) const override;
    void      ReadRegions            (uint64_t offset, std::span<uint16_t> out) const override;
    bool      TryGetRegionStyle      (uint16_t region, uint32_t & outArgb, std::wstring & outLabel) const override;
    bool      TryGetShortRegionLabel (uint16_t region, std::wstring & outLabel) const override;
    bool      IsRegionRaised         (uint16_t region) const override;
    bool      IsByteAbsent           (uint64_t offset) const override;
    bool      TryGetRowLabel         (uint64_t offset, std::wstring & outLabel) const override;
    int       GetRowLabelChars       () const override { return m_labelChars; }
    uint32_t  GetRegionLabelArgb     (uint16_t region, uint32_t outlineArgb) const override;

private:
    struct Box
    {
        vector<Byte>     bytes;
        vector<uint8_t>  marks;
    };

    static int   CountLabelChars (uint32_t slotBytes);
    const Box *  FindEntry       (uint32_t box) const;

    std::unordered_map<uint32_t, Box>  m_boxes;
    LabelFn                            m_label;
    LabelFn                            m_shortLabel;
    StyleFn                            m_style;
    uint32_t                           m_boxCount   = 0;
    uint32_t                           m_boxBytes   = 1;
    uint32_t                           m_rowBytes   = 1;
    uint32_t                           m_slotBytes  = 1;    // a box's bytes, to the end of its last row
    int                                m_labelChars = 3;    // the row labels' width, from m_slotBytes
    uint8_t                            m_absentMark = 0;
    mutable uint32_t                   m_lastBox    = 0;    // the box last read, for resolving region ids

    //  The box FindEntry last found, as a row's bytes are all in one box.
    mutable uint32_t                   m_foundBox   = 0;
    mutable const Box                * m_foundEntry = nullptr;
};

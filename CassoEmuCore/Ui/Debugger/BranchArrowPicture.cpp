#include "Pch.h"

#include "Ui/Debugger/BranchArrowPicture.h"
#include "Ui/Debugger/BranchArrow.h"
#include "Ui/Debugger/DisassemblyCells.h"





static constexpr float  s_kCaptionDip = 18.0f;
static constexpr float  s_kRowDip     = 16.0f;
static constexpr float  s_kCodeDip    = 12.0f;
static constexpr float  s_kGapDip     = 8.0f;
static constexpr float  s_kIndentDip  = 24.0f;
static constexpr float  s_kLineDip    = 1.5f;





////////////////////////////////////////////////////////////////////////////////
//
//  BranchArrowPicture::Paint
//
//  The three samples in equal columns across the rectangle.
//
////////////////////////////////////////////////////////////////////////////////

void BranchArrowPicture::Paint (IDxuiTextRenderer & text, const IDxuiTheme & theme, const DxuiDpiScaler & scaler, const RECT & rectPx)
{
    static const Sample  s_kSamples[] =
    {
        { L"Taken",       { L"BNE $0306", L"INX", L"DEY", L"LDA #$00"  }, 0, 3, true,  false },
        { L"Not taken",   { L"BEQ $0306", L"INX", L"DEY", L"LDA #$00"  }, 0, 3, false, false },
        { L"Just jumped", { L"LDA #$00",  L"INX", L"DEY", L"BNE $0300" }, 3, 0, true,  true  },
    };



    LONG  gap    = static_cast<LONG> (scaler.ToPxf (s_kGapDip));
    LONG  width  = (rectPx.right - rectPx.left - 2 * gap) / static_cast<LONG> (std::size (s_kSamples));
    LONG  left   = rectPx.left;



    for (const Sample & sample : s_kSamples)
    {
        PaintSample (text, theme, scaler, RECT { left, rectPx.top, left + width, rectPx.bottom }, sample);
        left += width + gap;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BranchArrowPicture::PaintSample
//
//  The caption, then the rows on the code's background with the arrow
//  from the source row to the target row, as the disassembly draws it.
//
////////////////////////////////////////////////////////////////////////////////

void BranchArrowPicture::PaintSample (IDxuiTextRenderer & text, const IDxuiTheme & theme, const DxuiDpiScaler & scaler, const RECT & rectPx, const Sample & sample)
{
    float                caption = scaler.ToPxf (s_kCaptionDip);
    float                row     = scaler.ToPxf (s_kRowDip);
    float                code    = scaler.ToPxf (s_kCodeDip);
    float                lineW   = scaler.ToPxf (s_kLineDip);
    float                left    = static_cast<float> (rectPx.left);
    float                top     = static_cast<float> (rectPx.top) + caption;
    float                width   = static_cast<float> (rectPx.right - rectPx.left);
    uint32_t             argb    = sample.isTaken ? DisassemblyCells::GetPcMarkerArgb (theme.ContentBackground()) : theme.ForegroundDisabled();
    BranchArrow::Input   input;
    BranchArrow::Result  arrow;
    float                along   = 0.0f;



    text.DrawString (sample.caption, left, static_cast<float> (rectPx.top), width, caption, theme.ForegroundMuted(), scaler.ToPxf (s_kCodeDip), DxuiTheme::kBodyFace,
                     DxuiTextHAlign::Left, DxuiTextVAlign::Top, DxuiFontWeight::Normal, false);
    text.FillRect (left, top, width, static_cast<float> (rectPx.bottom) - top, theme.ContentBackground());

    input.mnemonicX     = left + scaler.ToPxf (s_kIndentDip);
    input.sourceY       = top + row * (sample.source + 0.5f);
    input.targetY       = top + row * (sample.target + 0.5f);
    input.isTargetBelow = sample.target > sample.source;
    input.marginPx      = scaler.ToPxf (input.marginPx);
    input.stubPx        = scaler.ToPxf (input.stubPx);
    input.radiusPx      = scaler.ToPxf (input.radiusPx);
    input.headPx        = scaler.ToPxf (input.headPx);

    for (int i = 0; i < static_cast<int> (std::size (sample.rows)); i++)
    {
        text.DrawString (sample.rows[i], input.mnemonicX, top + row * i, width - (input.mnemonicX - left), row, theme.Foreground(), code, DxuiTheme::kMonoFace,
                         DxuiTextHAlign::Left, DxuiTextVAlign::Center, DxuiFontWeight::Normal, false);
    }

    arrow = BranchArrow::Build (input);

    //  A dot every two line widths along the whole arrow, as the
    //  disassembly spaces them, through the corners' short segments too.
    for (const BranchArrow::Segment & segment : arrow.segments)
    {
        float  dx     = segment.x1 - segment.x0;
        float  dy     = segment.y1 - segment.y0;
        float  length = std::sqrt (dx * dx + dy * dy);
        float  period = 2.0f * lineW;

        if (!sample.isDotted)
        {
            text.DrawLine (segment.x0, segment.y0, segment.x1, segment.y1, lineW, argb);
        }
        else if (length > 0.0f)
        {
            for (float at = std::ceil (along / period) * period - along; at <= length; at += period)
            {
                text.FillEllipse (segment.x0 + dx * at / length, segment.y0 + dy * at / length, lineW / 2.0f, lineW / 2.0f, argb);
            }
        }

        along += length;
    }

    if (arrow.hasHead)
    {
        DxuiPointF  head[] = { { arrow.head[0], arrow.head[1] }, { arrow.head[2], arrow.head[3] }, { arrow.head[4], arrow.head[5] } };

        text.FillPolygon (head, std::size (head), argb);
    }
}

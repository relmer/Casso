#include "Pch.h"

#include "AssetBootstrap.h"
#include "Ui/Chrome/CassoTheme.h"





////////////////////////////////////////////////////////////////////////////////
//
//  CassoTheme::GetTypography
//
//  The body face falls back to the system face when its font is missing
//  from the module image.
//
////////////////////////////////////////////////////////////////////////////////

DxuiTypographySpec CassoTheme::GetTypography() const
{
    DxuiTypographySpec  spec;
    span<const Byte>    bytes = AssetBootstrap::GetBodyFaceBytes (bodyFace);



    if (!bytes.empty())
    {
        spec.bodyFaceBytes     = bytes.data();
        spec.bodyFaceByteCount = bytes.size();
        spec.bodyFaceScale     = bodyFaceScale;
    }

    spec.glowAlpha        = textGlowAlpha;
    spec.glowRadiusEm     = textGlowRadiusEm;
    spec.monochromeGlyphs = monochromeGlyphs;

    return spec;
}






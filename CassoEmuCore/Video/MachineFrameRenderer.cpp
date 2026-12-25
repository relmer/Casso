#include "Pch.h"

#include "Video/MachineFrameRenderer.h"
#include "Machines/Apple2/Common/Apple80ColTextMode.h"
#include "Machines/Apple2/Common/AppleDoubleHiResMode.h"
#include "Machines/Apple2/Common/AppleHiResMode.h"
#include "Machines/Apple2/Common/AppleTextMode.h"
#include "Machines/Apple3/Apple3VideoOutput.h"
#include "Shell/MachineBuilder.h"
#include "Shell/MachineHost.h"
#include "Video/VideoFrameComposer.h"





////////////////////////////////////////////////////////////////////////////////
//
//  MachineFrameRenderer::Render
//
//  The same steps the emulator takes for its own frame: text in white, the
//  graphics modes decoding for color, every text row drawn afresh, and each
//  line in the mode the soft switches selected as the beam drew it.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT MachineFrameRenderer::Render (
    MachineHost            & machine,
    MachineBuilder         & builder,
    bool                     flashOn,
    std::vector<uint32_t>  & outBgra)
{
    HRESULT        hr       = S_OK;
    MachineRefs  & refs     = machine.GetRefs();
    bool           hasModes = refs.text40 != nullptr && refs.text80 != nullptr && refs.hiRes != nullptr && refs.doubleHiRes != nullptr;



    outBgra.assign ((size_t) kWidth * kHeight, kBlackArgb);

    CBRA (hasModes);

    refs.text40->SetOnColor    (kWhiteArgb);
    refs.text40->SetFlashState (flashOn);
    refs.text80->SetOnColor    (kWhiteArgb);
    refs.text80->SetFlashState (flashOn);

    refs.hiRes->SetMonochrome       (false);
    refs.doubleHiRes->SetMonochrome (false);

    if (refs.apple3Video != nullptr)
    {
        refs.apple3Video->SetMonochrome (false);
    }

    refs.text40->InvalidateCache();
    refs.text80->InvalidateCache();

    VideoFrameComposer::Compose (machine, builder, outBgra.data(), kWidth, kHeight);

Error:
    return hr;
}

#pragma once

#include "Pch.h"
#include "Video/VideoOutput.h"

class MemoryBus;





////////////////////////////////////////////////////////////////////////////////
//
//  AppleDoubleLoResMode
//
//  80x48 16-color double lo-res graphics from interleaved main/aux text
//  memory.
//
////////////////////////////////////////////////////////////////////////////////

class AppleDoubleLoResMode : public VideoOutput
{
public:
    explicit AppleDoubleLoResMode (MemoryBus & bus);

    void Render (
        const Byte * videoRam,
        uint32_t * framebuffer,
        int fbWidth,
        int fbHeight) override;

    void RenderScanlines (
        int          firstLine,
        int          endLine,
        const Byte * videoRam,
        uint32_t   * framebuffer,
        int          fbWidth,
        int          fbHeight) override;

    Word GetActivePageAddress (bool page2) const override;

    const char * GetModeName () const override { return "apple2-doublelores"; }

    // The two banks, read directly in preference to the bus, which follows
    // the CPU's banking. See Apple80ColTextMode::SetAuxMemory.
    void SetAuxMemory  (const Byte * auxMem)  { m_auxMem  = auxMem; }
    void SetMainMemory (const Byte * mainMem) { m_mainMem = mainMem; }

private:
    Byte ReadScreenByte (const Byte * direct, const Byte * videoRam, Word addr) const;

    static Byte GetAuxColor (Byte nibble);

    MemoryBus  & m_bus;
    const Byte * m_auxMem  = nullptr;
    const Byte * m_mainMem = nullptr;
};
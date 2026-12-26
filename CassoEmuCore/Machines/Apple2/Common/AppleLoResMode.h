#pragma once

#include "Pch.h"
#include "Video/VideoOutput.h"

class MemoryBus;





////////////////////////////////////////////////////////////////////////////////
//
//  AppleLoResMode
//
//  40x48 16-color lo-res graphics renderer.
//
////////////////////////////////////////////////////////////////////////////////

class AppleLoResMode : public VideoOutput
{
public:
    explicit AppleLoResMode (MemoryBus & bus);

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

    const char * GetModeName () const override { return "apple2-lores"; }

    // Main RAM, read directly in preference to the bus; see ReadScreenByte.
    void SetMainMemory (const Byte * mainMem) { m_mainMem = mainMem; }

private:
    static constexpr int  kBlockRows = 48;

    static Word GetRowBaseAddress (int row, Word pageBase);

    void RenderBlockRow (
        int          blockRow,
        int          firstFbY,
        int          endFbY,
        const Byte * videoRam,
        uint32_t   * framebuffer,
        int          fbWidth,
        int          fbHeight);

    Byte ReadScreenByte (const Byte * videoRam, Word addr) const;

    MemoryBus  & m_bus;
    const Byte * m_mainMem = nullptr;
};

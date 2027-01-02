#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  StateSaveProgress
//
//  How much of a save of the machine's state is done: a step for each hard disk
//  and 3.5-inch disk image packed, and one for the rest. The saving thread
//  updates it, and the UI thread reads it for the progress dialog.
//
////////////////////////////////////////////////////////////////////////////////

class StateSaveProgress
{
public:
    static constexpr uint64_t  kShowAfterMs = 500;

    void  Begin     (uint64_t nowMs);
    void  SetImages (int count) { m_images = count; }
    void  AddImage  ()          { m_done++; }
    void  End       ()          { m_isSaving = false; }

    bool      IsSaving    () const { return m_isSaving; }
    float     GetFraction () const;

    //  Whether the save has run long enough for the dialog.
    bool      IsDue       (uint64_t nowMs) const;

    //  Different for each save, so a dialog closes when its save is over
    //  even if another has begun.
    uint32_t  GetSaveId   () const { return m_saveId; }

private:
    std::atomic<bool>      m_isSaving = false;
    std::atomic<uint64_t>  m_startMs  = 0;
    std::atomic<uint32_t>  m_saveId   = 0;
    std::atomic<int>       m_images   = 0;
    std::atomic<int>       m_done     = 0;
};

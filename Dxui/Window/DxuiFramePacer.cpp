#include "Pch.h"

#include "DxuiFramePacer.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiFramePacer::Start
//
////////////////////////////////////////////////////////////////////////////////

void DxuiFramePacer::Start (FrameFn frame)
{
    if (IsRunning())
    {
        return;
    }

    m_isStopping.store (false);
    m_isPending.store (false);

    m_thread = std::thread ([this, frame = std::move (frame)] ()
    {
        while (!m_isStopping.load())
        {
            m_wait();

            if (!m_isStopping.load() && !m_isPending.exchange (true) && !frame())
            {
                m_isPending.store (false);
            }
        }
    });
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiFramePacer::Stop
//
////////////////////////////////////////////////////////////////////////////////

void DxuiFramePacer::Stop()
{
    m_isStopping.store (true);

    if (m_thread.joinable())
    {
        m_thread.join();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiFramePacer::WaitForComposition
//
//  DwmFlush returns at once, or fails, with no display to compose for; a
//  short sleep then avoids a busy loop.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiFramePacer::WaitForComposition()
{
    static constexpr DWORD  s_kQuickMs = 4;
    ULONGLONG               before     = GetTickCount64();
    HRESULT                 hr         = DwmFlush();



    if (FAILED (hr) || GetTickCount64() == before)
    {
        Sleep (s_kQuickMs);
    }
}

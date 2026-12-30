#pragma once

#include "Pch.h"

#include "Core/IWorkQueue.h"
#include "Debugger/Reverse/KeyframePackQueue.h"





////////////////////////////////////////////////////////////////////////////////
//
//  LatePackQueue
//
//  Packs each keyframe only once something waits for it, as when the thread
//  pool is behind. With isFailing, the packing fails, as when memory runs out.
//
////////////////////////////////////////////////////////////////////////////////

struct LatePackQueue : public IWorkQueue
{
    struct Item
    {
        WorkFunction  function = nullptr;
        void        * context  = nullptr;
    };

    std::vector<Item>  items;
    size_t             failures  = 0;
    bool               isFailing = false;



    HRESULT Submit (WorkFunction function, void * context) override
    {
        items.push_back (Item { function, context });
        return S_OK;
    }


    void WaitAll() override
    {
        for (const Item & item : items)
        {
            item.function (item.context);

            if (isFailing)
            {
                static_cast<KeyframePackQueue::Job *> (item.context)->hr = E_OUTOFMEMORY;
                failures++;
            }
        }

        items.clear();
    }
};

#pragma once

#include "Debugger/CFrameUnwinder.h"
#include "Debugger/CWatchRow.h"





////////////////////////////////////////////////////////////////////////////////
//
//  CSoftStackSlot
//
//  A variable at `size` bytes of the soft stack from `address`.
//
////////////////////////////////////////////////////////////////////////////////

struct CSoftStackSlot
{
    std::string  name;
    Word         address = 0;
    uint32_t     size    = 0;
};





////////////////////////////////////////////////////////////////////////////////
//
//  CSoftStackLine
//
//  One line of the Stack pane's Soft stack section: the heading of a C frame,
//  or a row of `bytes` from `address` with the `variable` that has them, empty
//  for bytes that have no variable. `bytes` is "..." on the row that ends a frame
//  cut short.
//
////////////////////////////////////////////////////////////////////////////////

struct CSoftStackLine
{
    bool         isHeading = false;
    std::string  heading;
    Word         address   = 0;
    std::string  bytes;
    std::string  variable;
};





////////////////////////////////////////////////////////////////////////////////
//
//  CSoftStackRows
//
//  The soft stack from the lowest frame's RS0 up to the stack top, grouped by
//  C frame. Each frame has a heading, the function's name and `(inlined)` for
//  an inlined call. A function's rows are the bytes from its RS0 up to the RS0
//  of the next function out, or the stack top for the outermost; an inlined
//  call has the heading only, since it shares its function's frame, and its
//  variables label that function's rows.
//
////////////////////////////////////////////////////////////////////////////////

class CSoftStackRows
{
public:
    using ReadFn = std::function<bool (Word address, Byte & value)>;

    static constexpr size_t        kBytesPerRow   = 8;
    static constexpr size_t        kMaxFrameBytes = 512;
    static constexpr const char  * kpszCut        = "...";

    //  The slots a frame's rows have, for each scalar row whose bytes are
    //  consecutive memory addresses.
    static std::vector<CSoftStackSlot>  GetSlots (const std::vector<CWatchRow> & rows);

    //  `slots` has the slots of the frame at the same index.
    static std::vector<CSoftStackLine>  Build (const std::vector<CFrame>                       & frames,
                                               const std::vector<std::vector<CSoftStackSlot>>  & slots,
                                               std::optional<Word>                               top,
                                               const ReadFn                                    & read);

private:
    static void            AddRows  (const CFrame                  & frame,
                                     std::optional<Word>             end,
                                     std::vector<CSoftStackSlot>   & group,
                                     const ReadFn                  & read,
                                     std::vector<CSoftStackLine>   & lines);
    static CSoftStackLine  MakeLine (Word address, size_t count, const std::string & variable, const ReadFn & read);
};

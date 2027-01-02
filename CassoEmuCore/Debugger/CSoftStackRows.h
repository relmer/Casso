#pragma once

#include "Debugger/CFrameUnwinder.h"
#include "Debugger/CWatchRow.h"





////////////////////////////////////////////////////////////////////////////////
//
//  CSoftStackSlot
//
//  A variable at `size` bytes of the soft stack from `address`. `function` is
//  the function that has the variable when that is not the function whose
//  frame has the bytes, as for a variable of an inlined call.
//
////////////////////////////////////////////////////////////////////////////////

struct CSoftStackSlot
{
    std::string  name;
    Word         address  = 0;
    uint32_t     size     = 0;
    std::string  function;
};





////////////////////////////////////////////////////////////////////////////////
//
//  CSoftStackLine
//
//  One row of the Soft stack pane: `bytes` from `address` with the `variable`
//  that has them, empty for bytes that have no variable, and the `function`
//  whose frame has them, with " (inlined)" for an inlined call. `isRepeat` is
//  set when the row above is in the same frame with the same function, so the
//  pane can draw the function's name dimmed. `bytes` is "..." on the row that
//  ends a frame cut short.
//
////////////////////////////////////////////////////////////////////////////////

struct CSoftStackLine
{
    std::string  function;
    bool         isRepeat = false;
    Word         address  = 0;
    std::string  bytes;
    std::string  variable;
};





////////////////////////////////////////////////////////////////////////////////
//
//  CSoftStackRows
//
//  The soft stack from the lowest frame's RS0 up to the stack top, in rows
//  grouped by C frame. A function's rows are the bytes from its RS0 up to the
//  RS0 of the next function out, or the stack top for the outermost. An
//  inlined call shares its function's frame, so it has no rows:
//  its variables label that function's rows, with the call's name and
//  `(inlined)` as their function.
//
////////////////////////////////////////////////////////////////////////////////

class CSoftStackRows
{
public:
    using ReadFn = std::function<bool (Word address, Byte & value)>;

    static constexpr size_t        kBytesPerRow   = 8;
    static constexpr size_t        kMaxFrameBytes = 512;
    static constexpr const char  * kpszCut        = "...";
    static constexpr const char  * kpszInlined    = " (inlined)";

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
    static CSoftStackLine  MakeLine (const std::string & function, Word address, size_t count, const std::string & variable, const ReadFn & read);
};

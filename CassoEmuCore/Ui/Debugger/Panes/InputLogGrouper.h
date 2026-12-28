#pragma once

#include "Pch.h"

#include "Ui/Debugger/Panes/LogGrouper.h"





////////////////////////////////////////////////////////////////////////////////
//
//  InputLogGrouper
//
//  The keys typed or pasted one after another as one row of text, with the
//  program's reads of them, up to a Return or a pause. A key the next one
//  replaced before the program read it is counted as lost. The host's mouse
//  moves are one row too, up to a pause.
//
//  UI thread only.
//
////////////////////////////////////////////////////////////////////////////////

class InputLogGrouper : public LogGrouper<InputEvent>
{
public:
    using InstructionFn = std::function<std::wstring (Word address)>;

    //  `instruction` returns the Instruction column's text for an address.
    explicit InputLogGrouper (InstructionFn instruction) : m_instruction (std::move (instruction)) {}

    void  AddGroupCells (const Rows & rows, size_t first, Cells & out) const override;

    static bool  IsKey (const InputEvent & event);

protected:
    void    Restart   () override;
    void    EndGroups (bool isUnknown) override;
    size_t  FindGroup (const Rows & rows, size_t index) override;

private:
    static constexpr uint64_t  kMaxPause = 2'040'968;     // two seconds
    static constexpr uint64_t  kMaxMove  = 510'242;       // half a second
    static constexpr size_t    kMaxKeys  = 256;
    static constexpr Byte      kReturn   = 0x0D;

    struct Typing
    {
        std::vector<Byte>  keys;
        size_t             lost       = 0;
        uint64_t           lastKey    = 0;
        uint64_t           firstCycle = 0;
        uint64_t           firstRead  = 0;
        Word               reader     = 0;         // the instruction of that read
        bool               isUnread   = false;     // the last key
        bool               isPaste    = false;
    };

    static std::wstring  FormatKeys (std::span<const Byte> keys);
    static std::wstring  Format     (const Typing & typing);

    size_t  FindTyping (const InputEvent & event, uint64_t cycle, size_t index);

    InstructionFn             m_instruction;
    std::map<size_t, Typing>  m_typing;     // by first row
    std::optional<size_t>     m_open;
    std::optional<size_t>     m_move;
    uint64_t                  m_moveCycle = 0;
};

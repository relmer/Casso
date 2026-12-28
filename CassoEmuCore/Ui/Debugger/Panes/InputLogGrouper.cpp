#include "Pch.h"

#include "Ui/Debugger/Panes/InputLogGrouper.h"
#include "Core/TextEncoding.h"
#include "Debugger/DeviceValueText.h"
#include "Ui/Debugger/Panes/InputLogPane.h"
#include "Ui/Debugger/Panes/ToggleRuns.h"





////////////////////////////////////////////////////////////////////////////////
//
//  InputLogGrouper::Restart
//
////////////////////////////////////////////////////////////////////////////////

void InputLogGrouper::Restart()
{
    m_typing.clear();
    EndGroups (true);
}





////////////////////////////////////////////////////////////////////////////////
//
//  InputLogGrouper::EndGroups
//
////////////////////////////////////////////////////////////////////////////////

void InputLogGrouper::EndGroups (bool isUnknown)
{
    (void) isUnknown;

    m_open.reset();
    m_move.reset();
}





////////////////////////////////////////////////////////////////////////////////
//
//  InputLogGrouper::IsKey
//
////////////////////////////////////////////////////////////////////////////////

bool InputLogGrouper::IsKey (const InputEvent & event)
{
    return event.type == InputEventType::HostKeyDown || event.type == InputEventType::HostPaste || event.type == InputEventType::HostAutoRepeat;
}





////////////////////////////////////////////////////////////////////////////////
//
//  InputLogGrouper::FindGroup
//
////////////////////////////////////////////////////////////////////////////////

size_t InputLogGrouper::FindGroup (const Rows & rows, size_t index)
{
    const InputEvent  & event = rows[index].event;
    uint64_t            cycle = rows[index].cycle;
    size_t              first = index;



    switch (event.type)
    {
    case InputEventType::HostKeyDown:
    case InputEventType::HostPaste:
    case InputEventType::HostAutoRepeat:
    case InputEventType::HostKeyUp:
    case InputEventType::KbdDataRead:
    case InputEventType::KbdStrobe:
        return FindTyping (event, cycle, index);

    case InputEventType::HostMouseMove:
        first       = (m_move.has_value() && cycle <= m_moveCycle + kMaxMove) ? *m_move : index;
        m_move      = first;
        m_moveCycle = cycle;
        return first;

    case InputEventType::HostMouseButton:
        m_move.reset();
        return index;

    default:
        return index;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  InputLogGrouper::FindTyping
//
////////////////////////////////////////////////////////////////////////////////

size_t InputLogGrouper::FindTyping (const InputEvent & event, uint64_t cycle, size_t index)
{
    bool      isPaste = event.type == InputEventType::HostPaste;
    bool      isRead  = event.type == InputEventType::KbdDataRead && (event.payload.io.flags & InputEvent::kFlagStrobe) != 0;
    bool      isClear = event.type == InputEventType::KbdStrobe && (event.payload.io.flags & InputEvent::kFlagStrobe) != 0;
    Typing  * typing  = m_open.has_value() ? &m_typing[*m_open] : nullptr;
    bool      isDone  = typing == nullptr || cycle > typing->lastKey + kMaxPause;



    if (!IsKey (event))
    {
        if (typing == nullptr || (isDone && !typing->isUnread))
        {
            return index;
        }

        if ((isRead || isClear) && typing->isUnread)
        {
            typing->isUnread = false;

            if (typing->firstRead == 0)
            {
                typing->firstRead = cycle;
                typing->reader    = event.instruction;
            }
        }

        return *m_open;
    }

    if (isDone || typing->isPaste != isPaste || typing->keys.back() == kReturn || typing->keys.size() >= kMaxKeys)
    {
        m_open             = index;
        typing             = &m_typing[index];
        *typing            = Typing();
        typing->firstCycle = cycle;
        typing->isPaste    = isPaste;
    }

    typing->lost    += typing->isUnread ? 1 : 0;
    typing->isUnread = true;
    typing->lastKey  = cycle;

    typing->keys.push_back (event.payload.key.ascii);

    return *m_open;
}





////////////////////////////////////////////////////////////////////////////////
//
//  InputLogGrouper::FormatKeys
//
//  The characters in quotes, with another key among them in brackets, and a
//  Return at the end by its name.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring InputLogGrouper::FormatKeys (std::span<const Byte> keys)
{
    constexpr Byte  kCharacter = 0x7F;
    constexpr Byte  kSpace     = 0x20;
    bool            isReturn   = !keys.empty() && (keys.back() & kCharacter) == kReturn;
    std::wstring    text;
    Byte            ch         = 0;



    if (keys.size() == 1)
    {
        return TextEncoding::NarrowToWide (DeviceValueText::FormatKey (keys.front()));
    }

    for (Byte key : keys.first (keys.size() - (isReturn ? 1 : 0)))
    {
        ch    = (Byte) (key & kCharacter);
        text += (ch >= kSpace && ch < kCharacter) ? std::wstring (1, (wchar_t) ch) : L"[" + TextEncoding::NarrowToWide (DeviceValueText::GetKeyName (key)) + L"]";
    }

    return std::format (L"\"{}\"{}", text, isReturn ? L" and Return" : L"");
}





////////////////////////////////////////////////////////////////////////////////
//
//  InputLogGrouper::Format
//
////////////////////////////////////////////////////////////////////////////////

std::wstring InputLogGrouper::Format (const Typing & typing)
{
    std::wstring  text = (typing.isPaste ? L"Pasted " : L"Typed ") + FormatKeys (typing.keys);



    if (typing.keys.size() == 1 && typing.firstRead != 0)
    {
        text += L", read after " + TextEncoding::NarrowToWide (ToggleRuns::FormatLength (typing.firstRead - typing.firstCycle));
    }

    if (typing.lost > 0)
    {
        text += std::format (L", {} {} lost before the program read {}", typing.lost, (typing.lost == 1) ? L"key" : L"keys", (typing.lost == 1) ? L"it" : L"them");
    }

    if (typing.isUnread)
    {
        text += (typing.keys.size() == 1) ? L", not read yet" : L", the last key not read yet";
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  InputLogGrouper::AddGroupCells
//
////////////////////////////////////////////////////////////////////////////////

void InputLogGrouper::AddGroupCells (const Rows & rows, size_t first, Cells & out) const
{
    std::map<size_t, Typing>::const_iterator  found = m_typing.find (first);
    int                                       dx    = 0;
    int                                       dy    = 0;



    if (found != m_typing.end())
    {
        out[InputLogPane::kMeaning].text = Format (found->second);

        if (found->second.firstRead != 0)
        {
            out[InputLogPane::kInstruction].text = m_instruction (found->second.reader);
        }

        if (found->second.keys.size() > 1)
        {
            out[InputLogPane::kInput].text = L"Keyboard";
            out[InputLogPane::kValue].text.clear();
        }

        return;
    }

    for (size_t at = first; at < rows.size(); at = GetNext (at))
    {
        dx += rows[at].event.payload.motion.dx;
        dy += rows[at].event.payload.motion.dy;
    }

    out[InputLogPane::kValue].text   = std::format (L"{}, {}", dx, dy);
    out[InputLogPane::kMeaning].text = L"HOST mouse moved " + out[InputLogPane::kValue].text;
}

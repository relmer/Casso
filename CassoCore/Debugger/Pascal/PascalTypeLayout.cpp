#include "Pch.h"

#include "Debugger/Pascal/PascalTypeLayout.h"

#include "Debugger/Pascal/PascalLibrary.h"
#include "Debugger/Pascal/PascalTokenizer.h"





static constexpr int   s_kMaxDepth   = 32;
static constexpr int   s_kMaxChar    = 255;
static constexpr char  s_kFirstLevel = 'A';





////////////////////////////////////////////////////////////////////////////////
//
//  PascalTypeLayout::FillArray
//
//  An array's least index is the one the code checks for or subtracts. When it does
//  neither, 0 is as good as any. The last one is from the check or the room.
//
////////////////////////////////////////////////////////////////////////////////

void PascalTypeLayout::FillArray (int node, int room, int depth)
{
    Node  & type    = m_graph.Get (node);
    int     perWord = (type.kind == Kind::Bytes) ? PascalTypes::kCharsPerWord : (type.kind == Kind::PackedArray) ? (std::max) (1, type.perWord) : 0;
    int     size    = 1;
    int     words   = (type.words > 0) ? type.words : room;
    int     count   = 0;



    if (type.kind == Kind::Array && type.element >= 0)
    {
        Fill (type.element, m_graph.Get (type.element).words, depth + 1);
        size = (std::max) (1, m_graph.GetWords (type.element));
    }

    if (type.hasRange)
    {
        return;
    }

    type.low = (type.bases.size() == 1) ? *type.bases.begin() : 0;
    count    = (perWord > 0) ? words * perWord : words / size;

    if (type.length > 0)
    {
        count = type.length;
    }

    if (count <= 0)
    {
        count = (std::max) (type.largest - type.low + 1, 1);
    }

    type.high     = type.low + count - 1;
    type.hasRange = true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalTypeLayout::FillRecord
//
////////////////////////////////////////////////////////////////////////////////

void PascalTypeLayout::FillRecord (int node, int room, int depth)
{
    std::map<int, int>  fields = m_graph.Get (node).fields;
    int                 end    = (std::max) (m_graph.Get (node).words, room);



    for (auto field = fields.begin(); field != fields.end(); ++field)
    {
        auto  next = std::next (field);
        int   last = (next != fields.end()) ? next->first : end;

        Fill (field->second, (std::max) (0, last - field->first), depth + 1);
    }

    m_graph.Get (node).words = m_graph.GetWords (node);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalTypeLayout::Fill
//
//  Sets the sizes the code doesn't indicate, from the words there are up to the next
//  variable, or 0 when that isn't known.
//
////////////////////////////////////////////////////////////////////////////////

void PascalTypeLayout::Fill (int node, int room, int depth)
{
    constexpr int  kDefaultLength = 80;
    int            root           = m_graph.Find (node);
    int            longest        = room * PascalTypes::kCharsPerWord - 1;



    if (depth > s_kMaxDepth || !m_filled.insert (root).second)
    {
        return;
    }

    Node  & type = m_graph.Get (root);

    switch (type.kind)
    {
        case Kind::None:
            type.words = (type.words > 0) ? type.words : (std::max) (1, room);
            break;

        case Kind::String:
            if (type.length == 0)
            {
                type.length = (type.words > 0) ? type.words * PascalTypes::kCharsPerWord - 1 : (room > 0 && longest < kDefaultLength) ? longest : kDefaultLength;
            }

            type.length = (std::min) (type.length, PascalTypes::kMaxStringLength);
            break;

        case Kind::Bytes:
        case Kind::Array:
        case Kind::PackedArray:
            FillArray (root, room, depth);
            break;

        case Kind::Record:
            FillRecord (root, room, depth);
            break;

        case Kind::Alternates:
        {
            std::vector<int>  alternates = type.alternates;

            for (int alternate : alternates)
            {
                Fill (alternate, m_graph.GetWords (alternate), depth + 1);
            }

            break;
        }

        case Kind::File:
            if (type.target >= 0)
            {
                Fill (type.target, m_graph.GetWords (type.target), depth + 1);
            }

            break;

        default:
            break;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalTypeLayout::MakeRange
//
////////////////////////////////////////////////////////////////////////////////

int PascalTypeLayout::MakeRange (int low, int high)
{
    return m_declarations->types.MakeSubrange (PascalTypes::kInteger, low, (std::max) (low, high));
}


int PascalTypeLayout::MakeCharRange (int low, int high)
{
    return m_declarations->types.MakeSubrange (PascalTypes::kChar, low, (std::max) (low, high));
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalTypeLayout::MakeFiller
//
//  Words the code doesn't use as anything.
//
////////////////////////////////////////////////////////////////////////////////

int PascalTypeLayout::MakeFiller (int words)
{
    return (words <= 1) ? PascalTypes::kInteger : m_declarations->types.MakeArray (MakeRange (1, words), PascalTypes::kInteger, false);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalTypeLayout::MakeColor
//
//  TURTLEGRAPHICS' type, which the unit declares.
//
////////////////////////////////////////////////////////////////////////////////

int PascalTypeLayout::MakeColor()
{
    std::vector<std::string>  identifiers;



    if (m_color < 0)
    {
        for (int i = 0; PascalLibraryRoutine::FindColor (i) != nullptr; i++)
        {
            identifiers.push_back (PascalLibraryRoutine::FindColor (i));
        }

        m_color = m_declarations->types.SetIdentifier (m_declarations->types.MakeEnumeration (std::move (identifiers)), "SCREENCOLOR");
    }

    return m_color;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalTypeLayout::MakeWord
//
//  A word with evidence of more than one type is the one that the others can be
//  made from: ORD of a pointer, a character, or a Boolean is an integer.
//
////////////////////////////////////////////////////////////////////////////////

int PascalTypeLayout::MakeWord (int node)
{
    const Node  & type      = m_graph.Get (node);
    int           most      = (type.bits > 0) ? (1 << type.bits) - 1 : 0;
    bool          isNumber  = (type.stored & (Node::kInteger | Node::kSoft | Node::kNumber)) != 0 || (type.hasRange && type.high > 1);
    bool          isBoolean = (type.uses & Node::kBoolean) != 0 && !isNumber && ((type.stored & Node::kBoolean) != 0 || (type.uses & Node::kInteger) == 0);
    bool          isChar    = (type.uses & Node::kChar) != 0 && (!type.hasRange || IsPrintable (type.low, type.high));
    int           pointer   = 0;



    if (type.isSet)
    {
        return m_declarations->types.MakeSet (MakeRange (0, type.bits - 1));
    }

    if (type.bits > 0)
    {
        if (type.bits == 1 && !type.hasRange && !(isNumber && !isBoolean))
        {
            return PascalTypes::kBoolean;
        }

        if (type.bits == PascalTypes::kCharBits && !type.hasRange && (isChar || (type.uses & Node::kInteger) == 0))
        {
            return PascalTypes::kChar;
        }

        return (type.hasRange && type.low >= 0 && (std::bit_width ((unsigned) type.high) == type.bits || (type.bits == PascalTypes::kCharBits && type.high < 1 << PascalTypes::kCharBits))) ? MakeRange (type.low, type.high) : MakeRange (0, most);
    }

    if ((type.uses & Node::kPointer) != 0)
    {
        int   target   = (type.target >= 0) ? m_graph.Find (type.target) : -1;
        auto  found    = m_pointerTypes.find (target);
        bool  isStored = (type.stored & (Node::kInteger | Node::kSoft | Node::kNumber | Node::kFlag)) != 0 && !m_plain.contains (m_graph.Find (node));

        if (found != m_pointerTypes.end())
        {
            pointer = found->second;
        }
        else
        {
            pointer                = m_declarations->types.MakePointer (PascalTypes::kInteger);
            m_pointerTypes[target] = pointer;

            if (target >= 0)
            {
                m_pointers.push_back ({ pointer, target });
            }
        }

        //  Only a variant record can have an integer where it has a pointer.
        return isStored ? MakeVariants ({ PascalTypes::kInteger, pointer }) : pointer;
    }

    if ((type.uses & Node::kColor) != 0)
    {
        return MakeColor();
    }

    if (isChar)
    {
        return type.hasRange ? MakeCharRange (type.low, type.high) : PascalTypes::kChar;
    }

    if (isBoolean)
    {
        return PascalTypes::kBoolean;
    }

    return type.hasRange ? MakeRange (type.low, type.high) : PascalTypes::kInteger;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalTypeLayout::MakeSet
//
//  A set's size in words is all that is known of its last element.
//
////////////////////////////////////////////////////////////////////////////////

int PascalTypeLayout::MakeSet (int node)
{
    const Node  & type   = m_graph.Get (node);
    int           last   = (std::max) (1, type.words) * PascalTypes::kWordBits - 1;
    bool          isChar = type.element >= 0 && (m_graph.Get (type.element).uses & Node::kChar) != 0;



    if (isChar && last == s_kMaxChar)
    {
        return m_declarations->types.MakeSet (PascalTypes::kChar);
    }

    return m_declarations->types.MakeSet ((isChar && IsPrintable (' ', last)) ? MakeCharRange (' ', last) : MakeRange (0, last));
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalTypeLayout::MakeArray
//
////////////////////////////////////////////////////////////////////////////////

int PascalTypeLayout::MakeArray (int node)
{
    Node   type    = m_graph.Get (node);
    int    element = (type.element >= 0) ? MakeType (type.element) : (type.kind == Kind::Bytes) ? PascalTypes::kChar : PascalTypes::kInteger;
    int    uses    = (type.index >= 0) ? m_graph.Get (type.index).uses : 0;
    bool   isChar  = (uses & Node::kChar) != 0 && (uses & Node::kInteger) == 0 && IsPrintable (type.low, type.high);
    bool   isFlag  = uses == Node::kBoolean && type.low == 0 && type.high == 1;
    int    index   = isFlag ? PascalTypes::kBoolean : isChar ? MakeCharRange (type.low, type.high) : MakeRange (type.low, type.high);
    int    result  = m_declarations->types.MakeArray (index, element, type.kind != Kind::Array);



    return (result != PascalTypes::kUnknown) ? result : MakeFiller (m_graph.GetWords (node));
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalTypeLayout::MakeVariants
//
//  A record whose variants are each one of the types, at the same words.
//
////////////////////////////////////////////////////////////////////////////////

int PascalTypeLayout::MakeVariants (const std::vector<int> & types)
{
    std::vector<PascalField>  fields;
    int                       size   = 0;
    int                       number = ++m_records;



    for (size_t i = 0; i < types.size(); i++)
    {
        PascalField  field;

        field.identifier = std::format ("R{}V{}", number, i);
        field.variant    = std::to_string (i);
        field.part.type  = types[i];
        size             = (std::max) (size, m_declarations->types.Get (types[i]).size);
        fields.push_back (std::move (field));
    }

    return m_declarations->types.MakeRecord (std::move (fields), size, false);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalTypeLayout::MakeBits
//
//  A packed record's fields. The compiler puts them in a word from its first bit, so
//  bits the code doesn't use are a field too.
//
////////////////////////////////////////////////////////////////////////////////

int PascalTypeLayout::MakeBits (const std::vector<Item> & items)
{
    std::vector<PascalField>  fields;
    int                       number = ++m_records;
    int                       at     = items[0].offset * PascalTypes::kWordBits;



    auto  add = [&] (int position, int width, int type)
    {
        PascalField  field;

        field.part = { type, position / PascalTypes::kWordBits - items[0].offset, position % PascalTypes::kWordBits, width };
        field.identifier = std::format ("R{}F{}{}", number, field.part.offset, (char) (s_kFirstLevel + field.part.bitOffset));
        fields.push_back (std::move (field));
    };

    for (const Item & item : items)
    {
        int  position = item.offset * PascalTypes::kWordBits + item.bit;

        while (at < position)
        {
            int  width = (std::min) ((std::min) (position - at, PascalTypes::kWordBits - at % PascalTypes::kWordBits), PascalTypes::kWordBits - 1);

            add (at, width, MakeRange (0, (1 << width) - 1));
            at += width;
        }

        add (position, item.width, item.type);
        at = position + item.width;
    }

    //  And so the last one the code uses isn't the last one there is.
    if (at % PascalTypes::kWordBits != 0)
    {
        add (at, PascalTypes::kWordBits - at % PascalTypes::kWordBits, MakeRange (0, (1 << (PascalTypes::kWordBits - at % PascalTypes::kWordBits)) - 1));
        at += PascalTypes::kWordBits - at % PascalTypes::kWordBits;
    }

    return m_declarations->types.MakeRecord (std::move (fields), (at + PascalTypes::kWordBits - 1) / PascalTypes::kWordBits - items[0].offset, true);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalTypeLayout::MakePacked
//
//  A packed record of whole words and of words with fields in their bits.
//
////////////////////////////////////////////////////////////////////////////////

int PascalTypeLayout::MakePacked (int node, const std::vector<Item> & parts, const std::vector<Item> & packed)
{
    constexpr int             kWord   = PascalTypes::kWordBits;
    int                       words   = m_graph.GetWords (node);
    int                       number  = ++m_records;
    int                       at      = 0;
    std::vector<Item>         items   = parts;
    std::vector<PascalField>  fields;



    auto  add = [&] (int position, int width, int type)
    {
        PascalField  field;



        field.part       = { type, position / kWord, position % kWord, width };
        field.identifier = std::format ("R{}F{}", number, field.part.offset) + ((width > 0) ? std::string (1, (char) (s_kFirstLevel + field.part.bitOffset)) : std::string());

        fields.push_back (std::move (field));
        at = position + ((width > 0) ? width : m_declarations->types.Get (type).size * kWord);
    };



    items.insert (items.end(), packed.begin(), packed.end());
    std::ranges::stable_sort (items, {}, [] (const Item & item) { return item.offset * PascalTypes::kWordBits + item.bit; });
    items.push_back ({ words, 0, PascalTypes::kUnknown });

    for (const Item & item : items)
    {
        int   position = item.offset * kWord + item.bit;
        bool  isByte   = item.bit == PascalTypes::kCharBits && item.width == PascalTypes::kCharBits && at / kWord == item.offset && item.offset + 1 < words;

        if (position < at)
        {
            continue;
        }

        //  The compiler moves the last field of a word to its second byte.
        while (at < position && !isByte)
        {
            int  rest  = kWord - at % kWord;
            int  width = (std::min) (position - at, rest);

            if (width == kWord)
            {
                add (at, 0, PascalTypes::kInteger);
            }
            else
            {
                add (at, width, MakeRange (0, (1 << width) - 1));
            }
        }

        if (item.offset < words)
        {
            add (position, item.width, item.type);
        }
    }

    return m_declarations->types.MakeRecord (std::move (fields), words, true);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalTypeLayout::MakeRecord
//
//  Fields the code uses in the same words are in a separate record with a
//  variant for each.
//
////////////////////////////////////////////////////////////////////////////////

int PascalTypeLayout::MakeRecord (int node)
{
    const Node                 & type      = m_graph.Get (node);
    std::map<int, int>           parts     = type.fields;
    std::map<Node::Bits, int>    bits      = type.bitFields;
    int                          words     = m_graph.GetWords (node);
    std::vector<Item>            items;
    std::vector<Item>            packed;
    std::vector<PascalField>     fields;
    int                          number    = 0;
    int                          at        = 0;
    bool                         isWidened = false;
    bool                         isOne     = !type.isWhole && bits.empty() && parts.size() <= 1 && (parts.empty() || parts.begin()->first == 0);



    //  All the code uses is one part.
    if (isOne && parts.empty())
    {
        return MakeFiller (words);
    }

    if (isOne && (m_graph.GetWords (parts.begin()->second) >= words || m_graph.Get (parts.begin()->second).kind == Kind::File))
    {
        return MakeType (parts.begin()->second);
    }

    for (const auto & [key, field] : bits)
    {
        isWidened = isWidened || (PascalTypeGraph::IsWidened (key, m_graph.Get (field)) && std::get<0> (key) + 1 < words);

        Item  item = { std::get<0> (key), 1, MakeType (field), std::get<1> (key), std::get<2> (key) };

        //  A field in the bits of the one before it can't be in the same type.
        if (packed.empty() || packed.back().offset * PascalTypes::kWordBits + packed.back().bit + packed.back().width <= item.offset * PascalTypes::kWordBits + item.bit)
        {
            packed.push_back (item);
        }
    }

    if (parts.empty() && !packed.empty() && packed[0].offset == 0 && packed.back().offset + 1 == words)
    {
        return MakeBits (packed);
    }

    for (const auto & [offset, field] : parts)
    {
        int  made = MakeType (field);

        items.push_back ({ offset, m_declarations->types.Get (made).size, made });
    }

    if (isWidened)
    {
        return MakePacked (node, items, packed);
    }

    for (size_t i = 0; i < packed.size();)
    {
        size_t  end = i;

        while (end < packed.size() && packed[end].offset == packed[i].offset)
        {
            end++;
        }

        items.push_back ({ packed[i].offset, 1, MakeBits (std::vector<Item> (packed.begin() + (ptrdiff_t) i, packed.begin() + (ptrdiff_t) end)) });
        i = end;
    }

    std::ranges::stable_sort (items, {}, &Item::offset);
    number = ++m_records;

    auto  add = [&] (int offset, int made)
    {
        PascalField  field;

        field.identifier  = std::format ("R{}F{}", number, offset);
        field.part.type   = made;
        field.part.offset = offset;
        fields.push_back (std::move (field));
        at = offset + m_declarations->types.Get (made).size;
    };

    for (size_t i = 0; i < items.size();)
    {
        size_t            end  = i + 1;
        int               last = items[i].offset + items[i].words;
        std::vector<int>  variants;

        while (end < items.size() && items[end].offset < last)
        {
            last = (std::max) (last, items[end].offset + items[end].words);
            end++;
        }

        if (items[i].offset > at)
        {
            add (at, MakeFiller (items[i].offset - at));
        }

        if (end == i + 1)
        {
            add (items[i].offset, items[i].type);
            i = end;
            continue;
        }

        for (size_t k = i; k < end; k++)
        {
            int  before = items[k].offset - items[i].offset;

            if (before == 0)
            {
                variants.push_back (items[k].type);
                continue;
            }

            PascalField  gap;
            PascalField  field;
            int          inner = ++m_records;

            gap.identifier    = std::format ("R{}F0", inner);
            gap.part.type     = MakeFiller (before);
            field.identifier  = std::format ("R{}F{}", inner, before);
            field.part.type   = items[k].type;
            field.part.offset = before;
            variants.push_back (m_declarations->types.MakeRecord ({ gap, field }, before + items[k].words, false));
        }

        add (items[i].offset, MakeVariants (variants));
        i = end;
    }

    if (at < words)
    {
        add (at, MakeFiller (words - at));
    }

    return m_declarations->types.MakeRecord (std::move (fields), (std::max) (at, 1), false);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalTypeLayout::MakeType
//
//  A node's type, made the first time. A node that is a part of itself, as only
//  damaged code makes, is an integer there.
//
////////////////////////////////////////////////////////////////////////////////

int PascalTypeLayout::MakeType (int node)
{
    int   root   = m_graph.Find (node);
    auto  found  = m_types.find (root);
    int   result = PascalTypes::kInteger;



    if (found != m_types.end())
    {
        return found->second;
    }

    if (!m_making.insert (root).second)
    {
        return PascalTypes::kInteger;
    }

    Fill (root, m_graph.GetWords (root), 0);

    PascalTypes  & types = m_declarations->types;
    Node           type  = m_graph.Get (root);

    switch (type.kind)
    {
        case Kind::None:
            result = MakeFiller (type.words);
            break;

        case Kind::Word:
            result = MakeWord (root);
            break;

        case Kind::Real:
            result = PascalTypes::kReal;
            break;

        case Kind::LongInteger:
            result = types.MakeLongInteger ((std::clamp) ((type.words - 1) * PascalTypes::kDigitsPerWord, 1, PascalTypes::kMaxLongDigits));
            break;

        case Kind::Set:
            result = MakeSet (root);
            break;

        case Kind::String:
            result = (type.length == types.Get (PascalTypes::kString).length) ? PascalTypes::kString : types.MakeString (type.length);
            break;

        case Kind::Bytes:
        case Kind::Array:
        case Kind::PackedArray:
            result = MakeArray (root);
            break;

        case Kind::Record:
            result = MakeRecord (root);
            break;

        case Kind::File:
            result = (type.length == PascalFileOpening::kText)        ? PascalTypes::kText :
                     (type.length == PascalFileOpening::kInteractive) ? PascalTypes::kInteractive :
                     (type.length == PascalFileOpening::kUntyped)     ? types.MakeFile (-1) : types.MakeFile (MakeType (type.target));
            break;

        case Kind::Alternates:
        {
            std::vector<int>  variants;
            bool              hasSet = std::ranges::any_of (type.alternates, [&] (int alternate) { return m_graph.Get (alternate).kind == Kind::Set; });
            auto              file   = std::ranges::find_if (type.alternates, [&] (int alternate) { return m_graph.Get (alternate).kind == Kind::File; });

            //  A record can't have a file in it.
            if (file != type.alternates.end())
            {
                result = MakeType (*file);
                break;
            }

            //  A constant is no evidence of an integer: a set of one word has one too.
            for (int alternate : type.alternates)
            {
                const Node  & one        = m_graph.Get (alternate);
                bool          isConstant = hasSet && one.kind == Kind::Word && (one.uses & ~(Node::kNumber | Node::kFlag)) == 0 && !one.hasRange;

                if (!isConstant)
                {
                    variants.push_back (MakeType (alternate));
                }
            }

            result = variants.empty() ? PascalTypes::kInteger : (variants.size() == 1) ? variants[0] : MakeVariants (variants);
            break;
        }

        default:
            break;
    }

    m_making.erase (root);
    m_types[root] = result;

    return result;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalTypeLayout::MakeTargets
//
//  The types that pointers are to, each made after the pointer's type, since a record
//  can have a pointer to itself.
//
////////////////////////////////////////////////////////////////////////////////

void PascalTypeLayout::MakeTargets()
{
    while (!m_pointers.empty())
    {
        auto  [pointer, node] = m_pointers.front();

        m_pointers.pop_front();
        m_declarations->types.SetTarget (pointer, MakeType (node));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalTypeLayout::GetSuffix
//
//  A letter for a procedure inside another, so its variables don't have the
//  identifiers of the outer one's.
//
////////////////////////////////////////////////////////////////////////////////

std::string PascalTypeLayout::GetSuffix (int procedure) const
{
    int  level = m_tree.GetDepth (procedure);



    return (level > 1) ? std::string (1, (char) (s_kFirstLevel + level - 1)) : std::string();
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalTypeLayout::AddVariable
//
////////////////////////////////////////////////////////////////////////////////

void PascalTypeLayout::AddVariable (PascalScope & ioScope, const std::string & identifier, int type, int offset)
{
    PascalVariable  variable;



    variable.identifier = identifier;
    variable.type       = type;
    variable.offset     = offset;

    ioScope.variables.push_back (std::move (variable));
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalTypeLayout::AddParameters
//
//  The last parameter has the lowest word.
//
////////////////////////////////////////////////////////////////////////////////

void PascalTypeLayout::AddParameters (int procedure, PascalScope & ioScope)
{
    const PascalTreeProcedure             & owner      = m_tree.procedures[(size_t) procedure];
    std::vector<PascalInferredParameter>    parameters = m_inference.GetParameters (procedure);
    std::string                             suffix     = GetSuffix (procedure);



    std::ranges::reverse (parameters);

    for (size_t i = 0; i < parameters.size(); i++)
    {
        const PascalInferredParameter  & parameter = parameters[i];
        auto                             copy      = std::ranges::find (owner.copies, parameter.offset, &PascalCopy::parameter);
        bool                             isCopied  = copy != owner.copies.end();
        int                              node      = m_inference.GetCell ({ owner.frame, isCopied ? copy->offset : parameter.offset });
        int                              type      = 0;

        if (parameter.isByReference && !isCopied)
        {
            type = MakeType (m_graph.GetTarget (m_graph.NeedWord (node)));
        }
        else
        {
            m_plain.insert (m_graph.Find (node));
            Fill (node, isCopied ? copy->words : parameter.words, 0);
            type = MakeType (node);
        }

        AddVariable (ioScope, std::format ("P{}{}", i + 1, suffix), type, isCopied ? copy->offset : parameter.offset);

        ioScope.variables.back().isParameter   = true;
        ioScope.variables.back().isByReference = parameter.isByReference && !isCopied;
        ioScope.variables.back().source        = isCopied ? parameter.offset : 0;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalTypeLayout::AddLocals
//
//  Every word up to the first that the compiler added is a variable's, so the ones
//  after a word the code never uses have the same words when the text is compiled.
//
////////////////////////////////////////////////////////////////////////////////

void PascalTypeLayout::AddLocals (int procedure, PascalScope & ioScope)
{
    const PascalTreeProcedure  & owner  = m_tree.procedures[(size_t) procedure];
    bool                         isMain = IsOuter (procedure);
    int                          at     = owner.identifiers.empty() ? owner.parameterWords + 1 : owner.identifiers.begin()->first;
    int                          end    = m_inference.GetFirstTemporary (procedure);
    std::vector<int>             offsets;
    std::string                  suffix = GetSuffix (procedure);



    for (const PascalCopy & copy : owner.copies)
    {
        at = (std::max) (at, copy.offset + copy.words);
    }

    //  A program's parameters are the operating system's.
    for (int word = 1; word <= owner.parameterWords && isMain; word++)
    {
        if (m_inference.GetCells().contains ({ owner.frame, word }))
        {
            AddVariable (ioScope, std::format ("G{}", word), MakeType (m_inference.GetCell ({ owner.frame, word })), word);
            ioScope.variables.back().isParameter = true;
        }
    }

    for (const auto & [cell, node] : m_inference.GetCells())
    {
        if (cell.scope == owner.frame && cell.offset >= at && cell.offset < PascalTree::kFirstWith && (cell.offset < end || isMain))
        {
            offsets.push_back (cell.offset);
        }
    }

    for (size_t i = 0; i <= offsets.size(); i++)
    {
        int  offset = (i < offsets.size()) ? offsets[i] : end;
        int  limit  = (i + 1 < offsets.size()) ? offsets[i + 1] : end;
        int  node   = 0;
        int  type   = 0;

        if (offset > at)
        {
            AddVariable (ioScope, std::format ("{}{}{}", isMain ? 'G' : 'L', at, suffix), MakeFiller (offset - at), at);
        }

        if (i == offsets.size())
        {
            break;
        }

        node = m_inference.GetCell ({ owner.frame, offset });
        Fill (node, (std::max) (1, limit - offset), 0);
        type = MakeType (node);

        AddVariable (ioScope, owner.identifiers.contains (offset) ? owner.identifiers.at (offset) : std::format ("{}{}{}", isMain ? 'G' : 'L', offset, suffix), type, offset);
        at = offset + m_declarations->types.Get (type).size;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalTypeLayout::AddProcedure
//
////////////////////////////////////////////////////////////////////////////////

void PascalTypeLayout::AddProcedure (int procedure)
{
    const PascalTreeProcedure  & owner = m_tree.procedures[(size_t) procedure];
    PascalScope                  scope;



    scope.segment       = owner.segment;
    scope.procedure     = owner.number;
    scope.parent        = owner.parent;
    scope.isGlobal      = IsOuter (procedure);
    scope.parameterSize = owner.parameterWords;
    scope.dataSize      = owner.dataWords;
    scope.identifier    = scope.isGlobal                ? m_tree.segments[owner.segment] :
                          (owner.segment == kProgram)   ? std::format ("{}{}", owner.IsFunction() ? "FUNC" : "PROC", owner.number) :
                          (owner.number == 1)           ? m_tree.segments[owner.segment] : std::format ("S{}P{}", owner.segment, owner.number);

    if (owner.frame == procedure)
    {
        if (owner.IsFunction())
        {
            m_plain.insert (m_graph.Find (m_inference.GetCell ({ procedure, 1 })));
            AddVariable (scope, scope.identifier, MakeType (m_inference.GetCell ({ procedure, 1 })), 1);
            scope.variables.back().isResult = true;
        }

        if (!scope.isGlobal)
        {
            AddParameters (procedure, scope);
        }

        if (owner.failure.empty() && !owner.isAssembly)
        {
            AddLocals (procedure, scope);
        }
    }

    m_declarations->scopes.push_back (std::move (scope));
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalTypeLayout::AddOthers
//
//  The variables of units and of the operating system that the program uses. INPUT,
//  OUTPUT, and KEYBOARD are the ones every program has.
//
////////////////////////////////////////////////////////////////////////////////

void PascalTypeLayout::AddOthers()
{
    static constexpr const char  * s_kFiles[] = { nullptr, nullptr, "INPUT", "OUTPUT", "KEYBOARD" };



    for (const auto & [cell, node] : std::map<PascalCell, int> (m_inference.GetCells()))
    {
        bool         isSystem = cell.scope == PascalCell::kSystem;
        bool         isFile   = isSystem && cell.offset < (int) std::size (s_kFiles) && s_kFiles[cell.offset] != nullptr;
        std::string  identifier;

        if (cell.scope >= 0)
        {
            continue;
        }

        if (!m_others.contains (cell.scope))
        {
            PascalScope  scope;

            scope.isGlobal         = true;
            scope.segment          = isSystem ? 0 : PascalCell::kUnit - cell.scope;
            scope.procedure        = 1;
            m_others[cell.scope]   = (int) m_declarations->scopes.size();
            m_declarations->scopes.push_back (std::move (scope));
        }

        identifier = isFile ? s_kFiles[cell.offset] : isSystem ? std::format ("SYS{}", cell.offset) : std::format ("U{}V{}", PascalCell::kUnit - cell.scope, cell.offset);
        AddVariable (m_declarations->scopes[(size_t) m_others[cell.scope]], identifier, isFile ? PascalTypes::kInteractive : MakeType (node), cell.offset);
        m_declarations->scopes[(size_t) m_others[cell.scope]].variables.back().isByReference = isFile;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalTypeLayout::Declare
//
//  Arrays, records, sets, and pointers get an identifier. A string, a subrange, or
//  another type a declaration can have in place gets one only where the compiler
//  takes nothing but an identifier: for a parameter, and after a pointer's ^.
//
////////////////////////////////////////////////////////////////////////////////

void PascalTypeLayout::Declare (int type)
{
    using TypeKind = PascalType::Kind;

    PascalTypes        & types   = m_declarations->types;
    const PascalType     of      = types.Get (type);
    bool                 isOwn   = of.kind == TypeKind::Array || of.kind == TypeKind::Record || of.kind == TypeKind::Pointer;
    const char         * prefix  = "";
    std::string  text;
    std::string  identifier;
    bool         isNew      = true;
    bool         isNeeded   = false;



    if (!of.identifier.empty())
    {
        return;
    }

    isNeeded = !isOwn && m_needed.contains (types.GetDefinition (type));

    switch (of.kind)
    {
        case TypeKind::Array:       prefix = "ARR";                          break;
        case TypeKind::Record:      prefix = "REC";                          break;
        case TypeKind::Pointer:     prefix = "PTR";                          break;
        case TypeKind::Set:         prefix = "SET";                          break;
        case TypeKind::String:      prefix = isNeeded ? "STR"  : "";  break;
        case TypeKind::LongInteger: prefix = isNeeded ? "LONG" : "";  break;
        case TypeKind::Subrange:    prefix = isNeeded ? "RNG"  : "";  break;
        case TypeKind::File:        prefix = isNeeded ? "FILE" : "";  break;
        default:                                                             break;
    }

    if (*prefix != '\0' && !m_visited.insert (type).second)
    {
        return;
    }

    if (of.kind == TypeKind::Pointer)
    {
        m_targets.push_back (of.base);
    }
    else if (of.kind == TypeKind::Array || of.kind == TypeKind::File)
    {
        Declare (of.base);
    }

    for (const PascalField & field : of.fields)
    {
        Declare (field.part.type);
    }

    if (*prefix == '\0')
    {
        return;
    }

    text  = isOwn ? std::string() : types.GetDefinition (type);
    isNew = isOwn || !m_definitions.contains (text);

    if (isNew)
    {
        identifier = std::format ("{}{}", prefix, (of.length > 0) ? of.length : ++m_counts[prefix]);
    }
    else
    {
        identifier = m_definitions[text];
    }

    if (!isOwn)
    {
        m_definitions[text] = identifier;
    }

    types.SetIdentifier (type, identifier);

    if (isNew)
    {
        m_declared.push_back (type);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalTypeLayout::DeclareTypes
//
////////////////////////////////////////////////////////////////////////////////

void PascalTypeLayout::DeclareTypes()
{
    const PascalTypes  & types = m_declarations->types;



    for (const PascalScope & scope : m_declarations->scopes)
    {
        for (const PascalVariable & variable : scope.variables)
        {
            if (variable.isParameter || variable.isResult)
            {
                m_needed.insert (types.GetDefinition (variable.type));
            }
        }
    }

    for (int type = 0; type < (int) types.GetCount(); type++)
    {
        if (types.Get (type).kind == PascalType::Kind::Pointer)
        {
            m_needed.insert (types.GetDefinition (types.Get (type).base));
        }
    }

    for (const PascalScope & scope : m_declarations->scopes)
    {
        for (const PascalVariable & variable : scope.variables)
        {
            Declare (variable.type);

            while (!m_targets.empty())
            {
                int  target = m_targets.front();

                m_targets.pop_front();
                Declare (target);
            }
        }
    }

    for (const auto & [cell, type] : m_withs)
    {
        Declare (type);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalTypeLayout::Run
//
////////////////////////////////////////////////////////////////////////////////

void PascalTypeLayout::Run (PascalDeclarations & outDeclarations)
{
    m_declarations = &outDeclarations;

    if (m_tree.isApple3)
    {
        m_declarations->types.SetApple3();
    }

    for (size_t i = 0; i < m_tree.procedures.size(); i++)
    {
        AddProcedure ((int) i);
    }

    AddOthers();

    for (const auto & [cell, node] : std::map<PascalCell, int> (m_inference.GetCells()))
    {
        if (cell.offset >= PascalTree::kFirstWith)
        {
            m_withs[cell] = MakeType (m_graph.GetTarget (m_graph.NeedWord (node)));
        }
    }

    MakeTargets();
    DeclareTypes();

    for (PascalScope & scope : m_declarations->scopes)
    {
        for (int type : (scope.parent < 0) ? m_declared : std::vector<int>())
        {
            scope.types[PascalTokenizer::GetSignificant (m_declarations->types.Get (type).identifier)] = type;
        }
    }
}

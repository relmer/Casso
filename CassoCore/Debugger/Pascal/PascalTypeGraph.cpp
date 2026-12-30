#include "Pch.h"

#include "Debugger/Pascal/PascalTypeGraph.h"

#include "Debugger/Pascal/PascalType.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PascalTypeGraph::Add
//
////////////////////////////////////////////////////////////////////////////////

int PascalTypeGraph::Add (Kind kind)
{
    int  node = (int) m_nodes.size();



    m_nodes.emplace_back().kind = kind;
    m_links.push_back (node);

    return node;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalTypeGraph::Find
//
////////////////////////////////////////////////////////////////////////////////

int PascalTypeGraph::Find (int node) const
{
    while (m_links[(size_t) node] != node)
    {
        node = m_links[(size_t) node];
    }

    return node;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalTypeGraph::GetWords
//
//  The size of a node, as far as the code indicates it.
//
////////////////////////////////////////////////////////////////////////////////

int PascalTypeGraph::GetWords (int node, int depth) const
{
    const PascalTypeNode  & type  = Get (node);
    int                     words = type.words;



    if (depth > kMaxDepth)
    {
        return words;
    }

    switch (type.kind)
    {
        case Kind::Word:
            return 1;

        case Kind::Real:
            return 2;

        case Kind::String:
            return (type.length > 0) ? type.length / PascalTypes::kCharsPerWord + 1 : words;

        case Kind::Bytes:
            return (words > 0) ? words : type.hasRange ? (type.high - type.low) / PascalTypes::kCharsPerWord + 1 : 0;

        case Kind::Array:
            return type.hasRange ? (type.high - type.low + 1) * (std::max) (1, GetWords (type.element, depth + 1)) : words;

        case Kind::PackedArray:
            return type.hasRange ? (type.high - type.low) / type.perWord + 1 : words;

        case Kind::Record:
            for (const auto & [offset, field] : type.fields)
            {
                words = (std::max) (words, offset + (std::max) (1, GetWords (field, depth + 1)));
            }

            for (const auto & [bits, field] : type.bitFields)
            {
                words = (std::max) (words, std::get<0> (bits) + 1);
            }

            return words;

        case Kind::Alternates:
            for (int alternate : type.alternates)
            {
                words = (std::max) (words, GetWords (alternate, depth + 1));
            }

            return words;

        default:
            return words;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalTypeGraph::IsWidened
//
////////////////////////////////////////////////////////////////////////////////

bool PascalTypeGraph::IsWidened (const PascalTypeNode::Bits & bits, const PascalTypeNode & field)
{
    constexpr int  kByte = PascalTypes::kCharBits;



    return std::get<1> (bits) == kByte && std::get<2> (bits) == kByte && field.hasRange && field.low >= 0 && std::bit_width ((unsigned) field.high) < kByte;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalTypeGraph::MakeRecord
//
//  What the node was becomes the record's first field.
//
////////////////////////////////////////////////////////////////////////////////

void PascalTypeGraph::MakeRecord (int node)
{
    int             root  = Find (node);
    int             first = 0;
    PascalTypeNode  record;



    if (m_nodes[(size_t) root].kind == Kind::Record)
    {
        return;
    }

    record.kind = Kind::Record;

    if (m_nodes[(size_t) root].kind == Kind::None)
    {
        record.words = m_nodes[(size_t) root].words;
    }
    else
    {
        first                     = Add();
        m_nodes[(size_t) first]   = m_nodes[(size_t) root];
        record.fields[0]          = first;
    }

    m_nodes[(size_t) root] = std::move (record);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalTypeGraph::MakeAlternates
//
////////////////////////////////////////////////////////////////////////////////

void PascalTypeGraph::MakeAlternates (int node)
{
    int             root  = Find (node);
    int             first = 0;
    PascalTypeNode  both;



    if (m_nodes[(size_t) root].kind == Kind::Alternates)
    {
        return;
    }

    first                   = Add();
    m_nodes[(size_t) first] = m_nodes[(size_t) root];
    both.kind               = Kind::Alternates;
    both.alternates.push_back (first);
    m_nodes[(size_t) root] = std::move (both);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalTypeGraph::NeedAlternate
//
////////////////////////////////////////////////////////////////////////////////

int PascalTypeGraph::NeedAlternate (int node, Kind kind, int words)
{
    int  added = 0;



    MakeAlternates (node);

    for (int alternate : Get (node).alternates)
    {
        const PascalTypeNode  & type = Get (alternate);

        if (type.kind == kind && (words == 0 || type.words == 0 || type.words == words))
        {
            return Need (alternate, kind, words);
        }
    }

    added             = Add (kind);
    Get (added).words = words;
    Get (node).alternates.push_back (added);

    return added;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalTypeGraph::Need
//
//  A record's first field is at the record's address, so the code to use one is
//  the same as for the record when nothing else indicates the size.
//
////////////////////////////////////////////////////////////////////////////////

int PascalTypeGraph::Need (int node, Kind kind, int words)
{
    PascalTypeNode  & type = Get (node);
    int               size = GetWords (node);



    if (type.kind == Kind::Word && type.bits > 0 && kind == Kind::Set)
    {
        type.isSet = true;
        return Find (node);
    }

    if (type.kind == Kind::None)
    {
        if (IsSmaller (words, size))
        {
            MakeRecord (node);
            Get (node).words = size;
            return Need (GetField (node, 0), kind, words);
        }

        type.kind  = kind;
        type.words = (words > 0) ? words : type.words;
        return Find (node);
    }

    if (type.kind == Kind::Alternates)
    {
        return NeedAlternate (node, kind, words);
    }

    if (type.kind == kind && !(IsSmaller (words, size) && kind == Kind::Record) && !(IsSmaller (type.words, words) || IsSmaller (words, type.words)))
    {
        type.words = (words > 0) ? words : type.words;
        return Find (node);
    }

    if (type.kind == Kind::Record)
    {
        return Need (GetField (node, 0), kind, words);
    }

    //  The words are more than what they were used as.
    if (kind == Kind::Record || (type.kind == kind && IsSmaller (type.words, words)))
    {
        MakeRecord (node);
        SetWords (node, words);
        return (kind == Kind::Record) ? Find (node) : NeedAlternate (node, kind, words);
    }

    //  A string's characters.
    if ((type.kind == Kind::String && kind == Kind::Bytes) || (type.kind == Kind::Bytes && kind == Kind::String))
    {
        type.kind   = Kind::String;
        type.length = (type.kind == Kind::Bytes) ? 0 : type.length;
        return Find (node);
    }

    return NeedAlternate (node, kind, words);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalTypeGraph::NeedWord
//
////////////////////////////////////////////////////////////////////////////////

int PascalTypeGraph::NeedWord (int node, int uses)
{
    int  word = Need (node, Kind::Word, 1);



    Get (word).uses |= uses;
    return word;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalTypeGraph::GetTarget
//
////////////////////////////////////////////////////////////////////////////////

int PascalTypeGraph::GetTarget (int pointer)
{
    int  target = 0;



    if (Get (pointer).target < 0)
    {
        target                 = Add (Kind::Record);
        Get (pointer).target   = target;
    }

    return Get (pointer).target;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalTypeGraph::GetField
//
////////////////////////////////////////////////////////////////////////////////

int PascalTypeGraph::GetField (int node, int offset)
{
    int  record = 0;
    int  field  = 0;



    if (Get (node).kind == Kind::Alternates)
    {
        record = NeedAlternate (node, Kind::Record, 0);
    }
    else
    {
        MakeRecord (node);
        record = Find (node);
    }

    if (!Get (record).fields.contains (offset))
    {
        field                         = Add();
        Get (record).fields[offset]   = field;
    }

    return Get (record).fields[offset];
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalTypeGraph::GetBits
//
////////////////////////////////////////////////////////////////////////////////

int PascalTypeGraph::GetBits (int node, int word, int bit, int width)
{
    PascalTypeNode::Bits  key    = { word, bit, width };
    int                   record = 0;
    int                   field  = 0;



    if (Get (node).kind == Kind::Alternates)
    {
        record = NeedAlternate (node, Kind::Record, 0);
    }
    else
    {
        MakeRecord (node);
        record = Find (node);
    }

    if (!Get (record).bitFields.contains (key))
    {
        field                           = Add (Kind::Word);
        Get (field).bits                = width;
        Get (record).bitFields[key]     = field;
    }

    return Get (record).bitFields[key];
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalTypeGraph::GetElement
//
////////////////////////////////////////////////////////////////////////////////

int PascalTypeGraph::GetElement (int node, int words)
{
    int  array   = 0;
    int  element = 0;



    //  The elements of the array that is there already can be of another size.
    if (Get (node).kind == Kind::Alternates)
    {
        for (int alternate : Get (node).alternates)
        {
            if (Get (alternate).kind == Kind::Array && Get (Get (alternate).element).words == words)
            {
                return Find (alternate);
            }
        }

        array = Add (Kind::Array);
        Get (node).alternates.push_back (array);
    }
    else
    {
        array = Need (node, Kind::Array);

        if (Get (array).element >= 0 && Get (Get (array).element).words != words && GetWords (Get (array).element) != words)
        {
            MakeAlternates (array);
            return GetElement (array, words);
        }
    }

    if (Get (array).element < 0)
    {
        element              = Add();
        Get (element).words  = words;
        Get (array).element  = element;
    }

    return Find (array);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalTypeGraph::GetPacked
//
////////////////////////////////////////////////////////////////////////////////

int PascalTypeGraph::GetPacked (int node, int perWord, int bits)
{
    int  array   = 0;
    int  element = 0;



    //  The elements of the array that is there already can be of another size.
    if (Get (node).kind == Kind::Alternates)
    {
        for (int alternate : Get (node).alternates)
        {
            if (Get (alternate).kind == Kind::PackedArray && Get (alternate).perWord == perWord)
            {
                return Find (alternate);
            }
        }

        array = Add (Kind::PackedArray);
        Get (node).alternates.push_back (array);
    }
    else
    {
        array = Need (node, Kind::PackedArray);

        if (Get (array).element >= 0 && Get (array).perWord != perWord)
        {
            MakeAlternates (array);
            return GetPacked (array, perWord, bits);
        }
    }

    if (Get (array).element < 0)
    {
        element              = Add (Kind::Word);
        Get (element).bits   = bits;
        Get (array).element  = element;
        Get (array).perWord  = perWord;
        Get (array).bits     = bits;
    }

    return Find (array);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalTypeGraph::GetByte
//
//  A string stays one, and other words are packed characters.
//
////////////////////////////////////////////////////////////////////////////////

int PascalTypeGraph::GetByte (int node)
{
    int  array   = (Get (node).kind == Kind::String) ? Find (node) : Need (node, Kind::Bytes);
    int  element = 0;



    if (Get (array).element < 0)
    {
        element              = Add (Kind::Word);
        Get (element).bits   = PascalTypes::kCharBits;
        Get (array).element  = element;
    }

    return Find (array);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalTypeGraph::SetWords
//
////////////////////////////////////////////////////////////////////////////////

void PascalTypeGraph::SetWords (int node, int words)
{
    PascalTypeNode  & type = Get (node);
    int               size = GetWords (node);



    if (words <= 0 || size == words)
    {
        type.words = (words > 0) ? words : type.words;
        return;
    }

    //  A part of what is there already.
    if (IsSmaller (words, size) && type.kind == Kind::Record)
    {
        SetWords (GetField (node, 0), words);
        return;
    }

    if (IsSmaller (size, words) && type.kind != Kind::Record && type.kind != Kind::None && type.words > 0)
    {
        MakeRecord (node);
    }

    Get (node).words = (std::max) (Get (node).words, words);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalTypeGraph::IsPart
//
//  Whether a node is inside another. The two can't be one, whatever the code does with
//  them.
//
////////////////////////////////////////////////////////////////////////////////

bool PascalTypeGraph::IsPart (int node, int whole) const
{
    std::vector<int>  open = { Find (whole) };
    std::set<int>     seen;



    while (!open.empty())
    {
        int                     next = open.back();
        const PascalTypeNode  & type = Get (next);

        open.pop_back();

        if (!seen.insert (next).second)
        {
            continue;
        }

        if (next == Find (node) && next != Find (whole))
        {
            return true;
        }

        if (type.element >= 0)
        {
            open.push_back (Find (type.element));
        }

        for (const auto & [offset, field] : type.fields)
        {
            open.push_back (Find (field));
        }

        for (int alternate : type.alternates)
        {
            open.push_back (Find (alternate));
        }
    }

    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalTypeGraph::Merge
//
//  Puts what is known of one node with what is known of another of its kind.
//
////////////////////////////////////////////////////////////////////////////////

void PascalTypeGraph::Merge (int into, int from)
{
    PascalTypeNode  other = m_nodes[(size_t) from];



    m_links[(size_t) from] = into;

    {
        PascalTypeNode  & type = m_nodes[(size_t) into];

        type.words       = (std::max) (type.words, other.words);
        type.length      = (std::max) (type.length, other.length);
        type.uses       |= other.uses;
        type.stored     |= other.stored;
        type.largest     = (std::max) (type.largest, other.largest);
        type.isUnchecked = type.isUnchecked || other.isUnchecked;
        type.isSet       = type.isSet || other.isSet;
        type.isWhole     = type.isWhole || other.isWhole;
        type.bits        = (std::max) (type.bits, other.bits);
        type.perWord     = (std::max) (type.perWord, other.perWord);
        type.bases.insert (other.bases.begin(), other.bases.end());

        if (other.hasRange && !type.hasRange)
        {
            type.hasRange = true;
            type.low      = other.low;
            type.high     = other.high;
        }
    }

    for (int PascalTypeNode::* part : { &PascalTypeNode::target, &PascalTypeNode::element, &PascalTypeNode::index })
    {
        if (other.*part >= 0 && Get (into).*part >= 0)
        {
            Unify (Get (into).*part, other.*part);
        }
        else if (other.*part >= 0)
        {
            Get (into).*part = other.*part;
        }
    }

    for (const auto & [offset, field] : other.fields)
    {
        if (Get (into).kind == Kind::Record)
        {
            Unify (GetField (into, offset), field);
        }
    }

    for (const auto & [bits, field] : other.bitFields)
    {
        if (Get (into).kind == Kind::Record)
        {
            Unify (GetBits (into, std::get<0> (bits), std::get<1> (bits), std::get<2> (bits)), field);
        }
    }

    for (int alternate : other.alternates)
    {
        if (Get (into).kind == Kind::Alternates)
        {
            Unify (NeedAlternate (into, Get (alternate).kind, Get (alternate).words), alternate);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalTypeGraph::Unify
//
//  Two nodes of different sizes, or arrays with different ranges, stay apart: the
//  smaller is the first part of the larger. So do strings of different lengths,
//  which a program compiled with (*$V-*) can have.
//
////////////////////////////////////////////////////////////////////////////////

void PascalTypeGraph::Unify (int a, int b)
{
    int  first  = Find (a);
    int  second = Find (b);



    if (first == second || IsPart (first, second) || IsPart (second, first))
    {
        return;
    }

    PascalTypeNode  & one      = m_nodes[(size_t) first];
    PascalTypeNode  & two      = m_nodes[(size_t) second];
    int               oneWords = GetWords (first);
    int               twoWords = GetWords (second);

    if (two.kind == Kind::None && !IsSmaller (twoWords, oneWords) && !(IsSmaller (oneWords, twoWords) && one.kind != Kind::Record))
    {
        Merge (first, second);
        return;
    }

    if (one.kind == Kind::None && !IsSmaller (oneWords, twoWords) && !(IsSmaller (twoWords, oneWords) && two.kind != Kind::Record))
    {
        Merge (second, first);
        return;
    }

    if (one.kind == Kind::Record && two.kind == Kind::Record && one.words > 0 && two.words > 0 && one.words != two.words)
    {
        Unify ((oneWords > twoWords) ? GetField (first, 0) : first, (oneWords > twoWords) ? second : GetField (second, 0));
        return;
    }

    if (one.kind == two.kind)
    {
        bool  isOther = (one.kind == Kind::String && one.length > 0 && two.length > 0 && one.length != two.length) ||
                        ((one.kind == Kind::Array || one.kind == Kind::PackedArray || one.kind == Kind::Bytes) && one.hasRange && two.hasRange && (one.low != two.low || one.high != two.high)) ||
                        (one.kind == Kind::Array && one.element >= 0 && two.element >= 0 && Get (one.element).words != Get (two.element).words) ||
                        (one.kind == Kind::PackedArray && one.perWord != two.perWord && one.perWord != 0 && two.perWord != 0) ||
                        ((one.kind == Kind::Set || one.kind == Kind::LongInteger) && one.words > 0 && two.words > 0 && one.words != two.words);

        if (!isOther)
        {
            Merge (first, second);
        }

        return;
    }

    if (one.kind == Kind::Record || two.kind == Kind::Record)
    {
        int  record = (one.kind == Kind::Record) ? first : second;
        int  other  = (one.kind == Kind::Record) ? second : first;

        //  The same words with fields in one place and not in another.
        if (GetWords (other) > 0 && Get (record).words == GetWords (other) && Get (other).kind == Kind::None)
        {
            Merge (record, other);
            return;
        }

        Unify (GetField (record, 0), other);
        return;
    }

    if ((one.kind == Kind::String && two.kind == Kind::Bytes) || (one.kind == Kind::Bytes && two.kind == Kind::String))
    {
        Merge ((one.kind == Kind::String) ? first : second, (one.kind == Kind::String) ? second : first);
        return;
    }

    MakeAlternates (first);

    if (Get (second).kind == Kind::Alternates)
    {
        Merge (first, second);
        return;
    }

    //  What is known of the second goes in an alternate of its kind.
    int  copy = Add();

    m_nodes[(size_t) copy]   = m_nodes[(size_t) second];
    m_links[(size_t) second] = Find (first);
    Unify (NeedAlternate (first, m_nodes[(size_t) copy].kind, m_nodes[(size_t) copy].words), copy);
}

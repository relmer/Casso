#include "Pch.h"

#include "FileTypes/WizardryText.h"
#include "Machines/Apple2/Common/ProDosSkeleton.h"





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryText::ReadSymbol
//
//  One character, by the tree from its root, or false when the bits run
//  out before a leaf.
//
////////////////////////////////////////////////////////////////////////////////

bool WizardryText::ReadSymbol (std::span<const Byte> tree, Bits & ioBits, Byte & outSymbol)
{
    int   node   = 0;
    bool  isLeaf = false;



    for (size_t steps = 0; !isLeaf && steps < kMaxSteps; steps++)
    {
        if (ioBits.left == 0)
        {
            if (ioBits.at >= ioBits.data.size())
            {
                return false;
            }

            ioBits.byte = ioBits.data[ioBits.at++];
            ioBits.left = 8;
        }

        bool  bit = (ioBits.byte & 1) != 0;

        ioBits.byte >>= 1;
        ioBits.left--;

        isLeaf = ((tree[(size_t) node] >> (bit ? 0 : 1)) & 1) != 0;
        node   = tree[(bit ? kTableBytes : 2 * kTableBytes) + (size_t) node];
    }

    outSymbol = (Byte) node;

    return isLeaf;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryText::GetPictureWord
//
//  Null for a character that isn't a picture.
//
////////////////////////////////////////////////////////////////////////////////

LPCWSTR WizardryText::GetPictureWord (Byte symbol)
{
    switch (symbol)
    {
        case 9:    return L" OF ";
        case 10:   return L"POTION";
        case 11:   return L"SCROLL";
        case 127:  return L"HEART";
        default:   return nullptr;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryText::ReadString
//
//  False for a string that runs out of bits or has a character that is
//  neither printable nor a picture, as the bytes past a block's last string
//  do.
//
////////////////////////////////////////////////////////////////////////////////

bool WizardryText::ReadString (std::span<const Byte> tree, Bits & ioBits, std::wstring & outText)
{
    Byte     length      = 0;
    Byte     symbol      = 0;
    LPCWSTR  pszPicture  = nullptr;
    bool     isPrintable = false;
    bool     isRead      = false;



    //  Each string starts on a byte, past the bits left of the last one's.
    ioBits.left = 0;
    isRead      = ReadSymbol (tree, ioBits, length) && length > 0;

    outText.clear();

    for (int i = 0; isRead && i < length; i++)
    {
        isRead      = ReadSymbol (tree, ioBits, symbol);
        pszPicture  = GetPictureWord (symbol);
        isPrintable = symbol >= ' ' && symbol < 0x7F;
        isRead      = isRead && (pszPicture != nullptr || isPrintable);

        outText += (pszPicture != nullptr) ? std::wstring (pszPicture) : std::wstring (1, (wchar_t) symbol);
    }

    return isRead;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryText::TryReadTree
//
////////////////////////////////////////////////////////////////////////////////

bool WizardryText::TryReadTree (std::span<const Byte> sectors, std::vector<Byte> & outTree)
{
    outTree.clear();

    if (sectors.size() < (size_t) kFirstTextBlock * kBlockBytes)
    {
        return false;
    }

    for (size_t i = 0; i < 3 * kTableBytes; i++)
    {
        outTree.push_back (sectors[ProDosSkeleton::GetBlockByteOffset (sectors.size(), kTreeBlock + (int) (i / kBlockBytes), i % kBlockBytes)]);
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryText::GetItemName
//
////////////////////////////////////////////////////////////////////////////////

std::wstring WizardryText::GetItemName (const std::vector<ItemName> & items, int item, bool identified)
{
    if (item < 0 || item >= (int) items.size())
    {
        return std::format (L"Item {}", item);
    }

    return GetItemCase (identified ? items[(size_t) item].name : items[(size_t) item].unknown);
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryText::GetItemCase
//
//  A short word such as OF is lowercase past the first word, and a Roman
//  numeral stays in capitals. A name with a lowercase letter is returned as
//  it is.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring WizardryText::GetItemCase (const std::wstring & name)
{
    static const std::set<std::wstring>  s_kLowerWords = { L"A", L"AN", L"AND", L"BY", L"FOR", L"FROM", L"IN", L"OF", L"OR", L"THE", L"TO", L"WITH" };
    std::wstring                         text          = name;
    size_t                               at            = 0;



    if (std::any_of (name.begin(), name.end(), [] (wchar_t c) { return c >= L'a' && c <= L'z'; }))
    {
        return text;
    }

    while (at < text.size())
    {
        size_t        end     = at;
        std::wstring  word;
        bool          isLower = false;
        bool          isRoman = false;

        while (end < text.size() && ((text[end] >= L'A' && text[end] <= L'Z') || text[end] == L'\''))
        {
            end++;
        }

        word    = text.substr (at, end - at);
        isLower = at > 0 && s_kLowerWords.contains (word);
        isRoman = word.size() > 1 && word.find_first_not_of (L"IVX") == std::wstring::npos;

        for (size_t i = at; i < end && !isRoman; i++)
        {
            text[i] = (i > at || isLower) ? (wchar_t) towlower (text[i]) : text[i];
        }

        at = end + 1;
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryText::ReadItemNames
//
////////////////////////////////////////////////////////////////////////////////

bool WizardryText::ReadItemNames (std::span<const Byte> sectors, std::vector<ItemName> & outItems)
{
    std::vector<Byte>          tree;
    std::vector<Byte>          block (kBlockBytes);
    std::vector<std::wstring>  strings;
    bool                       isFound = false;



    outItems.clear();

    if (sectors.size() < (size_t) (kLastTextBlock + 1) * kBlockBytes || !TryReadTree (sectors, tree))
    {
        return false;
    }

    for (int number = kFirstTextBlock; number <= kLastTextBlock; number++)
    {
        Bits          bits;
        std::wstring  text;

        for (size_t i = 0; i < kBlockBytes; i++)
        {
            block[i] = sectors[ProDosSkeleton::GetBlockByteOffset (sectors.size(), number, i)];
        }

        bits.data = block;

        while (ReadString (tree, bits, text))
        {
            strings.push_back (text);
        }
    }

    for (size_t i = 0; i + 1 < strings.size(); i++)
    {
        isFound = isFound || strings[i] == L"BROKEN ITEM";

        if (isFound)
        {
            outItems.push_back (ItemName { strings[i], strings[i + 1] });
            i++;
        }
    }

    return !outItems.empty();
}

#include "Pch.h"

#include "FileTypes/WizardryMessages.h"
#include "Core/TextEncoding.h"
#include "FileTypes/WizardryText.h"
#include "FileTypes/WizardryVolume.h"





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryMessages::ReadCount
//
//  A word, unsigned.
//
////////////////////////////////////////////////////////////////////////////////

int WizardryMessages::ReadCount (std::span<const Byte> bytes, size_t at)
{
    return bytes[at] | (bytes[at + 1] << 8);
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryMessages::Open
//
//  An index whose numbers don't rise isn't one, as when its block couldn't be
//  read from the disk and is zeros.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT WizardryMessages::Open (std::span<const Byte> strings, std::span<const Byte> tree)
{
    HRESULT           hr       = S_OK;
    bool              hasSizes = strings.size() >= kBlockBytes && tree.size() >= 3 * WizardryText::kTableBytes;
    bool              hasIndex = false;
    size_t            at       = 0;
    size_t            entries  = 0;
    int               last     = 0;
    std::vector<int>  index;



    m_index.clear();
    CBREx (hasSizes, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    at       = (size_t) ReadCount (strings, 0) * kBlockBytes;
    entries  = (size_t) ReadCount (strings, 2) / 2;
    hasIndex = entries > 0 && entries <= strings.size() / kBlockBytes && at + 2 * entries <= strings.size();
    CBREx (hasIndex, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    for (size_t i = 0; i < entries; i++)
    {
        int  first = ReadCount (strings, at + 2 * i);

        CBREx (first > last, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

        index.push_back (first);
        last = first;
    }

    m_strings.assign (strings.begin(), strings.end());
    m_tree.assign    (tree.begin(), tree.end());
    m_index = std::move (index);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryMessages::OpenDisk
//
////////////////////////////////////////////////////////////////////////////////

HRESULT WizardryMessages::OpenDisk (std::span<const Byte> sectors)
{
    HRESULT            hr     = S_OK;
    std::vector<Byte>  strings;
    std::vector<Byte>  tree;
    bool               isRead = WizardryVolume::TryReadFile (sectors, "ASCII.KRN", strings) && WizardryVolume::TryReadFile (sectors, "ASCII.HUFF", tree);



    m_index.clear();
    CBREx (isRead, HRESULT_FROM_WIN32 (ERROR_FILE_NOT_FOUND));

    hr = Open (strings, tree);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryMessages::TryFindText
//
//  The coded bytes of a message in its block, from the table of sizes. False
//  when the block doesn't have the number, or its table runs past the start
//  of the block or into the text.
//
////////////////////////////////////////////////////////////////////////////////

bool WizardryMessages::TryFindText (std::span<const Byte> block, size_t textAt, int first, int number, std::span<const Byte> & outCoded)
{
    int     at      = (int) kBlockBytes - 1;
    int     runs    = block[(size_t) at--];
    int     current = first;
    size_t  end     = textAt;



    for (; runs > 0 && at >= 0; runs--)
    {
        int  count = block[(size_t) at--];
        int  step  = 0;

        for (; count > 0 && at >= 0; count--, current++)
        {
            size_t  size = block[(size_t) at--];

            if (end + size > (size_t) (at + 1))
            {
                return false;
            }

            if (current == number)
            {
                outCoded = block.subspan (end, size);
                return true;
            }

            end += size;
        }

        if (runs == 1 || at < 1)
        {
            break;
        }

        step = block[(size_t) at--];

        if ((step & kLongStep) != 0)
        {
            step = ((step & ~kLongStep) << 8) | block[(size_t) at--];
        }

        current += step - 1;
    }

    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryMessages::Read
//
//  The message is in the last block whose first number isn't past it. Its
//  first character is its length.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT WizardryMessages::Read (int number, std::string & outText) const
{
    HRESULT                hr      = S_OK;
    auto                   next    = std::upper_bound (m_index.begin(), m_index.end(), number);
    size_t                 block   = 0;
    bool                   isFound = next != m_index.begin();
    std::span<const Byte>  coded;
    WizardryText::Bits     bits;
    Byte                   length  = 0;
    Byte                   symbol  = 0;
    bool                   isRead  = false;



    outText.clear();
    CBREx (isFound, HRESULT_FROM_WIN32 (ERROR_NOT_FOUND));

    block   = (size_t) (next - m_index.begin()) - 1;
    isFound = TryFindText (std::span<const Byte> (m_strings).subspan (block * kBlockBytes, kBlockBytes), (block == 0) ? kHeaderBytes : 0, m_index[block], number, coded);
    CBREx (isFound, HRESULT_FROM_WIN32 (ERROR_NOT_FOUND));

    bits.data = coded;
    isRead    = WizardryText::ReadSymbol (m_tree, bits, length);

    for (int i = 0; isRead && i < length; i++)
    {
        isRead = WizardryText::ReadSymbol (m_tree, bits, symbol);
        outText.push_back ((char) symbol);
    }

    CBREx (isRead, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

Error:
    if (FAILED (hr))
    {
        outText.clear();
    }

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryMessages::IsPrintable
//
////////////////////////////////////////////////////////////////////////////////

bool WizardryMessages::IsPrintable (const std::string & text)
{
    return !text.empty() && std::all_of (text.begin(), text.end(), [] (char ch) { return ch >= ' ' && ch < 0x7F; });
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryMessages::TryGetMonsterName
//
//  A monster past the last would have an item's message.
//
////////////////////////////////////////////////////////////////////////////////

bool WizardryMessages::TryGetMonsterName (int monster, bool isOne, std::string & outName) const
{
    HRESULT  hr      = S_OK;
    bool     isValid = monster >= 0 && monster < kMonsters;



    outName.clear();
    CBR (isValid);

    hr = Read (kFirstMonster + kMonsterStep * monster + (isOne ? 0 : 1), outName);
    CHR (hr);

    isValid = IsPrintable (outName);
    CBR (isValid);

Error:
    return SUCCEEDED (hr);
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryMessages::TryGetItemName
//
////////////////////////////////////////////////////////////////////////////////

bool WizardryMessages::TryGetItemName (int item, std::wstring & outName) const
{
    static constexpr const char  * kpszPictures[] = { " OF ", "POTION", "SCROLL" };
    constexpr char                 kFirstPicture  = 9;
    HRESULT                        hr             = S_OK;
    bool                           isValid        = item >= 0 && item < kItems;
    std::string                    text;
    std::string                    words;



    outName.clear();
    CBR (isValid);

    hr = Read (kFirstItem + kItemStep * item, text);
    CHR (hr);

    for (char ch : text)
    {
        int  picture = ch - kFirstPicture;

        words += (picture >= 0 && picture < (int) std::size (kpszPictures)) ? std::string (kpszPictures[picture]) : std::string (1, ch);
    }

    isValid = IsPrintable (words);
    CBR (isValid);

    outName = TextEncoding::NarrowToWide (words);

Error:
    return SUCCEEDED (hr);
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryMessages::TryGetSpellName
//
////////////////////////////////////////////////////////////////////////////////

bool WizardryMessages::TryGetSpellName (int spell, std::wstring & outName) const
{
    HRESULT      hr      = S_OK;
    bool         isValid = spell >= 1 && spell <= kSpells;
    std::string  text;



    outName.clear();
    CBR (isValid);

    hr = Read (kNoSpell + spell, text);
    CHR (hr);

    if (text.starts_with (kLevelMark))
    {
        text.erase (0, 1);
    }

    isValid = IsPrintable (text);
    CBR (isValid);

    outName = TextEncoding::NarrowToWide (text);

Error:
    return SUCCEEDED (hr);
}

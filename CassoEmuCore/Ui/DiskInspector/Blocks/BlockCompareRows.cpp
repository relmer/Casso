#include "Pch.h"

#include "Ui/DiskInspector/Blocks/BlockCompareRows.h"





////////////////////////////////////////////////////////////////////////////////
//
//  BlockCompareRows::Build
//
////////////////////////////////////////////////////////////////////////////////

void BlockCompareRows::Build (const vector<bool> & isMatch, uint32_t bytesPerRow)
{
    uint32_t  size    = (uint32_t) isMatch.size();
    uint32_t  count   = 0;
    bool      differs = false;



    m_rows.clear();
    m_bytesPerRow = std::max (1u, bytesPerRow);

    for (uint32_t first = 0; first < size; first += m_bytesPerRow)
    {
        count   = std::min (m_bytesPerRow, size - first);
        differs = std::find (isMatch.begin() + first, isMatch.begin() + first + count, false) != isMatch.begin() + first + count;

        m_rows.push_back ({ first, count, false, differs });

        if (differs)
        {
            m_rows.push_back ({ first, count, true, true });
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockCompareRows::ToBlock
//
////////////////////////////////////////////////////////////////////////////////

bool BlockCompareRows::ToBlock (uint64_t viewOffset, bool & outIsB, uint32_t & outOffset) const
{
    uint64_t  row    = viewOffset / m_bytesPerRow;
    uint32_t  column = (uint32_t) (viewOffset % m_bytesPerRow);



    if (row >= m_rows.size() || column >= m_rows[(size_t) row].count)
    {
        return false;
    }

    outIsB    = m_rows[(size_t) row].isB;
    outOffset = m_rows[(size_t) row].first + column;

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockCompareRows::ToView
//
////////////////////////////////////////////////////////////////////////////////

uint64_t BlockCompareRows::ToView (uint32_t blockOffset, bool isB) const
{
    for (size_t row = 0; row < m_rows.size(); row++)
    {
        const BlockCompareRow  & r = m_rows[row];

        if (blockOffset >= r.first && blockOffset - r.first < r.count && (r.isB == isB || !r.isPair))
        {
            return (uint64_t) row * m_bytesPerRow + (blockOffset - r.first);
        }
    }

    return blockOffset;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockCompareRows::GetRowLabel
//
////////////////////////////////////////////////////////////////////////////////

std::wstring BlockCompareRows::GetRowLabel (size_t row) const
{
    const BlockCompareRow  & r = m_rows[row];



    if (!r.isPair)
    {
        return std::format (L" {:03X}", r.first);
    }

    return std::format (L"{}{:03X}", r.isB ? L'B' : L'A', r.first);
}

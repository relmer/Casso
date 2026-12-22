#include "Pch.h"

#include "Ca65UnnamedLabels.h"
#include "Ca65Diagnostics.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65UnnamedLabels::Define
//
////////////////////////////////////////////////////////////////////////////////

void Ca65UnnamedLabels::Define (const Ca65Expr::Ptr & address, const Ca65Position & position)
{
    if (m_definedCount == m_labels.size())
    {
        m_labels.emplace_back();
    }

    m_labels[m_definedCount].address  = address;
    m_labels[m_definedCount].position = position;
    m_definedCount++;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65UnnamedLabels::Reference
//
////////////////////////////////////////////////////////////////////////////////

Ca65Expr::Ptr Ca65UnnamedLabels::Reference (int distance, const Ca65Position & position)
{
    int            index = (int) m_definedCount + (distance > 0 ? distance - 1 : distance);
    Ca65Expr::Ptr  expr;



    if (distance != 0 && index >= 0)
    {
        while ((size_t) index >= m_labels.size())
        {
            m_labels.emplace_back();
            m_labels.back().position = position;
        }

        m_labels[(size_t) index].isReferenced = true;
        expr                                  = m_labels[(size_t) index].address;

        if (expr == nullptr)
        {
            expr = Ca65Expr::MakeUnnamedLabel (index);
        }
    }

    return expr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65UnnamedLabels::Finish
//
////////////////////////////////////////////////////////////////////////////////

void Ca65UnnamedLabels::Finish (Ca65Diagnostics & diagnostics)
{
    size_t  index = 0;



    for (index = 0; index < m_labels.size(); index++)
    {
        if (index >= m_definedCount)
        {
            diagnostics.AddError (m_labels[index].position, "There is no unnamed label that far ahead");
        }
        else if (!m_labels[index].isReferenced)
        {
            diagnostics.AddWarning (m_labels[index].position, "Nothing refers to this unnamed label", 1);
        }
    }

    m_isFinished = true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65UnnamedLabels::Resolve
//
//  An operand's size is set where it is written, so a label is unknown
//  until the whole source has been read.
//
////////////////////////////////////////////////////////////////////////////////

Ca65Expr::Ptr Ca65UnnamedLabels::Resolve (int index) const
{
    return m_isFinished ? m_labels[(size_t) index].address : nullptr;
}

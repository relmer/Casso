#pragma once

#include "Ca65Expr.h"
#include "Ca65SourceLines.h"





class Ca65Diagnostics;





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65UnnamedLabels
//
//  Labels written as a colon alone, in source order. :- is the last one before
//  the reference and :+ is the next one after it.
//
////////////////////////////////////////////////////////////////////////////////

class Ca65UnnamedLabels
{
public:
    void           Define     (const Ca65Expr::Ptr & address);

    //  Null for a reference to a label before the first one.
    Ca65Expr::Ptr  Reference  (int distance, const Ca65Position & position);

    //  Reports the forward references that have no label.
    void           Finish     (Ca65Diagnostics & diagnostics);

    //  Null until the label has been read.
    Ca65Expr::Ptr  Resolve    (int index) const;

private:
    struct Label
    {
        Ca65Expr::Ptr  address;
        Ca65Position   firstReference;
    };

    std::vector<Label>  m_labels;
    size_t              m_definedCount = 0;
    bool                m_isFinished   = false;
};

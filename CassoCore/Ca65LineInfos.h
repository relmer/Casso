#pragma once

#include "Ca65Segments.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65LineInfos
//
//  The source lines that are active at each point of the assembly, and the
//  bytes that came from each. A statement in a file has one active line. In an
//  expansion the lines of the macro, the argument, or the repeated block are
//  active too.
//
////////////////////////////////////////////////////////////////////////////////

class Ca65LineInfos
{
public:
    //  A range of bytes in a segment.
    struct Span
    {
        int       segment = 0;
        uint32_t  offset  = 0;
        uint32_t  size    = 0;
    };

    //  The bytes of one data directive.
    struct TypedSpan
    {
        Span          span;
        Ca65DataKind  kind = Ca65DataKind::None;
    };

    struct Info
    {
        int                line   = -1;     // in Ca65SourceLines; -1 for no line
        uint32_t           column = 0;      // starts at 0
        uint32_t           type   = 0;      // cc65's line type and nesting depth
        std::vector<Span>  spans;
    };

    Ca65LineInfos (const Ca65SourceLines & lines, const Ca65Segments & segments);

    //  Makes a line active until End is called with the index that Start
    //  returns.
    int                             Start            (const Ca65Position & position, uint32_t type, int depth);
    void                            End              (int info);
    void                            EndAll           ();

    //  The line of a file for an info. For the line being read, this is the
    //  current reading of a file that is included more than once.
    Ca65Position                    GetPosition      (int info) const;

    //  The position of a token that was read from a file.
    void                            SetFileLine      (const Ca65Position & position);

    //  Sets of lines, by index. The same lines always have the same index.
    int                             GetFileLineSet   ();
    int                             GetActiveSet     ();
    const std::vector<int>        & GetSet           (int set) const { return m_sets[(size_t) set]; }

    const std::vector<Info>       & GetInfos         () const { return m_infos; }

    void                            AddTypedSpan     (const TypedSpan & span) { m_typedSpans.push_back (span); }
    const std::vector<TypedSpan>  & GetTypedSpans    () const { return m_typedSpans; }

private:
    static constexpr int  kNoSet = -1;

    using Sizes = std::shared_ptr<const std::vector<uint32_t>>;

    //  The segment sizes at the start of the line.
    struct Active
    {
        int    info    = 0;
        int    segment = 0;
        Sizes  sizes;
    };

    using Key = std::pair<int, uint32_t>;

    int   GetOrAdd    (const Ca65Position & position, uint32_t type);
    int   GetOrAddSet (const std::vector<int> & infos);
    bool  IsSameLine  (int left, int right) const;
    int   FindFirst   (int line);
    void  UpdateSizes ();

    const Ca65SourceLines                       & m_lines;
    const Ca65Segments                          & m_segments;
    std::vector<Info>                             m_infos;
    std::map<Key, int>                            m_indexes;          // by source line and type
    std::map<std::pair<std::string, int>, int>    m_firstReadings;    // the first reading of each line of a file
    std::vector<Active>                           m_active;
    int                                           m_fileLine      = 0;
    int                                           m_fileReading   = -1;     // the source line of m_fileLine
    std::vector<std::vector<int>>                 m_sets;
    std::map<std::vector<int>, int>               m_setIndexes;
    int                                           m_activeSet     = kNoSet;
    int                                           m_fileSet       = kNoSet;
    std::vector<TypedSpan>                        m_typedSpans;
    Sizes                                         m_sizes;              // the current ones
    uint32_t                                      m_fragmentCount = 0;  // when m_sizes was made
    std::vector<int>                              m_firsts;             // by line, what FindFirst returned
};

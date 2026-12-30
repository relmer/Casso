#pragma once

#include "Pch.h"

#include "Debugger/Pascal/PascalSourceMap.h"
#include "Debugger/Pascal/PascalTokenizer.h"
#include "PCodeDisassembler.h"

class  PCodeCalleeTable;
struct PascalCodeSegment;
struct PascalListing;





////////////////////////////////////////////////////////////////////////////////
//
//  PascalListingLines
//
//  The code of each line of a listing. The listing's offset is where the
//  compiler was when it read the line, and it reads one token past a statement's
//  end before it writes the last of its code. So the code of a statement with no
//  semicolon after it is counted in part, or whole, in the next line, and this
//  class moves it back: to where the evaluation stack is next empty.
//
//  The code a loop ends with is its first line's: a FOR's increment, which is a
//  place a step stops at, and the jump back, which is not. The jump over an ELSE
//  and the jump out of a CASE are the line's before them, and the table of a CASE
//  is the line with its selector.
//
////////////////////////////////////////////////////////////////////////////////

class PascalListingLines
{
public:
    //  Adds the ranges of one segment, whose number in the listing can differ
    //  from the code's.
    static void  AddRanges (const PascalListing           & listing,
                            int                             listingSegment,
                            const PascalCodeSegment       & code,
                            const PCodeCalleeTable        & callees,
                            std::vector<PascalLineRange>  & ioRanges);

private:
    //  A code line that has a token, with what was unfinished at its end.
    struct Row
    {
        int                       line    = 0;
        int                       offset  = 0;
        std::vector<PascalToken>  tokens;
        std::vector<PascalToken>  pending;      // the statement it ends inside
        size_t                    first   = 0;  // the instruction its code starts at
    };

    //  An instruction of the procedure, with the row it is from.
    struct Step
    {
        PCodeLine  line;
        bool       isStatement = false;         // the evaluation stack is empty before it
        size_t     row         = 0;
        bool       isStart     = false;
    };

    static void    GetRows       (const PascalListing & listing, int segment, std::map<int, std::vector<Row>> & outRows);
    static void    NoteTokens    (const std::vector<PascalToken> & tokens, std::vector<PascalToken> & ioPending, int & ioDepth);
    static void    GetSteps      (const PascalCodeSegment & code, int procedure, const PCodeCalleeTable & callees, std::vector<Step> & outSteps);
    static size_t  FindTailEnd   (const std::vector<Step> & steps, size_t at, const std::vector<PascalToken> & pending);
    static size_t  SkipStatement (const std::vector<Step> & steps, size_t at);
    static size_t  SkipCheck     (const std::vector<Step> & steps, size_t at);
    static size_t  FindStep      (const std::vector<Step> & steps, size_t offset);
    static void    AssignRows    (std::vector<Row> & ioRows, std::vector<Step> & ioSteps);
    static void    MoveLoopEnds  (const std::vector<Row> & rows, size_t exit, std::vector<Step> & ioSteps);
    static void    MoveJumps     (const std::vector<Row> & rows, std::vector<Step> & ioSteps);
    static bool    IsIncrement   (const std::vector<Step> & steps, size_t jump);
    static bool    HasToken      (const std::vector<PascalToken> & tokens, std::string_view word);
};

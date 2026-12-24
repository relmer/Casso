#pragma once

struct Ld65AreaEntry;
struct Ld65Config;
struct Ld65Program;
class  Ld65Evaluator;
class  Ld65Report;





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65Placement
//
//  Places the segments in the memory areas and defines the symbols of the
//  configuration.
//
////////////////////////////////////////////////////////////////////////////////

class Ld65Placement
{
public:
    Ld65Placement (Ld65Program & program, const Ld65Config & config, Ld65Evaluator & evaluator, Ld65Report & report);

    //  False when an address could not be calculated, so nothing after it has
    //  an address either.
    bool  TryPlace ();

private:
    void  CreateAreas      ();
    void  AssignSegments   ();
    void  CheckBssSegment  (size_t segment, const Ld65AreaEntry & entry);
    bool  TryPlaceArea     (size_t area);
    bool  TryReadAddress   (size_t area, int32_t expr, const char * what, uint32_t & value);
    void  PlaceSegments    (size_t area);
    void  CheckOverwrite   (const Ld65AreaEntry & entry, bool & hasOverwrite);
    void  PlaceRun         (size_t area, const Ld65AreaEntry & entry, uint32_t & address);
    void  MoveToAddress    (size_t area, const Ld65AreaEntry & entry, uint32_t & address);
    void  CheckAlignment   (size_t area, const Ld65AreaEntry & entry);
    void  DefineSegment    (size_t area, const Ld65AreaEntry & entry, uint32_t address);
    void  DefineArea       (size_t area);
    void  ReportOverflow   (size_t area, const std::string & segment);

    std::string  DescribeLine (const std::vector<uint32_t> & lines) const;

    Ld65Program       & m_program;
    const Ld65Config  & m_config;
    Ld65Evaluator     & m_evaluator;
    Ld65Report        & m_report;
};

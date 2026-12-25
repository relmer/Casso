#pragma once





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65Report
//
//  The errors and warnings of one link, as text for the console.
//
////////////////////////////////////////////////////////////////////////////////

class Ld65Report
{
public:
    //  `details` are further lines, each printed under the first.
    void  AddError   (const std::string & text, const std::vector<std::string> & details = {});
    void  AddWarning (const std::string & text, const std::vector<std::string> & details = {});

    bool                 HasErrors   () const { return m_hasErrors; }
    bool                 HasWarnings () const { return m_hasWarnings; }
    const std::string &  GetText     () const { return m_text; }

private:
    void  Add (const char * label, const std::string & text, const std::vector<std::string> & details);

    std::string  m_text;
    bool         m_hasErrors   = false;
    bool         m_hasWarnings = false;
};

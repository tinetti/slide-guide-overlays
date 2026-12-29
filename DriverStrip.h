#pragma once

// Who drove the corners of the team optimum, as a panel shows it: short names, colors and the sections of the strip.
// No iRacing, overlay or config dependency, so tests/telemetry_tests.cpp can exercise it.

#include <windows.h>
#include <algorithm>
#include <string>
#include <vector>

static const int NO_DRIVER = -1;        // in a history of ids: nothing is known there

// Every driver seen since the app started, in order. The user is always the first.
class DriverColors
{
public:

    // As far as it is known: it can come later and change. Teammates keep their ids.
    void setUser( const std::string& name ) { m_names[0] = name; }

    int id( const std::string& name )                   // "" = the user
    {
        if( name.empty() )
            return 0;
        const auto it = std::find( m_names.begin() + 1, m_names.end(), name );
        if( it != m_names.end() )
            return (int)( it - m_names.begin() );
        m_names.push_back( name );
        return (int)m_names.size() - 1;
    }

    unsigned color( int id ) const                      // 0xRRGGBB. Only the user's is never used again.
    {
        static const unsigned COLORS[] = { 0x4aa3ff, 0xffb02e, 0xff5fc4, 0xffffff, 0xa866ff, 0xfff04a };
        return id < 1 ? COLORS[0] : COLORS[1 + ( id - 1 ) % 5];
    }

    // UTF-8, at most 3 characters. Worked out each time, because the user's name can change.
    std::string shortName( int id ) const
    {
        if( id < 0 || id >= (int)m_names.size() )
            return "-";
        std::vector<std::wstring> taken;                // of everyone up to this driver
        for( int i = 0; i <= id; ++i )
        {
            const std::wstring name = capitals( m_names[i] );
            std::wstring text = trimmed( firstCharacters( name, 3 ) );
            if( std::find( taken.begin(), taken.end(), text ) != taken.end() )
            {
                const size_t space = name.rfind( L' ' );
                const std::wstring other = space == std::wstring::npos ? text : firstCharacters( name, 1 ) + firstCharacters( name.substr( space + 1 ), 2 );
                if( std::find( taken.begin(), taken.end(), other ) == taken.end() )
                    text = other;
            }
            taken.push_back( text );
        }
        return taken.back().empty() ? "ME" : utf8( taken.back() );      // only the user's can be unknown
    }

private:

    static std::wstring trimmed( const std::wstring& s )
    {
        const size_t from = s.find_first_not_of( L' ' );
        return from == std::wstring::npos ? std::wstring() : s.substr( from, s.find_last_not_of( L' ' ) - from + 1 );
    }

    // Also of letters with accents. toupper() would damage those.
    static std::wstring capitals( const std::string& name )
    {
        std::wstring w( MultiByteToWideChar( CP_UTF8, 0, name.data(), (int)name.size(), NULL, 0 ), L'\0' );
        if( w.empty() )
            return w;
        MultiByteToWideChar( CP_UTF8, 0, name.data(), (int)name.size(), &w[0], (int)w.size() );
        std::wstring upper( w.size(), L'\0' );          // LCMAP_UPPERCASE keeps the length
        if( LCMapStringEx( LOCALE_NAME_INVARIANT, LCMAP_UPPERCASE, w.data(), (int)w.size(), &upper[0], (int)upper.size(), NULL, NULL, 0 ) == 0 )
            upper = w;
        return trimmed( upper );
    }

    // An emoji is two of UTF-16 and stays whole
    static std::wstring firstCharacters( const std::wstring& s, int count )
    {
        size_t end = 0;
        for( ; count > 0 && end < s.size(); --count )
            end += end + 1 < s.size() && IS_SURROGATE_PAIR( s[end], s[end + 1] ) ? 2 : 1;
        return s.substr( 0, end );
    }

    static std::string utf8( const std::wstring& w )
    {
        std::string s( WideCharToMultiByte( CP_UTF8, 0, w.data(), (int)w.size(), NULL, 0, NULL, NULL ), '\0' );
        WideCharToMultiByte( CP_UTF8, 0, w.data(), (int)w.size(), &s[0], (int)s.size(), NULL, NULL );
        return s;
    }

    std::vector<std::string> m_names = { std::string() };
};

struct DriverSection { int from, to; int id; };     // samples, both included

// Oldest first, without the samples that have no driver. Every change counts, unlike in gearSections().
inline std::vector<DriverSection> driverSections( const std::vector<int>& ids )
{
    std::vector<DriverSection> sections;
    for( int i = 0; i < (int)ids.size(); ++i )
    {
        if( ids[i] < 0 )
            continue;
        if( !sections.empty() && sections.back().to + 1 == i && sections.back().id == ids[i] )
            sections.back().to = i;
        else
            sections.push_back( { i, i, ids[i] } );
    }
    return sections;
}

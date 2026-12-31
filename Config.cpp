/*
MIT License

Copyright (c) 2021-2022 L. E. Spalt

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
*/


#include "Config.h"

Config              g_cfg;

static const wchar_t FILE_NAME[] = L"config.json", DAMAGED_NAME[] = L"config.damaged.json";

bool Config::load()
{
    m_unread = GetFileAttributesW( FILE_NAME ) != INVALID_FILE_ATTRIBUTES;

    std::string json;
    if( !loadFile( "config.json", json ) )
    {
        if( m_unread )
            printf("Could not open the config file!\n");
        return false;
    }

    picojson::value pjval;
    std::string parseError = picojson::parse( pjval, json );
    if( parseError.empty() && !pjval.is<picojson::object>() )
        parseError = "it isn't an object";
    if( !parseError.empty() )
    {
        printf("Config file is not valid JSON!\n%s\n", parseError.c_str() );
        return false;
    }

    m_pj = pjval.get<picojson::object>();
    m_unread = false;
    return true;
}

// True if there is a copy now, or no file to copy
static bool copyOldFile()
{
    if( GetFileAttributesW( FILE_NAME ) == INVALID_FILE_ATTRIBUTES )
        return GetLastError() == ERROR_FILE_NOT_FOUND;
    std::wstring name = L"config.before-widgets.json";
    for( int i = 2; GetFileAttributesW( name.c_str() ) != INVALID_FILE_ATTRIBUTES; ++i )
        name = L"config.before-widgets-" + std::to_wstring( i ) + L".json";
    const std::wstring temp = name + L".tmp";   // so that a full disk doesn't leave half a copy
    if( !CopyFileW( FILE_NAME, temp.c_str(), FALSE ) || !MoveFileExW( temp.c_str(), name.c_str(), MOVEFILE_WRITE_THROUGH ) )
    {
        DeleteFileW( temp.c_str() );
        return false;
    }
    printf( "The settings as they were before are now in %ls\n", name.c_str() );
    return true;
}

bool Config::save()
{
    // Settings that couldn't be read may still be of use: keep them instead of overwriting them
    if( m_unread && GetFileAttributesW( FILE_NAME ) != INVALID_FILE_ATTRIBUTES )
    {
        if( !replaceFile( FILE_NAME, DAMAGED_NAME ) )
        {
            printf("Could not save config file! The old one couldn't be read, and couldn't be renamed to config.damaged.json either.\n");
            m_notSaved = "config.json couldn't be read, and can't be renamed to config.damaged.json";
            return false;
        }
        printf("The config file that couldn't be read is now config.damaged.json\n");
    }
    m_unread = false;

    if( m_keepOld && !copyOldFile() )
    {
        printf("Could not save config file! The old one has to be copied to config.before-widgets.json first, and that failed.\n");
        m_notSaved = "the old settings can't be copied to config.before-widgets.json first";
        return false;
    }
    m_keepOld = false;

    const picojson::value value = picojson::value( m_pj );
    const std::string json = value.serialize(true);
    const bool ok = saveFile( FILE_NAME, json );
    m_notSaved = ok ? "" : "config.json can't be written";
    if( !ok )
    {
        char s[1024];
        GetCurrentDirectory( sizeof(s), s );
        printf("Could not save config file! Please make sure the application is started from a directory for which it has write permissions. The current directory is: %s.\n", s);
    }
    return ok;
}

static bool isFourNumbers( const picojson::value& value )
{
    if( !value.is<picojson::array>() || value.get<picojson::array>().size() != 4 )
        return false;
    for( const picojson::value& entry : value.get<picojson::array>() )
        if( !entry.is<double>() )
            return false;
    return true;
}

bool Config::getBool( const std::string& component, const std::string& key, bool defaultVal )
{
    picojson::value& value = getOrInsertValue( component, key );
    if( !value.is<bool>() )
        value.set<bool>( defaultVal );

    return value.get<bool>();
}

int Config::getInt( const std::string& component, const std::string& key, int defaultVal )
{
    picojson::value& value = getOrInsertValue( component, key );
    if( !value.is<double>() )
        value.set<double>( defaultVal );

    return (int)value.get<double>();
}

float Config::getFloat( const std::string& component, const std::string& key, float defaultVal )
{
    picojson::value& value = getOrInsertValue( component, key );
    if( !value.is<double>() )
        value.set<double>( defaultVal );

    return (float)value.get<double>();
}

float4 Config::getFloat4( const std::string& component, const std::string& key, const float4& defaultVal )
{
    picojson::value& value = getOrInsertValue( component, key );
    if( !isFourNumbers( value ) )
    {
        picojson::array arr( 4 );
        arr[0].set<double>( defaultVal.x );
        arr[1].set<double>( defaultVal.y );
        arr[2].set<double>( defaultVal.z );
        arr[3].set<double>( defaultVal.w );
        value.set<picojson::array>( arr );
    }

    picojson::array& arr = value.get<picojson::array>();
    float4 ret;
    ret.x = (float)arr[0].get<double>();
    ret.y = (float)arr[1].get<double>();
    ret.z = (float)arr[2].get<double>();
    ret.w = (float)arr[3].get<double>();
    return ret;
}

std::string Config::getString( const std::string& component, const std::string& key, const std::string& defaultVal )
{
    picojson::value& value = getOrInsertValue( component, key );
    if( !value.is<std::string>() )
        value.set<std::string>( defaultVal );

    return value.get<std::string>();
}

picojson::value Config::getValue( const std::string& component, const std::string& key )
{
    const auto section = m_pj.find( component );
    if( section == m_pj.end() || !section->second.is<picojson::object>() )
        return picojson::value();
    const picojson::object& values = section->second.get<picojson::object>();
    const auto it = values.find( key );
    return it == values.end() ? picojson::value() : it->second;
}

void Config::setInt( const std::string& component, const std::string& key, int v )
{
    getOrInsertValue( component, key ).set<double>( double(v) );
}

void Config::setFloat( const std::string& component, const std::string& key, float v )
{
    getOrInsertValue( component, key ).set<double>( double(v) );
}

void Config::setBool( const std::string& component, const std::string& key, bool v )
{
    getOrInsertValue( component, key ).set<bool>( v );
}

void Config::setString( const std::string& component, const std::string& key, const std::string& v )
{
    getOrInsertValue( component, key ).set<std::string>( v );
}

void Config::setValue( const std::string& component, const std::string& key, const picojson::value& v )
{
    getOrInsertValue( component, key ) = v;
}

void Config::remove( const std::string& component, const std::string& key )
{
    const auto it = m_pj.find( component );
    if( it != m_pj.end() && it->second.is<picojson::object>() )
        it->second.get<picojson::object>().erase( key );
}

picojson::value& Config::getOrInsertValue( const std::string& component, const std::string& key )
{
    // The file can be edited by hand: a section that isn't an object holds no settings, and get() would throw
    picojson::value& section = m_pj[component];
    if( !section.is<picojson::object>() )
        section = picojson::value( picojson::object() );
    return section.get<picojson::object>()[key];
}

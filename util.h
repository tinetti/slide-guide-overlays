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


#pragma once

#include <stdlib.h>
#include <stdio.h>
#include <string>
#include <windows.h>
#include <d2d1_3.h>
#include <ctype.h>

#define HRCHECK( x_ ) do{ \
    HRESULT hr_ = x_; \
    if( FAILED(hr_) ) { \
        char msg_[1024]; \
        snprintf( msg_, sizeof(msg_), "ERROR: failed call to %s (%s:%d), hr=0x%x\n", #x_, __FILE__, __LINE__,hr_ ); \
        printf( "%s", msg_ ); \
        MessageBoxA( NULL, msg_, "Slide Guide has to close", MB_OK|MB_ICONERROR|MB_SETFOREGROUND ); \
        exit(1); \
    } } while(0)

struct float2
{
    union { float r; float x; };
    union { float g; float y; };
    float2() = default;
    float2( float _x, float _y ) : x(_x), y(_y) {}
    float2( const D2D1_POINT_2F& p ) : x(p.x), y(p.y) {}
    operator D2D1_POINT_2F() const { return {x,y}; }
    float* operator&() { return &x; }
    const float* operator&() const { return &x; }
};

struct float4
{
    union { float r; float x; };
    union { float g; float y; };
    union { float b; float z; };
    union { float a; float w; };
    float4() = default;
    float4( float _x, float _y, float _z, float _w ) : x(_x), y(_y), z(_z), w(_w) {}
    float4( const D2D1_COLOR_F& c ) : r(c.r), g(c.g), b(c.b), a(c.a) {}
    operator D2D1_COLOR_F() const { return {r,g,b,a}; }
    float* operator&() { return &x; }
    const float* operator&() const { return &x; }
};

inline bool loadFile( const std::string& fname, std::string& output )
{
    FILE* fp = fopen( fname.c_str(), "rb" );
    if( !fp )
        return false;

    fseek( fp, 0, SEEK_END );
    const long sz = ftell( fp );
    fseek( fp, 0, SEEK_SET );

    char* buf = new char[sz];

    fread( buf, 1, sz, fp );
    fclose( fp );
    output = std::string( buf, sz );

    delete[] buf;
    return true;
}

// Replaces a file. Another program, such as a virus scanner, can have it open for a moment: tries for about 50 ms
inline bool replaceFile( const std::wstring& from, const std::wstring& to )
{
    for( int i = 0; ; ++i )
    {
        if( MoveFileExW( from.c_str(), to.c_str(), MOVEFILE_REPLACE_EXISTING ) )
            return true;
        const DWORD error = GetLastError();
        if( i == 5 || ( error != ERROR_SHARING_VIOLATION && error != ERROR_ACCESS_DENIED ) )
            return false;
        Sleep( 10 );
    }
}

// Writes a file next to it first, so that a crash or a full disk doesn't leave half a file
inline bool saveFile( const std::wstring& path, const std::string& s )
{
    const std::wstring temp = path + L".tmp";
    FILE* fp = _wfopen( temp.c_str(), L"wb" );
    if( !fp )
        return false;
    const bool written = fwrite( s.data(), 1, s.size(), fp ) == s.size();
    const bool closed = fclose( fp ) == 0;
    if( written && closed && replaceFile( temp, path ) )
        return true;
    DeleteFileW( temp.c_str() );
    return false;
}

inline std::wstring toWide( const std::string& narrow )
{
    return std::wstring(narrow.begin(),narrow.end());
}

//-----------------------------------------------------------------------------
// MurmurHash2, by Austin Appleby

// Note - This code makes a few assumptions about how your machine behaves -

// 1. We can read a 4-byte value from any address without crashing
// 2. sizeof(int) == 4

// And it has a few limitations -

// 1. It will not work incrementally.
// 2. It will not produce the same results on little-endian and big-endian
//    machines.

inline unsigned int MurmurHash2 ( const void * key, int len, unsigned int seed )
{
    // 'm' and 'r' are mixing constants generated offline.
    // They're not really 'magic', they just happen to work well.

    const unsigned int m = 0x5bd1e995;
    const int r = 24;

    // Initialize the hash to a 'random' value

    unsigned int h = seed ^ len;

    // Mix 4 bytes at a time into the hash

    const unsigned char * data = (const unsigned char *)key;

    while(len >= 4)
    {
        unsigned int k = *(unsigned int *)data;

        k *= m; 
        k ^= k >> r; 
        k *= m; 

        h *= m; 
        h ^= k;

        data += 4;
        len -= 4;
    }

    // Handle the last few bytes of the input array

    switch(len)
    {
    case 3: h ^= data[2] << 16;
    case 2: h ^= data[1] << 8;
    case 1: h ^= data[0];
        h *= m;
    };

    // Do a few final mixes of the hash to ensure the last few
    // bytes are well-incorporated.

    h ^= h >> 13;
    h *= m;
    h ^= h >> 15;

    return h;
} 
// End MurmurHash2
//-----------------------------------------------------------------------------

inline bool parseHotkey( const std::string& desc, UINT* mod, UINT* vk )
{
    // Dumb but good-enough way to turn strings like "Ctrl-Shift-F1" into values understood by RegisterHotkey.

    std::string s = desc;
    for( char& c : s )
        c = (char)toupper( (unsigned char)c );

    // Need at least one modifier
    size_t pos = s.find_last_of("+- ");
    if( pos == std::string::npos )
        return false;

    // "Parse" modifier
    *mod = 0;
    if( strstr(s.c_str(),"CTRL") || strstr(s.c_str(),"CONTROL"))
        *mod |= MOD_CONTROL;
    if( strstr(s.c_str(),"ALT") )
        *mod |= MOD_ALT;
    if( strstr(s.c_str(),"SHIFT") )
        *mod |= MOD_SHIFT;

    // Parse key
    const std::string key = s.substr( pos+1 );

    for( int i=1; i<=24; ++i )
    {
        const std::string fkey = "F" + std::to_string(i);
        if( key == fkey ) {
            *vk = VK_F1 + (i-1);
            return true;
        }
    }

    if( key == "ENTER" || key == "RETURN" )
    {
        *vk = VK_RETURN;
        return true;
    }

    if( key == "SPACE" )
    {
        *vk = VK_SPACE;
        return true;
    }

    if( key.length() == 1 )
    {
        const char c = key[0];
        if( (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') )
        {
            *vk = c;
            return true;
        }

        // Punctuation like '[' or ']' maps to layout-dependent VK_OEM_* codes
        const SHORT scan = VkKeyScanA( c );
        if( scan == -1 )
            return false;
        *vk = LOBYTE( scan );
        return true;
    }

    return false;
}

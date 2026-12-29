#include <windows.h>
#include <mmsystem.h>
#include <stdio.h>
#include "Bell.h"
#include "Version.h"

#pragma comment(lib,"winmm.lib")

void bell_ring( bool last, int volume )
{
    // Never deleted: Windows reads them while they play, also when the app exits
    static std::string* const sounds[] = { new std::string, new std::string };
    static int made = -1;
    static bool failed = false;
    if( volume != made )
    {
        PlaySoundA( NULL, NULL, 0 );    // nothing reads them now
        *sounds[0] = bellWav( false, volume );
        *sounds[1] = bellWav( true, volume );
        made = volume;
    }
    if( !PlaySoundA( sounds[last]->data(), NULL, SND_MEMORY | SND_ASYNC | SND_NODEFAULT ) && !failed )
    {
        failed = true;
        printf( "bell: Windows can't play it\n" );
    }
    static const bool dev = std::string( appVersion() ) == "dev";
    if( dev )
        printf( "bell: %s, %d%%\n", last ? "high" : "low", volume );
}

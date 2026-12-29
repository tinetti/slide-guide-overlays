#pragma once

#include <math.h>
#include <algorithm>
#include <string>

// The bell that rings with the flashes of the corner marker. The sound is calculated, so the app needs no file for it.

// Percent. There is a switch to turn it off.
static const int MIN_BELL_VOLUME = 5, DEFAULT_BELL_VOLUME = 100;

// A setting that may have been edited by hand -> a volume
inline int limitBellVolume( double percent )
{
    return (int)lround( std::min( 100.0, std::max( (double)MIN_BELL_VOLUME, percent ) ) );
}

// A strike as a WAV file: 16 bits, mono. The last of the three is higher.
inline std::string bellWav( bool last, int volume )
{
    const int rate = 44100, count = rate * 6 / 10;
    std::string wav;
    const auto number = [&]( unsigned n, int bytes ) { for( ; bytes-- > 0; n >>= 8 ) wav += (char)( n & 255 ); };
    wav += "RIFF";
    number( 36 + count * 2, 4 );
    wav += "WAVEfmt ";
    number( 16, 4 );
    number( 1, 2 );             // PCM
    number( 1, 2 );
    number( rate, 4 );
    number( rate * 2, 4 );
    number( 2, 2 );
    number( 16, 2 );
    wav += "data";
    number( count * 2, 4 );

    // The tones of a struck bar. The higher ones are over sooner.
    const struct { double ratio, share, decay; } tones[] = { { 1, 0.6, 0.12 }, { 2.76, 0.27, 0.06 }, { 5.4, 0.12, 0.03 } };
    const double loudness = 32000 * pow( volume / 100.0, 2 );    // even steps for the ear
    for( int i = 0; i < count; ++i )
    {
        const double t = (double)i / rate;
        double v = 0;
        for( const auto& tone : tones )
            v += tone.share * exp( -t / tone.decay ) * sin( 2 * 3.14159265 * ( last ? 1320 : 880 ) * tone.ratio * t );
        v *= std::min( 1.0, std::min( t / 0.002, ( count - 1 - i ) / ( 0.02 * rate ) ) );   // no click at the ends
        number( (unsigned)(int)lround( v * loudness ), 2 );
    }
    return wav;
}

// Doesn't wait for the sound, and ends the strike before. A dev build logs it, for the smoke tests: "bell: high, 100%"
void bell_ring( bool last, int volume );

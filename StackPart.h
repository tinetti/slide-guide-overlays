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

#include <algorithm>
#include <string>
#include <vector>
#include "Overlay.h"
#include "Config.h"
#include "CornerDisplay.h"
#include "Layout.h"
#include "Opacity.h"
#include "OptimumLap.h"
#include "ReferenceLap.h"
#include "StackShape.h"
#include "TeamTelemetry.h"

static const float MAX_OUTLINE = 6;  // pixels around a text; wider, the copies it is made of show

// What a stack's parts draw with, for the window or for VR
struct Canvas
{
    ID2D1RenderTarget*    target;
    ID2D1Factory2*        d2d;
    IDWriteFactory*       dwrite;
    ID2D1SolidColorBrush* brush;
    float                 textPx;   // as Overlay::m_textPx, but for a widget the size at 100%
    bool                  vr, edit; // edit: Move & resize
};

// Where a part is in what is drawn now. The image for VR has the shape of the saved row and can be stretched, so all edges are scaled.
struct PartRect
{
    int       left, width;  // in pixels of the picture
    int       top;          // the rest before it is scaled, as stackShape() gives it
    ItemShape item;
    int       rowH;         // of all panels of the stack
    float     scale;
    SideBox   box;          // beside the panels, in pixels of the picture

    int edge( int y ) const { return (int)lround( ( top + y ) * scale ); }     // y: from the top of the part
};

// One update of a stack
struct StackClock
{
    int newSamples;     // to add to each history. The same for all parts, so all curves stay in step.
};

// Something that a stack shows: a graph panel (GraphPart.h) or a live widget. The stack keeps it as long as its item is there.
class StackPart
{
public:

    virtual ~StackPart() {}

    // The item of the layout, with new settings or the first time
    virtual void configChanged( const Panel& item, const Layout& layout ) = 0;

    // Once in each update, before anything is drawn
    virtual void sample( const StackClock& clock, bool edit ) = 0;

    // Only draws, for the window, for VR or for both. The opacity of the panels is added around all parts.
    virtual void draw( const Canvas& c, const PartRect& r ) = 0;

    // What belongs to the device and the factory goes now
    virtual void deviceLost() {}
};

// Keeps text legible on top of anything. Before it gets colors of its own.
inline void drawOutline( const Canvas& c, IDWriteTextLayout* text, float2 pos, float px )
{
    const float by = std::min( MAX_OUTLINE, std::max( 1.0f, px / 16 ) );
    c.brush->SetColor( float4( 0, 0, 0, 0.6f ) );   // it overlaps itself, so it ends up darker
    for( int y = -1; y <= 1; ++y )
        for( int x = -1; x <= 1; ++x )
            if( x != 0 || y != 0 )
                c.target->DrawTextLayout( float2( pos.x + x * by, pos.y + y * by ), text, c.brush );
}

// Lays out one line of numbers or letters, and returns where they are themselves: a line has room above and below them
inline D2D1_RECT_F layoutInk( const Canvas& c, const std::wstring& text, float px, Microsoft::WRL::ComPtr<IDWriteTextLayout>& layout )
{
    const float size = 10000;
    Microsoft::WRL::ComPtr<IDWriteTextFormat> format;
    HRCHECK( c.dwrite->CreateTextFormat( L"Consolas", NULL, DWRITE_FONT_WEIGHT_BOLD, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, px, L"en-us", &format ) );
    HRCHECK( c.dwrite->CreateTextLayout( text.data(), (UINT32)text.size(), format.Get(), size, size, layout.ReleaseAndGetAddressOf() ) );
    DWRITE_OVERHANG_METRICS out;
    HRCHECK( layout->GetOverhangMetrics( &out ) );
    return { -out.left, -out.top, size + out.right, size + out.bottom };
}

// Why a widget of this size has nothing else to show: one line in its middle, as large as the least text of the corner list, or
// smaller if there is less room. Only ASCII.
inline void drawNote( const Canvas& c, const std::string& note, float w, float h, unsigned color )
{
    std::wstring text( note.begin(), note.end() );
    if( text.empty() )
        return;
    text[0] = (wchar_t)toupper( text[0] );
    Microsoft::WRL::ComPtr<IDWriteTextLayout> layout;
    D2D1_RECT_F ink = layoutInk( c, text, 100, layout );
    const float px = std::max( 1.0f, std::min( c.textPx * 12 / TEXT_PX, markerTextPx( w, h, ink.right - ink.left, ink.bottom - ink.top, 8 ) ) );
    ink = layoutInk( c, text, px, layout );
    c.brush->SetColor( D2D1::ColorF( color ) );
    c.target->DrawTextLayout( float2( ( w - ink.left - ink.right ) / 2, ( h - ink.top - ink.bottom ) / 2 ), layout.Get(), c.brush );
}

// The panel that a graph or a table is on, solid whatever its fourth number says (0.7 in older settings): only the opacity of
// the panels lets something through
inline float4 panelBackground()
{
    const float4 color = g_cfg.getFloat4( PANELS_SECTION, "background_col", float4( 0, 0, 0, 1 ) );
    return float4( color.r, color.g, color.b, 1 );
}

// Around it, inside its edges
inline void drawPanelBorder( const Canvas& c, float w, float h, float opacity )
{
    const float line = PANEL_BORDER / 2.0f;
    c.brush->SetColor( D2D1::ColorF( 0xebf0f5, opacity ) );     // almost white
    c.target->DrawRoundedRectangle( D2D1::RoundedRect( D2D1::RectF( line, line, w - line, h - line ), PANEL_RADIUS - line, PANEL_RADIUS - line ), c.brush, (float)PANEL_BORDER );
}

// The settings that stacks and their parts share
struct StackSettings
{
    static Layout readLayout()
    {
        return orStartLayout( layoutFromJson( g_cfg.getValue( "Layout", "stacks" ), g_cfg.getValue( "Layout", "mates" ) ) );
    }

    // In memory only: callers save
    static void writeLayout( const Layout& l )
    {
        g_cfg.setValue( "Layout", "stacks", layoutToJson( l ) );
        g_cfg.setValue( "Layout", "mates", matesToJson( l ) );
    }

    // Seconds that the graphs show, within the limits
    static float readDuration()
    {
        const char* section = "OverlaySlipAngleFrontRear";
        const picojson::value speed = g_cfg.getValue( section, "scroll_speed" );
        if( speed.is<double>() )    // settings from before there was a duration
        {
            if( g_cfg.getValue( section, "duration_s" ).is<picojson::null>() )
            {
                const bool saved = !g_cfg.getValue( "Layout", "stacks" ).is<picojson::null>();
                writeDuration( durationFromScrollSpeed( (float)speed.get<double>(), saved ? readLayout().stacks[0].row.w : 800 ) );  // what a new one was then
            }
            g_cfg.remove( section, "scroll_speed" );
            g_cfg.remove( section, "scroll_speed_step" );
        }
        return std::min( MAX_DURATION, std::max( MIN_DURATION, g_cfg.getFloat( section, "duration_s", DEFAULT_DURATION ) ) );
    }

    // In memory only: callers save
    static void writeDuration( float seconds )
    {
        g_cfg.setFloat( "OverlaySlipAngleFrontRear", "duration_s", std::min( MAX_DURATION, std::max( MIN_DURATION, seconds ) ) );
    }

    // The zoom of all stacks on this PC, percent
    static int readZoom( bool vr )
    {
        const picojson::value v = g_cfg.getValue( "General", vr ? "zoom_vr" : "zoom_screen" );
        return v.is<double>() ? limitZoom( v.get<double>() ) : 100;
    }

    // In memory only: callers save
    static void writeZoom( bool vr, int percent )
    {
        g_cfg.setValue( "General", vr ? "zoom_vr" : "zoom_screen", picojson::value( (double)percent ) );
    }

    // The size of the text on this PC, percent
    static int readTextSize( bool vr )
    {
        const picojson::value v = g_cfg.getValue( "General", vr ? "text_vr" : "text_screen" );
        return v.is<double>() ? limitTextSize( v.get<double>() ) : 100;
    }

    // In memory only: callers save
    static void writeTextSize( bool vr, int percent )
    {
        g_cfg.setValue( "General", vr ? "text_vr" : "text_screen", picojson::value( (double)percent ) );
    }

    // How strongly the panels show on this PC, on screen and in VR, percent
    static int readOpacity()
    {
        const picojson::value v = g_cfg.getValue( "General", "opacity" );
        return v.is<double>() ? limitOpacity( v.get<double>(), MIN_OPACITY ) : DEFAULT_OPACITY;
    }

    // The same for the tint where two gears differ, before the opacity of the panels
    static int readGearTint()
    {
        const picojson::value v = g_cfg.getValue( "General", "gear_tint" );
        return v.is<double>() ? limitOpacity( v.get<double>(), 0 ) : DEFAULT_GEAR_TINT;
    }

    // And for the area between the lines of a slip angle in the foreground
    static int readSlipFill()
    {
        const picojson::value v = g_cfg.getValue( "General", "slip_fill" );
        return v.is<double>() ? limitOpacity( v.get<double>(), 0 ) : DEFAULT_SLIP_FILL;
    }

    // And for the border of every panel
    static int readBorder()
    {
        const picojson::value v = g_cfg.getValue( "General", "border" );
        return v.is<double>() ? limitOpacity( v.get<double>(), 0 ) : DEFAULT_BORDER;
    }

    // The height of the strip for corners, percent of its usual one
    static int readCornerSize()
    {
        const picojson::value v = g_cfg.getValue( "General", "corner_delta_size" );
        return v.is<double>() ? limitCornerSize( v.get<double>() ) : DEFAULT_CORNER_SIZE;
    }

    // In memory only: callers save
    static void writeCornerSize( int percent )
    {
        g_cfg.setValue( "General", "corner_delta_size", picojson::value( (double)percent ) );
    }

    // Reference Side had a size like that when it was a strip in a panel, 150% if it was never changed. Now it is a widget with a
    // height of its own, and this is 100 since convertOldSideSize().
    static int readOldSideSize()
    {
        const picojson::value v = g_cfg.getValue( "General", "reference_side_size" );
        return v.is<double>() ? limitCornerSize( v.get<double>() ) : 150;
    }

    static void clearOldSideSize()
    {
        g_cfg.setValue( "General", "reference_side_size", picojson::value( 100.0 ) );
    }

    // In memory only: callers save
    static void writeOpacity( OpacityOf of, int percent )
    {
        g_cfg.setValue( "General", opacityKey( of ), picojson::value( (double)percent ) );
    }

    // Whether the reference is the team optimum, not only chosen. Then its panels show who was quickest in each corner.
    static bool showsDrivers() { return laps_shown() == PRESETS[PRESET_TEAM_OPTIMUM]; }
};

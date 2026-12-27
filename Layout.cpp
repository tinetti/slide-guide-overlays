#include <algorithm>
#include <map>
#include <math.h>
#include <string>
#include "Layout.h"

// ---- Reading and writing ----

static double getNumber( const picojson::object& o, const char* k, double defaultVal, double low, double high )
{
    const auto it = o.find( k );
    if( it == o.end() || !it->second.is<double>() || !isfinite( it->second.get<double>() ) )
        return defaultVal;
    return std::min( high, std::max( low, it->second.get<double>() ) );
}

// 0 when it isn't a valid id
static int getId( const picojson::object& o )
{
    const auto it = o.find( "id" );
    if( it == o.end() || !it->second.is<double>() )
        return 0;
    const double id = it->second.get<double>();
    return id >= 1 && id <= MAX_LAYOUT_ID && id == floor( id ) ? (int)id : 0;
}

// Leaves out a number that JSON can't hold: it reads back as the default
static void putNumber( picojson::object& o, const char* k, double v )
{
    if( isfinite( v ) )
        o[k] = picojson::value( v );
}

Layout layoutFromJson( const picojson::value& v )
{
    Layout l;
    if( !v.is<picojson::array>() )
        return l;
    for( const picojson::value& entry : v.get<picojson::array>() )
    {
        if( l.stacks.size() == MAX_STACKS )
            break;
        if( !entry.is<picojson::object>() )
            continue;
        const picojson::object& o = entry.get<picojson::object>();
        const auto panels = o.find( "panels" );
        Stack s;
        s.id = getId( o );
        if( !s.id || findStack( l, s.id ) || panels == o.end() || !panels->second.is<picojson::array>() )
            continue;

        for( const picojson::value& p : panels->second.get<picojson::array>() )
        {
            if( s.panels.size() == MAX_PANELS )
                break;
            if( !p.is<picojson::object>() )
                continue;
            std::map<std::string,std::string> section;
            for( const auto& kv : p.get<picojson::object>() )
                if( kv.second.is<std::string>() )
                    section[kv.first] = kv.second.get<std::string>();
            Panel panel;
            panel.id = getId( p.get<picojson::object>() );
            panel.show = placeFromConfig( section );
            const bool used = findPanel( l, panel.id ) || std::any_of( s.panels.begin(), s.panels.end(), [&]( const Panel& other ) { return other.id == panel.id; } );
            if( panel.id && !used && !panel.show.graph.empty() )
                s.panels.push_back( panel );
        }
        if( s.panels.empty() )
            continue;

        // The upper limits only keep the calculations with rows within an int
        s.row.x = (int)getNumber( o, "x", s.row.x, -100000, 100000 );
        s.row.y = (int)getNumber( o, "y", s.row.y, -100000, 100000 );
        s.row.w = (int)getNumber( o, "w", s.row.w, MIN_ROW_HEIGHT, 16384 );
        s.row.h = (int)getNumber( o, "h", s.row.h, MIN_ROW_HEIGHT, 16384 );
        s.top = (int)getNumber( o, "top", s.top, -1000, 1000 );
        s.vr.posX = (float)getNumber( o, "vr_pos_x", s.vr.posX, -1000, 1000 );
        s.vr.posY = (float)getNumber( o, "vr_pos_y", s.vr.posY, -1000, 1000 );
        s.vr.posZ = (float)getNumber( o, "vr_pos_z", s.vr.posZ, -1000, 1000 );
        s.vr.yawDeg = (float)getNumber( o, "vr_yaw", s.vr.yawDeg, -90, 90 );
        s.vr.pitchDeg = (float)getNumber( o, "vr_pitch", s.vr.pitchDeg, -90, 90 );
        s.vr.widthM = (float)getNumber( o, "vr_width", s.vr.widthM, 0.02, 1000 );
        s.vr.heightM = (float)getNumber( o, "vr_height", s.vr.heightM, 0, 1000 );
        l.stacks.push_back( s );
    }
    return l;
}

picojson::value layoutToJson( const Layout& l )
{
    picojson::array stacks;
    for( const Stack& s : l.stacks )
    {
        picojson::array panels;
        for( const Panel& p : s.panels )
        {
            picojson::object panel;
            panel["id"] = picojson::value( (double)p.id );
            panel["graph"] = picojson::value( p.show.graph );
            panel["who"] = picojson::value( p.show.who );
            if( !p.show.name.empty() )
                panel["name"] = picojson::value( p.show.name );
            if( !p.show.linedUp )
                panel["lined_up"] = picojson::value( "off" );
            panels.push_back( picojson::value( panel ) );
        }

        picojson::object stack;
        stack["id"] = picojson::value( (double)s.id );
        stack["x"] = picojson::value( (double)s.row.x );
        stack["y"] = picojson::value( (double)s.row.y );
        stack["w"] = picojson::value( (double)s.row.w );
        stack["h"] = picojson::value( (double)s.row.h );
        stack["top"] = picojson::value( (double)s.top );
        putNumber( stack, "vr_pos_x", s.vr.posX );
        putNumber( stack, "vr_pos_y", s.vr.posY );
        putNumber( stack, "vr_pos_z", s.vr.posZ );
        putNumber( stack, "vr_yaw", s.vr.yawDeg );
        putNumber( stack, "vr_pitch", s.vr.pitchDeg );
        putNumber( stack, "vr_width", s.vr.widthM );
        putNumber( stack, "vr_height", s.vr.heightM );
        stack["panels"] = picojson::value( panels );
        stacks.push_back( picojson::value( stack ) );
    }
    return picojson::value( stacks );
}

// ---- Finding ----

// Position of a panel's stack in the layout and of the panel in that stack
static bool locate( const Layout& l, int panelId, size_t& stack, size_t& panel )
{
    for( stack = 0; stack < l.stacks.size(); ++stack )
        for( panel = 0; panel < l.stacks[stack].panels.size(); ++panel )
            if( l.stacks[stack].panels[panel].id == panelId )
                return true;
    return false;
}

const Stack* findStack( const Layout& l, int stackId )
{
    for( const Stack& s : l.stacks )
        if( s.id == stackId )
            return &s;
    return nullptr;
}

const Panel* findPanel( const Layout& l, int panelId, const Stack** stack )
{
    size_t s, p;
    if( !locate( l, panelId, s, p ) )
        return nullptr;
    if( stack )
        *stack = &l.stacks[s];
    return &l.stacks[s].panels[p];
}

// ---- Changing ----

// The largest id + 1, or the first free one if that is over the limit (a file edited by hand)
template<typename Used>
static int nextId( int largest, const Used& used )
{
    if( largest < MAX_LAYOUT_ID )
        return largest + 1;
    int id = 1;
    while( used( id ) )
        ++id;
    return id;
}

static Panel newPanel( const Layout& l, const Place& show )
{
    int largest = 0;
    for( const Stack& s : l.stacks )
        for( const Panel& p : s.panels )
            largest = std::max( largest, p.id );
    Panel panel;
    panel.id = nextId( largest, [&]( int id ) { return findPanel( l, id ) != nullptr; } );
    panel.show = show;
    return panel;
}

static bool overlapsStack( const Layout& l, const RowRect& r )
{
    for( const Stack& s : l.stacks )
    {
        const RowRect w = stackWindow( s.row, s.above(), s.below() );
        if( r.x < w.x + w.w && w.x < r.x + r.w && r.y < w.y + w.h && w.y < r.y + r.h )
            return true;
    }
    return false;
}

static RowRect freeSpot( const Layout& l, int screenW, int screenH )
{
    const int margin = 40;
    RowRect r = Stack().row;
    for( r.y = margin; r.y + r.h + margin <= screenH; r.y += r.h + margin )
        for( r.x = margin; r.x + r.w + margin <= screenW; r.x += r.w + margin )
            if( !overlapsStack( l, r ) )
                return r;

    r.x = r.y = 0;
    if( !l.stacks.empty() )
    {
        const Stack& newest = l.stacks.back();
        const RowRect w = stackWindow( newest.row, newest.above(), newest.below() );
        r.x = w.x;
        r.y = w.y;
    }
    r.x = std::max( 0, std::min( r.x + margin, screenW - r.w ) );
    r.y = std::max( 0, std::min( r.y + margin, screenH - r.h ) );
    return r;
}

bool addStack( Layout& l, const Place& show, int screenW, int screenH )
{
    if( l.stacks.size() >= MAX_STACKS || show.graph.empty() )
        return false;
    Stack s;
    int largest = 0;
    for( const Stack& other : l.stacks )
        largest = std::max( largest, other.id );
    s.id = nextId( largest, [&]( int id ) { return findStack( l, id ) != nullptr; } );
    s.row = freeSpot( l, screenW, screenH );
    for( const int column : { 0, 1, -1, 2 } )
    {
        const float x = VrPlacement().posX + column * 1.1f * s.vr.widthM;
        // Saved numbers are rounded to 2 decimals
        if( std::none_of( l.stacks.begin(), l.stacks.end(), [&]( const Stack& other ) { return fabsf( other.vr.posX - x ) < 0.01f; } ) )
        {
            s.vr.posX = x;
            break;
        }
    }
    s.panels.push_back( newPanel( l, show ) );
    l.stacks.push_back( s );
    return true;
}

Layout orStartLayout( Layout l )
{
    if( l.stacks.empty() )
        addStack( l, { "slip", "me", "" }, 1920, 1080 );    // the first one goes to the same spot on any screen
    return l;
}

bool addPanel( Layout& l, int panelId, bool above, const Place& show )
{
    size_t s, p;
    if( !locate( l, panelId, s, p ) || l.stacks[s].panels.size() >= MAX_PANELS || show.graph.empty() )
        return false;
    const Panel panel = newPanel( l, show );
    Stack& stack = l.stacks[s];
    stack.panels.insert( stack.panels.begin() + p + ( above ? 0 : 1 ), panel );
    if( above )
        stack.top--;
    return true;
}

bool setPanel( Layout& l, int panelId, const Place& show )
{
    size_t s, p;
    if( !locate( l, panelId, s, p ) || show.graph.empty() )
        return false;
    Place& current = l.stacks[s].panels[p].show;
    const bool linedUp = keepsLinedUp( current, show ) ? current.linedUp : true;
    current = show;
    current.linedUp = linedUp;
    return true;
}

bool setLinedUp( Layout& l, int panelId, bool on )
{
    size_t s, p;
    if( !locate( l, panelId, s, p ) || l.stacks[s].panels[p].show.who != "mate" )
        return false;
    l.stacks[s].panels[p].show.linedUp = on;
    return true;
}

bool movePanel( Layout& l, int panelId, bool up )
{
    size_t s, p;
    if( !locate( l, panelId, s, p ) )
        return false;
    std::vector<Panel>& panels = l.stacks[s].panels;
    if( up ? p == 0 : p + 1 == panels.size() )
        return false;
    std::swap( panels[p], panels[up ? p - 1 : p + 1] );
    return true;
}

bool placePanel( Layout& l, int panelId, bool above, int nextId )
{
    size_t s, p, nextS, nextP;
    if( panelId == nextId || !locate( l, panelId, s, p ) || !locate( l, nextId, nextS, nextP ) )
        return false;
    const Panel panel = l.stacks[s].panels[p];
    if( s == nextS )
    {
        // The rows stay where they are, so `top` does too
        size_t to = nextP + ( above ? 0 : 1 );
        if( p < to )
            --to;
        if( to == p )
            return false;
        std::vector<Panel>& panels = l.stacks[s].panels;
        panels.erase( panels.begin() + p );
        panels.insert( panels.begin() + to, panel );
        return true;
    }
    if( l.stacks[nextS].panels.size() >= MAX_PANELS )
        return false;
    removePanel( l, panelId );      // possible, because there is another stack
    locate( l, nextId, nextS, nextP );
    Stack& stack = l.stacks[nextS];
    stack.panels.insert( stack.panels.begin() + nextP + ( above ? 0 : 1 ), panel );
    if( above )
        stack.top--;
    return true;
}

bool splitPanel( Layout& l, int panelId, int screenW, int screenH )
{
    size_t s, p;
    if( !locate( l, panelId, s, p ) || l.stacks[s].panels.size() == 1 || l.stacks.size() >= MAX_STACKS )
        return false;
    const Panel panel = l.stacks[s].panels[p];
    removePanel( l, panelId );
    addStack( l, panel.show, screenW, screenH );
    l.stacks.back().panels[0] = panel;      // keeps its id
    return true;
}

bool removePanel( Layout& l, int panelId )
{
    size_t s, p;
    if( !locate( l, panelId, s, p ) )
        return false;
    Stack& stack = l.stacks[s];
    if( l.stacks.size() == 1 && stack.panels.size() == 1 )
        return false;
    stack.panels.erase( stack.panels.begin() + p );
    if( p == 0 )
        stack.top++;
    if( stack.panels.empty() )
        l.stacks.erase( l.stacks.begin() + s );
    return true;
}

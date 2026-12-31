#include <algorithm>
#include <math.h>
#include <string>
#include "Layout.h"
#include "StackShape.h"

// ---- Reading and writing ----

static double getNumber( const picojson::object& o, const char* k, double defaultVal, double low, double high )
{
    const auto it = o.find( k );
    if( it == o.end() || !it->second.is<double>() || !isfinite( it->second.get<double>() ) )
        return defaultVal;
    return std::min( high, std::max( low, it->second.get<double>() ) );
}

int getLayoutId( const picojson::object& o )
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
        o[k] = picojson::value( v == 0 ? 0 : v );   // not "-0"
}

static bool contains( const std::vector<Metric>& metrics, const Metric& m )
{
    return std::find( metrics.begin(), metrics.end(), m ) != metrics.end();
}

static bool clashes( const std::vector<Metric>& front, const Metric& m )
{
    return std::any_of( front.begin(), front.end(), [&]( const Metric& other ) { return metricsClash( other, m ); } );
}

// The first background metric moves to the foreground
static void promote( Panel& p )
{
    p.front.push_back( p.back.front() );
    p.back.erase( p.back.begin() );
}

static std::string getText( const picojson::object& o, const char* k )
{
    const auto it = o.find( k );
    return it != o.end() && it->second.is<std::string>() ? it->second.get<std::string>() : std::string();
}

static std::vector<Metric> getMetrics( const picojson::object& o, const char* k )
{
    std::vector<Metric> metrics;
    const auto it = o.find( k );
    if( it == o.end() || !it->second.is<picojson::array>() )
        return metrics;
    for( const picojson::value& v : it->second.get<picojson::array>() )
    {
        if( !v.is<picojson::object>() )
            continue;
        const Metric m = { getText( v.get<picojson::object>(), "graph" ), getText( v.get<picojson::object>(), "who" ) };
        if( validMetric( m ) )
            metrics.push_back( m );
    }
    return metrics;
}

// At the bottom of that side, unless the panel has it already
static void addStrip( Panel& p, bool above, const Metric& m )
{
    std::vector<Metric>& side = above ? p.above : p.below;
    if( validMetric( m ) && isStrip( m.graph ) && side.size() < MAX_STRIPS && !contains( p.above, m ) && !contains( p.below, m ) )
        side.push_back( m );
}

// One that was among the curves
static void addOldStrip( Panel& p, const Metric& m )
{
    addStrip( p, m.graph == "cornerDelta", m );
}

// Without its id. False if it shows nothing. With only strips it is settleStrips() that decides.
static bool readPanel( const picojson::object& o, Panel& out )
{
    for( const bool above : { true, false } )
        for( const Metric& m : getMetrics( o, above ? "above" : "below" ) )
            addStrip( out, above, m );
    for( const Metric& m : getMetrics( o, "front" ) )
        if( isStrip( m.graph ) )
            addOldStrip( out, m );
        else if( out.front.size() < MAX_FRONT && !clashes( out.front, m ) )  // the same metric clashes too
            out.front.push_back( m );
    for( const Metric& m : getMetrics( o, "back" ) )
        if( isStrip( m.graph ) )
            addOldStrip( out, m );
        else if( out.back.size() < MAX_BACK && !contains( out.front, m ) && !contains( out.back, m ) )
            out.back.push_back( m );
    if( out.front.empty() && !out.back.empty() )
        promote( out );
    return !out.front.empty() || !out.above.empty() || !out.below.empty();
}

// Panels with only strips go. The panel above gets them below it, or if there is none, the next one gets them above it.
// If no panel of the stack has a curve, the first one gets my slip angle and stays.
static void settleStrips( Stack& s )
{
    const auto hasCurve = []( const Panel& p ) { return !p.front.empty(); };
    if( !s.panels.empty() && std::none_of( s.panels.begin(), s.panels.end(), hasCurve ) )
        s.panels[0].front.push_back( { "slip", "me" } );
    for( size_t i = 0; i < s.panels.size(); )
    {
        if( hasCurve( s.panels[i] ) )
        {
            ++i;
            continue;
        }
        std::vector<Metric> strips = s.panels[i].above;
        strips.insert( strips.end(), s.panels[i].below.begin(), s.panels[i].below.end() );
        s.panels.erase( s.panels.begin() + i );
        if( i > 0 )
        {
            for( const Metric& m : strips )
                addStrip( s.panels[i-1], false, m );
            continue;
        }
        s.top++;    // the others stay where they are, as in removePanel()
        Panel& next = s.panels[0];
        std::vector<Metric> own;
        own.swap( next.above );
        for( const Metric& m : strips )
            if( !contains( own, m ) )
                addStrip( next, true, m );
        for( const Metric& m : own )
            addStrip( next, true, m );
    }
}

template<typename Read>
static std::vector<Stack> readStacks( const picojson::value& v, const Read& read )
{
    Layout l;
    if( !v.is<picojson::array>() )
        return l.stacks;
    for( const picojson::value& entry : v.get<picojson::array>() )
    {
        if( l.stacks.size() == MAX_STACKS )
            break;
        if( !entry.is<picojson::object>() )
            continue;
        const picojson::object& o = entry.get<picojson::object>();
        const auto panels = o.find( "panels" );
        Stack s;
        s.id = getLayoutId( o );
        if( !s.id || findStack( l, s.id ) || panels == o.end() || !panels->second.is<picojson::array>() )
            continue;

        for( const picojson::value& p : panels->second.get<picojson::array>() )
        {
            if( s.panels.size() == MAX_PANELS )
                break;
            if( !p.is<picojson::object>() )
                continue;
            Panel panel;
            panel.id = getLayoutId( p.get<picojson::object>() );
            const bool used = findPanel( l, panel.id ) || std::any_of( s.panels.begin(), s.panels.end(), [&]( const Panel& other ) { return other.id == panel.id; } );
            if( panel.id && !used && read( p.get<picojson::object>(), panel ) )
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
    return l.stacks;
}

Layout layoutFromJson( const picojson::value& stacks, const picojson::value& mates )
{
    Layout l;
    l.stacks = readStacks( stacks, readPanel );
    for( Stack& s : l.stacks )
        settleStrips( s );
    if( mates.is<picojson::array>() )
    {
        const picojson::array& names = mates.get<picojson::array>();
        for( int slot = 0; slot < 2 && slot < (int)names.size(); ++slot )
            if( names[slot].is<std::string>() )
                setMate( l, slot, names[slot].get<std::string>() );
    }
    return l;
}

picojson::value metricsToJson( const std::vector<Metric>& metrics )
{
    picojson::array list;
    for( const Metric& m : metrics )
    {
        picojson::object o;
        o["graph"] = picojson::value( m.graph );
        o["who"] = picojson::value( m.who );
        list.push_back( picojson::value( o ) );
    }
    return picojson::value( list );
}

picojson::value matesToJson( const Layout& l )
{
    picojson::array names;
    for( const std::string& name : l.mates )
        names.push_back( picojson::value( name ) );
    return picojson::value( names );
}

bool convertOldLayout( const picojson::value& stacks, const std::string& myName, Layout& out, std::vector<std::string>& leftOut )
{
    // Until the slots are known, `who` of a teammate is "=" and the name
    bool old = false;
    Layout l;
    l.stacks = readStacks( stacks, [&]( const picojson::object& o, Panel& panel )
    {
        if( o.count( "front" ) || o.count( "back" ) )
            return readPanel( o, panel );
        Metric m = { getText( o, "graph" ), getText( o, "who" ) };
        const std::string name = getText( o, "name" );
        if( !graphLabel( m.graph ) || m.who != "me" && m.who != "reference" && !( m.who == "mate" && validDriverName( name ) ) )
            return false;
        if( m.who == "mate" )
            m.who = "=" + name;
        panel.front.push_back( m );
        old = true;
        return true;
    } );
    if( !old )
        return false;

    std::vector<std::string> names;     // in reading order
    for( const Stack& s : l.stacks )
        for( const Panel& p : s.panels )
            if( !p.front.empty() && p.front[0].who[0] == '=' && std::find( names.begin(), names.end(), p.front[0].who.substr( 1 ) ) == names.end() )
                names.push_back( p.front[0].who.substr( 1 ) );
    std::stable_partition( names.begin(), names.end(), [&]( const std::string& name ) { return name != myName; } );
    for( size_t i = 0; i < names.size() && i < 2; ++i )
        l.mates[i] = names[i];

    for( Stack& s : l.stacks )
    {
        std::vector<Panel> panels;
        for( Panel& p : s.panels )
        {
            if( !p.front.empty() && p.front[0].who[0] == '=' )
            {
                std::string& who = p.front[0].who;
                const std::string name = who.substr( 1 );
                if( name != l.mates[0] && name != l.mates[1] )
                {
                    if( panels.empty() )
                        s.top++;    // the others stay where they are, as in removePanel()
                    continue;
                }
                who = name == l.mates[0] ? "mate1" : "mate2";
            }
            // Now that it is known whose it is
            if( !p.front.empty() && isStrip( p.front[0].graph ) )
            {
                addOldStrip( p, p.front[0] );
                p.front.erase( p.front.begin() );
            }
            panels.push_back( p );
        }
        s.panels = panels;
        settleStrips( s );
    }
    l.stacks.erase( std::remove_if( l.stacks.begin(), l.stacks.end(), []( const Stack& s ) { return s.panels.empty(); } ), l.stacks.end() );
    leftOut.assign( names.begin() + std::min<size_t>( 2, names.size() ), names.end() );
    out = l;
    return true;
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
            panel["front"] = metricsToJson( p.front );
            panel["back"] = metricsToJson( p.back );
            if( !p.above.empty() )
                panel["above"] = metricsToJson( p.above );
            if( !p.below.empty() )
                panel["below"] = metricsToJson( p.below );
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

static bool validCurve( const Metric& m )
{
    return validMetric( m ) && !isStrip( m.graph );
}

static Panel newPanel( const Layout& l, const Metric& m )
{
    int largest = 0;
    for( const Stack& s : l.stacks )
        for( const Panel& p : s.panels )
            largest = std::max( largest, p.id );
    Panel panel;
    panel.id = nextLayoutId( largest, [&]( int id ) { return findPanel( l, id ) != nullptr; } );
    panel.front.push_back( m );
    return panel;
}

static bool overlapsStack( const Layout& l, const RowRect& r )
{
    for( const Stack& s : l.stacks )
    {
        const RowRect w = stackWindow( s );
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
        const RowRect w = stackWindow( l.stacks.back() );
        r.x = w.x;
        r.y = w.y;
    }
    r.x = std::max( 0, std::min( r.x + margin, screenW - r.w ) );
    r.y = std::max( 0, std::min( r.y + margin, screenH - r.h ) );
    return r;
}

bool addStack( Layout& l, const Metric& m, int screenW, int screenH )
{
    if( l.stacks.size() >= MAX_STACKS || !validCurve( m ) )
        return false;
    Stack s;
    int largest = 0;
    for( const Stack& other : l.stacks )
        largest = std::max( largest, other.id );
    s.id = nextLayoutId( largest, [&]( int id ) { return findStack( l, id ) != nullptr; } );
    s.row = freeSpot( l, screenW, screenH );
    for( const int column : { 0, 1, -1, 2, -2, 3, -3 } )
    {
        const float x = VrPlacement().posX + column * 1.1f * s.vr.widthM;
        // By width, because older ones are narrower. Saved numbers are rounded to 2 decimals.
        if( std::none_of( l.stacks.begin(), l.stacks.end(), [&]( const Stack& other ) { return fabsf( other.vr.posX - x ) < (other.vr.widthM + s.vr.widthM) / 2 - 0.01f; } ) )
        {
            s.vr.posX = x;
            break;
        }
    }
    s.panels.push_back( newPanel( l, m ) );
    l.stacks.push_back( s );
    return true;
}

Layout orStartLayout( Layout l )
{
    if( l.stacks.empty() )
        addStack( l, { "slip", "me" }, 1920, 1080 );    // the first one goes to the same spot on any screen
    return l;
}

bool addPanel( Layout& l, int panelId, bool above, const Metric& m )
{
    size_t s, p;
    if( !locate( l, panelId, s, p ) || l.stacks[s].panels.size() >= MAX_PANELS || !validCurve( m ) )
        return false;
    const Panel panel = newPanel( l, m );
    Stack& stack = l.stacks[s];
    stack.panels.insert( stack.panels.begin() + p + ( above ? 0 : 1 ), panel );
    if( above )
        stack.top--;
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
    addStack( l, panel.front[0], screenW, screenH );
    l.stacks.back().panels[0] = panel;      // itself, with its id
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

bool setMate( Layout& l, int slot, const std::string& name )
{
    if( slot != 0 && slot != 1 || !name.empty() && ( !validDriverName( name ) || name == l.mates[1 - slot] ) )
        return false;
    l.mates[slot] = name;
    return true;
}

bool renameMate( Layout& l, const std::string& name, const std::string& newName )
{
    if( !validDriverName( newName ) )
        return false;
    for( int slot = 0; slot < 2; ++slot )
    {
        if( name.empty() || l.mates[slot] != name )
            continue;
        l.mates[slot] = l.mates[1 - slot] == newName ? "" : newName;    // nobody is there twice
        return true;
    }
    return false;
}

DropResult dropMetric( Layout& l, const Metric& m, int from, DropAt at, int panel, int screenW, int screenH )
{
    Layout now = l;
    const auto find = [&]( int id ) { return const_cast<Panel*>( findPanel( now, id ) ); };     // `now` isn't const
    const auto has = [&]( const Panel& p ) { return contains( metricsOf( p ), m ); };
    const auto take = [&]( Panel& p )
    {
        for( std::vector<Metric>* row : { &p.front, &p.back, &p.above, &p.below } )
            row->erase( std::remove( row->begin(), row->end(), m ), row->end() );
    };

    if( !validMetric( m ) || from && !( find( from ) && has( *find( from ) ) ) )
        return DropResult::Invalid;
    const bool toStrips = at == DropAt::StripAbove || at == DropAt::StripBelow;
    if( at != DropAt::Remove && toStrips != isStrip( m.graph ) )
        return DropResult::Invalid;
    DropResult result = DropResult::Done;

    if( at == DropAt::Front || at == DropAt::Back )
    {
        Panel* p = find( panel );
        if( !p )
            return DropResult::Invalid;
        bool back = at == DropAt::Back;
        if( contains( back ? p->back : p->front, m ) || from && from != panel && has( *p ) )
            return DropResult::AlreadyHere;
        take( *p );
        if( from )
            take( *find( from ) );

        if( !back && clashes( p->front, m ) )
        {
            back = true;
            result = DropResult::WentToBack;
        }
        if( back && p->front.empty() )
        {
            if( p->back.empty() )
                return DropResult::NeedsForeground;
            promote( *p );
            result = DropResult::Promoted;
        }
        std::vector<Metric>& row = back ? p->back : p->front;
        if( row.size() >= ( back ? MAX_BACK : MAX_FRONT ) )
            return result == DropResult::WentToBack ? DropResult::Clash : DropResult::Full;
        row.push_back( m );
    }
    else if( toStrips )
    {
        Panel* p = find( panel );
        if( !p )
            return DropResult::Invalid;
        std::vector<Metric>& side = at == DropAt::StripAbove ? p->above : p->below;
        if( contains( side, m ) || from && from != panel && has( *p ) )
            return DropResult::AlreadyHere;
        take( *p );
        if( from )
            take( *find( from ) );
        if( side.size() >= MAX_STRIPS )
            return DropResult::Full;
        side.insert( at == DropAt::StripAbove ? side.begin() : side.end(), m );
    }
    else if( at == DropAt::Remove )
    {
        if( !from )
            return DropResult::Invalid;
        take( *find( from ) );
    }
    else if( at == DropAt::NewStack )
    {
        if( !addStack( now, m, screenW, screenH ) )
            return DropResult::TooManyStacks;
        if( from )
            take( *find( from ) );
    }
    else
    {
        if( !find( panel ) )
            return DropResult::Invalid;
        if( !addPanel( now, panel, at == DropAt::Above, m ) )
            return DropResult::TooManyPanels;
        if( from )
            take( *find( from ) );
        if( from == panel && find( from )->front.empty() && find( from )->back.empty() )
            return DropResult::AlreadyHere;     // it would only take the place of its own panel
    }

    // The panel it left. Without curves it goes, also if it still has strips.
    if( from && find( from )->front.empty() )
    {
        if( !find( from )->back.empty() )
        {
            promote( *find( from ) );
            if( result == DropResult::Done )
                result = DropResult::Promoted;
        }
        else if( !removePanel( now, from ) )
            return DropResult::LastMetric;
    }
    l = now;
    return result;
}

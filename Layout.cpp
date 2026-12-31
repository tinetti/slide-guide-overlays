#include <algorithm>
#include <math.h>
#include <string>
#include "Layout.h"
#include "StackShape.h"
#include "VrShared.h"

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

// In older layouts Reference Side was a metric of a panel, which showed it at its top
static const char* const OLD_SIDE = "referenceSide";

static bool hasOldSide( const picojson::object& panel )
{
    for( const char* list : { "front", "back" } )
    {
        const auto it = panel.find( list );
        if( it == panel.end() || !it->second.is<picojson::array>() )
            continue;
        for( const picojson::value& v : it->second.get<picojson::array>() )
            if( v.is<picojson::object>() && getText( v.get<picojson::object>(), "graph" ) == OLD_SIDE && getText( v.get<picojson::object>(), "who" ) == "me" )
                return true;
    }
    return false;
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

static bool hasWidgets( const Stack& s )
{
    return panelCount( s ) < s.panels.size();
}

static float vrPerPx( const Stack& s )  // upwards
{
    return s.vr.heightM > 0 ? s.vr.heightM / s.row.h : s.vr.widthM / s.row.w;
}

// From the middle of the anchor row down to the middle of an item's body, in pixels
static double fromAnchor( const Stack& s, size_t item )
{
    const std::vector<ItemShape> items = stackShape( s, s.row.w, s.row.h, 100, DEFAULT_CORNER_SIZE, {} );
    double y = items[item].above + items[item].body / 2.0 - stackSpan( items, s.top, s.row.h ).before - s.row.h / 2.0;
    for( size_t i = 0; i < item; ++i )
        y += items[i].height();
    return y;
}

// Another item is in the anchor row of `s` now, and the row can have another size. was: the stack before that. The item that
// was number `old` in it and is number `now` in this one keeps its middle, on screen and in VR.
static void keepInPlace( Stack& s, size_t now, const Stack& was, size_t old )
{
    const double before = fromAnchor( was, old ), after = fromAnchor( s, now );
    s.row.x = was.row.x + ( was.row.w - s.row.w ) / 2;
    s.row.y = (int)lround( was.row.y + was.row.h / 2.0 + before - after - s.row.h / 2.0 );
    s.vr.posX = was.vr.posX;
    s.vr.posY = was.vr.posY;
    s.vr.posZ = was.vr.posZ;
    moveVrUp( s.vr, (float)( after * vrPerPx( s ) - before * vrPerPx( was ) ) );
}

// The same if only the row number changed. Without a jump, what is saved stays. Else that item gets into the anchor row.
static void keepNeighbor( Stack& s, size_t now, const Stack& was, size_t old )
{
    if( fromAnchor( s, now ) == fromAnchor( was, old ) )
        return;
    s.top = -(int)now;
    keepInPlace( s, now, was, old );
}

// Panels are as high as the row, so when one comes or goes, the others can stay where they are if the row number changes by one.
// A widget has its own height: in a stack with widgets, what is in the anchor row stays in it, and all others move around it.
// If nothing is there, or that one goes, an item next to the one that comes or goes stays where it is.
static void insertItem( Stack& s, size_t at, const Panel& item, bool above )
{
    const Stack was = s;
    const int anchor = -s.top;
    const bool widgets = item.isWidget() || hasWidgets( s ), found = anchor >= 0 && anchor < (int)s.panels.size();
    s.panels.insert( s.panels.begin() + at, item );
    if( widgets && found ? (int)at <= anchor : above )
        s.top--;
    if( widgets && !found )
        keepNeighbor( s, above ? at + 1 : at - 1, was, above ? at : at - 1 );
}

static void eraseItem( Stack& s, size_t at )
{
    const Stack was = s;
    const int anchor = -s.top;
    const bool widgets = hasWidgets( s ), found = anchor >= 0 && anchor < (int)s.panels.size();
    s.panels.erase( s.panels.begin() + at );
    if( at == 0 || widgets && found && (int)at < anchor )
        s.top++;
    if( widgets && !s.panels.empty() && ( !found || (int)at == anchor ) )
    {
        // The one above it, or the one below it if the anchor row is there
        const bool next = at == 0 || anchor >= (int)was.panels.size() && at + 1 < was.panels.size();
        keepNeighbor( s, next ? at : at - 1, was, next ? at + 1 : at - 1 );
    }
}

// Panels with only strips go. The panel above gets them below it, or if there is none, the next one gets them above it.
// If no panel of the stack has a curve, the first one gets my slip angle and stays.
static void settleStrips( Stack& s )
{
    const auto isPanel = []( const Panel& p ) { return !p.isWidget(); };
    const auto hasCurve = []( const Panel& p ) { return !p.front.empty(); };
    const auto first = std::find_if( s.panels.begin(), s.panels.end(), isPanel );
    if( first != s.panels.end() && std::none_of( s.panels.begin(), s.panels.end(), hasCurve ) )
        first->front.push_back( { "slip", "me" } );
    int before = -1;    // the last panel with a curve
    for( size_t i = 0; i < s.panels.size(); )
    {
        if( !isPanel( s.panels[i] ) || hasCurve( s.panels[i] ) )
        {
            if( isPanel( s.panels[i] ) )
                before = (int)i;
            ++i;
            continue;
        }
        std::vector<Metric> strips = s.panels[i].above;
        strips.insert( strips.end(), s.panels[i].below.begin(), s.panels[i].below.end() );
        eraseItem( s, i );
        if( before >= 0 )
        {
            for( const Metric& m : strips )
                addStrip( s.panels[before], false, m );
            continue;
        }
        Panel& next = *std::find_if( s.panels.begin(), s.panels.end(), isPanel );
        std::vector<Metric> own;
        own.swap( next.above );
        for( const Metric& m : strips )
            if( !contains( own, m ) )
                addStrip( next, true, m );
        for( const Metric& m : own )
            addStrip( next, true, m );
    }
}

// Without panels one of the widgets is in the anchor row, which has its height and the width of the widest one. The widgets stay
// where they are, and as large as they are in VR. was: the stack before a widget got another size.
static void settleRow( Stack& s, const Stack& was )
{
    if( panelCount( s ) > 0 || s.panels.empty() )
        return;
    const size_t anchor = (size_t)std::min( (int)s.panels.size() - 1, std::max( 0, -s.top ) );
    s.top = -(int)anchor;
    s.row.w = 0;
    for( const Panel& p : s.panels )
        s.row.w = std::max( s.row.w, p.w );
    s.row.h = s.panels[anchor].h;
    if( s.row.w == was.row.w && s.row.h == was.row.h && s.top == was.top )
        return;     // not even rounded
    s.vr.widthM = std::max( 0.02f, was.vr.widthM * s.row.w / was.row.w );
    if( was.vr.heightM > 0 )
        s.vr.heightM = std::max( 0.02f, was.vr.heightM * s.row.h / was.row.h );
    keepInPlace( s, anchor, was, anchor );
}

static void settleRow( Stack& s )
{
    settleRow( s, Stack( s ) );
}

// Without its id. False if this version doesn't know the widget.
static bool readWidget( const picojson::object& o, Panel& out )
{
    const WidgetKind* const kind = widgetKind( getText( o, "widget" ) );
    if( !kind )
        return false;
    out.widget = kind->id;
    out.w = (int)getNumber( o, "w", kind->w, MIN_ROW_HEIGHT, 16384 );
    out.h = (int)getNumber( o, "h", kind->h, kind->minH, 16384 );
    return true;
}

// sides: gets the ids of the panels that had Reference Side. They can be empty without it, and settleSides() has to come next.
template<typename Read>
static std::vector<Stack> readStacks( const picojson::value& v, std::vector<int>& sides, const Read& read )
{
    Layout l;
    if( !v.is<picojson::array>() )
        return l.stacks;
    for( const picojson::value& entry : v.get<picojson::array>() )
    {
        if( !entry.is<picojson::object>() )
            continue;
        const picojson::object& o = entry.get<picojson::object>();
        const auto panels = o.find( "panels" );
        Stack s;
        s.id = getLayoutId( o );
        if( !s.id || findStack( l, s.id ) || panels == o.end() || !panels->second.is<picojson::array>() )
            continue;

        std::vector<int> sidesHere;
        for( const picojson::value& p : panels->second.get<picojson::array>() )
        {
            if( !p.is<picojson::object>() )
                continue;
            const picojson::object& item = p.get<picojson::object>();
            const bool isWidget = item.count( "widget" ) > 0;
            if( !isWidget && panelCount( s ) == MAX_PANELS )
                continue;
            Panel panel;
            panel.id = getLayoutId( item );
            const bool side = !isWidget && hasOldSide( item );
            if( !panel.id || !( isWidget ? readWidget( item, panel ) : read( item, panel ) ) && !side )
                continue;
            const auto same = [&]( const Panel& other ) { return other.id == panel.id || isWidget && other.widget == panel.widget; };
            if( findPanel( l, panel.id ) || isWidget && findWidget( l, panel.widget ) || std::any_of( s.panels.begin(), s.panels.end(), same ) )
                continue;
            s.panels.push_back( panel );
            if( side )
                sidesHere.push_back( panel.id );
        }
        if( s.panels.empty() || panelCount( s ) > 0 && !canAddStack( l ) )
            continue;

        // The upper limits only keep the calculations with rows within an int
        s.row.x = (int)getNumber( o, "x", s.row.x, -100000, 100000 );
        s.row.y = (int)getNumber( o, "y", s.row.y, -100000, 100000 );
        s.row.w = (int)getNumber( o, "w", s.row.w, MIN_ROW_HEIGHT, 16384 );
        s.top = (int)getNumber( o, "top", s.top, -1000, 1000 );
        s.row.h = (int)getNumber( o, "h", s.row.h, leastRowHeight( s ), 16384 );
        s.vr.posX = (float)getNumber( o, "vr_pos_x", s.vr.posX, -1000, 1000 );
        s.vr.posY = (float)getNumber( o, "vr_pos_y", s.vr.posY, -1000, 1000 );
        s.vr.posZ = (float)getNumber( o, "vr_pos_z", s.vr.posZ, -1000, 1000 );
        s.vr.yawDeg = (float)getNumber( o, "vr_yaw", s.vr.yawDeg, -90, 90 );
        s.vr.pitchDeg = (float)getNumber( o, "vr_pitch", s.vr.pitchDeg, -90, 90 );
        s.vr.widthM = (float)getNumber( o, "vr_width", s.vr.widthM, 0.02, 1000 );
        s.vr.heightM = (float)getNumber( o, "vr_height", s.vr.heightM, 0, 1000 );
        l.stacks.push_back( s );
        sides.insert( sides.end(), sidesHere.begin(), sidesHere.end() );
    }
    return l.stacks;
}

static bool locate( const Layout& l, int panelId, size_t& stack, size_t& panel );
static Panel newItem( const Layout& l );

// The first panel that had Reference Side gets it above it as a widget, as wide as the row and as high as it was there at 100%.
// If the panel has nothing else, the widget takes its place. The others only lose it, because a widget is in a layout once.
static void settleSides( Layout& l, const std::vector<int>& sides )
{
    for( const int id : sides )
    {
        size_t s, p;
        if( !locate( l, id, s, p ) )
            continue;
        Stack& stack = l.stacks[s];
        const bool empty = metricsOf( stack.panels[p] ).empty();
        if( !findWidget( l, OLD_SIDE ) )
        {
            Panel item = newItem( l );
            if( empty )
                item.id = id;
            item.widget = OLD_SIDE;
            item.w = stack.row.w;
            item.h = (int)cornerStripHeight( (float)insidePanel( 1, stack.row.h ).h, 100 );
            if( empty )
                stack.panels[p] = item;
            else
                insertItem( stack, p, item, true );
        }
        else if( empty )
            eraseItem( stack, p );
        if( stack.panels.empty() )
            l.stacks.erase( l.stacks.begin() + s );
    }
}

Layout layoutFromJson( const picojson::value& stacks, const picojson::value& mates )
{
    Layout l;
    std::vector<int> sides;
    l.stacks = readStacks( stacks, sides, readPanel );
    settleSides( l, sides );
    for( Stack& s : l.stacks )
    {
        settleStrips( s );
        settleRow( s );
    }
    if( !sides.empty() )
        l = orStartLayout( l );     // here, so that a layout file is still one with a panel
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
    std::vector<int> sides;
    l.stacks = readStacks( stacks, sides, [&]( const picojson::object& o, Panel& panel )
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
        for( const Panel& p : s.panels )     // a widget has no metrics
            if( !p.front.empty() && p.front[0].who[0] == '=' && std::find( names.begin(), names.end(), p.front[0].who.substr( 1 ) ) == names.end() )
                names.push_back( p.front[0].who.substr( 1 ) );
    std::stable_partition( names.begin(), names.end(), [&]( const std::string& name ) { return name != myName; } );
    for( size_t i = 0; i < names.size() && i < 2; ++i )
        l.mates[i] = names[i];

    settleSides( l, sides );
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
        settleRow( s );
    }
    l.stacks.erase( std::remove_if( l.stacks.begin(), l.stacks.end(), []( const Stack& s ) { return s.panels.empty(); } ), l.stacks.end() );
    if( !sides.empty() )
        l = orStartLayout( l );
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
            if( p.isWidget() )
            {
                panel["widget"] = picojson::value( p.widget );
                panel["w"] = picojson::value( (double)p.w );
                panel["h"] = picojson::value( (double)p.h );
                panels.push_back( picojson::value( panel ) );
                continue;
            }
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

const Panel* findWidget( const Layout& l, const std::string& widget, const Stack** stack )
{
    for( const Stack& s : l.stacks )
        for( const Panel& p : s.panels )
            if( p.isWidget() && p.widget == widget )
                return findPanel( l, p.id, stack );
    return nullptr;
}

bool canAddStack( const Layout& l )
{
    size_t n = 0;
    for( const Stack& s : l.stacks )
        n += panelCount( s ) > 0;
    return n < MAX_STACKS;
}

bool canAddPanel( const Layout& l, const Stack& s )
{
    const size_t n = panelCount( s );
    return n == 0 ? canAddStack( l ) : n < MAX_PANELS;
}

int leastRowHeight( const Stack& s )
{
    if( panelCount( s ) > 0 || s.panels.empty() )
        return MIN_ROW_HEIGHT;
    return widgetKind( s.panels[std::min( (int)s.panels.size() - 1, std::max( 0, -s.top ) )].widget )->minH;
}

int widgetSlot( const Stack& s )
{
    int lowest = -1;
    if( panelCount( s ) > 0 )
        return lowest;
    for( const Panel& p : s.panels )
    {
        const int slot = vrSlotOf( p.widget.c_str() );
        lowest = lowest < 0 ? slot : std::min( lowest, slot );
    }
    return lowest;
}

// ---- Changing ----

static bool validCurve( const Metric& m )
{
    return validMetric( m ) && !isStrip( m.graph );
}

// Without anything in it yet
static Panel newItem( const Layout& l )
{
    int largest = 0;
    for( const Stack& s : l.stacks )
        for( const Panel& p : s.panels )
            largest = std::max( largest, p.id );
    Panel item;
    item.id = nextLayoutId( largest, [&]( int id ) { return findPanel( l, id ) != nullptr; } );
    return item;
}

static Panel newPanel( const Layout& l, const Metric& m )
{
    Panel panel = newItem( l );
    panel.front.push_back( m );
    return panel;
}

static Panel newWidget( const Layout& l, const WidgetKind& kind )
{
    Panel item = newItem( l );
    item.widget = kind.id;
    item.w = kind.w;
    item.h = kind.h;
    return item;
}

static int newStackId( const Layout& l )
{
    int largest = 0;
    for( const Stack& s : l.stacks )
        largest = std::max( largest, s.id );
    return nextLayoutId( largest, [&]( int id ) { return findStack( l, id ) != nullptr; } );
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
    if( !canAddStack( l ) || !validCurve( m ) )
        return false;
    Stack s;
    s.id = newStackId( l );
    s.row = freeSpot( l, screenW, screenH );
    for( const int column : { 0, 1, -1, 2, -2, 3, -3 } )
    {
        const float x = VrPlacement().posX + column * 1.1f * s.vr.widthM;
        // By width, because older ones are narrower. Saved numbers are rounded to 2 decimals. Floating widgets don't count, or
        // the markers, which are higher up, would push a stack far to the side.
        if( std::none_of( l.stacks.begin(), l.stacks.end(), [&]( const Stack& other ) { return panelCount( other ) > 0 && fabsf( other.vr.posX - x ) < (other.vr.widthM + s.vr.widthM) / 2 - 0.01f; } ) )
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
    if( std::all_of( l.stacks.begin(), l.stacks.end(), []( const Stack& s ) { return panelCount( s ) == 0; } ) )
        addStack( l, { "slip", "me" }, 1920, 1080 );    // it goes to the same spot on any screen
    return l;
}

bool addPanel( Layout& l, int panelId, bool above, const Metric& m )
{
    size_t s, p;
    if( !locate( l, panelId, s, p ) || l.stacks[s].panels[p].isWidget() || !canAddPanel( l, l.stacks[s] ) || !validCurve( m ) )
        return false;
    insertItem( l.stacks[s], p + ( above ? 0 : 1 ), newPanel( l, m ), above );
    return true;
}

// To another number in its stack. The rows stay where they are, so `top` does too, but see insertItem() for widgets.
static void moveInStack( Stack& s, size_t from, size_t to )
{
    const int anchor = -s.top;
    const bool follow = hasWidgets( s ) && anchor >= 0 && anchor < (int)s.panels.size();
    const int anchorId = follow ? s.panels[anchor].id : 0;
    const Panel item = s.panels[from];
    s.panels.erase( s.panels.begin() + from );
    s.panels.insert( s.panels.begin() + to, item );
    for( size_t i = 0; follow && i < s.panels.size(); ++i )
        if( s.panels[i].id == anchorId )
            s.top = -(int)i;
}

bool movePanel( Layout& l, int id, bool up )
{
    size_t s, p;
    if( !locate( l, id, s, p ) || ( up ? p == 0 : p + 1 == l.stacks[s].panels.size() ) )
        return false;
    moveInStack( l.stacks[s], p, up ? p - 1 : p + 1 );
    return true;
}

// Whatever is left of its stack
static void takeOut( Layout& l, size_t s, size_t p )
{
    eraseItem( l.stacks[s], p );
    settleRow( l.stacks[s] );
    if( l.stacks[s].panels.empty() )
        l.stacks.erase( l.stacks.begin() + s );
}

// Its row becomes the anchor row, as large as it was in the stack that it comes from. The widget next to it stays in its place.
static void addFirstPanel( Stack& s, size_t next, bool above, const Panel& panel, const Stack& from )
{
    const Stack was = s;
    const size_t at = next + ( above ? 0 : 1 );
    s.panels.insert( s.panels.begin() + at, panel );
    s.top = -(int)at;
    s.row.w = from.row.w;
    s.row.h = from.row.h;
    s.vr.widthM = from.vr.widthM;
    s.vr.heightM = from.vr.heightM;
    keepInPlace( s, next + ( above ? 1 : 0 ), was, next );
}

bool placePanel( Layout& l, int id, bool above, int nextId )
{
    size_t s, p, nextS, nextP;
    if( id == nextId || !locate( l, id, s, p ) || !locate( l, nextId, nextS, nextP ) )
        return false;
    if( s == nextS )
    {
        size_t to = nextP + ( above ? 0 : 1 );
        if( p < to )
            --to;
        if( to == p )
            return false;
        moveInStack( l.stacks[s], p, to );
        return true;
    }
    const Stack from = l.stacks[s];
    const Panel item = from.panels[p];
    if( !item.isWidget() && !canAddPanel( l, l.stacks[nextS] ) )
        return false;
    takeOut( l, s, p );
    locate( l, nextId, nextS, nextP );
    Stack& stack = l.stacks[nextS];
    if( !item.isWidget() && panelCount( stack ) == 0 )
        addFirstPanel( stack, nextP, above, item, from );
    else
        insertItem( stack, nextP + ( above ? 0 : 1 ), item, above );
    settleRow( stack );
    return true;
}

WidgetPlace floatingPlace( const WidgetKind& kind, int w, int h, int screenW, int screenH )
{
    WidgetPlace p;
    p.row = { 0, ( screenH - h ) / 2, w, h };
    p.vr.widthM = kind.vrWidth;
    if( isCornerMarker( kind.id ) )
    {
        // At the edges of the screen, and in VR on both sides of straight ahead
        const bool left = std::string( "cornerMarkerLeft" ) == kind.id;
        if( !left )
            p.row.x = screenW - w;
        p.vr.posX = left ? -0.45f : 0.45f;
        p.vr.posY = 0;
        p.vr.pitchDeg = 0;
        return p;
    }
    if( kind.id == std::string( "referenceSide" ) || kind.id == std::string( "cornerTime" ) )
    {
        // At the top edge and below the middle, and in VR straight ahead: above the eyes, and between them and the first stack
        const bool side = kind.id == std::string( "referenceSide" );
        p.row.x = ( screenW - w ) / 2;
        p.row.y = side ? 0 : screenH / 2 + h;
        p.vr.posY = side ? 0.12f : -0.1f;
        p.vr.pitchDeg = 0;
        return p;
    }
    // At the left edge above the left corner marker, and in VR to the left of where the first stack is
    p.row.y = std::max( 0, ( screenH - 220 ) / 2 - 270 );
    p.vr.posX -= ( VrPlacement().widthM + kind.vrWidth ) / 2 + 0.025f;
    return p;
}

static void addFloatingItem( Layout& l, const Panel& item, const WidgetPlace& place )
{
    Stack s;
    s.id = newStackId( l );
    s.row = place.row;
    s.vr = place.vr;
    s.panels.push_back( item );
    l.stacks.push_back( s );
}

void addFloating( Layout& l, const std::string& widget, const WidgetPlace& place )
{
    Panel item = newWidget( l, *widgetKind( widget ) );
    item.w = place.row.w;
    item.h = place.row.h;
    addFloatingItem( l, item, place );
}

bool splitPanel( Layout& l, int id, int screenW, int screenH )
{
    size_t s, p;
    if( !locate( l, id, s, p ) || l.stacks[s].panels.size() == 1 )
        return false;
    const Stack from = l.stacks[s];
    const Panel item = from.panels[p];
    if( item.isWidget() )
    {
        // As large as it was, also in VR
        WidgetPlace place = floatingPlace( *widgetKind( item.widget ), item.w, item.h, screenW, screenH );
        place.vr.widthM = std::max( 0.02f, item.w * from.vr.widthM / from.row.w );
        place.vr.heightM = from.vr.heightM > 0 ? std::max( 0.02f, item.h * from.vr.heightM / from.row.h ) : 0;
        takeOut( l, s, p );
        addFloatingItem( l, item, place );
        return true;
    }
    if( !canAddStack( l ) )
        return false;
    takeOut( l, s, p );
    addStack( l, item.front[0], screenW, screenH );
    l.stacks.back().panels[0] = item;       // itself, with its id
    return true;
}

bool removePanel( Layout& l, int id )
{
    size_t s, p, panels = 0;
    if( !locate( l, id, s, p ) )
        return false;
    for( const Stack& stack : l.stacks )
        panels += panelCount( stack );
    if( !l.stacks[s].panels[p].isWidget() && panels == 1 )
        return false;
    takeOut( l, s, p );
    return true;
}

bool placeWidget( Layout& l, const std::string& widget, DropAt at, int next, int screenW, int screenH )
{
    const WidgetKind* const kind = widgetKind( widget );
    const bool beside = at == DropAt::Above || at == DropAt::Below;
    if( !kind || !beside && at != DropAt::NewStack )
        return false;
    if( const Panel* const there = findWidget( l, widget ) )
        return beside ? placePanel( l, there->id, at == DropAt::Above, next ) : splitPanel( l, there->id, screenW, screenH );
    if( !beside )
    {
        addFloating( l, widget, floatingPlace( *kind, kind->w, kind->h, screenW, screenH ) );
        return true;
    }
    size_t s, p;
    if( !locate( l, next, s, p ) )
        return false;
    insertItem( l.stacks[s], p + ( at == DropAt::Above ? 0 : 1 ), newWidget( l, *kind ), at == DropAt::Above );
    settleRow( l.stacks[s] );
    return true;
}

void resizeWidgets( Stack& s, const Stack& from, RowRect row )
{
    const auto scaled = []( int size, int now, int was, int least ) { return std::min( 16384, std::max( least, (int)lround( (double)size * now / was ) ) ); };
    s.row = row;
    for( size_t i = 0; i < s.panels.size() && i < from.panels.size(); ++i )
    {
        s.panels[i].w = scaled( from.panels[i].w, row.w, from.row.w, MIN_ROW_HEIGHT );
        s.panels[i].h = scaled( from.panels[i].h, row.h, from.row.h, widgetKind( s.panels[i].widget )->minH );
    }
}

bool scaleWidget( Layout& l, const std::string& widget, int percent )
{
    size_t s, p;
    const Panel* const there = findWidget( l, widget );
    if( !there || !locate( l, there->id, s, p ) )
        return false;
    Stack& stack = l.stacks[s];
    const Stack was = stack;
    int& h = stack.panels[p].h;
    h = std::min( 16384, std::max( widgetKind( widget )->minH, (int)lround( h * percent / 100.0 ) ) );
    settleRow( stack, was );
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
    const auto find = [&]( int id )     // null for a widget too, which has no metrics
    {
        const Panel* const p = findPanel( now, id );
        return p && !p->isWidget() ? const_cast<Panel*>( p ) : nullptr;     // `now` isn't const
    };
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

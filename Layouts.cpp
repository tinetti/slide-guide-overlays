#include <algorithm>
#include <math.h>
#include "Layouts.h"

// ---- Names ----

// The position after this many characters. Never in the middle of one.
static size_t endOfChars( const std::string& s, size_t chars )
{
    size_t i = 0;
    for( ; i < s.size(); ++i )
        if( ( (unsigned char)s[i] & 0xC0 ) != 0x80 && chars-- == 0 )    // not a continuation byte
            break;
    return i;
}

static bool hasControlChars( const std::string& s )
{
    for( size_t i = 0; i < s.size(); ++i )
    {
        const unsigned char c = s[i], next = i + 1 < s.size() ? s[i + 1] : 0;
        if( c < 0x20 || c == 0x7F || c == 0xC2 && next >= 0x80 && next < 0xA0 )     // the last are U+0080 to U+009F
            return true;
    }
    return false;
}

static std::string trim( const std::string& s )
{
    const size_t first = s.find_first_not_of( " \t\r\n" );
    return first == std::string::npos ? std::string() : s.substr( first, s.find_last_not_of( " \t\r\n" ) - first + 1 );
}

std::string layoutName( const std::string& text )
{
    const std::string name = trim( text );
    const bool ok = endOfChars( name, MAX_LAYOUT_NAME ) == name.size() && name.size() <= 4 * MAX_LAYOUT_NAME && !hasControlChars( name );
    return ok ? name : std::string();
}

static bool nameUsed( const Layouts& l, const std::string& name )
{
    return std::any_of( l.all.begin(), l.all.end(), [&]( const SavedLayout& s ) { return s.name == name; } );
}

std::string freeLayoutName( const Layouts& l, const std::string& wanted )
{
    std::string name = trim( wanted.substr( 0, endOfChars( wanted, MAX_LAYOUT_NAME ) ) );
    for( int n = 2; nameUsed( l, name ); ++n )
    {
        const std::string number = " (" + std::to_string( n ) + ")";
        name = trim( wanted.substr( 0, endOfChars( wanted, MAX_LAYOUT_NAME - number.size() ) ) ) + number;
    }
    return name;
}

// ---- Reading and writing ----

// One with only widgets, which the app never writes, gets the start panel as it does when it is read for use. An empty one stays empty.
static Layout withPanel( const Layout& l )
{
    return l.stacks.empty() ? l : orStartLayout( l );
}

Layouts layoutsFromJson( const picojson::value& saved, const picojson::value& open, size_t* leftOut, bool* openFound )
{
    Layouts l;
    size_t bad = 0;
    if( saved.is<picojson::array>() )
    {
        for( const picojson::value& v : saved.get<picojson::array>() )
        {
            SavedLayout s;
            if( v.is<picojson::object>() )
            {
                const picojson::object& o = v.get<picojson::object>();
                const auto name = o.find( "name" ), stacks = o.find( "stacks" );
                s.id = getLayoutId( o );
                if( name != o.end() && name->second.is<std::string>() )
                    s.name = layoutName( name->second.get<std::string>() );
                if( stacks != o.end() )
                    s.stacks = withPanel( layoutFromJson( stacks->second, picojson::value() ) ).stacks;
            }
            if( s.id && !s.name.empty() && !s.stacks.empty() && l.all.size() < MAX_LAYOUTS && !findLayout( l, s.id ) && !nameUsed( l, s.name ) )
                l.all.push_back( s );
            else
                ++bad;
        }
    }
    if( leftOut )
        *leftOut = bad;

    for( const SavedLayout& s : l.all )
        if( open.is<double>() && open.get<double>() == s.id )
            l.open = s.id;
    if( openFound )
        *openFound = l.open != 0;
    if( !l.open && !l.all.empty() )
        l.open = l.all[0].id;
    return l;
}

static picojson::value stacksToJson( const std::vector<Stack>& stacks )
{
    Layout l;
    l.stacks = stacks;
    return layoutToJson( l );
}

picojson::value layoutsToJson( const Layouts& l )
{
    picojson::array saved;
    for( const SavedLayout& s : l.all )
    {
        picojson::object o;
        o["id"] = picojson::value( (double)s.id );
        o["name"] = picojson::value( s.name );
        o["stacks"] = stacksToJson( s.stacks );
        saved.push_back( picojson::value( o ) );
    }
    return picojson::value( saved );
}

// The text that the file has from the second time on. The first time it can be another one for the same number: 0.997 is
// written as 1.00, which is read as 1 and written as 1.
static std::string fileText( const std::vector<Stack>& stacks )
{
    picojson::value v;
    picojson::parse( v, stacksToJson( stacks ).serialize() );
    return layoutToJson( layoutFromJson( v, picojson::value() ) ).serialize();
}

// ---- Using them ----

const SavedLayout* findLayout( const Layouts& l, int id )
{
    for( const SavedLayout& s : l.all )
        if( s.id == id )
            return &s;
    return nullptr;
}

bool ensureLayouts( Layouts& l, const Layout& inUse )
{
    return l.all.empty() && addLayout( l, "My layout", inUse.stacks );
}

bool settleLayouts( Layouts& l, bool openFound, Layout& inUse )
{
    if( l.all.empty() )
    {
        inUse = orStartLayout( inUse );
        return ensureLayouts( l, inUse );
    }
    if( inUse.stacks.empty() )
        return openLayout( l, l.open, inUse );
    inUse = withPanel( inUse );
    if( openFound )
        return saveLayout( l, inUse );

    const std::string text = fileText( inUse.stacks );
    for( const SavedLayout& s : l.all )
        if( fileText( s.stacks ) == text )
            return openLayout( l, s.id, inUse );
    if( addLayout( l, "My layout", inUse.stacks ) )
        return openLayout( l, l.all.back().id, inUse );
    openLayout( l, l.open, inUse );
    return false;
}

// Calls f with each entry of a list that is an object. True if one of them returned true.
static bool anyOf( const picojson::value& list, const std::function<bool( const picojson::object& )>& f )
{
    if( list.is<picojson::array>() )
        for( const picojson::value& v : list.get<picojson::array>() )
            if( v.is<picojson::object>() && f( v.get<picojson::object>() ) )
                return true;
    return false;
}

static picojson::value entry( const picojson::object& o, const char* key )
{
    const auto it = o.find( key );
    return it == o.end() ? picojson::value() : it->second;
}

static bool hasOldPanels( const picojson::value& stacks )
{
    const auto isOld = []( const picojson::object& metric )
    {
        const picojson::value graph = entry( metric, "graph" );
        return graph.is<std::string>() && ( isStrip( graph.get<std::string>() ) || graph.get<std::string>() == "referenceSide" );
    };
    return anyOf( stacks, [&]( const picojson::object& stack )
    {
        return anyOf( entry( stack, "panels" ), [&]( const picojson::object& panel )
        {
            return isOld( panel ) || anyOf( entry( panel, "front" ), isOld ) || anyOf( entry( panel, "back" ), isOld );     // the first: see convertOldLayout()
        } );
    } );
}

bool needsConversion( const std::function<picojson::value( const char*, const char* )>& get )
{
    for( const char* section : { "CornerList", "CornerMarker" } )
    {
        const picojson::value on = get( section, "enabled" );
        if( on.is<bool>() && on.get<bool>() )
            return true;
    }
    return hasOldPanels( get( "Layout", "stacks" ) ) ||
           anyOf( get( "Layout", "saved" ), []( const picojson::object& layout ) { return hasOldPanels( entry( layout, "stacks" ) ); } );
}

std::vector<OldWidget> oldWidgets( const std::function<picojson::value( const char*, const char* )>& get, int screenW, int screenH )
{
    const auto isOn = [&]( const char* section )
    {
        const picojson::value v = get( section, "enabled" );
        return v.is<bool>() && v.get<bool>();
    };
    struct Old { const char* widget; const char* section; const char* enabledIn; };
    static const Old ALL[] =
    {
        { "cornerList", "CornerList", "CornerList" },
        { "cornerMarkerLeft", "CornerMarkerLeft", "CornerMarker" }, { "cornerMarkerRight", "CornerMarkerRight", "CornerMarker" }
    };
    std::vector<OldWidget> widgets;
    for( const Old& old : ALL )
    {
        if( !isOn( old.enabledIn ) )
            continue;
        const WidgetKind& kind = *widgetKind( old.widget );
        WidgetPlace p = floatingPlace( kind, kind.w, kind.h, screenW, screenH );
        const auto number = [&]( const char* key, double usual, double low, double high )     // the limits of layoutFromJson()
        {
            const picojson::value v = get( old.section, key );
            return v.is<double>() && isfinite( v.get<double>() ) ? std::min( high, std::max( low, v.get<double>() ) ) : usual;
        };
        p.row.x = (int)number( "window_pos_x", p.row.x, -100000, 100000 );
        p.row.y = (int)number( "window_pos_y", p.row.y, -100000, 100000 );
        p.row.w = (int)number( "window_size_x", p.row.w, MIN_ROW_HEIGHT, 16384 );
        p.row.h = (int)number( "window_size_y", p.row.h, kind.minH, 16384 );
        p.vr.posX = (float)number( "vr_pos_x", p.vr.posX, -1000, 1000 );
        p.vr.posY = (float)number( "vr_pos_y", p.vr.posY, -1000, 1000 );
        p.vr.posZ = (float)number( "vr_pos_z", p.vr.posZ, -1000, 1000 );
        p.vr.yawDeg = (float)number( "vr_yaw", p.vr.yawDeg, -90, 90 );
        p.vr.pitchDeg = (float)number( "vr_pitch", p.vr.pitchDeg, -90, 90 );
        p.vr.widthM = (float)number( "vr_width", p.vr.widthM, 0.02, 1000 );
        p.vr.heightM = (float)number( "vr_height", p.vr.heightM, 0, 1000 );
        widgets.push_back( { old.widget, p } );
    }
    return widgets;
}

void convertWidgets( Layouts& l, Layout& inUse, const std::vector<OldWidget>& widgets )
{
    const auto add = [&]( std::vector<Stack>& stacks )
    {
        Layout one;
        one.stacks = stacks;
        for( const OldWidget& w : widgets )
            if( !findWidget( one, w.widget ) )
                addFloating( one, w.widget, w.place );
        stacks = one.stacks;
    };
    add( inUse.stacks );
    for( SavedLayout& s : l.all )
        add( s.stacks );
}

bool convertSideSize( Layouts& l, Layout& inUse, int percent )
{
    bool any = scaleWidget( inUse, "referenceSide", percent );
    for( SavedLayout& s : l.all )
    {
        Layout one;
        one.stacks = s.stacks;
        if( !scaleWidget( one, "referenceSide", percent ) )
            continue;
        s.stacks = one.stacks;
        any = true;
    }
    return any;
}

bool hasUnsaved( const Layouts& l, const Layout& inUse )
{
    const SavedLayout* s = findLayout( l, l.open );
    return s && fileText( s->stacks ) != fileText( inUse.stacks );
}

bool saveLayout( Layouts& l, const Layout& inUse )
{
    for( SavedLayout& s : l.all )
    {
        if( s.id != l.open || inUse.stacks.empty() )
            continue;
        s.stacks = inUse.stacks;
        return true;
    }
    return false;
}

bool openLayout( Layouts& l, int id, Layout& inUse )
{
    const SavedLayout* s = findLayout( l, id );
    if( !s )
        return false;
    l.open = id;
    inUse.stacks = s->stacks;
    return true;
}

bool addLayout( Layouts& l, const std::string& name, const std::vector<Stack>& stacks )
{
    if( l.all.size() >= MAX_LAYOUTS || layoutName( name ).empty() || stacks.empty() )
        return false;
    int largest = 0;
    for( const SavedLayout& other : l.all )
        largest = std::max( largest, other.id );
    SavedLayout s;
    s.id = nextLayoutId( largest, [&]( int id ) { return findLayout( l, id ) != nullptr; } );
    s.name = freeLayoutName( l, layoutName( name ) );
    s.stacks = stacks;
    l.all.push_back( s );
    if( l.all.size() == 1 )
        l.open = s.id;      // one is always open
    return true;
}

bool renameLayout( Layouts& l, int id, const std::string& name )
{
    if( !findLayout( l, id ) || layoutName( name ).empty() )
        return false;
    Layouts others = l;     // its own name is free
    others.all.erase( std::remove_if( others.all.begin(), others.all.end(), [&]( const SavedLayout& s ) { return s.id == id; } ), others.all.end() );
    for( SavedLayout& s : l.all )
        if( s.id == id )
            s.name = freeLayoutName( others, layoutName( name ) );
    return true;
}

bool deleteLayout( Layouts& l, int id, Layout& inUse )
{
    if( !findLayout( l, id ) || l.all.size() == 1 )
        return false;
    size_t i = 0;
    while( l.all[i].id != id )
        ++i;
    l.all.erase( l.all.begin() + i );
    return id != l.open || openLayout( l, l.all[i ? i - 1 : 0].id, inUse );
}

// ---- Undo ----

bool keepChange( Layouts& l, const Layout& inUse, LayoutUndo& undo, bool keys, double now )
{
    if( !hasUnsaved( l, inUse ) )
        return false;
    const std::vector<Stack> before = findLayout( l, l.open )->stacks;
    if( !saveLayout( l, inUse ) )
        return false;

    const bool sameStep = keys && !undo.steps.empty() && now - undo.lastKey < KEYS_APART;
    undo.lastKey = keys ? now : NO_KEY;
    if( !sameStep )
    {
        undo.steps.push_back( before );
        if( undo.steps.size() > MAX_UNDO )
            undo.steps.erase( undo.steps.begin() );
    }
    else if( fileText( undo.steps.back() ) == fileText( inUse.stacks ) )    // moved there and back
    {
        undo.steps.pop_back();
        undo.lastKey = NO_KEY;  // the step before it is another change
    }
    return true;
}

bool undoChange( Layouts& l, Layout& inUse, LayoutUndo& undo )
{
    if( undo.steps.empty() || !findLayout( l, l.open ) )
        return false;
    inUse.stacks = undo.steps.back();
    undo.steps.pop_back();
    undo.lastKey = NO_KEY;
    return saveLayout( l, inUse );
}

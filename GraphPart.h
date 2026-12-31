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

#include "StackPart.h"
#include "Clock.h"
#include "iracing.h"
#include "Corners.h"
#include "DriverStrip.h"
#include "Gear.h"
#include "Incidents.h"
#include <cmath>
#include <array>
#include <map>

// A graph panel of a stack: the histories of its metrics, and one drawing of them with the strips above and below
class GraphPart : public StackPart
{
public:

    virtual void configChanged(const Panel& item, const Layout& layout)
    {
        m_onlyChangingPedals = g_cfg.getBool(PANELS_SECTION, "only_changing_pedals", true);
        m_showText = g_cfg.getBool(PANELS_SECTION, "show_text", true);
        m_gearTint = StackSettings::readGearTint() / 100.0f;
        m_slipFill = StackSettings::readSlipFill() / 100.0f;
        m_border = StackSettings::readBorder() / 100.0f;
        m_cornerSize = StackSettings::readCornerSize();
        m_sideSize = StackSettings::readSideSize();

        // Metrics that stay in the panel keep their curves, wherever they are in it now
        const int n = durationSamples(StackSettings::readDuration());
        std::map<std::string, Trace> traces;
        for (const Metric& m : metricsOf(item))
        {
            const std::string key = traceKey(m);
            const int slot = mateSlot(m.who);
            Trace& t = traces[key];
            if (slot < 0 || layout.mates[slot] == m_mates[slot])  // never an old curve under a new name
                t = std::move(m_traces[key]);
            resizeHistory(t, n);
        }
        m_traces.swap(traces);
        m_item = item;
        m_hasDrivers = hasDrivers(item);
        std::copy(layout.mates, layout.mates + 2, m_mates);
    }

    virtual void sample(const StackClock& clock, bool edit)
    {
        m_newSamples = clock.newSamples;
        m_edit = edit;

        Own own;
        own.onTrack = localRowData(own.data);
        own.spot = own.onTrack ? team_myLapPos() : LapPos();
        own.movedFrom = movedFrom(own.spot);
        own.geom = readSlipGeom(PANELS_SECTION);  // can be tuned per car for accuracy
        m_side = own.onTrack ? side_now() : m_edit ? sampleSide(clock_sec()) : Side();
        driverColors().setUser(team_myName());

        const Panel& p = m_item;
        const bool alone = metricsOf(p).size() == 1;
        m_view = PanelView();
        for (const std::vector<Metric>* metrics : { &p.front, &p.above, &p.below })
            for (const Metric& m : *metrics)
                m_view.front.push_back(sampleMetric(m, m_traces[traceKey(m)], own, alone));
        for (const Metric& m : p.back)
            m_view.back.push_back(sampleMetric(m, m_traces[traceKey(m)], own, alone));
    }

    // The panel with its strips
    virtual void draw(const Canvas& c, const PartRect& r)
    {
        const Panel& p = m_item;
        const ItemShape& item = r.item;
        m_c = &c;
        m_left = r.left;
        m_width = r.width;
        m_box = r.box;
        m_rowH = r.rowH;
        m_scale = r.scale;
        const int top = r.edge(item.above), height = r.edge(item.above + item.body) - top;
        const int above = top - r.edge(0), below = r.edge(item.height()) - top - height;  // of all strips there
        const RowRect in = insidePanel(m_width, height);
        const float h = (float)in.h;
        const auto wholePanel = D2D1::Matrix3x2F::Translation((float)m_left, (float)top);
        const auto inside = D2D1::Matrix3x2F::Translation((float)(m_left + in.x), (float)(top + in.y));
        const std::vector<Strip> strips = stripsOf(p, r.top, item, m_hasDrivers);

        m_c->target->SetTransform(wholePanel);
        m_c->brush->SetColor(panelBackground());
        m_c->target->FillRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(0, 0, (float)m_width, (float)height), (float)PANEL_RADIUS, (float)PANEL_RADIUS), m_c->brush);
        // Also behind the strips, up to where the panel's corners are round
        const float corner = std::min((float)PANEL_RADIUS, height / 2.0f);
        if (above > 0)
            m_c->target->FillRectangle(D2D1::RectF(0, (float)-above, (float)m_width, corner), m_c->brush);
        if (below > 0)
            m_c->target->FillRectangle(D2D1::RectF(0, height - corner, (float)m_width, (float)(height + below)), m_c->brush);

        // Everything up to PopLayer() draws in coordinates of the area inside the border and can't leave it
        m_innerWidth = in.w;
        m_c->target->SetTransform(inside);
        m_c->target->PushLayer(D2D1::LayerParameters(D2D1::RectF(0, 0, (float)in.w, h), insideShape(in)), nullptr);

        // The strip for the side of the reference is at the top. Everything else gets the height below it.
        const float least = lineThickness() + 1.0f;
        const float sideH = limitTopStrips(hasReferenceSide(p) ? cornerStripHeight(h, m_sideSize) : 0.0f, 0, h - least).side;
        const auto belowSide = inside * D2D1::Matrix3x2F::Translation(0, sideH);
        std::vector<const Strip*> gears;
        for (const Strip& s : strips)
            if (s.gears)
                gears.push_back(&s);
        const std::vector<GearDifference> differences = gearDifferencesOf(gears);
        const float graphH = std::max(h - sideH, least);

        // The first of each row ends up on top
        m_c->target->SetTransform(belowSide);
        drawGuides(graphH);
        if (!differences.empty())
            drawGearTint(differences, gears[0]->gears->size(), graphH);
        for (size_t i = p.back.size(); i-- > 0; )
            drawMetric(p.back[i], m_traces[traceKey(p.back[i])], true, graphH);
        for (size_t i = p.front.size(); i-- > 0; )
            drawMetric(p.front[i], m_traces[traceKey(p.front[i])], false, graphH);
        drawIncidents(p, graphH);
        m_c->target->SetTransform(inside);
        if (!gears.empty())
            drawGearChanges(*gears[0], h);
        if (sideH > 0)
            drawSideStrip(sideH);
        m_c->target->SetTransform(belowSide);
        if (m_showText)
            drawTitle(m_view.front, m_view.back, graphH);

        // Not the old "show_current_values" key: existing config.json files have its former default (true) saved.
        const auto slip = std::find_if(p.front.begin(), p.front.end(), [](const Metric& m) { return m.graph == "slip"; });
        if (m_showText && slip != p.front.end() && g_cfg.getBool(PANELS_SECTION, "show_readout", false))
            drawReadout(m_traces[traceKey(*slip)], graphH);

        m_c->target->SetTransform(inside);
        m_c->target->PopLayer();

        m_c->target->SetTransform(wholePanel);
        drawPanelBorder(c, (float)m_width, (float)height, m_border);

        // The strips are as wide as the area inside the border, so they line up with the curves
        const std::vector<int> driverIds = m_hasDrivers ? driversOf(p) : std::vector<int>();
        for (size_t i = 0; i < strips.size(); ++i)
        {
            const Strip& s = strips[i];
            m_c->target->SetTransform(D2D1::Matrix3x2F::Translation((float)(m_left + in.x), top + s.top));
            if (!s.metric)
                drawDriverStrip(driverIds, s.height);
            else if (s.gears)
                drawGearStrip(s);
            else
                drawCornerStrip(m_traces[traceKey(*s.metric)], s.height, m_scale * cornerStripHeight((float)insidePanel(1, m_rowH).h, DEFAULT_CORNER_SIZE));
            if (i > 0 && strips[i - 1].above == s.above)
                drawStripEdge();
        }

        std::vector<BoxText> texts = gearTexts(gears, differences);
        const float itemH = (float)(above + height + below);
        if (m_hasDrivers)
            texts.push_back(driverText(driverIds.empty() ? NO_DRIVER : driverIds.back(), itemH));
        m_c->target->SetTransform(D2D1::Matrix3x2F::Translation((float)m_left, (float)(top - above)));
        if (!texts.empty())
            drawSideBox(texts, itemH);
        m_c->target->SetTransform(D2D1::Matrix3x2F::Identity());
    }

    virtual void deviceLost()
    {
        m_fade.Reset();
        for (InsideShape& s : m_insideShapes)
            s.geometry.Reset();
    }

    static bool isGear( const Metric& m ) { return m.graph == "gear"; }

    static bool hasGear( const Panel& p )
    {
        return std::any_of( p.above.begin(), p.above.end(), isGear ) || std::any_of( p.below.begin(), p.below.end(), isGear );
    }

    static bool hasDrivers( const Panel& p )
    {
        const std::vector<Metric> all = metricsOf( p );
        return StackSettings::showsDrivers() && std::any_of( all.begin(), all.end(), []( const Metric& m ) { return m.who == "reference"; } );
    }

protected:

    static bool isCornerDelta( const Metric& m ) { return m.graph == "cornerDelta"; }

    static bool isReferenceSide( const Metric& m ) { return m.graph == "referenceSide"; }

    static bool hasReferenceSide( const Panel& p )
    {
        return std::any_of( p.front.begin(), p.front.end(), isReferenceSide ) || std::any_of( p.back.begin(), p.back.end(), isReferenceSide );
    }

    // Color constants
    float4 COLOR_FRONT_SLIP = float4(1.0f, 0.5f, 0.0f, 0.9f);    // Orange
    float4 COLOR_REAR_SLIP = float4(0.2f, 0.5f, 1.0f, 0.9f);     // Blue
    float4 COLOR_GUIDE = D2D1::ColorF(0xaaaaaa);                 // Gray, with the opacity of GUIDE_LINES
    float4 COLOR_NEUTRAL = float4(0.3f, 0.3f, 1.0f, 0.9f);       // Blue
    float4 COLOR_UNDERSTEER = float4(1.0f, 0.5f, 0.0f, 0.9f);    // Orange
    float4 COLOR_OVERSTEER = float4(0.2f, 0.5f, 1.0f, 0.9f);     // Blue
    float4 COLOR_LOWER_GEAR = float4(1.0f, 1.0f, 1.0f, 1.0f);        // White: the gear behind is lower
    float4 COLOR_HIGHER_GEAR = D2D1::ColorF(0xff5fc4);               // Pink
    float4 COLOR_INCIDENT = D2D1::ColorF(0xff2a2a);                  // Red, but not the brake's
    float4 COLOR_GEAR_BOX = float4(0.0f, 0.0f, 0.0f, 1.0f);

    // The lines of a graph other than slip angles, in the order of graphValues()
    static std::array<float4, 3> lineColors(const std::string& graph, bool back)
    {
        const float opacity = back ? 0.45f : 0.9f;
        const float4 throttle = back ? D2D1::ColorF(0x85df78, opacity) : D2D1::ColorF(0x61e84f, opacity);
        const float4 brake = back ? D2D1::ColorF(0xe34a5b, opacity) : D2D1::ColorF(0xed0821, opacity);
        const float4 steering = back ? D2D1::ColorF(0xeaecee, opacity) : D2D1::ColorF(0xffffff, 0.6f);
        if (graph == "inputs")
            return { throttle, brake, steering };
        const float4 only = graph == "throttle" ? throttle
                          : graph == "brake"    ? brake
                          : graph == "steering" ? steering
                          : graph == "speed"    ? float4(D2D1::ColorF(0xffd84a, opacity))
                          : graph == "g"        ? float4(D2D1::ColorF(0xc39bff, opacity))
                          : graph == "delta"    ? float4(D2D1::ColorF(0x35dcd5, opacity))
                          :                       float4(D2D1::ColorF(0xc49a6c, opacity));  // yaw rate
        return { only, float4(D2D1::ColorF(0xff7ac6, opacity)), only };  // the second is G forward
    }

    // The history of one metric in one panel, and its latest values
    struct Trace
    {
        std::vector<float> frontSlip; // Absolute slip angle on the graph's scale, 0 = top, 1 = bottom (0 degrees)
        std::vector<float> rearSlip;
        std::array<std::vector<float>, 3> values; // The lines of the other graphs, like y above; NAN = no value
        std::vector<int> gears;
        std::vector<int> passes; // Of corners, by their numbers in CornerBoard: their differences are looked up when drawing
        std::vector<int> drivers; // Ids of driverColors(), only for the team optimum. What is drawn keeps its driver when the optimum changes.
        std::vector<int> incidents; // Points that iRacing counted at each sample, mostly 0
        IncidentCounter incidentCounter; // For the user and for live teammates
        float lastFrontSlip = 0.0f;
        float lastRearSlip = 0.0f;
        float lastForwardSpeed = 0.0f;
        bool showingSample = false; // The history holds made-up driving
        unsigned lapVersion = 0; // laps_version() of the reference lap in the history
        bool linedUp = false; // The history is a teammate's at the user's spots, not what they did at the time
    };

    static std::string traceKey(const Metric& m)
    {
        return m.graph + " " + m.who;
    }

    // The user's own data in this frame
    struct Own
    {
        bool onTrack = false;
        RowData data;
        SlipGeom geom;
        LapPos spot;
        float movedFrom = NAN; // Where the user was before, if they drove from there to the spot in this frame
    };

    // For a panel's title. The strips are in front.
    struct MetricView { std::string label; bool live; };
    struct PanelView { std::vector<MetricView> front, back; };

    // Resize the sample history, keeping the newest samples (right side) and padding older ones with neutral values
    void resizeHistory(Trace& t, int n)
    {
        if (t.frontSlip.size() == (size_t)n)
            return;

        std::vector<float> front(n), rear(n);
        std::array<std::vector<float>, 3> values;
        values.fill(std::vector<float>(n, NAN));
        std::vector<int> gears(n, GEAR_UNKNOWN), passes(n, NO_PASS), drivers(n, NO_DRIVER), incidents(n, 0);
        const int oldN = (int)t.frontSlip.size();
        for (int i = 0; i < n; ++i)
        {
            const int src = oldN - n + i;
            const bool have = src >= 0;
            front[i] = have ? t.frontSlip[src] : 1.0f;
            rear[i] = have ? t.rearSlip[src] : 1.0f;
            for (size_t k = 0; have && k < values.size(); ++k)
                values[k][i] = t.values[k][src];
            if (have)
            {
                gears[i] = t.gears[src];
                passes[i] = t.passes[src];
                drivers[i] = t.drivers[src];
                incidents[i] = t.incidents[src];
            }
        }
        t.frontSlip.swap(front);
        t.rearSlip.swap(rear);
        t.values.swap(values);
        t.gears.swap(gears);
        t.passes.swap(passes);
        t.drivers.swap(drivers);
        t.incidents.swap(incidents);
    }

    // The position before this one, or NAN if the car didn't drive from there or iRacing has nothing new
    float movedFrom(const LapPos& spot)
    {
        const double now = ir_SessionTime.getDouble();
        if (spot.valid && m_lastSpot.valid && now == m_lastSpotTime)
            return NAN;
        const bool drove = spot.valid && m_lastSpot.valid && spot.track == m_lastSpot.track && droveOn(m_lastSpot.pct, spot.pct, now - m_lastSpotTime);
        const float from = drove ? m_lastSpot.pct : NAN;
        m_lastSpot = spot;
        m_lastSpotTime = now;
        return from;
    }

    // Why a metric doesn't show what its driver did at the user's spot
    static const char* sourceNote(RowSource source)
    {
        return source == RowSource::NotHereYet     ? "not here yet"
             : source == RowSource::LiveNoSpot     ? "live"
             : source == RowSource::LiveOtherTrack ? "live, other track"
             : source == RowSource::LiveOldVersion ? "live, needs the new version"
             : "";
    }

    // The rounded area inside the panel's border, for the window or for VR
    ID2D1Geometry* insideShape(const RowRect& in)
    {
        InsideShape& s = m_insideShapes[m_c->vr ? 1 : 0];
        if (!s.geometry || s.w != in.w || s.h != in.h)
        {
            const float radius = (float)(PANEL_RADIUS - PANEL_BORDER);
            HRCHECK(m_c->d2d->CreateRoundedRectangleGeometry(D2D1::RoundedRect(D2D1::RectF(0, 0, (float)in.w, (float)in.h), radius, radius), s.geometry.ReleaseAndGetAddressOf()));
            s.w = in.w;
            s.h = in.h;
        }
        return s.geometry.Get();
    }

    // Why there are no differences in corners
    static const char* cornerNote()
    {
        const CornerBoard& board = corners_board();
        return !laps_reference()       ? "no reference lap"
             : board.corners().empty() ? "no corners found"
             : !board.hasTimes()       ? "import the reference again"
             : "";
    }

    // Why the side of the reference isn't shown
    static const char* sideNote(const LapPos& spot)
    {
        const Lap* lap = laps_reference();
        const std::string shown = laps_shown();
        const bool team = shown == PRESETS[PRESET_TEAM_BEST] || shown == PRESETS[PRESET_TEAM_OPTIMUM] || shown == PRESETS[PRESET_MATE_OPTIMUM];
        return !lap                                               ? "no reference lap"
             : lap->path.empty()                                  ? team ? "needs the new version" : "save or import a newer lap"
             : !side_now().known && spot.valid && !spot.onPit     ? "finding the position"
             : "";
    }

    // Adds this frame's sample to the trace. Without live data that is a resting car, or made-up driving while the
    // overlay is being placed. alone: the panel has no other metric, so the title has room for the scale.
    MetricView sampleMetric(const Metric& m, Trace& t, const Own& own, bool alone)
    {
        bool live = own.onTrack;
        RowData data = own.data;
        SlipGeom geom = own.geom;
        std::string note;
        const auto addNote = [&](const std::string& text) {
            if (!text.empty())
                note += (note.empty() ? "" : ", ") + text;
        };

        const int slot = mateSlot(m.who);
        RowSource source = RowSource::Live;
        if (slot >= 0)
        {
            const std::string& name = m_mates[slot];
            source = team_row(name, own.spot, data, geom);
            live = source != RowSource::None;
            if (!name.empty() && name == team_myName())
                addNote("relay");

            // Never lined-up curves beside live ones. A short dropout keeps the history.
            const bool linedUp = source == RowSource::LinedUp || source == RowSource::NotHereYet;
            if (live && linedUp != t.linedUp)
            {
                restartHistory(t);
                t.linedUp = linedUp;
            }
        }

        // The reference lap at the user's spot, also on pit road. A resting car where it has no data.
        bool known = true, optimum = false;
        int driver = NO_DRIVER;
        if (m.who == "reference")
        {
            const Lap* lap = laps_reference();
            known = lap && own.spot.valid && lap->trace.at(own.spot.pct, data);
            if (!known)
                data = RowData();
            if (lap)
            {
                const LapSource part = lapSourceAt(*lap, own.spot.pct);
                geom = part.geom;  // an optimum can have parts from different cars
                if (live && known && StackSettings::showsDrivers())
                    driver = driverColors().id(part.driver);
                optimum = !lap->sources.empty();
                if (laps_shown() != laps_chosen())  // the substitute is never a teammate's optimum. There is no such lap yet, so say which one this is
                    addNote(presetName(laps_shown()));
            }
            else
                addNote("none yet");
            live = live && lap;
            if (live && t.lapVersion != laps_version())  // never two laps in one curve
            {
                restartHistory(t);
                t.lapVersion = laps_version();
            }
        }

        // A sample from before a teammate gets here is neutral, which says nothing about their version
        if (live && known && source != RowSource::NotHereYet && !data.extra && graphNeedsExtra(m.graph))
        {
            addNote("needs the new version");
            data = RowData();
        }
        else
        {
            addNote(sourceNote(source));
            if (live && known && source != RowSource::NotHereYet && m.graph == "delta" && std::isnan(data.delta))
                addNote(optimum ? "not for an optimum" : "no best lap yet");
            // Without positions sourceNote() has said it already
            if (live && known && source != RowSource::NotHereYet && source != RowSource::LiveOldVersion && isGear(m) && !validGear(data.gear) && m.who != "me")
                addNote(slot >= 0 ? "needs the new version" : "no gear in this lap");
        }

        if (live && isCornerDelta(m))
            addNote(cornerNote());
        if (live && isReferenceSide(m))
        {
            const std::string why = sideNote(own.spot);
            if (why != m_sideNote)
                printf("reference side: %s\n", why.empty() ? "ok" : why.c_str());
            m_sideNote = why;
            addNote(why);
        }

        const bool showSample = !live && m_edit;
        if (!live)
        {
            data = showSample ? sampleRowData(clock_sec()) : RowData();
            geom = SlipGeom();
        }
        separateSamples(t, showSample);
        addGears(t.drivers, driver, m_newSamples);

        // The reference has none: hardly any of its laps can, and they don't say where
        int points = 0;
        if (source == RowSource::LinedUp)
            points = std::isnan(own.movedFrom) ? 0 : team_incidentsBetween(m_mates[slot], own.movedFrom, own.spot.pct);
        else if (m.who != "reference" && source != RowSource::NotHereYet)
            points = t.incidentCounter.add(!live ? -1 : slot >= 0 ? team_incidentCount(m_mates[slot]) : own.spot.incidents);
        addIncident(t.incidents, points, m_newSamples);
        if (m.graph == "slip")
            addSlip(t, data.slip, geom);
        else if (isGear(m))
            addGears(t.gears, data.gear, m_newSamples);
        else if (isCornerDelta(m))
            addGears(t.passes, showSample ? sampleCornerPass(clock_sec()) : live ? corners_board().pass() : NO_PASS, m_newSamples);
        else if (!isReferenceSide(m))  // it has no history
        {
            float sample[3];
            const int lines = graphValues(m.graph, data, sample);
            for (int k = 0; k < lines; ++k)
                addSamples(t.values[k], 1.0f - sample[k], m_newSamples);  // 0 = top
        }

        std::string scale;
        if (alone && m.graph == "speed")
            scale = ir_DisplayUnits.getInt() == 0 ? "0-200 mph" : "0-320 km/h";
        else if (alone && m.graph == "g")
            scale = "+/-3, side purple, forward pink";
        return { metricName(m, m_mates, note, scale), live };
    }

    // Empties the history, but keeps its length
    void restartHistory(Trace& t)
    {
        const int n = std::max(1, (int)t.frontSlip.size());
        t = Trace();
        resizeHistory(t, n);
    }

    // Never leave sample curves beside real data, and always leave room for a sample
    void separateSamples(Trace& t, bool showSample)
    {
        if (showSample == t.showingSample && !t.frontSlip.empty())
            return;
        restartHistory(t);
        t.showingSample = showSample;
    }

    // The lines that the metrics are read against, behind all of them. In whole pixels, so they are never blurred over two.
    void drawGuides(float h)
    {
        for (const GuideLine& line : GUIDE_LINES)
        {
            const float top = guideTop(line.at, h, lineThickness());
            m_c->brush->SetColor(float4(COLOR_GUIDE.r, COLOR_GUIDE.g, COLOR_GUIDE.b, line.opacity));
            m_c->target->FillRectangle(D2D1::RectF(0, top, (float)m_innerWidth, top + 1), m_c->brush);
        }
    }

    // A line where iRacing counted incidents, with the points in a tag below the title. Once for each driver, however many
    // metrics of theirs the panel has. Fainter for a driver who is only in the background.
    void drawIncidents(const Panel& p, float h)
    {
        for (const char* who : { "mate2", "mate1", "me" })  // mine on top
        {
            std::vector<int> history;
            bool front = false;
            for (const Metric& m : metricsOf(p))
            {
                if (m.who != who)
                    continue;
                // They agree, but one that was just added has a shorter history
                const std::vector<int>& more = m_traces[traceKey(m)].incidents;
                history.resize(more.size(), 0);
                for (size_t i = 0; i < history.size(); ++i)
                    history[i] = std::max(history[i], more[i]);
                front = front || std::find(p.back.begin(), p.back.end(), m) == p.back.end();
            }

            const int slot = mateSlot(who);
            const float opacity = front ? 1.0f : 0.5f;
            const float titlePx = fitTextPx(m_c->textPx, h);
            for (const IncidentMark& mark : incidentMarks(history))
            {
                const float x = std::min(gearX(mark.sample, history.size()), m_innerWidth - 2.0f);
                m_c->brush->SetColor(float4(COLOR_INCIDENT.r, COLOR_INCIDENT.g, COLOR_INCIDENT.b, opacity));
                m_c->target->FillRectangle(D2D1::RectF(x, 0, x + 2, h), m_c->brush);

                DWRITE_TEXT_METRICS size;
                const auto text = stripLayout(incidentLabel(mark.points, slot < 0 ? std::string() : m_mates[slot]), 0.8f * titlePx, 1000, size);
                const float top = m_showText ? TITLE_PX * titlePx / TEXT_PX : 0.0f;  // below the title
                if (!text || top + size.height > h)
                    continue;
                const float left = std::max(0.0f, std::min(x, m_innerWidth - size.width - 6));  // a new one is at the right edge
                m_c->target->FillRectangle(D2D1::RectF(left, top, left + size.width + 6, top + size.height), m_c->brush);
                m_c->brush->SetColor(float4(1, 1, 1, opacity));
                m_c->target->DrawTextLayout(float2(left + 3, top), text.Get(), m_c->brush);
            }
        }
    }

    // One strip of a panel as it is drawn now
    struct Strip
    {
        const Metric* metric; // Null for who was quickest
        bool above, thin;
        float top, height; // From the top of the panel's row, so it is negative above it
        const std::vector<int>* gears; // Null for the others
        std::vector<GearSection> sections;
    };

    // From the top down, also past the panel between them. itemTop and item: before they are scaled
    std::vector<Strip> stripsOf(const Panel& p, int itemTop, const ItemShape& item, bool drivers)
    {
        const auto edge = [&](int y) { return roundf((itemTop + y) * m_scale); };
        const float row = edge(item.above);
        std::vector<Strip> strips;
        for (const bool above : { true, false })
        {
            int y = above ? 0 : item.above + item.body;
            for (const StripShape& s : stripShapes(p, above, m_rowH, m_cornerSize, drivers))
            {
                Strip strip = { s.metric, above, s.thin, edge(y) - row, edge(y + s.height) - edge(y), nullptr, {} };
                if (s.metric && isGear(*s.metric))
                {
                    strip.gears = &m_traces[traceKey(*s.metric)].gears;
                    strip.sections = gearSections(*strip.gears);
                }
                strips.push_back(strip);
                y += s.height;
            }
        }
        return strips;
    }

    // Between the panel's first gear from the top and the second one, whoever they are for
    static std::vector<GearDifference> gearDifferencesOf(const std::vector<const Strip*>& gears)
    {
        return gears.size() > 1 ? gearDifferences(*gears[0]->gears, *gears[1]->gears) : std::vector<GearDifference>();
    }

    // The left edge of a sample's gear, in whole pixels: sections touch without a seam, and the newest one always shows
    float gearX(int i, size_t count) const
    {
        return i <= 0 ? 0.0f : i >= (int)count ? (float)m_innerWidth : floorf(sampleX((float)i, count));
    }

    // Behind the curves, where the gears differ
    void drawGearTint(const std::vector<GearDifference>& differences, size_t count, float h)
    {
        for (const GearDifference& d : differences)
        {
            const float4& color = d.higher ? COLOR_HIGHER_GEAR : COLOR_LOWER_GEAR;
            m_c->brush->SetColor(float4(color.r, color.g, color.b, m_gearTint));
            m_c->target->FillRectangle(D2D1::RectF(gearX(d.from, count), 0, gearX(d.to + 1, count), h), m_c->brush);
        }
    }

    // Whether the gear before this section is known, so that a line shows the change
    static bool isGearChange(const Strip& s, size_t i)
    {
        return i > 0 && s.sections[i - 1].to + 1 == s.sections[i].from;
    }

    // At each change of the panel's first gear a line in the panel, which fades out away from the strip. h: of the area inside the border
    void drawGearChanges(const Strip& s, float h)
    {
        const float from = s.above ? 0 : h, to = s.above ? 0.4f * h : 0.6f * h;
        ID2D1LinearGradientBrush* fade = fadeBrush();
        if (!fade)
            return;
        fade->SetStartPoint(D2D1::Point2F(0, to));
        fade->SetEndPoint(D2D1::Point2F(0, from));
        for (size_t i = 0; i < s.sections.size(); ++i)
        {
            const float left = gearX(s.sections[i].from, s.gears->size());
            if (isGearChange(s, i))
                m_c->target->FillRectangle(D2D1::RectF(left, std::min(from, to), left + 1, std::max(from, to)), fade);
        }
    }

    void drawGearStrip(const Strip& s)
    {
        const size_t count = s.gears->size();
        for (size_t i = 0; i < s.sections.size(); ++i)
        {
            const GearSection& section = s.sections[i];
            const float left = gearX(section.from, count), right = gearX(section.to + 1, count);
            m_c->brush->SetColor(D2D1::ColorF(gearColor(section.gear)));
            m_c->target->FillRectangle(D2D1::RectF(left, 0, right, s.height), m_c->brush);
            if (s.thin)
                continue;
            if (isGearChange(s, i))
            {
                m_c->brush->SetColor(float4(1, 1, 1, 0.6f));
                m_c->target->FillRectangle(D2D1::RectF(left, 0, left + 1, s.height), m_c->brush);
            }
            drawStripText(gearText(section.gear), left, right, s.height, float4(1, 1, 1, 1));
        }
    }

    // At the start of a section, if it fits there. Returns whether it did.
    bool drawStripText(const std::string& utf8, float left, float right, float height, const float4& color)
    {
        return drawStripText(utf8, left, right, height, color, height);
    }

    // The same, but smaller if that makes it fit, down to the size for a strip of leastHeight
    bool drawStripText(const std::string& utf8, float left, float right, float height, const float4& color, float leastHeight)
    {
        if (height < 9 || right - left < 5)
            return false;
        DWRITE_TEXT_METRICS size;
        const float full = height * 0.85f, room = right - left - 4;
        auto text = stripLayout(utf8, full, 1000, size);
        const float px = text ? cornerTextPx(full, leastHeight * 0.85f, size.width, room) : 0;
        if (px == 0)
            return false;
        if (px < full && !(text = stripLayout(utf8, px, 1000, size)))
            return false;
        m_c->brush->SetColor(color);
        m_c->target->DrawTextLayout(float2(left + 3, (height - size.height) / 2), text.Get(), m_c->brush);
        return true;
    }

    // Between a strip and the one above it
    void drawStripEdge()
    {
        m_c->brush->SetColor(D2D1::ColorF(0x14171c));
        m_c->target->FillRectangle(D2D1::RectF(0, 0, (float)m_innerWidth, 1), m_c->brush);
    }

    // The same for all stacks, so that a driver has one color
    static DriverColors& driverColors()
    {
        static DriverColors colors;
        return colors;
    }

    // Who drove what the panel's reference metrics show. They agree, but one that was just added has a shorter history.
    std::vector<int> driversOf(const Panel& p)
    {
        std::vector<int> ids;
        for (const Metric& m : metricsOf(p))
        {
            if (m.who != "reference")
                continue;
            const std::vector<int>& more = m_traces[traceKey(m)].drivers;
            ids.resize(more.size(), NO_DRIVER);
            for (size_t i = 0; i < ids.size(); ++i)
                if (ids[i] == NO_DRIVER)
                    ids[i] = more[i];
        }
        return ids;
    }

    void drawDriverStrip(const std::vector<int>& ids, float height)
    {
        for (const DriverSection& section : driverSections(ids))
        {
            const float left = gearX(section.from, ids.size()), right = gearX(section.to + 1, ids.size());
            m_c->brush->SetColor(D2D1::ColorF(driverColors().color(section.id)));
            m_c->target->FillRectangle(D2D1::RectF(left, 0, right, height), m_c->brush);
            drawStripText(driverColors().shortName(section.id), left, right, height, D2D1::ColorF(0x14171c));  // all of the colors are bright
        }
    }

    // Each pass of a corner in the color of its difference, which is live for the last one.
    // usual: the height at 100%. Text gets smaller in a narrow section, but not smaller than it would be there.
    void drawCornerStrip(const Trace& t, float height, float usual)
    {
        const float least = std::min(height, std::max(9.0f, usual));    // lower strips have no text
        const size_t count = t.passes.size();
        const std::vector<DriverSection> sections = driverSections(t.passes);
        for (size_t i = 0; i < sections.size(); ++i)
        {
            const int pass = sections[i].id;
            const float delta = t.showingSample ? SAMPLE_CORNER_DELTAS[pass % 3] : corners_board().delta(pass);
            const std::string corner = std::to_string((t.showingSample ? pass % 3 : corners_board().cornerOf(pass)) + 1);
            const float left = gearX(sections[i].from, count), right = gearX(sections[i].to + 1, count);
            const unsigned color = cornerColor(delta);
            m_c->brush->SetColor(D2D1::ColorF(color));
            m_c->target->FillRectangle(D2D1::RectF(left, 0, right, height), m_c->brush);
            if (i > 0 && sections[i - 1].to + 1 == sections[i].from)
            {
                m_c->brush->SetColor(D2D1::ColorF(0x14171c));
                m_c->target->FillRectangle(D2D1::RectF(left, 0, left + 1, height), m_c->brush);
            }
            const float4 textColor = D2D1::ColorF(cornerTextColor(color));
            if (std::isnan(delta) || !drawStripText(corner + " " + cornerDeltaText(delta), left, right, height, textColor, least))
                drawStripText(corner, left, right, height, textColor, least);
        }
    }

    // At the very top of the row, as it is now
    void drawSideStrip(float height)
    {
        const float middle = floorf(m_innerWidth / 2.0f);
        const auto fill = [&](float left, float right, unsigned color, float opacity) {
            m_c->brush->SetColor(D2D1::ColorF(color, opacity));
            m_c->target->FillRectangle(D2D1::RectF(left, 0, right, height), m_c->brush);
        };
        fill(0, (float)m_innerWidth, SIDE_BACKGROUND, 1);
        // Dimmed while it isn't known on which side of it the user is
        fill(middle - 1, middle + 1, SIDE_MIDDLE, m_side.known ? 1.0f : 0.4f);
        if (!m_side.headingKnown)
            return;

        const std::vector<std::vector<IconPoint>> chevrons = sideChevrons(m_side, middle, height);
        if (chevrons.empty())
        {
            const float x = roundf(middle + sidePlace(m_side, middle)), y = roundf(height / 2);
            const float w = std::max(3.0f, roundf(0.4f * height)), h = std::max(1.0f, roundf(0.08f * height));
            m_c->brush->SetColor(D2D1::ColorF(SIDE_BACKGROUND));
            m_c->target->FillRectangle(D2D1::RectF(x - w - 1, y - h - 1, x + w + 1, y + h + 1), m_c->brush);
            m_c->brush->SetColor(float4(1, 1, 1, 1));
            m_c->target->FillRectangle(D2D1::RectF(x - w, y - h, x + w, y + h), m_c->brush);
            return;
        }
        Microsoft::WRL::ComPtr<ID2D1PathGeometry1> path;
        Microsoft::WRL::ComPtr<ID2D1GeometrySink> sink;
        HRCHECK(m_c->d2d->CreatePathGeometry(&path));
        HRCHECK(path->Open(&sink));
        for (const std::vector<IconPoint>& points : chevrons)
        {
            sink->BeginFigure(float2(middle + points[0].x, points[0].y), D2D1_FIGURE_BEGIN_FILLED);
            for (size_t i = 1; i < points.size(); ++i)
                sink->AddLine(float2(middle + points[i].x, points[i].y));
            sink->EndFigure(D2D1_FIGURE_END_CLOSED);
        }
        HRCHECK(sink->Close());
        m_c->brush->SetColor(D2D1::ColorF(SIDE_BACKGROUND));
        m_c->target->DrawGeometry(path.Get(), m_c->brush, 2 * sideOutline(height));
        m_c->brush->SetColor(float4(1, 1, 1, 1));
        m_c->target->FillGeometry(path.Get(), m_c->brush);
    }

    // White, from nothing at its start to where the panel's edge is. The caller sets the two points.
    ID2D1LinearGradientBrush* fadeBrush()
    {
        if (!m_fade)
        {
            const D2D1_GRADIENT_STOP stops[2] = { { 0, float4(1, 1, 1, 0) }, { 1, float4(1, 1, 1, 0.45f) } };
            Microsoft::WRL::ComPtr<ID2D1GradientStopCollection> collection;
            if (SUCCEEDED(m_c->target->CreateGradientStopCollection(stops, 2, &collection)))
                m_c->target->CreateLinearGradientBrush(D2D1::LinearGradientBrushProperties(D2D1::Point2F(), D2D1::Point2F()), collection.Get(), &m_fade);
        }
        return m_fade.Get();
    }

    // One line of the box beside a panel. part: how high it is, as a part of the box
    struct BoxText { std::string text; float4 color; float part; };

    // The newest gear of each strip, in the same order
    std::vector<BoxText> gearTexts(const std::vector<const Strip*>& gears, const std::vector<GearDifference>& differences) const
    {
        std::vector<BoxText> texts;
        for (size_t i = 0; i < gears.size(); ++i)
        {
            const Strip& s = *gears[i];
            const int count = (int)s.gears->size();
            const bool differs = i == 1 && !differences.empty() && differences.back().to == count - 1;
            const int gear = newestGear(s.sections, count);
            texts.push_back({ gearText(gear), differs ? (differences.back().higher ? COLOR_HIGHER_GEAR : COLOR_LOWER_GEAR)
                                                      : float4(1, 1, 1, s.thin || gear == GEAR_UNKNOWN ? 0.55f : 1.0f), s.thin ? 0.25f : 0.5f });
        }
        return texts;
    }

    // Whose corner it is now. 22 pixels high in a box of 48 pixels width, whatever its height.
    BoxText driverText(int id, float boxHeight) const
    {
        const float4 color = id == NO_DRIVER ? float4(1, 1, 1, 0.55f) : float4(D2D1::ColorF(driverColors().color(id)));
        return { driverColors().shortName(id), color, 22.0f / GEAR_BOX_WIDTH * m_box.width / boxHeight };
    }

    // Beside the panel, as high as all of it with its strips
    void drawSideBox(const std::vector<BoxText>& texts, float h)
    {
        const float w = (float)m_box.width;
        const float left = m_box.left ? -w : (float)m_width;
        m_c->brush->SetColor(COLOR_GEAR_BOX);
        m_c->target->FillRectangle(D2D1::RectF(left, 0, left + w, h), m_c->brush);

        // Each has its part, but if there are too many they have to share it
        const float gap = 0.06f;
        float total = gap * (texts.size() - 1);
        for (const BoxText& t : texts)
            total += t.part;
        const float scale = h * std::min(1.0f, 0.95f / total);
        float y = (h - total * scale) / 2;
        for (const BoxText& t : texts)
        {
            const float height = t.part * scale;
            DWRITE_TEXT_METRICS size;
            if (const auto text = stripLayout(t.text, height, w * 0.9f, size))
            {
                m_c->brush->SetColor(t.color);
                m_c->target->DrawTextLayout(float2(left + (w - size.width) / 2, y + (height - size.height) / 2), text.Get(), m_c->brush);
            }
            y += height + gap * scale;
        }
    }

    // A gear or a name at this font size, or a smaller one if it would be wider than `width`
    Microsoft::WRL::ComPtr<IDWriteTextLayout> stripLayout(const std::string& utf8, float fontSize, float width, DWRITE_TEXT_METRICS& size)
    {
        std::wstring wide(MultiByteToWideChar(CP_UTF8, 0, utf8.data(), (int)utf8.size(), NULL, 0), L'\0');
        MultiByteToWideChar(CP_UTF8, 0, utf8.data(), (int)utf8.size(), &wide[0], (int)wide.size());
        const DWRITE_TEXT_RANGE all = { 0, (UINT32)wide.size() };
        if (!m_gearFormat)
            HRCHECK(m_c->dwrite->CreateTextFormat(L"Consolas", NULL, DWRITE_FONT_WEIGHT_BOLD, DWRITE_FONT_STYLE_NORMAL,
                DWRITE_FONT_STRETCH_NORMAL, 16.0f, L"en-us", &m_gearFormat));
        Microsoft::WRL::ComPtr<IDWriteTextLayout> layout;
        if (FAILED(m_c->dwrite->CreateTextLayout(wide.data(), all.length, m_gearFormat.Get(), 1000, 1000, &layout)))
            return nullptr;
        layout->SetFontSize(std::max(1.0f, fontSize), all);
        layout->GetMetrics(&size);
        if (size.width > width)
        {
            layout->SetFontSize(std::max(1.0f, fontSize * width / size.width), all);
            layout->GetMetrics(&size);
        }
        return layout;
    }

    // First its area, then its lines
    void drawMetric(const Metric& m, const Trace& t, bool back, float h)
    {
        if (isReferenceSide(m))
            return;  // drawSideStrip()
        if (m.graph == "slip")
        {
            drawSlip(t, back, h);
            return;
        }
        const float thickness = lineThickness();
        const std::array<float4, 3> colors = lineColors(m.graph, back);
        const int lines = m.graph == "inputs" ? 3 : m.graph == "g" ? 2 : 1;

        // Only when drawing, so the setting also applies to what is already on screen
        std::array<std::vector<float>, 3> shown = t.values;
        if (m_onlyChangingPedals && (m.graph == "throttle" || m.graph == "brake"))
            for (float& v : shown[0])
                if (!pedalIsChanging(1.0f - v))
                    v = NAN;

        // Under the brake, which tells it and the throttle apart by more than color
        if (m.graph == "inputs" || back && m.graph == "brake")
        {
            const int k = m.graph == "inputs" ? 1 : 0;
            m_c->brush->SetColor(float4(colors[k].r, colors[k].g, colors[k].b, back ? 0.15f : 0.3f));
            m_c->target->FillGeometry(createValuePath(shown[k], h, thickness, true).Get(), m_c->brush);
        }
        for (int k = 0; k < lines; ++k)
        {
            m_c->brush->SetColor(colors[k]);
            m_c->target->DrawGeometry(createValuePath(shown[k], h, thickness, false).Get(), m_c->brush, back ? 1.5f : thickness);
        }
    }

    // The gap between the lines in the color of the axle that slips more, understeer or oversteer. In the background
    // nothing else, whatever the settings say.
    void drawSlip(const Trace& t, bool back, float h)
    {
        const float thickness = lineThickness();
        const std::vector<float> front = smoothed(t.frontSlip);
        const std::vector<float> rear = smoothed(t.rearSlip);
        const float4 frontCol = back ? float4(D2D1::ColorF(0xf09a45)) : g_cfg.getFloat4(PANELS_SECTION, "front_slip_col", COLOR_FRONT_SLIP);
        const float4 rearCol = back ? float4(D2D1::ColorF(0x6398ee)) : g_cfg.getFloat4(PANELS_SECTION, "rear_slip_col", COLOR_REAR_SLIP);

        if (back || g_cfg.getBool(PANELS_SECTION, "show_balance_fill", true))
        {
            const float opacity = back ? 0.25f : m_slipFill;
            m_c->brush->SetColor(float4(frontCol.r, frontCol.g, frontCol.b, opacity));
            m_c->target->FillGeometry(createGapPath(gapAreas(front, rear), front.size(), h, thickness).Get(), m_c->brush);
            m_c->brush->SetColor(float4(rearCol.r, rearCol.g, rearCol.b, opacity));
            m_c->target->FillGeometry(createGapPath(gapAreas(rear, front), rear.size(), h, thickness).Get(), m_c->brush);
        }
        if (back)
            return;

        m_c->brush->SetColor(frontCol);
        m_c->target->DrawGeometry(createValuePath(front, h, thickness, false).Get(), m_c->brush, thickness);
        m_c->brush->SetColor(rearCol);
        m_c->target->DrawGeometry(createValuePath(rear, h, thickness, false).Get(), m_c->brush, thickness);
    }

    struct TextStyle
    {
        float px = 0;
        Microsoft::WRL::ComPtr<IDWriteTextFormat> format;
        Microsoft::WRL::ComPtr<IDWriteInlineObject> ellipsis;
    };

    // Kept from frame to frame: the window and VR can have different sizes, and so can the readout
    const TextStyle& textStyle(bool readout, float px)
    {
        TextStyle& s = m_textStyles[m_c->vr ? 1 : 0][readout ? 1 : 0];
        if (s.px != px)
        {
            s = TextStyle();
            HRCHECK(m_c->dwrite->CreateTextFormat(L"Consolas", NULL, DWRITE_FONT_WEIGHT_BOLD, DWRITE_FONT_STYLE_NORMAL,
                DWRITE_FONT_STRETCH_NORMAL, px, L"en-us", &s.format));
            HRCHECK(s.format->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP));
            HRCHECK(m_c->dwrite->CreateEllipsisTrimmingSign(s.format.Get(), &s.ellipsis));
            s.px = px;
        }
        return s;
    }

    // The names of all metrics on one line, "Speed, Brake / Speed (Reference)". The ones behind are fainter, and so are the ones without data. Cut with an ellipsis at the panel's edge.
    void drawTitle(const std::vector<MetricView>& front, const std::vector<MetricView>& back, float h)
    {
        std::wstring text;
        std::vector<std::pair<DWRITE_TEXT_RANGE, float>> parts;  // with their opacity
        const auto add = [&](const std::string& utf8, float opacity) {
            const int len = MultiByteToWideChar(CP_UTF8, 0, utf8.data(), (int)utf8.size(), NULL, 0);
            const UINT32 start = (UINT32)text.size();
            text.resize(start + len);
            MultiByteToWideChar(CP_UTF8, 0, utf8.data(), (int)utf8.size(), &text[start], len);
            parts.push_back({ { start, (UINT32)len }, opacity });
        };
        for (size_t i = 0; i < front.size(); ++i)
            add(front[i].label + (i + 1 < front.size() ? ", " : ""), front[i].live ? 0.9f : 0.4f);
        for (size_t i = 0; i < back.size(); ++i)
            add((i == 0 ? " / " : "") + back[i].label + (i + 1 < back.size() ? ", " : ""), 0.55f * (back[i].live ? 0.9f : 0.4f));

        const float px = fitTextPx(m_c->textPx, h);
        const TextStyle& style = textStyle(false, px);
        const float2 pos(15.0f * px / TEXT_PX, 9.0f * px / TEXT_PX);
        Microsoft::WRL::ComPtr<IDWriteTextLayout> layout;
        if (FAILED(m_c->dwrite->CreateTextLayout(text.data(), (UINT32)text.size(), style.format.Get(), std::max(1.0f, m_innerWidth - 10.0f - pos.x), 1.25f * px, &layout)))
            return;
        const DWRITE_TRIMMING trimming = { DWRITE_TRIMMING_GRANULARITY_CHARACTER, 0, 0 };
        layout->SetTrimming(&trimming, style.ellipsis.Get());
        drawOutline(*m_c, layout.Get(), pos, px);

        m_c->brush->SetColor(float4(1, 1, 1, parts[0].second));
        for (const auto& part : parts)
        {
            if (part.second == parts[0].second)
                continue;
            Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> brush;
            if (SUCCEEDED(m_c->target->CreateSolidColorBrush(float4(1, 1, 1, part.second), &brush)))
                layout->SetDrawingEffect(brush.Get(), part.first);
        }
        m_c->target->DrawTextLayout(pos, layout.Get(), m_c->brush);
    }

    // Where a sample is, counted from the oldest of `count`, which is at the left edge. The newest is at the right one.
    float sampleX(float i, size_t count) const
    {
        return 0.5f + i * (m_innerWidth - 1) / (count - 1);
    }

    // The line through the values, newest at the right edge and with a gap where there are none, or the area under it
    Microsoft::WRL::ComPtr<ID2D1PathGeometry1> createValuePath(const std::vector<float>& values, float h, float thickness, bool fill)
    {
        const int newest = (int)values.size() - 1;
        const auto coord = [&](int i, float y) {
            return float2(sampleX((float)i, values.size()), 0.5f * thickness + y * (h - thickness));
        };

        Microsoft::WRL::ComPtr<ID2D1PathGeometry1> path;
        Microsoft::WRL::ComPtr<ID2D1GeometrySink> sink;
        HRCHECK(m_c->d2d->CreatePathGeometry(&path));
        HRCHECK(path->Open(&sink));
        bool open = false;
        for (int i = 0; i <= newest + 1; ++i)
        {
            if (i > newest || std::isnan(values[i]))
            {
                if (open && fill)
                    sink->AddLine(coord(i - 1, 1.0f));
                if (open)
                    sink->EndFigure(fill ? D2D1_FIGURE_END_CLOSED : D2D1_FIGURE_END_OPEN);
                open = false;
                continue;
            }
            if (!open)
                sink->BeginFigure(coord(i, fill ? 1.0f : values[i]), fill ? D2D1_FIGURE_BEGIN_FILLED : D2D1_FIGURE_BEGIN_HOLLOW);
            if (open || fill)
                sink->AddLine(coord(i, values[i]));
            open = true;
        }
        HRCHECK(sink->Close());
        return path;
    }

    float lineThickness() const { return g_cfg.getFloat(PANELS_SECTION, "line_thickness", 2.0f); }

    // Absolute slip angle to 0-1: 1.0 = zero slip (bottom), 0.0 = max slip (top)
    float normalizedSlip(float deg) const
    {
        // The top of the graph. Not the old "max_angle_deg" key: existing config.json files have its former default (15) saved.
        const float maxAngle = std::max(1.0f, g_cfg.getFloat(PANELS_SECTION, "slip_scale_deg", 8.0f));
        return std::min(1.0f, std::max(0.0f, 1.0f - fabsf(deg) / maxAngle));
    }

    void addSlip(Trace& t, const SlipInputs& in, const SlipGeom& geom)
    {
        const SlipAngles slip = slipAngles(in, geom);

        // Store raw values for display
        t.lastFrontSlip = slip.front;
        t.lastRearSlip = slip.rear;
        t.lastForwardSpeed = in.vx;

        addSamples(t.frontSlip, normalizedSlip(slip.front), m_newSamples);
        addSamples(t.rearSlip, normalizedSlip(slip.rear), m_newSamples);
    }

    // Labels and values of the latest slip angles (compact, below the title)
    void drawReadout(const Trace& t, float h)
    {
        // Calculate balance for display
        float balance = fabs(t.lastFrontSlip) - fabs(t.lastRearSlip);
        const char* balanceStr = "Neutral";
        float4 balanceCol = COLOR_NEUTRAL;
        const bool showBalance = g_cfg.getBool(PANELS_SECTION, "show_balance_indicator", true) && fabs(t.lastForwardSpeed) > 5.0f; // Only show when moving

        if (balance > 1.5f)
        {
            balanceStr = "Understeer";
            balanceCol = COLOR_UNDERSTEER;
        }
        else if (balance < -1.5f)
        {
            balanceStr = "Oversteer";
            balanceCol = COLOR_OVERSTEER;
        }

        // Smaller than the title if its lines wouldn't fit below that, but not less than half: then the last ones are cut off
        const float titlePx = fitTextPx(m_c->textPx, h);
        const float below = TITLE_PX * titlePx / TEXT_PX;
        const float px = std::min(titlePx, std::max(0.5f * titlePx, (h - below) * TEXT_PX / 101.0f));
        const float scale = px / TEXT_PX;
        const float lineHeight = 22.0f * scale;
        float2 pos(15.0f * scale, below + 10.0f * scale);

        // With sign and absolute value
        char buf[64];
        sprintf(buf, "F: %+.1f° |%.1f°|", t.lastFrontSlip, fabs(t.lastFrontSlip));
        drawReadoutLine(buf, pos, px, g_cfg.getFloat4(PANELS_SECTION, "front_slip_col", COLOR_FRONT_SLIP));
        pos.y += lineHeight;
        sprintf(buf, "R: %+.1f° |%.1f°|", t.lastRearSlip, fabs(t.lastRearSlip));
        drawReadoutLine(buf, pos, px, g_cfg.getFloat4(PANELS_SECTION, "rear_slip_col", COLOR_REAR_SLIP));
        pos.y += lineHeight;

        if (showBalance)
        {
            pos.y += 5.0f * scale;
            drawReadoutLine(balanceStr, pos, px, balanceCol);
            pos.y += lineHeight;
            sprintf(buf, "Δ: %.1f°", balance);
            drawReadoutLine(buf, pos, px, balanceCol);
        }
    }

    // The areas of gapAreas(), in the same place as the lines of createValuePath() with `count` values
    Microsoft::WRL::ComPtr<ID2D1PathGeometry1> createGapPath(const std::vector<std::vector<GapPoint>>& areas, size_t count, float h, float thickness)
    {
        const auto coord = [&](const GapPoint& p) {
            return float2(sampleX(p.x, count), 0.5f * thickness + p.y * (h - thickness));
        };

        Microsoft::WRL::ComPtr<ID2D1PathGeometry1> path;
        Microsoft::WRL::ComPtr<ID2D1GeometrySink> sink;
        HRCHECK(m_c->d2d->CreatePathGeometry(&path));
        HRCHECK(path->Open(&sink));
        for (const std::vector<GapPoint>& area : areas)
        {
            sink->BeginFigure(coord(area[0]), D2D1_FIGURE_BEGIN_FILLED);
            for (size_t i = 1; i < area.size(); ++i)
                sink->AddLine(coord(area[i]));
            sink->EndFigure(D2D1_FIGURE_END_CLOSED);
        }
        HRCHECK(sink->Close());
        return path;
    }

    void drawReadoutLine(const char* str, float2 pos, float px, const float4& color)
    {
        wchar_t wbuf[256];
        const int len = MultiByteToWideChar(CP_UTF8, 0, str, -1, wbuf, 256);  // with the terminator; 0 if it doesn't fit
        Microsoft::WRL::ComPtr<IDWriteTextLayout> layout;
        if (len <= 1 || FAILED(m_c->dwrite->CreateTextLayout(wbuf, (UINT32)(len - 1), textStyle(true, px).format.Get(), (float)m_innerWidth, 1.25f * px, &layout)))
            return;
        drawOutline(*m_c, layout.Get(), pos, px);
        m_c->brush->SetColor(color);
        m_c->target->DrawTextLayout(pos, layout.Get(), m_c->brush);
    }

    Panel m_item; // As of configChanged()
    bool m_hasDrivers = false; // The same: whether it shows who was quickest
    std::string m_mates[2]; // The same
    std::map<std::string, Trace> m_traces; // By traceKey()
    PanelView m_view; // As of sample()
    int m_newSamples = 1; // To add to each history in this update
    bool m_edit = false; // Move & resize
    LapPos m_lastSpot; // Of the user, see movedFrom()
    double m_lastSpotTime = 0; // SessionTime
    Side m_side; // To draw, as of sample()
    std::string m_sideNote; // The last one in the log

    bool m_onlyChangingPedals = true; // Throttle and brake graphs have a gap where the pedal is released or fully pressed
    bool m_showText = true; // The title and the readout. Gears and drivers' names belong to their strips and always show.
    float m_gearTint = DEFAULT_GEAR_TINT / 100.0f;
    float m_slipFill = DEFAULT_SLIP_FILL / 100.0f;
    float m_border = DEFAULT_BORDER / 100.0f;
    int m_cornerSize = DEFAULT_CORNER_SIZE;
    int m_sideSize = DEFAULT_SIDE_SIZE;

    Microsoft::WRL::ComPtr<IDWriteTextFormat> m_gearFormat;
    Microsoft::WRL::ComPtr<ID2D1LinearGradientBrush> m_fade; // See fadeBrush()
    TextStyle m_textStyles[2][2]; // [for VR][for the readout]
    struct InsideShape { int w = 0, h = 0; Microsoft::WRL::ComPtr<ID2D1RoundedRectangleGeometry> geometry; };
    InsideShape m_insideShapes[2]; // [for VR], see insideShape()

    // Only while it draws. The names are those of PartRect.
    const Canvas* m_c = nullptr;
    int m_left = 0, m_width = 0;
    SideBox m_box;
    int m_rowH = MIN_ROW_HEIGHT;
    float m_scale = 1;
    int m_innerWidth = 1; // Inside the border
};

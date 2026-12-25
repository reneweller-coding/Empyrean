/**
 * @file PluginEditor.cpp
 * @brief The panel (PluginEditor.h).
 * @author Rene Weller
 */
#include "PluginEditor.h"

#include "AdditivData.h"
#include "JourneyView.h"
#include "FocusView.h"
#include "HallView.h"
#include "KnobMod.h"
#include "MapView.h"
#include "SourcesView.h"
#include "SpaceView.h"
#include "CastView.h"
#include "NotesView.h"
#include "NearView.h"
#include "TuningView.h"

#include "additiv/Find.h"
#include "additiv/Landscape.h"
#include "additiv/Presets.h"

using additiv::ParamIdE;

namespace
{

constexpr const char *App = "Empyrean";   ///< the settings' name (application data/\<name\>)

/** @brief A page in a viewport: it scrolls only where the window is smaller than the page. */
class ScrollPage final : public juce::Viewport
{
public:
    /**
     * @brief Holds @p page, which needs @p heightFor at a width.
     * @param[in,out] page       the page (owned)
     * @param[in]     heightFor  its height at a width
     */
    ScrollPage( juce::Component *page, std::function<int( int )> heightFor )
        : m_page( page ), m_heightFor( std::move( heightFor ) )
    {
        setViewedComponent( page, true );
        setScrollBarsShown( true, false );
    }
    /** @brief The page as wide as the viewport and as high as it needs. */
    void resized() override
    {
        juce::Viewport::resized();
        const int w = getMaximumVisibleWidth();
        m_page->setSize( w, std::max( m_heightFor( w ), getMaximumVisibleHeight() ) );
    }
    /** @brief The height the page needs at the viewport's width. @return pixels */
    int pageHeight() const { return m_heightFor( getMaximumVisibleWidth() ); }
    /**
     * @brief The height the page needs at width @p w.
     * @param[in] w  pixels
     * @return pixels
     */
    int heightAt( int w ) const { return m_heightFor( w ); }

private:
    juce::Component          *m_page;        ///< the page (owned by the viewport)
    std::function<int( int )> m_heightFor;   ///< its height at a width
};

/**
 * @brief The Modulation page: the sixteen rows in a column, every source live beside them (below two columns of rows
 *        where the page is narrow). A click on a source opens it in the inspector -- its own knobs (an LFO's shape and
 *        rate, a macro, the fields' and the reservoir's) live there.
 */
class MatrixPage final : public juce::Component
{
public:
    /**
     * @brief Builds the page.
     * @param[in,out] proc    the processor
     * @param[in]     choose  a source clicked
     */
    MatrixPage( AdditivProcessor &proc, std::function<void( additiv::ModSourceE )> choose )
        : m_proc( proc ), m_sources( proc ), m_matrix( proc )
    {
        m_sources.m_onChoose = std::move( choose );
        addAndMakeVisible( m_matrix );
        addAndMakeVisible( m_sources );
    }
    /**
     * @brief The source the inspector shows, marked among the traces.
     * @param[in] s  the source
     */
    void setChosen( additiv::ModSourceE s ) { m_sources.setChosen( s ); }
    /**
     * @brief The height the page needs at a width.
     * @param[in] w  pixels
     * @return pixels
     */
    int heightFor( int w ) const
    {
        if ( beside( w ) )
            return 10 + std::max( MatrixView::heightFor( 1 ), SourcesView::heightFor( w - 30 - MatrixW ) ) + 10;
        return 10 + MatrixView::heightFor( 2 ) + 10 + SourcesView::heightFor( w - 20 ) + 10;
    }
    /** @brief The rows, and the sources beside or below them. */
    void resized() override
    {
        const int w = getWidth(), h = getHeight();
        if ( beside( w ) )
        {
            m_matrix.setBounds( 10, 10, MatrixW, h - 20 );
            m_sources.setBounds( 20 + MatrixW, 10, w - 30 - MatrixW, h - 20 );
        }
        else
        {
            m_matrix.setBounds( 10, 10, w - 20, MatrixView::heightFor( 2 ) );
            m_sources.setBounds( 10, m_matrix.getBottom() + 10, w - 20,
                                 std::max( SourcesView::heightFor( w - 20 ), h - m_matrix.getBottom() - 20 ) );
        }
    }
    /** @brief The page in words: the rows, and the modulators' knobs. @return the text */
    juce::String describe() const
    {
        juce::String s = m_matrix.describe() + "\nThe modulators (their knobs are in the inspector: click a source):\n";
        for ( const additiv::ParamDesc &d : additiv::paramTable() )
        {
            if ( juce::String( d.m_section ) != "Modulation" ) continue;
            s << "    " << d.m_name << " (" << d.m_key << "): now "
              << juce::String( m_proc.value( static_cast<int>( d.m_id ) ), 3 ) << "\n";
        }
        return s;
    }

private:
    static constexpr int MatrixW = 600;   ///< the rows' column, beside the sources
    AdditivProcessor    &m_proc;          ///< whose
    /**
     * @brief The sources fit beside the rows' column.
     * @param[in] w  the page's width
     * @return true then
     */
    static bool beside( int w ) { return w - 30 - MatrixW >= 440; }
    SourcesView m_sources;   ///< every source, live
    MatrixView  m_matrix;    ///< the rows
};

/** @brief A short way to list ParamIds. */
using IdsT = std::vector<ParamIdE>;

}   // namespace

static void findParamPages( juce::Component *c, std::vector<ParamPage *> &out );

AdditivEditor::AdditivEditor( AdditivProcessor &proc ) : juce::AudioProcessorEditor( proc ), m_proc( proc )
{
    setLookAndFeel( &m_house->m_look );
    m_actions.m_learn = [this]( int id ) { m_proc.learn( id ); };
    m_actions.m_controllerFor = [this]( int id ) { return m_proc.controllerFor( id ); };
    m_actions.m_forget = [this]( int id ) { m_proc.forget( id ); };
    m_actions.m_reset = [this]( int id )
    {
        m_history.begin( "Default", values(), matrixText(), true );
        m_proc.resetToDefault( id );
        endStep();
    };
    m_actions.m_more = [this]( juce::PopupMenu &m, int id )
    {
        // Back to where the preset had it, when it has moved.
        const auto &ref = m_proc.reference();
        if ( id >= 0 && id < additiv::NumParams && ref.size() == static_cast<size_t>( additiv::NumParams ) &&
             !additiv::keptByPresets( static_cast<ParamIdE>( id ) ) &&
             m_proc.value( id ) != ref[static_cast<size_t>( id )] )
        {
            const additiv::ParamDesc &d = additiv::paramDesc( static_cast<ParamIdE>( id ) );
            m.addItem( "Back to the preset's value (" + juce::String( ref[static_cast<size_t>( id )], 3 ) +
                           ( d.m_unit[0] != 0 ? juce::String( " " ) + d.m_unit : juce::String() ) + ")",
                       [this, id]
                       {
                           m_history.begin( "Back to the preset", values(), matrixText(), true );
                           m_proc.revertKnob( id );
                           endStep();
                       } );
        }
        knobmod::addMenuItems( m_proc, m, id );
    };
    // Alt-drag on a knob: the source the inspector shows modulates it, its depth set by the drag (up: more).
    m_actions.m_altDrag = [this]( int id, const juce::MouseEvent &e, int phase )
    {
        const additiv::ModSourceE s = m_inspector != nullptr ? m_inspector->source() : additiv::ModSourceE::OFF;
        if ( phase == 0 )
        {
            if ( s == additiv::ModSourceE::OFF || !knobmod::canTarget( id ) ) return false;
            m_altRow = knobmod::addRow( m_proc, s, id, 0.0f );
            if ( m_altRow < 0 ) return false;
            m_altDepth = m_proc.engine().modRow( m_altRow ).m_depth;
            return true;
        }
        if ( m_altRow < 0 ) return false;
        additiv::ModRow r = m_proc.engine().modRow( m_altRow );
        r.m_depth =
            juce::jlimit( -1.0f, 1.0f, m_altDepth - static_cast<float>( e.getDistanceFromDragStartY() ) / 200.0f );
        m_proc.engine().setModRow( m_altRow, r );
        if ( m_info != nullptr )
            m_info->showText( juce::String( additiv::ModSourceNames[static_cast<int>( s )] ) + " -> " +
                              additiv::paramDesc( static_cast<ParamIdE>( id ) ).m_name + "   depth " +
                              ( r.m_depth >= 0.0f ? "+" : "" ) + juce::String( r.m_depth, 2 ) +
                              "   (Alt-drag: up more, down less or the other way)" );
        if ( phase == 2 )
        {
            if ( std::fabs( r.m_depth ) < 0.005f )
                m_proc.engine().setModRow( m_altRow, additiv::ModRow{} );   // dragged back to nothing: no row
            chooseSource( s, false );
            m_altRow = -1;
        }
        return true;
    };
    m_actions.m_describe = []( int id )
    {
        const additiv::ParamDesc &d = additiv::paramDesc( static_cast<ParamIdE>( id ) );
        return juce::String( d.m_name ) + "  (" + d.m_key + ")";
    };

    addAndMakeVisible( m_title );
    addAndMakeVisible( m_play );
    m_play.onClick = [this]
    {
        if ( m_proc.halted() )
        {   // after a panic Play wakes the instrument; the conductor plays on when it was on
            m_proc.resume();
            if ( m_proc.value( static_cast<int>( ParamIdE::BRAIN_ON ) ) >= 0.5f ) return;
        }
        m_history.begin( "Autoplay", values(), matrixText(), true );
        m_proc.setValue( static_cast<int>( ParamIdE::BRAIN_ON ),
                         m_proc.value( static_cast<int>( ParamIdE::BRAIN_ON ) ) >= 0.5f ? 0.0f : 1.0f );
        endStep();
    };
    for ( auto *b : { &m_prevPreset, &m_presetName, &m_nextPreset } ) addAndMakeVisible( b );
    m_prevPreset.setTooltip( "The preset before (passing over those marked never again)" );
    m_nextPreset.setTooltip( "The preset after (passing over those marked never again)" );
    m_presetName.setTooltip(
        "The preset playing: click to browse the bank (304 groups of 64: the sounds, the living systems, the sleep concerts, the visions, the swarms and currents, the halls and orbits, ... the stars, the worlds and moons, the ships and voyages, deep time)" );
    // Through the bank, past the presets the player never wants again (20.11.2026).
    m_prevPreset.onClick = [this] { loadPreset( m_proc.stepPreset( m_proc.currentPreset(), -1 ) ); };
    m_nextPreset.onClick = [this] { loadPreset( m_proc.stepPreset( m_proc.currentPreset(), 1 ) ); };
    m_presetName.onClick = [this] { m_browser.open(); };
    addAndMakeVisible( m_step );
    m_step.setTooltip( "Autoplay: exchange one voice of the chord now" );
    m_step.onClick = [this] { m_proc.engine().autoplayStep(); };
    addAndMakeVisible( m_panic );
    m_panic.setTooltip(
        "Panic: everything silent at once -- every voice, echo and hall -- and it stays silent; a journey or a route stops. Play, a key played or a preset chosen wakes it. (Shift+Esc; MIDI All Sound Off silences too, without holding)" );
    m_panic.setColour( juce::TextButton::buttonOnColourId, juce::Colour( 0xffa8483c ) );
    m_panic.onClick = [this] { m_proc.panic(); };
    // Mix (18.12.2026, as in Noctuary 1296098): the layers with Mute and Solo in a window of their own.
    addAndMakeVisible( m_mixButton );
    m_mixButton.setTooltip(
        "The layers' mixer: the cloud, the floor, the near layer, the world and the sounds of space, each with Mute and Solo to hear it alone or the music without it, and its level where it has one. Mute and Solo are for listening: presets, projects and Undo never see them." );
    m_mixButton.onClick = [this] { toggleMixer(); };
    bindChoice( m_mode, ParamIdE::AUTO_MODE );
    bindChoice( m_scale, ParamIdE::SCALE );
    bindChoice( m_root, ParamIdE::ROOT_NOTE );
    bindChoice( m_motion, ParamIdE::MOTION );
    bindChoice( m_landscape, ParamIdE::LANDSCAPE );
    m_mode.setTooltip(
        "Autoplay: Free lets notes come and go; Chords keeps the chord full and exchanges one voice at a time" );
    m_motion.setTooltip( "How every partial's envelope moves" );
    m_landscape.setTooltip( "The landscape the Aurora motion reads" );
    m_status.setColour( juce::Label::textColourId, additivui::skin().m_dim );
    m_status.setFont( juce::FontOptions( 12.0f ) );
    addAndMakeVisible( m_status );
    for ( auto *b : { &m_undo, &m_redo, &m_help, &m_settings } ) addAndMakeVisible( b );
    addAndMakeVisible( m_save );
    m_save.onClick = [this] { showSaveMenu(); };
    m_undo.onClick = [this]
    {
        flushMatrix();
        apply( m_history.undo(), false );
    };
    m_redo.onClick = [this]
    {
        flushMatrix();
        apply( m_history.redo(), true );
    };
    m_help.onClick = [this] { showHelp( m_helpView == nullptr || !m_helpView->isVisible() ); };
    m_settings.onClick = [this] { showSettings(); };
    addAndMakeVisible( m_cloud );
    addAndMakeVisible( m_canvasButton );
    addAndMakeVisible( m_searchButton );
    m_searchButton.onClick = [this] { openPalette(); };
    addAndMakeVisible( m_compare );
    m_compare.onStateChange = [this] { m_proc.compareWithPreset( m_compare.isDown() && m_compare.isEnabled() ); };
    addAndMakeVisible( m_midi );
    m_midi.setClickingTogglesState( true );
    m_midi.onClick = [this]
    {
        ParamPage::M_ShowMidi = m_midi.getToggleState();
        m_tabs.repaint();
        for ( int t = 0; t < m_tabs.getNumTabs(); ++t )
            if ( auto *view = dynamic_cast<juce::Viewport *>( m_tabs.getTabContentComponent( t ) );
                 view != nullptr && view->getViewedComponent() != nullptr )
                view->getViewedComponent()->repaint();
    };
    addAndMakeVisible( m_meter );
    addChildComponent( m_palette );
    addChildComponent( m_browser );
    m_browser.m_onChoose = [this]( int factory, int user )
    {
        if ( factory >= 0 )
            loadPreset( factory );
        else if ( user >= 0 )
        {
            m_history.begin( "Preset", values(), matrixText(), true );
            m_proc.chooseUserPreset( user );
            endStep();
        }
    };
    m_info = std::make_unique<InfoLine>( m_proc, *this );
    addAndMakeVisible( *m_info );
    addAndMakeVisible( m_nightButton );
    m_nightButton.setClickingTogglesState( false );
    m_nightButton.onClick = [this] { setNight( !m_night ); };
    m_activity.m_last = &m_lastActivity;
    m_lastActivity = juce::Time::getMillisecondCounterHiRes();
    addMouseListener( &m_activity, true );
    m_night = m_proc.userSettings().getBoolValue( "night", false );
    m_nightButton.setToggleState( m_night, juce::dontSendNotification );
    addChildComponent( m_tour );
    m_veil.setInterceptsMouseClicks( false, false );
    addChildComponent( m_veil );   // over the window, then the overlays over it
    addChildComponent( m_deskLine );
    m_proc.desk().m_onSay = [this]( const juce::String &text ) { m_deskLine.show( text ); };
    m_palette.toFront( false );
    m_browser.toFront( false );
    m_tour.toFront( false );
    m_tour.m_onDone = [this]
    {
        m_proc.userSettings().setValue( "tourDone", true );
        m_proc.userSettings().saveIfNeeded();
    };
    m_canvasButton.onClick = [this] { setCanvas( !m_canvas ); };
    m_cloud.m_onDoubleClick = [this] { setCanvas( !m_canvas ); };

    // The pages: what belongs together sits in one box, coloured by its family. The tabs join the
    // editor first, so every page's controls are made under the frame's look and feel.
    addAndMakeVisible( m_tabs );
    using F = frame::FamilyE;
    auto page = [this]( const juce::String &name, std::vector<ParamPage::Group> groups )
    {
        auto *p = new ParamPage( m_proc, m_actions, std::move( groups ), &m_live );
        m_describe.push_back( [p] { return p->describe(); } );
        m_tabs.addTab( name, additivui::skin().m_panel, new ScrollPage( p, [p]( int w ) { return p->heightFor( w ); } ),
                       true );
    };
    {   // the simple ways in, first
        auto *f = new FocusPage(
            m_proc, m_actions, &m_live,
            [this]( const juce::String &name, std::function<void()> change )
            {
                m_history.begin( name, values(), matrixText(), true );
                change();
                endStep();
            },
            [this] { return m_cloud.thumbnail( 160, 60 ); } );
        m_describe.push_back( [f] { return f->describe(); } );
        m_tabs.addTab( "Focus", additivui::skin().m_panel,
                       new ScrollPage( f, [f]( int w ) { return f->heightFor( w ); } ), true );
    }
    page( "Cloud & Filter",
          { { "Spectrum", F::SOURCE,
              IdsT{ ParamIdE::PARTIALS, ParamIdE::TILT, ParamIdE::BRIGHTNESS, ParamIdE::ODD_EVEN, ParamIdE::INHARMONIC,
                    ParamIdE::STRETCH, ParamIdE::SHIFT } },
            { "Cloud", F::SOURCE,
              IdsT{ ParamIdE::CLOUD_WIDTH, ParamIdE::WIDTH_SLOPE, ParamIdE::DRIFT, ParamIdE::DRIFT_RATE,
                    ParamIdE::SHIMMER, ParamIdE::SHIMMER_RATE, ParamIdE::STEREO } },
            { "Air", F::SOURCE, IdsT{ ParamIdE::AIR, ParamIdE::AIR_CENTER, ParamIdE::AIR_WIDTH, ParamIdE::AIR_JITTER },
              IdsT{ ParamIdE::AIR } },
            { "Turbulence", F::SOURCE, IdsT{ ParamIdE::TURBULENCE, ParamIdE::TURBULENCE_TIME },
              IdsT{ ParamIdE::TURBULENCE } },
            { "Filter", F::FILTER,
              IdsT{ ParamIdE::FILTER_MODEL, ParamIdE::CUTOFF, ParamIdE::RESONANCE, ParamIdE::FILTER_ENV,
                    ParamIdE::KEY_TRACK, ParamIdE::FILTER_DRIFT },
              IdsT{ ParamIdE::FILTER_MODEL } },
            { "Spectral Comb", F::FILTER,
              IdsT{ ParamIdE::COMB_DEPTH, ParamIdE::COMB_DENSITY, ParamIdE::COMB_SWEEP, ParamIdE::COMB_STEREO },
              IdsT{ ParamIdE::COMB_DEPTH } },
            { "Envelope", F::ENVELOPE,
              IdsT{ ParamIdE::ATTACK, ParamIdE::DECAY, ParamIdE::SUSTAIN, ParamIdE::RELEASE } } } );
    page( "Motion",
          { { "Motion", F::MOTION,
              IdsT{ ParamIdE::MOTION, ParamIdE::MOTION_RATE, ParamIdE::MOTION_DEPTH, ParamIdE::LANDSCAPE },
              IdsT{ ParamIdE::MOTION } },
            { "Field", F::MOTION,
              IdsT{ ParamIdE::FIELD_MODE, ParamIdE::FIELD_STRENGTH, ParamIdE::FIELD_RADIUS, ParamIdE::FIELD_SPRING,
                    ParamIdE::FIELD_RATE, ParamIdE::FIELD_COUNT, ParamIdE::PHYSARUM_SHARE, ParamIdE::PHYSARUM_TRAIL },
              IdsT{ ParamIdE::FIELD_MODE } },
            { "Time", F::ENVELOPE, IdsT{ ParamIdE::DISPERSION, ParamIdE::TIME_BEND },
              IdsT{ ParamIdE::DISPERSION, ParamIdE::TIME_BEND } },
            { "Living Landscape", F::SOURCE,
              IdsT{ ParamIdE::LIFE_MODE, ParamIdE::LIFE_DEPTH, ParamIdE::LIFE_RATE, ParamIdE::LIFE_CHARACTER,
                    ParamIdE::LIFE_ZOOM, ParamIdE::LIFE_SIDES, ParamIdE::LIFE_TURN },
              IdsT{ ParamIdE::LIFE_MODE } },
            { "Partial Sync", F::ENVELOPE,
              IdsT{ ParamIdE::SYNC_DEPTH, ParamIdE::SYNC_MODE, ParamIdE::SYNC_COUPLING, ParamIdE::SYNC_RATE,
                    ParamIdE::SYNC_SPREAD, ParamIdE::SYNC_SWARM, ParamIdE::SYNC_REACH, ParamIdE::SYNC_LAG },
              IdsT{ ParamIdE::SYNC_DEPTH } },
            { "Swarmalators", F::ENVELOPE,
              IdsT{ ParamIdE::SWARMAL, ParamIdE::SWARMAL_GATHER, ParamIdE::SWARMAL_SYNC, ParamIdE::SWARMAL_RATE,
                    ParamIdE::SWARMAL_SPEED, ParamIdE::SWARMAL_SPREAD },
              IdsT{ ParamIdE::SWARMAL } } } );
    // Phase 26: the harmonics' own lives, the horizon and the grains (and Phase 27's Talbot timbre; the ripple and its
    // breathers, from the Motion page, Phase 28).
    page( "Harmonics",
          { { "Overblow", F::SOURCE, IdsT{ ParamIdE::OVERBLOW, ParamIdE::OVERBLOW_TIME }, IdsT{ ParamIdE::OVERBLOW } },
            { "Subharmonics", F::SOURCE, IdsT{ ParamIdE::SUBHARMONICS, ParamIdE::SUB_TIME },
              IdsT{ ParamIdE::SUBHARMONICS } },
            { "Horizon", F::SOURCE, IdsT{ ParamIdE::HORIZON, ParamIdE::HORIZON_HEIGHT }, IdsT{ ParamIdE::HORIZON } },
            { "Seasons", F::ENVELOPE, IdsT{ ParamIdE::SEASONS, ParamIdE::SEASON_TIME }, IdsT{ ParamIdE::SEASONS } },
            { "Avalanche", F::MOTION, IdsT{ ParamIdE::AVALANCHE, ParamIdE::AVALANCHE_RATE, ParamIdE::AVALANCHE_GLOW },
              IdsT{ ParamIdE::AVALANCHE } },
            { "Grain", F::SOURCE, IdsT{ ParamIdE::GRAIN, ParamIdE::GRAIN_LENGTH, ParamIdE::GRAIN_DENSITY },
              IdsT{ ParamIdE::GRAIN } },
            { "Talbot", F::ENVELOPE, IdsT{ ParamIdE::TALBOT, ParamIdE::TALBOT_MODE, ParamIdE::TALBOT_TIME },
              IdsT{ ParamIdE::TALBOT } },
            { "Ripple", F::SPACE,
              IdsT{ ParamIdE::RIPPLE_DEPTH, ParamIdE::RIPPLE_SPEED, ParamIdE::RIPPLE_DECAY, ParamIdE::RIPPLE_BEND,
                    ParamIdE::RIPPLE_BREATHERS },
              IdsT{ ParamIdE::RIPPLE_DEPTH } } } );
    // Phase 27: layers that are not notes -- the phantom layer, the dream -- and the premonition; the memory's ghosts
    // (from the Effects page, Phase 28).
    page( "Dreams",
          { { "Phantom", F::FILTER, IdsT{ ParamIdE::PHANTOM, ParamIdE::PHANTOM_LINE, ParamIdE::PHANTOM_WIDTH },
              IdsT{ ParamIdE::PHANTOM } },
            { "Dream", F::ENVELOPE,
              IdsT{ ParamIdE::DREAM, ParamIdE::DREAM_FOCUS, ParamIdE::DREAM_DRIFT, ParamIdE::DREAM_DEPTH,
                    ParamIdE::DREAM_JOURNAL },
              IdsT{ ParamIdE::DREAM } },
            { "Premonition", F::MOTION, IdsT{ ParamIdE::PREMONITION, ParamIdE::PREMONITION_TIME },
              IdsT{ ParamIdE::PREMONITION } },
            { "Memory", F::ENVELOPE,
              IdsT{ ParamIdE::MEMORY_LEVEL, ParamIdE::MEMORY_TIME, ParamIdE::MEMORY_BLOOM, ParamIdE::MEMORY_BLUR,
                    ParamIdE::MEMORY_SINK },
              IdsT{ ParamIdE::MEMORY_LEVEL } },
            { "Streams", F::SOURCE,
              IdsT{ ParamIdE::STREAM_DEPTH, ParamIdE::STREAMS, ParamIdE::STREAM_RATE, ParamIdE::FUSION },
              IdsT{ ParamIdE::STREAM_DEPTH } },
            { "Risset", F::MOTION,
              IdsT{ ParamIdE::RISSET, ParamIdE::RISSET_RATE, ParamIdE::RISSET_TIME, ParamIdE::RISSET_WAY },
              IdsT{ ParamIdE::RISSET } },
            { "Throat", F::SOURCE,
              IdsT{ ParamIdE::THROAT, ParamIdE::THROAT_SIZE, ParamIdE::THROAT_SUB, ParamIdE::THROAT_VOWEL,
                    ParamIdE::THROAT_VOICES },
              IdsT{ ParamIdE::THROAT } } } );
    // Phase 28: the wind and what it moves -- the chimes (Phase 27), the rain, the leaves, the sea.
    page( "Weather",
          { { "Wind", F::SPACE, IdsT{ ParamIdE::WIND, ParamIdE::GUSTS } },
            { "Chimes", F::SPACE,
              IdsT{ ParamIdE::CHIMES, ParamIdE::CHIME_KIND, ParamIdE::CHIME_PITCH, ParamIdE::CHIME_DECAY },
              IdsT{ ParamIdE::CHIMES } },
            { "Rain", F::FILTER,
              IdsT{ ParamIdE::RAIN, ParamIdE::RAIN_RATE, ParamIdE::RAIN_SURFACE, ParamIdE::RAIN_SHOWERS,
                    ParamIdE::RAIN_TUNE },
              IdsT{ ParamIdE::RAIN } },
            { "Leaves", F::SOURCE, IdsT{ ParamIdE::LEAVES, ParamIdE::FOLIAGE }, IdsT{ ParamIdE::LEAVES } },
            { "Surf", F::MOTION, IdsT{ ParamIdE::SURF, ParamIdE::SURF_SWELL, ParamIdE::SHORE, ParamIdE::SURF_DISTANCE },
              IdsT{ ParamIdE::SURF } } } );
    // Phase 30: the night -- the Aeolian harp in the wind, thunder, the singing ice, the night arc from the real sun.
    page( "Night",
          { { "Aeolian Harp", F::SOURCE, IdsT{ ParamIdE::HARP, ParamIdE::HARP_PITCH, ParamIdE::HARP_GAUGE },
              IdsT{ ParamIdE::HARP } },
            { "Thunder", F::SPACE, IdsT{ ParamIdE::THUNDER, ParamIdE::THUNDER_DISTANCE, ParamIdE::THUNDER_RUMBLE },
              IdsT{ ParamIdE::THUNDER } },
            { "Singing Ice", F::FILTER, IdsT{ ParamIdE::ICE, ParamIdE::ICE_THICKNESS, ParamIdE::ICE_COLD },
              IdsT{ ParamIdE::ICE } },
            { "Night Chorus", F::MOTION,
              IdsT{ ParamIdE::CHORUS, ParamIdE::CHORUS_KIND, ParamIdE::CHORUS_WARMTH, ParamIdE::CHORUS_SYNC,
                    ParamIdE::CHORUS_TUNE },
              IdsT{ ParamIdE::CHORUS } },
            { "Night", F::ENVELOPE, IdsT{ ParamIdE::NIGHT_ARC }, IdsT{ ParamIdE::NIGHT_ARC } },
            { "Magnetosphere", F::SPACE,
              IdsT{ ParamIdE::MAGNETO, ParamIdE::WHISTLERS, ParamIdE::WHISTLER_DISPERSION, ParamIdE::DAWN_CHORUS,
                    ParamIdE::GYRO, ParamIdE::HISS },
              IdsT{ ParamIdE::MAGNETO } } } );
    page( "Cosmos", { { "Star", F::SOURCE,
                        IdsT{ ParamIdE::STAR, ParamIdE::STAR_KIND, ParamIdE::STAR_AGE, ParamIdE::STAR_SPIN,
                              ParamIdE::STAR_PITCH },
                        IdsT{ ParamIdE::STAR } },
                      { "Black Hole", F::SPACE, IdsT{ ParamIdE::BLACK_HOLE, ParamIdE::HOLE_FALL, ParamIdE::HOLE_PLACE },
                        IdsT{ ParamIdE::BLACK_HOLE } },
                      { "Merger", F::FILTER,
                        IdsT{ ParamIdE::MERGER, ParamIdE::MERGER_MASS, ParamIdE::MERGER_RATIO, ParamIdE::MERGER_TIME },
                        IdsT{ ParamIdE::MERGER } },
                      { "Scintillation", F::MOTION,
                        IdsT{ ParamIdE::SCINTILLATION, ParamIdE::SCINT_STRENGTH, ParamIdE::SCINT_SPEED },
                        IdsT{ ParamIdE::SCINTILLATION } },
                      { "Spectral Lines", F::SOURCE,
                        IdsT{ ParamIdE::LINES, ParamIdE::LINE_HEAT, ParamIdE::ZEEMAN, ParamIdE::ABSORPTION } },
                      { "Wreck", F::ENVELOPE,
                        IdsT{ ParamIdE::WRECK, ParamIdE::WRECK_SHAPE, ParamIdE::WRECK_SIZE, ParamIdE::WRECK_HITS,
                              ParamIdE::WRECK_SNAP, ParamIdE::WRECK_DECAY },
                        IdsT{ ParamIdE::WRECK } } } );
    // Phase 38 (02.12.2026): four sounds of space, on a page of their own (on Cosmos they made it scroll)
    page( "Sky", { { "Pulsar", F::MOTION,
                        IdsT{ ParamIdE::PULSAR, ParamIdE::PULSAR_PERIOD, ParamIdE::PULSAR_DM, ParamIdE::PULSAR_NULLING,
                              ParamIdE::PULSAR_TUNE },
                        IdsT{ ParamIdE::PULSAR } },
                      { "Meteors", F::FILTER,
                        IdsT{ ParamIdE::METEORS, ParamIdE::METEOR_RATE, ParamIdE::METEOR_TRAIL, ParamIdE::METEOR_PITCH,
                              ParamIdE::METEOR_SHOWER },
                        IdsT{ ParamIdE::METEORS } },
                      { "Primordial", F::SOURCE,
                        IdsT{ ParamIdE::PRIMORDIAL, ParamIdE::PRIMORDIAL_FALL, ParamIdE::PRIMORDIAL_TIME,
                              ParamIdE::PRIMORDIAL_PEAKS },
                        IdsT{ ParamIdE::PRIMORDIAL } },
                      { "Ring Particles", F::SPACE,
                        IdsT{ ParamIdE::RINGS, ParamIdE::RING_DENSITY, ParamIdE::RING_SIZE, ParamIdE::RING_SHEAR,
                              ParamIdE::RING_CLUMPS },
                        IdsT{ ParamIdE::RINGS } } } );
    {   // the tuning, with its picture: the octave over the root, the scale, the voices and Self-Tune's pull
        auto *tp = new TuningPage( m_proc, m_actions, &m_live );
        m_describe.push_back( [tp] { return tp->describe(); } );
        m_tabs.addTab( "Tuning", additivui::skin().m_panel,
                       new ScrollPage( tp, [tp]( int w ) { return tp->heightFor( w ); } ), true );
    }
    // The conductor's pages as Noctuary's (04.12.2026, Rene: "Die Cast- und Conductor-Tabs sehen noch sehr
    // unterschiedlich aus ... die Noten-Ansicht von Noctuary"): Conductor -- the conductor, its register and floor --
    // and Autoplay -- the harmony it walks, the second conductor, the quantum walk --, each with the notes as they
    // happen below (the roll, its notes named). Until then one page, and it scrolled by a row at 1280 x 860; MPE went
    // to the Tuning page (by the envelope, where Noctuary has its expression, Cloud & Filter scrolled by 48 px).
    {
        auto *cp = new NotesPage(
            m_proc, m_actions,
            { { "Conductor",
                F::MOTION,
                IdsT{ ParamIdE::BRAIN_ON, ParamIdE::AUTO_MODE, ParamIdE::BRAIN_RATE, ParamIdE::AUTO_RATE,
                      ParamIdE::BRAIN_DENSITY, ParamIdE::BRAIN_HOLD_MIN, ParamIdE::BRAIN_HOLD_MAX },
                IdsT{ ParamIdE::BRAIN_ON },
                { { ParamIdE::BRAIN_HOLD_MIN, ParamIdE::BRAIN_HOLD_MAX } } },
              { "Register",
                F::MOTION,
                IdsT{ ParamIdE::BRAIN_LOW, ParamIdE::BRAIN_HIGH },
                {},
                { { ParamIdE::BRAIN_LOW, ParamIdE::BRAIN_HIGH } } },
              { "Sub & Fifth", F::ENVELOPE, IdsT{ ParamIdE::FLOOR_SUB, ParamIdE::FLOOR_FIFTH, ParamIdE::FLOOR_BREATH } },
              { "Floor", F::ENVELOPE,
                IdsT{ ParamIdE::BRAIN_FOUNDATION, ParamIdE::FLOOR, ParamIdE::PEDAL, ParamIdE::PRESSURE,
                      ParamIdE::PRESSURE_RATE },
                IdsT{ ParamIdE::BRAIN_FOUNDATION } } },
            { NotesView::WhoE::ALL }, &m_live );
        m_describe.push_back( [cp] { return cp->describe(); } );
        m_tabs.addTab( "Conductor", additivui::skin().m_panel,
                       new ScrollPage( cp, [cp]( int w ) { return cp->heightFor( w ); } ), true );
    }
    {
        auto *ap = new NotesPage(
            m_proc, m_actions,
            { { "Harmony", F::MOTION,
                IdsT{ ParamIdE::BRAIN_CONSONANCE, ParamIdE::BRAIN_WANDER, ParamIdE::AUTO_LEAD, ParamIdE::AUTO_TENSION,
                      ParamIdE::AUTO_ROOT_MOVE, ParamIdE::BRAIN_TIMBRE, ParamIdE::BRAIN_CASCADE, ParamIdE::BRAIN_LIGHT,
                      ParamIdE::AUTO_STEP } },
              { "Brain 2", F::ENVELOPE,
                IdsT{ ParamIdE::BRAIN2_ON, ParamIdE::BRAIN2_INTERVAL, ParamIdE::BRAIN2_DENSITY, ParamIdE::BRAIN2_RATE,
                      ParamIdE::BRAIN2_DEPTH },
                IdsT{ ParamIdE::BRAIN2_ON } },
              { "Quantum Walk", F::ENVELOPE, IdsT{ ParamIdE::QUANTUM, ParamIdE::QUANTUM_TIME, ParamIdE::QUANTUM_SPREAD },
                IdsT{ ParamIdE::QUANTUM } } },
            { NotesView::WhoE::ALL, NotesView::WhoE::SECOND }, &m_live );
        m_describe.push_back( [ap] { return ap->describe(); } );
        m_tabs.addTab( "Autoplay", additivui::skin().m_panel,
                       new ScrollPage( ap, [ap]( int w ) { return ap->heightFor( w ); } ), true );
    }
    // The cast (27.11.2026, plan M1 .. M3): a page of its own -- who plays what, and its knobs (Spread with them:
    // the Conductor page is full).
    {
        auto *cp = new CastPage( m_proc, m_actions, &m_live );
        m_describe.push_back( [cp] { return cp->describe(); } );
        m_tabs.addTab( "Cast", additivui::skin().m_panel,
                       new ScrollPage( cp, [cp]( int w ) { return cp->heightFor( w ); } ), true );
    }
    {   // Noctuary's near layer (29.11.2026): its bank in a box, what Auto drew, its knobs
        auto *np = new NearPage( m_proc, m_actions, &m_live );
        m_describe.push_back( [np] { return np->describe(); } );
        m_tabs.addTab( "Near", additivui::skin().m_panel,
                       new ScrollPage( np, [np]( int w ) { return np->heightFor( w ); } ), true );
    }
    // ... and its source on a page of its own, as Noctuary has it (both on one scrolled by 342 px at 1280 x 860)
    page( "Near Source",
          { { "Near Source", F::SOURCE,
              IdsT{ ParamIdE::FORE_TYPE, ParamIdE::FORE_OCTAVE, ParamIdE::FORE_RATIO, ParamIdE::FORE_BRIGHT,
                    ParamIdE::FORE_FORCE, ParamIdE::FORE_SPEED, ParamIdE::FORE_POSITION, ParamIdE::FORE_POS_DRIFT,
                    ParamIdE::FORE_DENSITY } },
            { "Model", F::SOURCE,
              IdsT{ ParamIdE::FORE_NOISE, ParamIdE::FORE_NOISE_Q, ParamIdE::FORE_FM_RATIO, ParamIdE::FORE_FM_INDEX,
                    ParamIdE::FORE_PARTIALS, ParamIdE::FORE_TILT, ParamIdE::FORE_INHARM, ParamIdE::FORE_DRIFT,
                    ParamIdE::FORE_TABLE, ParamIdE::FORE_FOLLOW } },
            { "Envelope & Filter", F::FILTER,
              IdsT{ ParamIdE::FORE_ATTACK, ParamIdE::FORE_DECAY, ParamIdE::FORE_SUSTAIN, ParamIdE::FORE_RELEASE,
                    ParamIdE::FORE_CUTOFF, ParamIdE::FORE_RESONANCE, ParamIdE::FORE_FILTER_MODEL,
                    ParamIdE::FORE_FILTER_ENV } },
            { "Strike", F::ENVELOPE,
              IdsT{ ParamIdE::FORE_STRIKE, ParamIdE::FORE_STRIKE_TYPE, ParamIdE::FORE_STRIKE_DECAY,
                    ParamIdE::FORE_STRIKE_DAMP },
              IdsT{ ParamIdE::FORE_STRIKE } } } );
    {
        auto *s = new SpacePage( m_proc, m_actions, &m_live );
        m_describe.push_back( [s] { return s->describe(); } );
        m_tabs.addTab( "Space", additivui::skin().m_panel,
                       new ScrollPage( s, [s]( int w ) { return s->heightFor( w ); } ), true );
    }
    page( "Effects", { { "Echo",
                         F::SPACE,
                         IdsT{ ParamIdE::DELAY_MIX, ParamIdE::DELAY_TIME_L, ParamIdE::DELAY_TIME_R,
                               ParamIdE::DELAY_FEEDBACK, ParamIdE::DELAY_CROSS, ParamIdE::DELAY_DAMP,
                               ParamIdE::DELAY_ABSORB, ParamIdE::DELAY_DUCK, ParamIdE::DELAY_TO_FAR },
                         IdsT{ ParamIdE::DELAY_MIX },
                         {},
                         { { ParamIdE::DELAY_TIME_L, ParamIdE::DELAY_TIME_R } } },
                       { "Echo 2",
                         F::SPACE,
                         IdsT{ ParamIdE::DELAY2_MIX, ParamIdE::DELAY2_TIME_L, ParamIdE::DELAY2_TIME_R,
                               ParamIdE::DELAY2_FEEDBACK, ParamIdE::DELAY2_DAMP, ParamIdE::DELAY2_TO_FAR },
                         IdsT{ ParamIdE::DELAY2_MIX },
                         {},
                         { { ParamIdE::DELAY2_TIME_L, ParamIdE::DELAY2_TIME_R } } },
                       { "Room", F::ENVELOPE,
                         IdsT{ ParamIdE::EARLY_LEVEL, ParamIdE::EARLY_SIZE, ParamIdE::EARLY_ABSORB, ParamIdE::NEAR_MIX,
                               ParamIdE::NEAR_DECAY, ParamIdE::NEAR_DAMP },
                         IdsT{ ParamIdE::EARLY_LEVEL, ParamIdE::NEAR_MIX } },
                       { "Spectral Echo", F::SPACE,
                         IdsT{ ParamIdE::SPEC_MIX, ParamIdE::SPEC_TIME, ParamIdE::SPEC_TILT, ParamIdE::SPEC_SCATTER,
                               ParamIdE::SPEC_FEEDBACK, ParamIdE::SPEC_DAMP, ParamIdE::SPEC_TO_FAR },
                         IdsT{ ParamIdE::SPEC_MIX } },
                       { "Melt", F::MOTION,
                         IdsT{ ParamIdE::MELT_MIX, ParamIdE::MELT_TIME, ParamIdE::MELT_SPREAD, ParamIdE::MELT_TO_FAR },
                         IdsT{ ParamIdE::MELT_MIX } },
                       { "Bloom", F::SPACE,
                         IdsT{ ParamIdE::BLOOM, ParamIdE::BLOOM_SIZE, ParamIdE::BLOOM_DECAY, ParamIdE::BLOOM_DRIVE,
                               ParamIdE::BLOOM_GLIDE },
                         IdsT{ ParamIdE::BLOOM } } } );
    // Phase 29: the wave room and the topological halo. The loop (Robert Rich's long loops, 20.10.2026; shown since
    // 19.11.2026) stands here beside the time mirror, the other sound sent round again: on the Effects page it made a
    // fourth row, and that page scrolled at 1280 x 860.
    page( "Rooms",
          { { "Wave Room", F::SPACE,
              IdsT{ ParamIdE::WAVE_ROOM, ParamIdE::ROOM_SIZE, ParamIdE::ROOM_ABSORB, ParamIdE::ROOM_WALK },
              IdsT{ ParamIdE::WAVE_ROOM } },
            { "Halo", F::MOTION,
              IdsT{ ParamIdE::HALO, ParamIdE::HALO_SPEED, ParamIdE::HALO_TOPOLOGY, ParamIdE::HALO_DISORDER,
                    ParamIdE::HALO_TURN },
              IdsT{ ParamIdE::HALO } },
            { "Time Mirror", F::SPACE, IdsT{ ParamIdE::MIRROR, ParamIdE::MIRROR_TIME }, IdsT{ ParamIdE::MIRROR } },
            { "Loop", F::SPACE,
              IdsT{ ParamIdE::LOOP_MIX, ParamIdE::LOOP_TIME, ParamIdE::LOOP_FEEDBACK, ParamIdE::LOOP_TONE,
                    ParamIdE::LOOP_DRIVE, ParamIdE::LOOP_TO_FAR },
              IdsT{ ParamIdE::LOOP_MIX } },
            { "Headset", F::FILTER, IdsT{ ParamIdE::VR_HANDS, ParamIdE::HEAD_TRACKING }, IdsT{ ParamIdE::VR_HANDS } },
            { "Deep Channel", F::SPACE, IdsT{ ParamIdE::SOFAR, ParamIdE::SOFAR_RANGE, ParamIdE::SOFAR_DEPTH },
              IdsT{ ParamIdE::SOFAR } } } );
    {
        auto *h = new HallPage( m_proc, m_actions, &m_live );
        m_describe.push_back( [h] { return h->describe(); } );
        m_tabs.addTab( "Hall", additivui::skin().m_panel,
                       new ScrollPage( h, [h]( int w ) { return h->heightFor( w ); } ), true );
    }
    {
        auto *x = new MatrixPage( m_proc, [this]( additiv::ModSourceE s ) { chooseSource( s, false ); } );
        m_matrixPage = x;
        m_describe.push_back( [x] { return x->describe(); } );
        m_tabs.addTab( "Modulation", additivui::skin().m_panel,
                       new ScrollPage( x, [x]( int w ) { return x->heightFor( w ); } ), true );
    }
    {
        // Glide, Morph and the slots: their own page under Modulation (04.12.2026, Rene: "Was hat Morph mit den Journeys
        // zu tun?")
        auto *mp = new MorphPage( m_proc, m_actions, &m_live );
        m_describe.push_back( [mp] { return mp->describe(); } );
        m_tabs.addTab( "Morph", additivui::skin().m_panel,
                       new ScrollPage( mp, [mp]( int w ) { return mp->heightFor( w ); } ), true );
    }
    {
        auto *j = new JourneyPage( m_proc, m_actions, &m_live );
        m_describe.push_back( [j] { return j->describe(); } );
        m_tabs.addTab( "Journeys", additivui::skin().m_panel,
                       new ScrollPage( j, [j]( int w ) { return j->heightFor( w ); } ), true );
    }
    {
        auto *m = new MapPage( m_proc, m_actions, &m_live );
        m_describe.push_back( [m] { return m->describe(); } );
        m_tabs.addTab( "Map", additivui::skin().m_panel,
                       new ScrollPage( m, [m]( int w ) { return m->heightFor( w ); } ), true );
    }
    m_tabs.setTabBarDepth( 0 );   // the strip shows the pages
    m_tabs.setOutline( 0 );
    sendLookAndFeelChange();

    // The pages' strip: the pages in their sections, each with what is on in it.
    // 04.12.2026 (Rene: the three ambient synths' panels "Kraut und Rueben"): the family's headings in the family's
    // order -- Sound, Worlds, Harmony, Space, Modulation, Journeys -- the same names for the same tasks (Conductor,
    // Chords, Cast, Tuning; Space, Effects first under Space; Journeys and Map last), as in Noctuary and Zodiacal.
    {
        const juce::StringArray         names = m_tabs.getTabNames();
        auto                            at = [&names]( const char *n ) { return names.indexOf( n ); };
        std::vector<PageStrip::Section> sections = {
            { "", { at( "Focus" ) } },
            { "Sound",
              { at( "Cloud & Filter" ), at( "Motion" ), at( "Harmonics" ), at( "Dreams" ), at( "Weather" ),
                at( "Night" ) } },
            { "Worlds", { at( "Cosmos" ), at( "Sky" ), at( "Near" ), at( "Near Source" ) } },
            // Space and Modulation shape the sound; Harmony plays it, so it stands by the Journeys (04.12.2026, Rene)
            { "Space", { at( "Space" ), at( "Effects" ), at( "Rooms" ), at( "Hall" ) } },
            { "Modulation", { at( "Modulation" ), at( "Morph" ) } },
            { "Harmony", { at( "Conductor" ), at( "Autoplay" ), at( "Cast" ), at( "Tuning" ) } },
            { "Journeys", { at( "Journeys" ), at( "Map" ) } }
        };
        for ( auto &s : sections )
            s.m_pages.erase( std::remove( s.m_pages.begin(), s.m_pages.end(), -1 ), s.m_pages.end() );
        m_strip.setPages( names, std::move( sections ) );
        m_strip.m_statusOf = [this]( int t ) { return pageStatus( t ); };
        m_strip.m_onSelect = [this]( int t )
        {
            if ( m_canvas ) setCanvas( false );
            if ( m_helpView != nullptr && m_helpView->isVisible() ) showHelp( false );
            m_tabs.setCurrentTabIndex( t );
            m_strip.setCurrent( t );
            if ( m_rememberSize ) m_proc.userSettings().setValue( "page", m_tabs.getTabNames()[t] );
        };
        addAndMakeVisible( m_strip );
        m_strip.refresh();
        const int last = m_tabs.getTabNames().indexOf( m_proc.userSettings().getValue( "page", "Focus" ) );
        if ( last > 0 && juce::SystemStats::getEnvironmentVariable( "ADDITIV_SHOT", {} ).isEmpty() )
            m_tabs.setCurrentTabIndex( last );
    }
    // The modulation dock and its inspector.
    m_dock = std::make_unique<ModDock>( m_proc );
    addAndMakeVisible( *m_dock );
    m_inspector = std::make_unique<SourceInspector>( m_proc, m_actions, *m_dock );
    addChildComponent( *m_inspector );
    m_dock->sendLookAndFeelChange();   // both made before they had the frame's look
    m_inspector->sendLookAndFeelChange();
    m_inspectorOpen = m_proc.userSettings().getBoolValue( "inspector", true );
    m_dock->m_onChoose = [this]( additiv::ModSourceE s ) { chooseSource( s, true ); };
    m_dock->m_onToggle = [this] { setInspector( !( m_inspectorDocked ? m_inspectorOpen : m_overlayOpen ) ); };
    m_dock->setChosen( m_inspector->source() );
    if ( m_matrixPage != nullptr ) static_cast<MatrixPage *>( m_matrixPage )->setChosen( m_inspector->source() );
    m_inspector->m_onClose = [this] { setInspector( false ); };
    m_inspector->m_onReveal = [this]( int id ) { revealParam( id ); };
    m_inspector->m_onMatrix = [this]
    {
        const int t = m_tabs.getTabNames().indexOf( "Modulation" );
        if ( t >= 0 ) m_strip.m_onSelect( t );
    };
    // The night's veil over all of it, the overlays over the veil.
    m_veil.toFront( false );
    m_deskLine.toFront( false );
    m_palette.toFront( false );
    m_browser.toFront( false );
    m_tour.toFront( false );

    for ( auto *p : m_proc.getParameters() ) p->addListener( this );
    frame::keepKeysForEditor( *this );   // the keys stay the editor's (Space plays, not the switch last clicked)
    setWantsKeyboardFocus( true );
    setResizable( true, true );
    setResizeLimits( 800, 520, 4800, 3100 );
    m_zoom = std::clamp( static_cast<float>( m_proc.userSettings().getDoubleValue( "zoom", 1.0 ) ), 1.0f, 1.5f );
    if ( const juce::String z = juce::SystemStats::getEnvironmentVariable( "ADDITIV_SHOT_ZOOM", {} ); z.isNotEmpty() )
        m_zoom = std::clamp( z.getFloatValue(), 1.0f, 1.5f );
    const auto size = startSize();
    setSize( size.x, size.y );
    if ( m_zoom != 1.0f ) juce::AudioProcessorEditor::setScaleFactor( m_hostScale * m_zoom );
    m_shotPrefix = juce::SystemStats::getEnvironmentVariable( "ADDITIV_SHOT", {} );
    m_rememberSize =
        m_shotPrefix.isEmpty() && juce::SystemStats::getEnvironmentVariable( "ADDITIV_LAYOUT", {} ).isEmpty();
    if ( !m_rememberSize ) m_tourAsked = true;   // no tour in the screenshot and layout modes
    startTimerHz( 15 );
    timerCallback();
}

std::vector<ParamPage *> AdditivEditor::pagesOn( int tab )
{
    // Looked up each time: a page that rebuilds its knobs (Focus) makes new ones.
    std::vector<ParamPage *> pages;
    if ( auto *view = dynamic_cast<juce::Viewport *>( m_tabs.getTabContentComponent( tab ) ) )
        findParamPages( view->getViewedComponent(), pages );
    return pages;
}

void AdditivEditor::modDropped( additiv::ModSourceE s, int, int row )
{
    if ( row < 0 )
        juce::AlertWindow::showMessageBoxAsync(
            juce::MessageBoxIconType::NoIcon, "Empyrean",
            "All sixteen rows of the matrix are taken: free one on the Modulation page.", "Close" );
    else
        chooseSource( s, false );
}

AdditivEditor::~AdditivEditor()
{
    if ( m_windowKeeper.m_window != nullptr ) m_windowKeeper.m_window->removeComponentListener( &m_windowKeeper );
    m_proc.userSettings().saveIfNeeded();   // the window's size and place
    removeMouseListener( &m_activity );
    for ( auto *p : m_proc.getParameters() ) p->removeListener( this );
    stopTimer();
    m_proc.desk().m_onSay = nullptr;
    m_mixer.reset();   // it uses the editor's look and feel
    setLookAndFeel( nullptr );
}

namespace
{
/**
 * @brief A vertical level meter (24.12.2026, as in Noctuary): a bar from -60 to 0 dB that rises at once and
 *        falls away, and a line at the last peak that holds for a second and a half.
 */
class LevelMeter : public juce::Component, public juce::SettableTooltipClient
{
public:
    static constexpr int Hz = 30;   ///< how often push() is to be called
    /**
     * @brief Takes a new reading, and draws only when the bar or the line moved by a pixel.
     * @param[in] peak  the loudest sample since the last one, linear
     */
    void push( float peak )
    {
        m_level = std::max( peak, m_level * 0.80f );   // 58 dB a second
        if ( peak >= m_hold )
        {
            m_hold = peak;
            m_holdAge = 0;
        }
        else if ( ++m_holdAge > Hz * 3 / 2 )
            m_hold *= 0.92f;
        const int bar = juce::roundToInt( yOf( m_level ) ), line = juce::roundToInt( yOf( m_hold ) );
        if ( bar == m_barAt && line == m_lineAt ) return;
        m_barAt = bar;
        m_lineAt = line;
        repaint();
    }
    /**
     * @brief The bar: green, amber above -12 dB, red above -3 dB.
     * @param[in,out] g  the graphics
     */
    void paint( juce::Graphics &g ) override
    {
        const auto r = getLocalBounds().toFloat();
        g.setColour( additivui::skin().m_raised );
        g.fillRoundedRectangle( r, 2.0f );
        const float top = yOf( m_level );
        const float amber = yOf( juce::Decibels::decibelsToGain( -12.0f ) );
        const float red = yOf( juce::Decibels::decibelsToGain( -3.0f ) );
        auto        band = [&]( float lower, float upper, juce::Colour colour )
        {
            const float t = std::max( top, upper );
            if ( t >= lower ) return;
            g.setColour( colour );
            g.fillRect( r.getX() + 1.0f, t, r.getWidth() - 2.0f, lower - t );
        };
        band( r.getBottom(), amber, additivui::skin().m_accent );
        band( amber, red, juce::Colour( 0xffe0b050 ) );
        band( red, r.getY(), juce::Colour( 0xffe05a4a ) );
        if ( m_hold <= 0.001f ) return;
        g.setColour( additivui::skin().m_ink.withAlpha( 0.8f ) );
        g.fillRect( r.getX() + 1.0f, std::min( yOf( m_hold ), r.getBottom() - 1.5f ), r.getWidth() - 2.0f, 1.5f );
    }

private:
    /**
     * @brief Where a level stands in the meter.
     * @param[in] level  linear
     * @return the height, from the component's top; over 0 dB the top
     */
    float yOf( float level ) const
    {
        const float db = std::min( 0.0f, juce::Decibels::gainToDecibels( level, -60.0f ) );
        return static_cast<float>( getHeight() ) * -db / 60.0f;
    }
    float m_level = 0.0f;   ///< the bar, linear
    float m_hold = 0.0f;    ///< the peak line, linear
    int   m_holdAge = 0;    ///< readings since the peak line was set
    int   m_barAt = -1;     ///< the bar as it was drawn, pixels
    int   m_lineAt = -1;    ///< the line as it was drawn, pixels
};

/**
 * @brief The layers' mixer (18.12.2026, as in Noctuary 1296098): a strip for each layer (additiv::MixLayerE) -- its
 *        name, what is in it, its level as a fader where it has one, Mute and Solo.
 *
 * A fader is the layer's own parameter, so it is the panel's knob moving, and automation, presets and Undo see it.
 * Mute and Solo are not parameters: they are the processor's (AdditivProcessor::setLayerMute), so they outlast the
 * window and the editor and are never saved. The buttons read the processor eight times a second, so they show what
 * the engine does whoever set it. Since 24.12.2026 (as in Noctuary, after a patch submitted there) the Master stands at
 * the end: its fader and a stereo peak meter. A layer has no Pan: its voices each stand in a place of their own.
 */
class MixerPanel : public juce::Component, private juce::Timer
{
public:
    /**
     * @brief Builds the strips on the processor.
     * @param[in] proc  the processor: the parameters, and Mute and Solo
     * @param[in] laf   the editor's look and feel
     */
    MixerPanel( AdditivProcessor &proc, juce::LookAndFeel &laf ) : m_proc( proc )
    {
        // what each layer holds, and its level (-1: none of its own -- the world and space are many knobs)
        static const char *const what[Count] = {
            "the played notes, the conductors', the cast's guests",
            "the foundation, its sub octave, fifth and octave",
            "the Near Source and the Near Events",
            "chimes, rain, leaves, surf, harp, thunder, singing ice, the chorus",
            "the star, wreck, magnetosphere, throats, pulsar, meteors, primordial, rings, merger" };
        static const int levels[Count] = { -1, static_cast<int>( ParamIdE::BRAIN_FOUNDATION ),
                                           static_cast<int>( ParamIdE::FORE_LEVEL ), -1, -1 };
        setLookAndFeel( &laf );
        for ( int k = 0; k < Count; ++k )
        {
            Strip &s = m_strips[static_cast<size_t>( k )];
            s.m_name.setText( additiv::MixLayerNames[k], juce::dontSendNotification );
            s.m_name.setJustificationType( juce::Justification::centred );
            s.m_name.setFont( juce::FontOptions( 13.0f, juce::Font::bold ) );
            s.m_what.setText( what[k], juce::dontSendNotification );
            s.m_what.setJustificationType( juce::Justification::centredTop );
            s.m_what.setFont( juce::FontOptions( 11.0f ) );
            s.m_what.setColour( juce::Label::textColourId, additivui::skin().m_dim );
            s.m_what.setMinimumHorizontalScale( 1.0f );
            if ( levels[k] >= 0 )
                if ( juce::RangedAudioParameter *p = proc.parameter( levels[k] ) )
                {
                    s.m_level =
                        std::make_unique<juce::Slider>( juce::Slider::LinearVertical, juce::Slider::TextBoxBelow );
                    s.m_level->setTextBoxStyle( juce::Slider::TextBoxBelow, false, 56, 18 );
                    const char *name = additiv::paramDesc( static_cast<ParamIdE>( levels[k] ) ).m_name;
                    s.m_level->setTooltip( juce::String( name ) + ": the same knob as on its page" );
                    s.m_attach = std::make_unique<juce::SliderParameterAttachment>( *p, *s.m_level );
                    addAndMakeVisible( *s.m_level );
                }
            s.m_mute.setColour( juce::TextButton::buttonOnColourId, juce::Colour( 0xffa8483c ) );
            s.m_solo.setColour( juce::TextButton::buttonOnColourId, juce::Colour( 0xffc9a227 ) );
            s.m_mute.setTooltip( "Mute: this layer falls silent in a tenth of a second (its echoes ring out); again "
                                 "and it sounds. Nothing of it is saved." );
            s.m_solo.setTooltip( "Solo: every layer that is not soloed falls silent; again and the others come back. "
                                 "Mute wins over Solo." );
            s.m_mute.onClick = [this, k]
            {
                m_proc.setLayerMute( k, !m_proc.layerMuted( k ) );
                refresh();
            };
            s.m_solo.onClick = [this, k]
            {
                m_proc.setLayerSolo( k, !m_proc.layerSoloed( k ) );
                refresh();
            };
            addAndMakeVisible( s.m_name );
            addAndMakeVisible( s.m_what );
            addAndMakeVisible( s.m_mute );
            addAndMakeVisible( s.m_solo );
        }
        m_masterName.setText( "Master", juce::dontSendNotification );
        m_masterName.setJustificationType( juce::Justification::centred );
        m_masterName.setFont( juce::FontOptions( 13.0f, juce::Font::bold ) );
        addAndMakeVisible( m_masterName );
        m_master.setSliderStyle( juce::Slider::LinearVertical );
        m_master.setTextBoxStyle( juce::Slider::TextBoxBelow, false, 56, 18 );
        m_master.setTooltip( "Master: the same knob as on its page" );
        if ( juce::RangedAudioParameter *p = proc.parameter( static_cast<int>( ParamIdE::MASTER_GAIN ) ) )
            m_masterAttach = std::make_unique<juce::SliderParameterAttachment>( *p, m_master );
        addAndMakeVisible( m_master );
        for ( LevelMeter &meter : m_meters )
        {
            meter.setTooltip( "The output's peaks, left and right: amber from -12 dB, red from -3 dB; the line holds "
                              "the last peak for a second and a half." );
            addAndMakeVisible( meter );
        }
        refresh();
        startTimerHz( LevelMeter::Hz );
    }
    /** @brief Stops the clock and lets go of the look and feel. */
    ~MixerPanel() override
    {
        stopTimer();
        setLookAndFeel( nullptr );
    }
    /**
     * @brief The window's fill, and a line before the Master.
     * @param[in,out] g  the graphics
     */
    void paint( juce::Graphics &g ) override
    {
        g.fillAll( additivui::skin().m_bg );
        g.setColour( additivui::skin().m_dim.withAlpha( 0.35f ) );
        g.fillRect( m_masterName.getX() - 4, 8, 1, getHeight() - 16 );
    }
    /** @brief The strips side by side; the fader (or what the layer holds) takes what the name and buttons leave. */
    void resized() override
    {
        const int pad = 8, w = ( getWidth() - 2 * pad ) / ( Count + 1 ), h = getHeight() - 2 * pad;
        for ( int k = 0; k < Count; ++k )
        {
            Strip &s = m_strips[static_cast<size_t>( k )];
            auto   r = juce::Rectangle<int>( pad + k * w, pad, w, h ).reduced( 4, 0 );
            s.m_name.setBounds( r.removeFromTop( 20 ) );
            auto buttons = r.removeFromBottom( 30 ).reduced( 0, 2 );
            s.m_mute.setBounds( buttons.removeFromLeft( buttons.getWidth() / 2 ).reduced( 2, 0 ) );
            s.m_solo.setBounds( buttons.reduced( 2, 0 ) );
            if ( s.m_level != nullptr )
            {
                s.m_what.setBounds( r.removeFromTop( 44 ) );
                s.m_level->setBounds( r.reduced( 6, 4 ) );
            }
            else
                s.m_what.setBounds( r.reduced( 0, 4 ) );
        }
        auto r = juce::Rectangle<int>( pad + Count * w, pad, w, h ).reduced( 4, 0 );
        m_masterName.setBounds( r.removeFromTop( 20 ) );
        r.reduce( 0, 4 );
        auto meters = r.removeFromRight( 21 ).withTrimmedBottom( 20 );   // beside the fader's track, over its number
        m_meters[0].setBounds( meters.removeFromLeft( 9 ) );
        m_meters[1].setBounds( meters.removeFromRight( 9 ) );
        m_master.setBounds( r.withTrimmedRight( 2 ) );
    }

private:
    static constexpr int Count = additiv::NumMixLayers;   ///< the layers
    /** @brief One layer's controls. */
    struct Strip
    {
        juce::Label                                       m_name;           ///< "Cloud" ...
        juce::Label                                       m_what;           ///< what the layer holds
        std::unique_ptr<juce::Slider>                     m_level;          ///< its level, where it has one
        std::unique_ptr<juce::SliderParameterAttachment>  m_attach;         ///< the level's link to its parameter
        juce::TextButton                                  m_mute{ "M" };    ///< Mute
        juce::TextButton                                  m_solo{ "S" };    ///< Solo
    };
    /** @brief Brings the buttons up to date (Mute and Solo may have been set elsewhere); a layer that Mute or
     *         another's Solo silences is dimmed. */
    void refresh()
    {
        bool anySolo = false;
        for ( int k = 0; k < Count; ++k ) anySolo = anySolo || m_proc.layerSoloed( k );
        for ( int k = 0; k < Count; ++k )
        {
            Strip     &s = m_strips[static_cast<size_t>( k )];
            const bool muted = m_proc.layerMuted( k ), soloed = m_proc.layerSoloed( k );
            s.m_mute.setToggleState( muted, juce::dontSendNotification );
            s.m_solo.setToggleState( soloed, juce::dontSendNotification );
            const float alpha = muted || ( anySolo && !soloed ) ? 0.45f : 1.0f;
            s.m_what.setAlpha( alpha );
            if ( s.m_level != nullptr ) s.m_level->setAlpha( alpha );
        }
    }
    /** @brief The clock: the meters at every tick, refresh() at every fourth. While the window is closed the peaks are
     *         read and dropped, or the next opening would show the loudest of all that time. */
    void timerCallback() override
    {
        float peaks[2] = { 0.0f, 0.0f };
        m_proc.takePeaks( peaks[0], peaks[1], 1 );
        if ( !isShowing() ) return;
        for ( size_t ch = 0; ch < 2; ++ch ) m_meters[ch].push( peaks[ch] );
        if ( ++m_tick % 4 == 0 ) refresh();
    }

    AdditivProcessor        &m_proc;     ///< the parameters, and Mute and Solo
    std::array<Strip, Count> m_strips;   ///< the strips
    juce::Label              m_masterName;   ///< "Master"
    juce::Slider             m_master;       ///< the Master's fader
    std::unique_ptr<juce::SliderParameterAttachment> m_masterAttach;   ///< its link to the parameter
    std::array<LevelMeter, 2> m_meters;     ///< the output's peaks, left and right
    int                       m_tick = 0;   ///< the clock's ticks
};

/** @brief The mixer's window: closing it hides it, so it keeps its place for the next time; the editor owns it. */
class MixerWindow : public juce::DocumentWindow
{
public:
    /**
     * @brief Makes the window around a panel.
     * @param[in] proc  the processor
     * @param[in] laf   the editor's look and feel
     */
    MixerWindow( AdditivProcessor &proc, juce::LookAndFeel &laf )
        : juce::DocumentWindow( "Empyrean: layers", additivui::skin().m_bg, juce::DocumentWindow::closeButton )
    {
        setUsingNativeTitleBar( true );
        setContentOwned( new MixerPanel( proc, laf ), false );
        setResizable( true, false );
        setResizeLimits( 430, 260, 1200, 900 );
        centreWithSize( 580, 380 );
    }
    /** @brief Hides the window; the editor keeps it. */
    void closeButtonPressed() override { setVisible( false ); }
};
}   // namespace

void AdditivEditor::toggleMixer()
{
    if ( m_mixer == nullptr ) m_mixer = std::make_unique<MixerWindow>( m_proc, getLookAndFeel() );
    m_mixer->setVisible( !m_mixer->isVisible() );
    if ( m_mixer->isVisible() ) m_mixer->toFront( true );
}

void AdditivEditor::bindChoice( frame::Choice &box, ParamIdE id )
{
    const additiv::ParamDesc &d = additiv::paramDesc( id );
    for ( int i = 0; i < d.m_numChoices; ++i ) box.addItem( d.m_choices[i], i + 1 );
    box.setColour( juce::ComboBox::arrowColourId, additivui::skin().m_accent );
    m_headerAttach.push_back(
        std::make_unique<juce::ComboBoxParameterAttachment>( *m_proc.parameter( static_cast<int>( id ) ), box ) );
    addAndMakeVisible( box );
}

std::vector<float> AdditivEditor::values() const
{
    std::vector<float> v( static_cast<size_t>( additiv::NumParams ) );
    for ( int i = 0; i < additiv::NumParams; ++i ) v[static_cast<size_t>( i )] = m_proc.value( i );
    return v;
}

void AdditivEditor::parameterGestureChanged( int index, bool starting )
{
    // Gestures from the panel come on the message thread; a host's from anywhere -- those are its own to undo.
    if ( m_applying || !juce::MessageManager::getInstance()->isThisTheMessageThread() ) return;
    if ( starting )
    {
        if ( !m_history.open() )
            m_history.begin( additiv::paramDesc( static_cast<ParamIdE>( index ) ).m_name, values(), matrixText(),
                             false );
        m_history.touch( index );
    }
    else if ( m_history.open() )
    {
        endStep();
    }
}

void AdditivEditor::apply( const frame::UndoStep *step, bool after )
{
    if ( step == nullptr ) return;
    m_applying = true;
    for ( const auto &[id, before, now] : step->m_values ) m_proc.setValue( id, after ? now : before );
    if ( step->m_extraBefore != step->m_extraAfter )
        m_proc.engine().setModText( ( after ? step->m_extraAfter : step->m_extraBefore ).toStdString() );
    m_applying = false;
    m_lastMatrix = matrixText();
    m_pendingBefore.clear();
}

void AdditivEditor::endStep()
{
    m_history.end( values(), matrixText() );
    m_lastMatrix = matrixText();
    m_pendingBefore.clear();
}

void AdditivEditor::watchMatrix()
{
    const juce::String now = matrixText();
    const juce::String key = juce::String( m_proc.currentPreset() ) + "|" + m_proc.currentUserPreset();
    // What a preset, a journey, the map, a morph or a preview does to the matrix is theirs, not an edit.
    const bool blended = m_proc.value( static_cast<int>( ParamIdE::MAP_ACTIVE ) ) >= 0.5f ||
                         m_proc.value( static_cast<int>( ParamIdE::MORPH_ACTIVE ) ) >= 0.5f ||
                         m_proc.journeyStatus().isNotEmpty() || m_proc.comparing() || m_proc.previewing() >= 0;
    if ( key != m_presetKey || blended || m_applying || m_history.open() )
    {
        m_presetKey = key;
        m_lastMatrix = now;
        m_pendingBefore.clear();
        return;
    }
    if ( now != m_lastMatrix )
    {
        if ( m_pendingBefore.isEmpty() ) m_pendingBefore = m_lastMatrix;
        m_pendingAt = juce::Time::getMillisecondCounterHiRes();
        m_lastMatrix = now;
    }
    if ( m_pendingBefore.isNotEmpty() && juce::Time::getMillisecondCounterHiRes() - m_pendingAt > 700.0 ) flushMatrix();
}

void AdditivEditor::flushMatrix()
{
    if ( m_pendingBefore.isEmpty() ) return;
    const juce::String before = m_pendingBefore;
    m_pendingBefore.clear();
    if ( before == matrixText() ) return;
    m_history.begin( "Modulation", values(), before, true );
    m_history.end( values(), matrixText() );
    m_lastMatrix = matrixText();
}

void AdditivEditor::timerCallback()
{
    additiv::Engine &e = m_proc.engine();
    const bool       halted = m_proc.halted();
    const bool       on = !halted && m_proc.value( static_cast<int>( ParamIdE::BRAIN_ON ) ) >= 0.5f;
    m_play.show( on ? frame::IconButton::IconE::STOP : frame::IconButton::IconE::PLAY,
                 halted ? "Play again: a panic holds everything silent"
                 : on   ? "Autoplay: stop the conductor"
                        : "Autoplay: start the conductor" );
    m_panic.setToggleState( halted, juce::dontSendNotification );
    const int    cp = m_proc.currentPreset();
    juce::String name = cp >= 0 ? juce::String( additiv::PresetGroupNames[additiv::preset( cp ).m_group] ) + ": " +
                                      additiv::preset( cp ).m_name
                        : m_proc.currentUserPreset().isNotEmpty() ? "Yours: " + m_proc.currentUserPreset()
                                                                  : juce::String( "Presets ..." );
    if ( ( cp >= 0 || m_proc.currentUserPreset().isNotEmpty() ) && m_proc.modified() )
        name << " *";   // moved from its preset
    if ( m_presetName.getButtonText() != name ) m_presetName.setButtonText( name );
    m_undo.setEnabled( m_history.canUndo() );
    m_redo.setEnabled( m_history.canRedo() );
    juce::String s;
    if ( m_proc.learning() >= 0 )
    {
        s << "MIDI learn: move a controller for "
          << additiv::paramDesc( static_cast<ParamIdE>( m_proc.learning() ) ).m_name;
    }
    else if ( const std::string lost = e.cardError(); !lost.empty() )
    {   // the card failed while playing: only a new process brings it back
        s << lost << " " << m_proc.relaunchText();
        m_status.setTooltip( s );
    }
    else if ( !e.prepared() )
    {
        const juce::String why = m_proc.engineError();
        s << "The GPU engine is not running: " << ( why.isEmpty() ? juce::String( "the audio is off" ) : why )
          << "  (an NVIDIA card, GeForce RTX 20 or newer, with a current driver)";
    }
    else if ( halted )
    {
        s << "Silent (Panic): Play, a key or a preset wakes it";
    }
    else
    {
        static const char *const Names[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
        const int                root = e.brainRoot();
        s << e.soundingVoices() << " voices (" << e.soundingFrom( 1 ) << " conductor, " << e.soundingFrom( 2 )
          << " brain 2, " << e.soundingFrom( 0 ) << " played)   root "
          << Names[( ( root % 12 ) + 12 ) % 12]
          << ( root / 12 - 1 );
        // The machine only when it matters: a block that took more than half its time, or audio that broke.
        const double blockMs = 1000.0 * e.config().m_gpuBlock / std::max( e.config().m_sampleRate, 1.0 );
        if ( e.lastGpuMs() > 0.5 * blockMs || e.underruns() > 0 )
            s << "   GPU " << juce::String( e.lastGpuMs(), 2 ) << " ms";
        if ( e.underruns() > 0 ) s << "   underruns " << static_cast<int>( e.underruns() );
        m_status.setTooltip( "GPU " + juce::String( e.lastGpuMs(), 3 ) + " ms a block of " +
                             juce::String( blockMs, 2 ) + " ms   latency " +
                             juce::String( e.latencySamples() * 1000.0 / std::max( e.config().m_sampleRate, 1.0 ), 1 ) +
                             " ms   " + e.deviceName() );
        const juce::String journey = m_proc.journeyStatus();
        if ( journey.isNotEmpty() )
            s << "      Journey: " << journey;
        else if ( e.morphProgress() < 1.0f )
            s << "      gliding " << juce::roundToInt( 100.0f * e.morphProgress() ) << " %";
    }
    m_status.setColour( juce::Label::textColourId,
                        e.cardError().empty() ? additivui::skin().m_dim : additivui::skin().m_bad );
    m_status.setText( s, juce::dontSendNotification );
    {   // the meter, the comparison, the Step's countdown, the matrix's undo
        float pl = 0.0f, pr = 0.0f;
        m_proc.takePeaks( pl, pr );
        m_meter.push( pl, pr );
        m_compare.setEnabled( m_proc.modified() || m_proc.comparing() );
        const float next = e.conductorNext(), span = std::max( e.conductorSpan(), 0.001f );
        m_stepLeft = on && e.prepared() ? std::clamp( next / span, 0.0f, 1.0f ) : -1.0f;
        m_step.setTooltip( m_stepLeft >= 0.0f ? "Autoplay: exchange one voice of the chord now (the next in " +
                                                    juce::String( juce::roundToInt( next ) ) + " s)"
                                              : juce::String( "Autoplay: exchange one voice of the chord now" ) );
        repaint( m_step.getBounds().expanded( 2, 4 ) );
        watchMatrix();
    }
    m_cloud.setPage( m_canvas ? juce::String()
                              : m_tabs.getCurrentTabName() );   // the picture shows what the page in front edits
    m_strip.setCurrent( m_tabs.getCurrentTabIndex() );
    if ( m_logTick % 4 == 0 ) m_strip.refresh();   // what is on in every page, four times a second
    // The night: the picture calmer (half as often), the veil -- deeper in a canvas left alone for a minute and a half.
    if ( !m_night || ( ++m_refreshTick & 1 ) == 0 ) m_cloud.refresh();
    float veil = 0.0f;
    if ( m_night )
    {
        veil = 0.5f;
        const double idle = ( juce::Time::getMillisecondCounterHiRes() - m_lastActivity ) * 0.001;
        if ( m_canvas && idle > 90.0 ) veil = static_cast<float>( std::min( 0.9, 0.5 + ( idle - 90.0 ) / 20.0 * 0.4 ) );
    }
    if ( std::abs( veil - m_veil.m_alpha ) > 0.004f )
    {
        m_veil.m_alpha = veil;
        m_veil.setVisible( veil > 0.0f );
        m_veil.repaint();
    }
    // ADDITIV_LAYOUT: the pages measured, then the standalone quits.
    if ( const juce::String layout = juce::SystemStats::getEnvironmentVariable( "ADDITIV_LAYOUT", {} );
         layout.isNotEmpty() && !m_layoutChecked && isShowing() )
    {
        m_layoutChecked = true;
        layoutCheck( juce::File( layout ) );
        return;
    }
    // The first steps, once, on the first start (not in the shot mode).
    if ( !m_tourAsked && m_shotPrefix.isEmpty() && !m_layoutChecked )
    {
        m_tourAsked = true;
        if ( !m_proc.userSettings().getBoolValue( "tourDone", false ) )
            juce::Timer::callAfterDelay( 1200,
                                         [safe = juce::Component::SafePointer<AdditivEditor>( this )]
                                         {
                                             if ( safe != nullptr ) safe->startTour();
                                         } );
    }
    shootStep();
    // ADDITIV_LOG: a line a second on the real-time path (the slowest block, the emptiest ring, the
    // largest callback, the underruns so far), for finding what makes it stutter; the slowest block
    // is split into its preparation, its wait for the GPU and its effects (each its own slowest).
    if ( ++m_logTick % 15 == 0 )
    {
        const juce::String path = juce::SystemStats::getEnvironmentVariable( "ADDITIV_LOG", {} );
        if ( path.isNotEmpty() && e.prepared() )
        {
            float prep = 0.0f, gpu = 0.0f, fx = 0.0f;
            e.takeWorstParts( prep, gpu, fx );
            float left = 0.0f, right = 0.0f;
            m_proc.takePeaks( left, right, 1 );   // the mixer's reading, which nobody looks at in a test
            juce::File( path ).appendText(
                juce::String( m_logTick / 15 ) + " s: worst block " + juce::String( e.takeWorstBlockMs(), 3 ) +
                " ms (prep " + juce::String( prep, 3 ) + ", gpu " + juce::String( gpu, 3 ) + ", effects " +
                juce::String( fx, 3 ) + "), min fill " + juce::String( e.takeMinFill() ) + " of " +
                juce::String( e.latencySamples() ) + ", callback " + juce::String( e.takeMaxCallback() ) +
                ", underruns " + juce::String( static_cast<int>( e.underruns() ) ) +
                ( m_proc.journeyPlayer().running() ? ", step " + juce::String( m_proc.journeyPlayer().step() )
                                                   : juce::String() ) +
                ", preset " + juce::String( m_proc.currentPreset() ) + ", meter " +
                juce::String( std::max( left, right ), 6 ) + " " + juce::String( e.cardError() ) + "\n" );
        }
    }
}

void AdditivEditor::shootStep()
{
    // ADDITIV_SHOT_AFTER seconds (at least 3) for the engine to sound, then every page: shown on one tick,
    // photographed three ticks later.
    const int start =
        15 * std::max( 3, juce::SystemStats::getEnvironmentVariable( "ADDITIV_SHOT_AFTER", "3" ).getIntValue() );
    // ADDITIV_PRESET (a name or a number): the preset the pictures show, loaded before the engine is heard.
    if ( m_shotPrefix.isNotEmpty() && m_shotTick == 0 )
    {
        // From the defaults, whatever the standalone's last session left (the map on, a morph, a
        // radius): the pictures are the same every time. What it left is given back before quitting.
        m_proc.getStateInformation( m_shotSaved );
        for ( int i = 0; i < additiv::NumParams; ++i ) m_proc.resetToDefault( i );
        const juce::String want = juce::SystemStats::getEnvironmentVariable( "ADDITIV_PRESET", {} );
        int                index = -1;
        for ( int i = 0; i < additiv::numPresets() && index < 0 && want.isNotEmpty(); ++i )
            if ( want == additiv::preset( i ).m_name ) index = i;
        if ( index < 0 && want.containsOnly( "0123456789" ) && want.isNotEmpty() ) index = want.getIntValue();
        if ( index >= 0 ) m_proc.applyPreset( index );
        // ADDITIV_ROUTE: a route by name, walked from the start.
        const juce::String routeName = juce::SystemStats::getEnvironmentVariable( "ADDITIV_ROUTE", {} );
        for ( const auto &r : m_proc.routes() )
            if ( routeName.isNotEmpty() && r.m_name == routeName && m_proc.loadRoute( r ) ) m_proc.startRoute();
        // ADDITIV_LANDSCAPE: a picture or a recording as the player's own landscape.
        const juce::String land = juce::SystemStats::getEnvironmentVariable( "ADDITIV_LANDSCAPE", {} );
        if ( land.isNotEmpty() )
        {
            juce::String why;
            m_proc.loadLandscape( juce::File( land ), true, &why );
        }
        // ADDITIV_SET ("key=value;key=value"): parameters after the preset, a choice by its name or its index.
        for ( const juce::String &item :
              juce::StringArray::fromTokens( juce::SystemStats::getEnvironmentVariable( "ADDITIV_SET", {} ), ";", "" ) )
            if ( const additiv::ParamDesc *d =
                     additiv::findParam( item.upToFirstOccurrenceOf( "=", false, false ).trim().toRawUTF8() ) )
            {
                const juce::String val = item.fromFirstOccurrenceOf( "=", false, false ).trim();
                float              v = val.getFloatValue();
                for ( int c = 0; c < d->m_numChoices; ++c )
                    if ( val == d->m_choices[c] ) v = static_cast<float>( c );
                m_proc.setValue( static_cast<int>( d->m_id ), v );
            }
        // ADDITIV_SHOT_SAVE: the sound saved as the player's preset of that name, then Tilt moved (the star, the marks).
        const juce::String saveName = juce::SystemStats::getEnvironmentVariable( "ADDITIV_SHOT_SAVE", {} );
        if ( saveName.isNotEmpty() )
        {
            juce::String why;
            m_proc.saveUserPreset( saveName, why );
            m_proc.setValue( static_cast<int>( ParamIdE::TILT ),
                             m_proc.value( static_cast<int>( ParamIdE::TILT ) ) + 0.4f );
        }
        // ADDITIV_SHOT_SHOW: a knob shown as the palette shows it (its page, lit, told about in the info line).
        if ( const additiv::ParamDesc *shown = additiv::findParam(
                 juce::SystemStats::getEnvironmentVariable( "ADDITIV_SHOT_SHOW", {} ).toRawUTF8() ) )
        {
            const int id = static_cast<int>( shown->m_id );
            juce::Timer::callAfterDelay( 3000,
                                         [safe = juce::Component::SafePointer<AdditivEditor>( this ), id]
                                         {
                                             if ( safe != nullptr ) safe->revealParam( id );
                                         } );
        }
        // ADDITIV_SHOT_NIGHT: the night mode, for this run only; ADDITIV_SHOT_SNAP: two snapshots a few seconds in;
        // ADDITIV_SHOT_TOUR: the tour's first step.
        if ( juce::SystemStats::getEnvironmentVariable( "ADDITIV_SHOT_NIGHT", {} ).isNotEmpty() ) m_night = true;
        if ( juce::SystemStats::getEnvironmentVariable( "ADDITIV_SHOT_SNAP", {} ).isNotEmpty() )
            for ( int ms : { 2000, 2600 } )
                juce::Timer::callAfterDelay( ms,
                                             [safe = juce::Component::SafePointer<AdditivEditor>( this )]
                                             {
                                                 if ( safe != nullptr )
                                                     safe->m_proc.takeSnapshot( safe->m_cloud.thumbnail( 160, 60 ) );
                                             } );
        if ( juce::SystemStats::getEnvironmentVariable( "ADDITIV_SHOT_TOUR", {} ).isNotEmpty() )
            juce::Timer::callAfterDelay( 1500,
                                         [safe = juce::Component::SafePointer<AdditivEditor>( this )]
                                         {
                                             if ( safe != nullptr ) safe->startTour();
                                         } );
        // ADDITIV_SHOT_SOURCE: a source in the inspector (by its name), opened.
        const juce::String sourceName = juce::SystemStats::getEnvironmentVariable( "ADDITIV_SHOT_SOURCE", {} );
        for ( int k = 1; k < additiv::NumModSources && sourceName.isNotEmpty(); ++k )
            if ( sourceName == additiv::ModSourceNames[k] )
                juce::Timer::callAfterDelay( 1000,
                                             [safe = juce::Component::SafePointer<AdditivEditor>( this ), k]
                                             {
                                                 if ( safe != nullptr )
                                                     safe->chooseSource( static_cast<additiv::ModSourceE>( k ), false );
                                             } );
        // ADDITIV_SHOT_DROP ("LFO 2>cutoff"): a source dropped on a knob, as the dock's chip drops it.
        const juce::String drop = juce::SystemStats::getEnvironmentVariable( "ADDITIV_SHOT_DROP", {} );
        if ( drop.contains( ">" ) )
            juce::Timer::callAfterDelay(
                1500,
                [safe = juce::Component::SafePointer<AdditivEditor>( this ), drop]
                {
                    if ( safe == nullptr ) return;
                    const additiv::ParamDesc *d =
                        additiv::findParam( drop.fromFirstOccurrenceOf( ">", false, false ).trim().toRawUTF8() );
                    int src = 0;
                    for ( int k = 1; k < additiv::NumModSources; ++k )
                        if ( drop.upToFirstOccurrenceOf( ">", false, false ).trim() == additiv::ModSourceNames[k] )
                            src = k;
                    if ( d == nullptr || src == 0 || !safe->revealParam( static_cast<int>( d->m_id ) ) ) return;
                    for ( ParamPage *p :
                          safe->pagesOn( safe->m_tabs.getCurrentTabIndex() ) )   // the page revealParam showed
                        if ( juce::Component *c = p->controlFor( static_cast<int>( d->m_id ) ) )
                        {
                            p->itemDropped( { knobmod::dragOf( static_cast<additiv::ModSourceE>( src ) ),
                                              safe->m_dock.get(), c->getBounds().getCentre() } );
                            break;
                        }
                } );
        // ADDITIV_SHOT_JOURNEY: a journey under way, by its name (the timeline's picture).
        const juce::String journeyName = juce::SystemStats::getEnvironmentVariable( "ADDITIV_SHOT_JOURNEY", {} );
        for ( const auto &entry : m_proc.journeys() )
            if ( journeyName.isNotEmpty() && entry.m_name == journeyName )
            {
                m_proc.startJourney( entry );
                // ADDITIV_SHOT_DRAFT: and a copy of it as the journey being written (the timeline's second band).
                if ( juce::SystemStats::getEnvironmentVariable( "ADDITIV_SHOT_DRAFT", {} ).isNotEmpty() )
                {
                    additiv::Journey copy = m_proc.journeyPlayer().journey();
                    copy.m_name += " (mine)";
                    m_proc.setJourneyDraft( copy );
                }
                break;
            }
        // ADDITIV_SHOT_UNDO: after a drop (ADDITIV_SHOT_DROP), Undo at four seconds -- the matrix as it was.
        if ( juce::SystemStats::getEnvironmentVariable( "ADDITIV_SHOT_UNDO", {} ).isNotEmpty() )
            juce::Timer::callAfterDelay( 4000,
                                         [safe = juce::Component::SafePointer<AdditivEditor>( this )]
                                         {
                                             if ( safe == nullptr ) return;
                                             safe->flushMatrix();
                                             safe->apply( safe->m_history.undo(), false );
                                         } );
        // ADDITIV_SHOT_BROWSER: the preset browser open.
        if ( juce::SystemStats::getEnvironmentVariable( "ADDITIV_SHOT_BROWSER", {} ).isNotEmpty() )
            juce::MessageManager::callAsync( [this] { m_browser.open(); } );
        // ADDITIV_SHOT_PALETTE: the command palette open with that typed into it.
        const juce::String query = juce::SystemStats::getEnvironmentVariable( "ADDITIV_SHOT_PALETTE", {} );
        if ( query.isNotEmpty() )
            juce::MessageManager::callAsync(
                [this, query]
                {
                    openPalette();
                    m_palette.type( query );
                } );
        // ADDITIV_SHOT_VARY: the Focus page's six variations made, for their picture.
        if ( juce::SystemStats::getEnvironmentVariable( "ADDITIV_SHOT_VARY", {} ).isNotEmpty() )
            m_proc.makeVariations( 0.3f );
        // ADDITIV_SHOT_MIXER: the mixer's window as well, as <prefix>-Mixer.png with the first page.
        if ( juce::SystemStats::getEnvironmentVariable( "ADDITIV_SHOT_MIXER", {} ).isNotEmpty() )
            juce::MessageManager::callAsync( [this] { toggleMixer(); } );
    }
    if ( m_shotPrefix.isEmpty() || ++m_shotTick < start || ( m_shotTick - start ) % 3 != 0 ) return;
    const int t = ( m_shotTick - start ) / 3;
    if ( t == 1 && juce::SystemStats::getEnvironmentVariable( "ADDITIV_SHOT_MENU", {} ).isNotEmpty() )
    {   // ADDITIV_SHOT_MENU: the settings' menu over the first page as well, as <prefix>-Menu.png (25.12.2026)
        const juce::File f( m_shotPrefix + "-Menu.png" );
        f.deleteFile();
        juce::FileOutputStream out( f );
        if ( out.openedOk() )
            juce::PNGImageFormat().writeImageToStream(
                frame::settingsPicture( *this, m_settings, [this] { showSettings(); }, m_proc.desk() ), out );
    }
    if ( t == 1 && m_mixer != nullptr && m_mixer->getContentComponent() != nullptr )
    {
        juce::Component      &c = *m_mixer->getContentComponent();
        const juce::File      f( m_shotPrefix + "-Mixer.png" );
        f.deleteFile();
        juce::FileOutputStream out( f );
        if ( out.openedOk() )
            juce::PNGImageFormat().writeImageToStream( c.createComponentSnapshot( c.getLocalBounds() ), out );
    }
    if ( t > 0 )
    {
        const juce::Image img = createComponentSnapshot( getLocalBounds() );
        const juce::File  f( m_shotPrefix + "-" + juce::String( t - 1 ) + "-" +
                             ( m_canvas ? juce::String( "Canvas" ) : m_tabs.getCurrentTabName() ) + ".png" );
        f.deleteFile();
        juce::FileOutputStream out( f );
        if ( out.openedOk() ) juce::PNGImageFormat().writeImageToStream( img, out );
    }
    if ( t == m_tabs.getNumTabs() && !m_canvas &&
         juce::SystemStats::getEnvironmentVariable( "ADDITIV_SHOT_CANVAS", {} ).isNotEmpty() )
    {
        setCanvas( true );   // ADDITIV_SHOT_CANVAS: the canvas last, photographed on the next round
        m_shotTick -= 3;
        return;
    }
    if ( t < m_tabs.getNumTabs() )
    {
        m_tabs.setCurrentTabIndex( t );
        // ADDITIV_SHOT_FULL: the window as tall as the page, so that nothing of it scrolls out of the picture.
        if ( juce::SystemStats::getEnvironmentVariable( "ADDITIV_SHOT_FULL", {} ).isNotEmpty() )
            if ( auto *sp = dynamic_cast<ScrollPage *>( m_tabs.getTabContentComponent( t ) ) )
                setSize( getWidth(),
                         std::clamp( getHeight() - sp->getMaximumVisibleHeight() + sp->pageHeight() + 16, 860, 3100 ) );
    }
    else
    {
        m_shotPrefix = {};
        if ( m_shotSaved.getSize() > 0 )
            m_proc.setStateInformation( m_shotSaved.getData(), static_cast<int>( m_shotSaved.getSize() ) );
        if ( standalone() ) juce::JUCEApplicationBase::quit();
    }
}

void AdditivEditor::layoutCheck( const juce::File &out )
{
    const auto   before = getBounds();
    juce::String report;
    int          scrolling = 0;
    const int    sizes[][2] = { { 1280, 860 }, { 1280, 800 }, { 1280, 760 }, { 1440, 900 }, { 1920, 1000 } };
    const int    front = m_tabs.getCurrentTabIndex();
    for ( const auto &s : sizes )
    {
        setSize( s[0], s[1] );
        report << s[0] << " x " << s[1] << "\n";
        for ( int t = 0; t < m_tabs.getNumTabs(); ++t )
        {
            // each page brought to the front, so it is measured at the width it gets (a page behind keeps the width it
            // had when last shown: 04.12.2026 the Conductor page scrolled by a row while this said it fitted)
            m_tabs.setCurrentTabIndex( t, false );
            if ( auto *sp = dynamic_cast<ScrollPage *>( m_tabs.getTabContentComponent( t ) ) )
            {
                const int need = sp->heightAt( sp->getMaximumVisibleWidth() ), room = sp->getHeight();
                report << "    " << m_tabs.getTabNames()[t].paddedRight( ' ', 12 ) << " needs " << need << ", has "
                       << room << ( need > room ? "   SCROLLS by " + juce::String( need - room ) : juce::String() )
                       << "\n";
                if ( need > room && s[0] == 1280 && s[1] == 860 ) ++scrolling;
            }
        }
    }
    m_tabs.setCurrentTabIndex( front, false );
    {   // and the kinds of audio device the standalone offers (ASIO among them on Windows)
        juce::AudioDeviceManager                  devices;
        juce::OwnedArray<juce::AudioIODeviceType> types;
        devices.createAudioDeviceTypes( types );
        report << "on screen " << getScreenBounds().getWidth() << " x " << getScreenBounds().getHeight() << " at zoom "
               << m_zoom << "\n";
        report << "audio device types:";
        for ( auto *type : types ) report << " " << type->getTypeName() << ";";
        report << "\n";
    }
    out.replaceWithText( report );
    setBounds( before );
    if ( standalone() )
    {
        juce::JUCEApplicationBase::getInstance()->setApplicationReturnValue( scrolling );
        juce::JUCEApplicationBase::quit();
    }
}

void AdditivEditor::paintOverChildren( juce::Graphics &g )
{
    if ( m_stepLeft < 0.0f || m_canvas || !m_step.isShowing() || m_palette.isVisible() || m_browser.isVisible() ||
         m_tour.isVisible() )
        return;
    const auto  b = m_step.getBounds().toFloat();
    const float w = ( b.getWidth() - 8.0f ) * m_stepLeft;
    g.setColour( additivui::skin().m_accent.withAlpha( 0.8f ) );
    g.fillRoundedRectangle( b.getX() + 4.0f, b.getBottom() + 1.0f, w, 2.0f, 1.0f );
}

void AdditivEditor::setNight( bool on )
{
    m_night = on;
    m_nightButton.setToggleState( on, juce::dontSendNotification );
    m_proc.userSettings().setValue( "night", on );
    m_proc.userSettings().saveIfNeeded();
    m_lastActivity = juce::Time::getMillisecondCounterHiRes();
}

void AdditivEditor::startTour()
{
    if ( m_canvas ) setCanvas( false );
    m_tabs.setCurrentTabIndex( 0 );
    std::vector<Tour::Step> s;
    s.push_back(
        { &m_play, "Play",
          "The conductor plays by itself: chords in just intonation that change one voice at a time. Space starts and stops it in the standalone; play the keys over it." } );
    s.push_back(
        { &m_presetName, "19456 presets",
          "Click the name to browse them: by name and group, by how they sound (darker, brighter, stiller, more moving ...), by your stars and the ones played lately. Hold a row's play mark to listen." } );
    s.push_back(
        { &m_cloud, "The partials themselves",
          "Twenty thousand sines a voice, as the graphics card has them. The page in front draws what it edits here -- the filter's curve, the register, the air -- and you can drag it. Double-click: the canvas." } );
    s.push_back(
        { &m_strip, "Focus",
          "The simple ways in: nudge the sound brighter, calmer, wider or airier; the few knobs that matter for it; snapshots; variations to evolve it by ear; macros taught by example; presets found by a recording." } );
    s.push_back(
        { &m_searchButton, "Search (Ctrl+K)",
          "Type a few letters to find any knob (its page opens, it lights up; \"cutoff 800\" sets it), any preset or action." } );
    if ( m_info != nullptr )
        s.push_back( { m_info.get(), "The info line",
                       "Point at any control: what it does, its value and what moves it are told here." } );
    s.push_back(
        { &m_save, "Your own presets",
          "Save the sound as your own (Ctrl+S); a star by the name tells that it has moved from its preset, a notch on a knob where the preset had it." } );
    m_tour.start( std::move( s ) );
}

void AdditivEditor::paint( juce::Graphics &g )
{
    m_backdrop.paint( g, getLocalBounds(), m_headerBottom, additivui::skin(), frame::Settings::of( App ).backdrop() );
    if ( additivui::skin().m_logo ) additivui::skin().m_logo( g, m_logo );
}

void AdditivEditor::resized()
{
    if ( m_dock == nullptr ) return;   // not built yet
    auto full = getLocalBounds();
    if ( m_info != nullptr )
    {   // the info line along the bottom (not in the canvas)
        m_info->setVisible( !m_canvas );
        if ( !m_canvas ) m_info->setBounds( full.removeFromBottom( 24 ) );
    }
    auto          area = full.reduced( 12, 8 );
    frame::Header h;
    h.m_logo = &m_logo;
    h.m_title = &m_title;
    h.m_titleWidth = static_cast<int>( frame::titleWidth( additivui::skin(), frame::HeaderRow * 0.62f ) ) + 8;
    h.m_choices = { { &m_prevPreset, 28 }, { &m_presetName, 250 }, { &m_nextPreset, 28 }, { &m_compare, 32 },
                    { &m_mode, 92 },       { &m_scale, 150 },      { &m_root, 58 },       { &m_motion, 104 } };
    m_landscape.setVisible( false );   // on the Motion page; the header has room for the bank
    h.m_actions = { { &m_step, 64 }, { &m_panic, 64 }, { &m_mixButton, 52 } };
    h.m_play = &m_play;
    h.m_status = &m_status;
    h.m_tools = { &m_undo, &m_redo, nullptr, &m_searchButton, &m_canvasButton, &m_nightButton,
                  &m_midi, nullptr, &m_save, &m_help,         &m_settings };
    frame::layoutHeader( area, h );
    {   // the meter at the status line's right end
        auto sb = m_status.getBounds();
        m_meter.setBounds( sb.removeFromRight( 110 ).reduced( 4, 5 ) );
        m_status.setBounds( sb );
    }
    m_headerBottom = area.getY();
    m_palette.setBounds( getLocalBounds() );
    m_veil.setBounds( getLocalBounds() );
    m_browser.setBounds( getLocalBounds() );
    m_strip.setVisible( !m_canvas );
    m_dock->setVisible( !m_canvas );
    if ( m_canvas ) m_inspector->setVisible( false );
    if ( m_rememberSize && juce::Desktop::getInstance().getKioskModeComponent() == nullptr )
    {
        // The size it is left at -- not a maximised one: that is kept in the window's state (restoreWindow).
        const auto *window = findParentComponentOfClass<juce::ResizableWindow>();
        if ( window == nullptr || !window->isFullScreen() )
        {
            m_proc.userSettings().setValue( "windowWidth", getWidth() );
            m_proc.userSettings().setValue( "windowHeight", getHeight() );
        }
    }
    if ( m_canvas )
    {   // the picture is the window
        m_cloud.setBounds( area );
        m_tour.setBounds( getLocalBounds() );
        return;
    }
    // The dock along the bottom. The picture a third of the room (at most 420 high), but never what a
    // page needs: the tallest page at this width fits under it while the picture can be 100 high. The inspector docked
    // over the dock where that leaves the picture 150 high, else it opens over the pages when wanted.
    const auto dockRow = area.removeFromBottom( ModDock::Height );
    m_dock->setBounds( dockRow );
    area.removeFromBottom( 4 );
    int need = 0;
    for ( int t = 0; t < m_tabs.getNumTabs(); ++t )
        if ( auto *sp = dynamic_cast<ScrollPage *>( m_tabs.getTabContentComponent( t ) ) )
            need = std::max( need, sp->heightAt( area.getWidth() ) );
    const int under = 8 + PageStrip::Height + need;
    m_inspectorDocked = area.getHeight() - under - ( SourceInspector::Height + 6 ) >= 150;
    const bool inspect = m_inspectorDocked ? m_inspectorOpen : m_overlayOpen;
    if ( m_inspectorDocked && inspect )
    {
        m_inspector->setBounds( area.removeFromBottom( SourceInspector::Height ) );
        area.removeFromBottom( 6 );
    }
    else if ( !m_inspectorDocked )
    {
        m_inspector->setBounds( dockRow.getX(), dockRow.getY() - 4 - SourceInspector::Height, dockRow.getWidth(),
                                SourceInspector::Height );
    }
    m_inspector->setOverlay( !m_inspectorDocked );
    m_inspector->setVisible( inspect );
    m_dock->setOpen( inspect );
    const int rest = area.getHeight() - under;
    // A strip of two rows (PageStrip::heightFor, 04.12.2026) takes its second row from the picture, not from the pages:
    // no page may need scrolling.
    const int stripExtra = m_strip.heightFor( area.getWidth() ) - PageStrip::Height;
    m_cloud.setBounds(
        area.removeFromTop( juce::jlimit( 100, 420, std::min( area.getHeight() / 3, rest ) - stripExtra ) ) );
    m_tour.setBounds( getLocalBounds() );
    area.removeFromTop( 8 );
    const auto pagesArea = area;
    m_strip.setBounds( area.removeFromTop( m_strip.heightFor( area.getWidth() ) ) );   // two rows when needed (04.12.)
    m_tabs.setBounds( area );
    if ( m_helpView != nullptr ) m_helpView->setBounds( pagesArea );
}

juce::Point<int> AdditivEditor::startSize()
{
    if ( juce::SystemStats::getEnvironmentVariable( "ADDITIV_SHOT", {} ).isNotEmpty() ||
         juce::SystemStats::getEnvironmentVariable( "ADDITIV_LAYOUT", {} ).isNotEmpty() )
    {
        // ADDITIV_SHOT_SIZE ("1920x1200"): the pictures at another size.
        const juce::String size = juce::SystemStats::getEnvironmentVariable( "ADDITIV_SHOT_SIZE", {} );
        const int          w = size.upToFirstOccurrenceOf( "x", false, false ).getIntValue(),
                           h = size.fromFirstOccurrenceOf( "x", false, false ).getIntValue();
        return w >= 800 && h >= 520 ? juce::Point<int>( w, h ) : juce::Point<int>( 1280, 860 );
    }
    const juce::Displays::Display *d = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay();
    const auto screen = d != nullptr ? d->userBounds.toNearestInt() : juce::Rectangle<int>( 0, 0, 1920, 1040 );
    const auto user = juce::Rectangle<int>( juce::roundToInt( static_cast<float>( screen.getWidth() ) / m_zoom ),
                                            juce::roundToInt( static_cast<float>( screen.getHeight() ) / m_zoom ) );
    const int  maxW = std::max( 800, user.getWidth() - 40 ),
               maxH = std::max( 520, user.getHeight() - 80 );   // room for the host's frame
    const int  lastW = m_proc.userSettings().getIntValue( "windowWidth", 0 ),
               lastH = m_proc.userSettings().getIntValue( "windowHeight", 0 );
    // The size it was left at, where it fits a screen: any of them, as it may have been on a larger one than the main one.
    int roomW = user.getWidth(), roomH = user.getHeight();
    for ( const auto &other : juce::Desktop::getInstance().getDisplays().displays )
    {
        roomW = std::max( roomW, juce::roundToInt( static_cast<float>( other.userBounds.getWidth() ) / m_zoom ) );
        roomH = std::max( roomH, juce::roundToInt( static_cast<float>( other.userBounds.getHeight() ) / m_zoom ) );
    }
    if ( lastW >= 800 && lastH >= 520 && lastW <= roomW && lastH <= roomH ) return { lastW, lastH };
    const int w = std::clamp( juce::roundToInt( static_cast<float>( user.getWidth() ) * 0.75f ), 1280, 2200 );
    const int h = std::max( 860, juce::roundToInt( static_cast<float>( w ) * 0.625f ) );
    return { std::max( 800, std::min( w, maxW ) ), std::max( 520, std::min( h, maxH ) ) };
}

PageStrip::Status AdditivEditor::pageStatus( int tab )
{
    PageStrip::Status s;
    if ( tab < 0 || tab >= m_tabs.getNumTabs() ) return s;
    juce::StringArray on, off;
    bool              free = false;   // a group that never rests
    for ( ParamPage *p : pagesOn( tab ) )
        for ( const ParamPage::GroupState &g : p->groupStates() )
        {
            if ( !g.m_gated )
            {
                free = true;
                continue;
            }
            s.m_dots.push_back( { g.m_colour, g.m_awake } );
            ( g.m_awake ? on : off ).add( g.m_title );
        }
    const juce::String name = m_tabs.getTabNames()[tab];
    if ( name == "Modulation" )
    {
        int rows = 0;
        for ( int i = 0; i < additiv::ModRows; ++i )
        {
            const additiv::ModRow r = m_proc.engine().modRow( i );
            if ( r.m_source != additiv::ModSourceE::OFF && r.m_target >= 0 ) ++rows;
        }
        if ( rows > 0 ) s.m_badge = juce::String( rows );
        s.m_tip = rows == 0 ? juce::String( "no row in use" )
                            : juce::String( rows ) + ( rows == 1 ? " row" : " rows" ) + " of 16 in use";
        return s;
    }
    if ( name == "Journeys" && m_proc.journeyStatus().isNotEmpty() )
    {
        s.m_dots.push_back( { additivui::skin().m_accent, true } );
        on.add( "a journey (" + m_proc.journeyStatus() + ")" );
    }
    if ( name == "Map" && m_proc.routeRunning() )
    {
        s.m_dots.push_back( { additivui::skin().m_accent, true } );
        on.add( "a route" );
    }
    s.m_quiet = !free && !s.m_dots.empty() && on.isEmpty();
    if ( !on.isEmpty() ) s.m_tip << "on: " << on.joinIntoString( ", " );
    if ( !off.isEmpty() ) s.m_tip << ( s.m_tip.isEmpty() ? "" : "; " ) << "off: " << off.joinIntoString( ", " );
    return s;
}

void AdditivEditor::chooseSource( additiv::ModSourceE s, bool toggle )
{
    const bool open = m_inspectorDocked ? m_inspectorOpen : m_overlayOpen;
    if ( toggle && open && m_inspector->source() == s )
    {
        setInspector( false );
        return;
    }
    m_inspector->show( s );
    m_dock->setChosen( s );
    if ( m_matrixPage != nullptr ) static_cast<MatrixPage *>( m_matrixPage )->setChosen( s );
    setInspector( true );
}

void AdditivEditor::setInspector( bool open )
{
    if ( m_inspectorDocked )
    {
        m_inspectorOpen = open;
        if ( m_rememberSize ) m_proc.userSettings().setValue( "inspector", open );   // not from the screenshot mode
    }
    else
    {
        m_overlayOpen = open;
    }
    resized();
}

bool AdditivEditor::keyPressed( const juce::KeyPress &key )
{
    if ( key == juce::KeyPress( 'k', juce::ModifierKeys::ctrlModifier, 0 ) ||
         key == juce::KeyPress( 'K', juce::ModifierKeys::ctrlModifier, 0 ) )
    {
        openPalette();
        return true;
    }
    if ( key == juce::KeyPress( juce::KeyPress::escapeKey, juce::ModifierKeys::shiftModifier, 0 ) )
    {   // the panic (in a host too: no host takes Shift+Esc)
        m_proc.panic();
        return true;
    }
    if ( m_proc.desk().keyPressed( key ) ) return true;   // F6 like, F7 never again, F8 keep the last minutes
    frame::Keys k;
    if ( standalone() )
    {   // in a host, Space and F11 are the host's
        k.m_playStop = [this] { m_play.triggerClick(); };
        k.m_fullScreen = [this] { toggleFullScreen(); };
    }
    k.m_save = [this] { quickSave(); };
    k.m_undo = [this]
    {
        flushMatrix();
        apply( m_history.undo(), false );
    };
    k.m_redo = [this]
    {
        flushMatrix();
        apply( m_history.redo(), true );
    };
    k.m_help = [this] { showHelp( m_helpView == nullptr || !m_helpView->isVisible() ); };
    k.m_escape = [this]
    {
        if ( m_overlayOpen && !m_inspectorDocked )
            setInspector( false );
        else if ( m_canvas )
            setCanvas( false );
        else if ( m_helpView != nullptr && m_helpView->isVisible() )
            showHelp( false );
        else if ( juce::Desktop::getInstance().getKioskModeComponent() != nullptr )
            toggleFullScreen();
    };
    return frame::handleKey( key, k );
}

void AdditivEditor::setScaleFactor( float newScale )
{
    m_hostScale = newScale;
    juce::AudioProcessorEditor::setScaleFactor( m_hostScale * m_zoom );
}

void AdditivEditor::setZoom( float z )
{
    m_zoom = std::clamp( z, 1.0f, 1.5f );
    if ( m_rememberSize ) m_proc.userSettings().setValue( "zoom", static_cast<double>( m_zoom ) );
    juce::AudioProcessorEditor::setScaleFactor( m_hostScale * m_zoom );
}

void AdditivEditor::parentHierarchyChanged()
{
    // On the next turn of the message loop: the standalone's window is still putting its content in
    // when this is called. In a host the plug-in lives in the host's window and this finds nothing.
    juce::MessageManager::callAsync(
        [safe = juce::Component::SafePointer<AdditivEditor>( this )]
        {
            if ( safe == nullptr ) return;
            if ( auto *window = safe->findParentComponentOfClass<juce::DocumentWindow>() )
            {
                window->setTitleBarButtonsRequired( juce::DocumentWindow::minimiseButton |
                                                        juce::DocumentWindow::maximiseButton |
                                                        juce::DocumentWindow::closeButton,
                                                    false );
                safe->restoreWindow( *window );
            }
        } );
}

void AdditivEditor::restoreWindow( juce::ResizableWindow &window )
{
    // Only the standalone's own window, once; never in the screenshot and layout modes.
    if ( !standalone() || !m_rememberSize || m_windowKeeper.m_window != nullptr ) return;
    // JUCE's window has put itself on one screen at the size the editor asked for; the state kept says exactly
    // where it was -- across two screens, maximised -- and is brought back onto a screen should that one be gone.
    const juce::String state = m_proc.userSettings().getValue( "windowState" );
    if ( state.isNotEmpty() ) window.restoreWindowStateFromString( state );
    m_windowKeeper.m_owner = this;
    m_windowKeeper.m_window = &window;
    window.addComponentListener( &m_windowKeeper );
}

void AdditivEditor::WindowKeeper::componentMovedOrResized( juce::Component &, bool, bool )
{
    // Not while minimised or in full screen (the state would be the screen's); maximised is kept as such.
    if ( m_owner == nullptr || m_window == nullptr || m_window->isMinimised() ||
         juce::Desktop::getInstance().getKioskModeComponent() != nullptr )
        return;
    m_owner->m_proc.userSettings().setValue( "windowState", m_window->getWindowStateAsString() );
}

void AdditivEditor::setCanvas( bool on )
{
    m_canvas = on;
    if ( on && m_helpView != nullptr && m_helpView->isVisible() ) showHelp( false );
    m_tabs.setVisible( !on );
    m_canvasButton.setToggleState( on, juce::dontSendNotification );
    m_cloud.setCanvas( on );
    resized();
}

/**
 * @brief Every ParamPage under a component, depth first.
 * @param[in,out] c    the component
 * @param[out]    out  receives them
 */
static void findParamPages( juce::Component *c, std::vector<ParamPage *> &out )
{
    if ( c == nullptr ) return;
    if ( auto *p = dynamic_cast<ParamPage *>( c ) ) out.push_back( p );
    for ( juce::Component *child : c->getChildren() ) findParamPages( child, out );
}

bool AdditivEditor::revealParam( int id )
{
    if ( m_canvas ) setCanvas( false );
    for ( int t = 0; t < m_tabs.getNumTabs(); ++t )
    {
        auto *view = dynamic_cast<juce::Viewport *>( m_tabs.getTabContentComponent( t ) );
        if ( view == nullptr ) continue;
        std::vector<ParamPage *> pages;
        findParamPages( view->getViewedComponent(), pages );
        for ( ParamPage *page : pages )
            if ( juce::Component *control = page->controlFor( id ) )
            {
                m_tabs.setCurrentTabIndex( t );
                const auto at = view->getViewedComponent()->getLocalPoint( control, juce::Point<int>( 0, 0 ) );
                view->setViewPosition( 0, std::max( 0, at.y - 80 ) );
                page->flash( id );
                if ( m_info != nullptr ) m_info->showParam( id );
                return true;
            }
    }
    // A modulator's knob: its source in the inspector, on the Modulation page.
    if ( const additiv::ModSourceE s = SourceInspector::sourceOf( id ); s != additiv::ModSourceE::OFF )
    {
        const int t = m_tabs.getTabNames().indexOf( "Modulation" );
        if ( t >= 0 ) m_tabs.setCurrentTabIndex( t );
        chooseSource( s, false );
        if ( m_info != nullptr ) m_info->showParam( id );
        return true;
    }
    return false;
}

void AdditivEditor::openPalette()
{
    if ( m_helpView != nullptr && m_helpView->isVisible() ) showHelp( false );
    // Words for how a preset sounds -- "dark calm wide", "hell luftig" -- find the presets measured so.
    m_palette.m_fromWords = [this]( const juce::StringArray &words )
    {
        struct Word
        {
            const char *m_text;    ///< the word
            int         m_trait;   ///< 0 brightness, 1 motion, 2 width, 3 noise
            float       m_way;     ///< -1 less, +1 more
        };
        static const Word Words[] = {
            { "dark", 0, -1 },    { "darker", 0, -1 },  { "dunkel", 0, -1 }, { "dusky", 0, -1 },   { "warm", 0, -1 },
            { "bright", 0, 1 },   { "brighter", 0, 1 }, { "hell", 0, 1 },    { "glassy", 0, 1 },   { "shiny", 0, 1 },
            { "calm", 1, -1 },    { "still", 1, -1 },   { "static", 1, -1 }, { "quiet", 1, -1 },   { "ruhig", 1, -1 },
            { "slow", 1, -1 },    { "moving", 1, 1 },   { "lively", 1, 1 },  { "busy", 1, 1 },     { "restless", 1, 1 },
            { "bewegt", 1, 1 },   { "lebendig", 1, 1 }, { "narrow", 2, -1 }, { "mono", 2, -1 },    { "schmal", 2, -1 },
            { "eng", 2, -1 },     { "wide", 2, 1 },     { "broad", 2, 1 },   { "spacious", 2, 1 }, { "breit", 2, 1 },
            { "weit", 2, 1 },     { "pure", 3, -1 },    { "clean", 3, -1 },  { "clear", 3, -1 },   { "rein", 3, -1 },
            { "klar", 3, -1 },    { "airy", 3, 1 },     { "noisy", 3, 1 },   { "breathy", 3, 1 },  { "luftig", 3, 1 },
            { "rauschig", 3, 1 },
        };
        static const char *const Said[4][2] = {
            { "dark", "bright" }, { "calm", "moving" }, { "narrow", "wide" }, { "pure", "airy" }
        };
        float want[4] = { 0, 0, 0, 0 };
        bool  asked = false;
        for ( const juce::String &w : words )
            for ( const Word &k : Words )
                if ( w == k.m_text )
                {
                    want[k.m_trait] = k.m_way;
                    asked = true;
                }
        std::vector<CommandPalette::Command> out;
        if ( !asked ) return out;
        juce::String said;
        for ( int t = 0; t < 4; ++t )
            if ( want[t] != 0.0f ) said << ( said.isEmpty() ? "" : ", " ) << Said[t][want[t] > 0.0f ? 1 : 0];
        // The nearest to a spread and a fifth that way in each trait asked for; the others free.
        std::vector<std::pair<float, int>> near;
        for ( int i = 0; i < additiv::numPresets(); ++i )
        {
            float f[4];
            if ( !additiv::presetFeatures( i, f ) ) continue;
            float d = 0.0f;
            for ( int t = 0; t < 4; ++t )
                if ( want[t] != 0.0f ) d += ( f[t] - 1.2f * want[t] ) * ( f[t] - 1.2f * want[t] );
            near.emplace_back( d, i );
        }
        const size_t n = std::min<size_t>( 10, near.size() );
        std::partial_sort( near.begin(), near.begin() + static_cast<std::ptrdiff_t>( n ), near.end() );
        for ( size_t k = 0; k < n; ++k )
        {
            const int              index = near[k].second;
            const additiv::Preset &p = additiv::preset( index );
            out.push_back( { p.m_name, "sounds " + said + "  (" + additiv::PresetGroupNames[p.m_group] + ")", "Preset",
                             false, [this, index]( const juce::String & ) { loadPreset( index ); } } );
        }
        return out;
    };
    // And words for what sounds in it -- "rain", "Glocken", "frogs" -- the presets that have it (additiv/Search.h).
    m_palette.m_bySound = [this]( const juce::StringArray &words )
    {
        constexpr int                        Some = 20;   // of the list's eighty; the browser shows them all
        std::vector<CommandPalette::Command> out;
        for ( const PresetBrowser::BySound &b : m_browser.bySound( words.joinIntoString( " " ), Some ) )
        {
            const additiv::Preset &p = additiv::preset( b.m_factory );
            out.push_back( { p.m_name, b.m_why + "  (" + additiv::PresetGroupNames[p.m_group] + ")", "Preset", false,
                             [this, index = b.m_factory]( const juce::String & ) { loadPreset( index ); } } );
        }
        return out;
    };
    m_browser.bySound( {}, 0 );   // the index, for the first word
    m_palette.open( paletteCommands() );
}

std::vector<CommandPalette::Command> AdditivEditor::paletteCommands()
{
    std::vector<CommandPalette::Command> c;
    auto action = [&c]( const juce::String &title, const juce::String &detail, std::function<void()> f )
    { c.push_back( { title, detail, "Action", false, [f]( const juce::String & ) { f(); } } ); };
    action( "Canvas", "the picture alone, the whole window", [this] { setCanvas( !m_canvas ); } );
    action( "Play / Stop", "the conductor", [this] { m_play.triggerClick(); } );
    action( "Step", "exchange one voice of the chord now", [this] { m_proc.engine().autoplayStep(); } );
    action( "Panic", "everything silent at once, and it stays silent (Shift+Esc)", [this] { m_proc.panic(); } );
    action( "Mixer: show or hide", "the layers -- cloud, floor, near, world, space -- with Mute and Solo",
            [this] { toggleMixer(); } );
    action( "Save", "your own preset (Ctrl+S)", [this] { quickSave(); } );
    action( "Save as ...", "your own preset under a new name", [this] { saveAs(); } );
    action( "Back to the preset", "every knob where the preset had it",
            [this]
            {
                m_history.begin( "Back to the preset", values(), matrixText(), true );
                m_proc.revert();
                endStep();
            } );
    action( "Variations", "six near the sound (Focus page)",
            [this]
            {
                m_proc.makeVariations( 0.3f );
                m_tabs.setCurrentTabIndex( 0 );
            } );
    action( "Help", "the manual (F1)", [this] { showHelp( true ); } );
    action( "Night mode", "the window dim and warm for a dark room", [this] { setNight( !m_night ); } );
    action( "Tour", "the first steps again", [this] { startTour(); } );
    action( "Snapshot", "keep the sound now (Focus page)",
            [this] { m_proc.takeSnapshot( m_cloud.thumbnail( 160, 60 ) ); } );
    action( "Browse presets", "by name, group, star, recent, what sounds in them and how",
            [this] { m_browser.open(); } );
    action( "Presets menu", "the bank's groups as a menu", [this] { showPresets(); } );
    for ( int t = 0; t < m_tabs.getNumTabs(); ++t )
        action( "Page: " + m_tabs.getTabNames()[t], "show it",
                [this, t]
                {
                    if ( m_canvas ) setCanvas( false );
                    m_tabs.setCurrentTabIndex( t );
                } );
    // Every knob, where it is: its page and its group.
    std::vector<juce::String> where( static_cast<size_t>( additiv::NumParams ) );
    for ( int t = m_tabs.getNumTabs() - 1; t >= 0; --t )
    {   // the first page that shows it wins
        auto *view = dynamic_cast<juce::Viewport *>( m_tabs.getTabContentComponent( t ) );
        if ( view == nullptr ) continue;
        std::vector<ParamPage *> pages;
        findParamPages( view->getViewedComponent(), pages );
        for ( ParamPage *page : pages )
            for ( int id = 0; id < additiv::NumParams; ++id )
                if ( page->controlFor( id ) != nullptr )
                    where[static_cast<size_t>( id )] = m_tabs.getTabNames()[t] + " / " + page->groupOf( id );
    }
    for ( int id = 0; id < additiv::NumParams; ++id )
    {
        if ( const additiv::ModSourceE s = SourceInspector::sourceOf( id );
             where[static_cast<size_t>( id )].isEmpty() && s != additiv::ModSourceE::OFF )
            where[static_cast<size_t>( id )] =
                juce::String( "Modulation / " ) + additiv::ModSourceNames[static_cast<int>( s )];
        if ( where[static_cast<size_t>( id )].isEmpty() ) continue;
        const additiv::ParamDesc &d = additiv::paramDesc( static_cast<ParamIdE>( id ) );
        const bool number = d.m_kind == additiv::ParamKindE::FLOAT || d.m_kind == additiv::ParamKindE::INT;
        c.push_back( { juce::String( d.m_name ), where[static_cast<size_t>( id )], "Knob", number,
                       [this, id]( const juce::String &value )
                       {
                           if ( value.isNotEmpty() )
                           {
                               m_history.begin( additiv::paramDesc( static_cast<ParamIdE>( id ) ).m_name, values(),
                                                matrixText(), true );
                               m_proc.setValue( id, value.getFloatValue() );
                               endStep();
                           }
                           revealParam( id );
                       } } );
    }
    // The player's presets, then the bank's.
    for ( size_t i = 0; i < m_proc.userPresets().size(); ++i )
        c.push_back( { m_proc.userPresets()[i].m_name, "your preset", "Yours", false, [this, i]( const juce::String & )
                       {
                           m_history.begin( "Preset", values(), matrixText(), true );
                           m_proc.chooseUserPreset( static_cast<int>( i ) );
                           endStep();
                       } } );
    for ( int i = 0; i < additiv::numPresets(); ++i )
        c.push_back( { juce::String( additiv::preset( i ).m_name ),
                       juce::String( additiv::PresetGroupNames[additiv::preset( i ).m_group] ), "Preset", false,
                       [this, i]( const juce::String & ) { loadPreset( i ); } } );
    return c;
}

void AdditivEditor::toggleFullScreen()
{
    if ( !standalone() ) return;
    auto &desk = juce::Desktop::getInstance();
    desk.setKioskModeComponent( desk.getKioskModeComponent() == nullptr ? getTopLevelComponent() : nullptr, false );
}

void AdditivEditor::showHelp( bool on )
{
    if ( on && m_helpView == nullptr )
    {
        m_helpView = std::make_unique<frame::HelpView>(
            juce::String::fromUTF8( AdditivData::chapters_txt, AdditivData::chapters_txtSize ), additivui::skin() );
        m_helpView->m_onClose = [this] { showHelp( false ); };
        m_helpView->m_extraTopics = [this]
        {
            std::vector<std::pair<juce::String, juce::String>> t;
            const int                                          i = m_tabs.getCurrentTabIndex();
            if ( i >= 0 && i < static_cast<int>( m_describe.size() ) )
                t.emplace_back( "This tab: " + m_tabs.getTabNames()[i], m_describe[static_cast<size_t>( i )]() );
            t.emplace_back( "Keys", "Shift+Esc\tpanic: everything silent at once (Play, a key or a preset wakes it)\n" +
                                        frame::keysText() );
            t.emplace_back(
                "Headset (Meta Quest)",
                frame::headsetGrammar( "Step", "Brain 2 in or out" ) +
                    "\n\nThe left hand's height is the brightness (Macro 2), the right hand's the motion (Macro 1); both hands pinched: the next preset.\n\n" +
                    m_proc.headset().statusText() );
            return t;
        };
        addChildComponent( *m_helpView );
    }
    if ( m_helpView == nullptr ) return;
    m_help.setToggleState( on, juce::dontSendNotification );
    if ( on ) m_helpView->refresh();
    m_helpView->setVisible( on );
    resized();
    if ( on )
        m_helpView->grabKeyboardFocus();
    else
        grabKeyboardFocus();
}

void AdditivEditor::loadPreset( int index )
{
    m_history.begin( "Preset", values(), matrixText(), true );
    m_proc.choosePreset( index );
    endStep();
}

void AdditivEditor::showSaveMenu()
{
    juce::PopupMenu    m;
    const juce::String own = m_proc.currentUserPreset();
    m.addItem( own.isNotEmpty() ? "Save \"" + own + "\"  (Ctrl+S)" : juce::String( "Save  (Ctrl+S)" ),
               [this] { quickSave(); } );
    m.addItem( "Save as ...", [this] { saveAs(); } );
    m.addSeparator();
    m.addItem( "Back to the preset", m_proc.modified(), false,
               [this]
               {
                   m_history.begin( "Back to the preset", values(), matrixText(), true );
                   m_proc.revert();
                   endStep();
               } );
    m.addItem( "Open your presets' folder",
               []
               {
                   AdditivProcessor::presetFolder().createDirectory();
                   AdditivProcessor::presetFolder().startAsProcess();
               } );
    m.showMenuAsync( juce::PopupMenu::Options().withTargetComponent( &m_save ) );
}

void AdditivEditor::quickSave()
{
    const juce::String own = m_proc.currentUserPreset();
    if ( own.isEmpty() )
    {
        saveAs();
        return;
    }
    juce::String why;
    if ( !m_proc.saveUserPreset( own, why ) )
        juce::AlertWindow::showMessageBoxAsync( juce::MessageBoxIconType::WarningIcon, "Save", "Not saved: " + why );
}

void AdditivEditor::saveAs()
{
    const int          cp = m_proc.currentPreset();
    const juce::String suggestion = m_proc.currentUserPreset().isNotEmpty() ? m_proc.currentUserPreset() + " 2"
                                    : cp >= 0 ? juce::String( "My " ) + additiv::preset( cp ).m_name
                                              : juce::String( "My Sound" );
    m_askName = std::make_unique<juce::AlertWindow>(
        "Save as your own preset",
        "Its name (in Documents/Empyrean/Presets; journeys find it by it):", juce::MessageBoxIconType::NoIcon, this );
    m_askName->addTextEditor( "name", suggestion );
    m_askName->addButton( "Save", 1, juce::KeyPress( juce::KeyPress::returnKey ) );
    m_askName->addButton( "Cancel", 0, juce::KeyPress( juce::KeyPress::escapeKey ) );
    m_askName->enterModalState( true,
                                juce::ModalCallbackFunction::create(
                                    [this]( int result )
                                    {
                                        const juce::String name = m_askName != nullptr
                                                                      ? m_askName->getTextEditorContents( "name" )
                                                                      : juce::String();
                                        m_askName.reset();
                                        if ( result != 1 ) return;
                                        juce::String why;
                                        if ( !m_proc.saveUserPreset( name, why ) )
                                            juce::AlertWindow::showMessageBoxAsync(
                                                juce::MessageBoxIconType::WarningIcon, "Save", "Not saved: " + why );
                                    } ),
                                false );
}

void AdditivEditor::showPresets()
{
    juce::PopupMenu bank;
    const int       current = m_proc.currentPreset();
    m_proc.refreshUserPresets();
    if ( !m_proc.userPresets().empty() )
    {   // the player's own first
        bank.addSectionHeader( "Yours" );
        juce::PopupMenu yours;
        for ( size_t i = 0; i < m_proc.userPresets().size(); ++i )
            yours.addItem( 100000 + static_cast<int>( i ) + 1, m_proc.userPresets()[i].m_name, true,
                           m_proc.userPresets()[i].m_name == m_proc.currentUserPreset() );
        bank.addSubMenu( "Your presets", yours, true, nullptr, m_proc.currentUserPreset().isNotEmpty() );
    }
    for ( int g = 0; g < additiv::NumPresetGroups; ++g )
    {
        if ( g == 0 ) bank.addSectionHeader( "Sounds" );
        if ( g == additiv::NumSoundGroups ) bank.addSectionHeader( "Living Systems" );
        if ( g == additiv::FirstSleepGroup ) bank.addSectionHeader( "Sleep Concerts" );
        if ( g == additiv::FirstVisionGroup ) bank.addSectionHeader( "Visions" );
        if ( g == additiv::FirstSwarmGroup ) bank.addSectionHeader( "Swarms & Currents" );
        if ( g == additiv::FirstHallGroup ) bank.addSectionHeader( "Halls & Orbits" );
        if ( g == additiv::FirstLivesGroup ) bank.addSectionHeader( "Harmonic Lives" );
        if ( g == additiv::FirstDreamGroup ) bank.addSectionHeader( "Dreams & Phantoms" );
        if ( g == additiv::FirstWeatherGroup ) bank.addSectionHeader( "Weather & Growth" );
        if ( g == additiv::FirstRoomsGroup ) bank.addSectionHeader( "Rooms & Topology" );
        if ( g == additiv::FirstNightGroup ) bank.addSectionHeader( "Night & Illusions" );
        if ( g == additiv::FirstChorusGroup ) bank.addSectionHeader( "Chorus & Mirrors" );
        if ( g == additiv::FirstFloorGroup ) bank.addSectionHeader( "Deep Floors" );
        if ( g == additiv::FirstSpaceGroup ) bank.addSectionHeader( "Stars & Gravity" );
        if ( g == additiv::FirstLightGroup ) bank.addSectionHeader( "Light & Depth" );
        if ( g == additiv::FirstVoiceGroup ) bank.addSectionHeader( "Plasma & Voice" );
        if ( g == additiv::FirstWorldGroup ) bank.addSectionHeader( "Worlds & Moons" );
        if ( g == additiv::FirstVoyageGroup ) bank.addSectionHeader( "Ships & Voyages" );
        if ( g == additiv::FirstDeepTimeGroup ) bank.addSectionHeader( "Deep Time" );
        juce::PopupMenu group;
        for ( int i = 0; i < 64; ++i )
        {
            const int index = additiv::presetAt( g, i );
            if ( index < 0 ) break;
            group.addItem( index + 1, additiv::preset( index ).m_name, true, index == current );
        }
        bank.addSubMenu( additiv::PresetGroupNames[g], group, true, nullptr,
                         current >= 0 && additiv::preset( current ).m_group == g );
    }
    bank.showMenuAsync( juce::PopupMenu::Options().withTargetComponent( &m_presetName ),
                        [this]( int id )
                        {
                            if ( id > 100000 )
                            {
                                m_history.begin( "Preset", values(), matrixText(), true );
                                m_proc.chooseUserPreset( id - 100001 );
                                endStep();
                            }
                            else if ( id > 0 )
                            {
                                loadPreset( id - 1 );
                            }
                        } );
}

void AdditivEditor::askPlace()
{
    double lat = 0.0, lon = 0.0;
    m_proc.engine().location( lat, lon );
    auto *w = new juce::AlertWindow( "Night arc", "Where the sun is read: degrees, north and east positive.",
                                     juce::MessageBoxIconType::NoIcon, this );
    w->addTextEditor( "lat", juce::String( lat, 4 ), "Latitude" );
    w->addTextEditor( "lon", juce::String( lon, 4 ), "Longitude" );
    w->addButton( "Keep", 1, juce::KeyPress( juce::KeyPress::returnKey ) );
    w->addButton( "Cancel", 0, juce::KeyPress( juce::KeyPress::escapeKey ) );
    w->enterModalState( true,
                        juce::ModalCallbackFunction::create(
                            [this, w]( int result )
                            {
                                if ( result == 1 )
                                    m_proc.setPlace( w->getTextEditorContents( "lat" ).getDoubleValue(),
                                                     w->getTextEditorContents( "lon" ).getDoubleValue() );
                            } ),
                        true );
}

void AdditivEditor::showSettings()
{
    frame::SettingsMenu m;
    m.m_app = App;
    m.m_version = JucePlugin_VersionString;
    m.m_canFullScreen = [this] { return standalone(); };
    m.m_isFullScreen = [] { return juce::Desktop::getInstance().getKioskModeComponent() != nullptr; };
    m.m_toggleFullScreen = [this] { toggleFullScreen(); };
    m.m_setWindowScale = [this]( float k )
    {
        if ( juce::Desktop::getInstance().getKioskModeComponent() == nullptr )
            setSize( juce::roundToInt( 1280.0f * k ), juce::roundToInt( 860.0f * k ) );
    };
    m.m_headsetStatus = [this] { return m_proc.headset().statusText(); };
    m.m_headsetItems = [this]( juce::PopupMenu &h )
    {   // Phase 30: the head and the hands in the cloud
        h.addItem( m_proc.pose().statusText(), false, false, nullptr );
    };
    m.m_cueStatus = [this] { return m_proc.cueStatus(); };   // notes and layers for a visualiser (ScoreCues.h)
    m.m_jamStatus = [this] { return m_proc.jamStatus(); };   // the family jam: Off, Lead, Follow
    m.m_jamHear = true;                                      // and "Hear leader" (plan E3)
    m.m_keys = frame::NightDesk::keysText() + frame::keysText();
    m.m_moreItems = [this]( juce::PopupMenu &menu )
    {
        m_proc.desk().fillMenu( menu );   // the sleep timer, the night's curve, quiet listening, the tape, the list
        if ( standalone() )
        {   // a failed card is dead for this process: only a new one plays again (Relaunch.h)
            const bool on = frame::Settings::of( App ).value( "relaunch", "1" ).getIntValue() != 0;
            menu.addItem( "Start again by itself when the graphics card fails", true, on,
                          [on] { frame::Settings::of( App ).setValue( "relaunch", on ? "0" : "1" ); } );
        }
        juce::PopupMenu zoom;   // the controls larger, beside the window's size
        for ( int pct : { 100, 115, 125, 150 } )
            zoom.addItem( juce::String( pct ) + " %", true, juce::roundToInt( m_zoom * 100.0f ) == pct,
                          [this, pct] { setZoom( static_cast<float>( pct ) / 100.0f ); } );
        menu.addSubMenu( "Zoom", zoom );
        menu.addItem( "Night mode", true, m_night, [this] { setNight( !m_night ); } );
        {   // Phase 30: where the night arc reads the sun
            juce::PopupMenu place;
            double          lat = 0.0, lon = 0.0;
            m_proc.engine().location( lat, lon );
            float       sun = 0.0f;
            const float night = m_proc.engine().nightNow( sun );
            place.addItem( juce::String( std::fabs( lat ), 2 ) + ( lat >= 0.0 ? " N, " : " S, " ) +
                               juce::String( std::fabs( lon ), 2 ) + ( lon >= 0.0 ? " E" : " W" ) + ": the sun at " +
                               juce::String( sun, 0 ) + " degrees, night " + juce::String( night, 2 ),
                           false, false, nullptr );
            place.addItem( "Set the place...", [this] { askPlace(); } );
            place.addItem( "From the time zone", [this] { m_proc.placeFromTimeZone(); } );
            menu.addSubMenu( "Night arc", place );
        }
        menu.addItem( "The first steps (tour)", [this] { startTour(); } );
    };
    m.m_about = [this]
    {
        return juce::String( "The additive ambient synth: 20,000 partials per voice on the GPU, after Noctuary.\n" ) +
               ( m_proc.engine().prepared() ? m_proc.engine().deviceName() : juce::String( "GPU engine not running" ) );
    };
    m.show( m_settings );
}

/**
 * @file NearView.cpp
 * @brief The Near page (NearView.h).
 * @author Rene Weller
 */
#include "NearView.h"
#include "Theme.h"
#include "additiv/NearLayer.h"
#include "additiv/Presets.h"

using additiv::ParamIdE;
using F = frame::FamilyE;   ///< the boxes' families (their colours), short

NearPage::NearPage( AdditivProcessor &proc, const frame::ControlActions &actions, frame::LiveRings *live )
    : m_proc( proc ),
      m_params( proc, actions,
                { { "Near Events",
                    F::MOTION,
                    { ParamIdE::FORE_LEVEL, ParamIdE::FORE_KIND, ParamIdE::FORE_RATE, ParamIdE::FORE_LENGTH,
                      ParamIdE::FORE_PITCH, ParamIdE::FORE_CHANCE, ParamIdE::FORE_CLUSTER, ParamIdE::FORE_GAIN },
                    { ParamIdE::FORE_LEVEL } },
                  { "Auto", F::MOTION, { ParamIdE::FORE_AUTO, ParamIdE::FORE_NIGHT, ParamIdE::FORE_HOLD } },
                  { "Place",
                    F::SPACE,
                    { ParamIdE::FORE_DISTANCE, ParamIdE::FORE_APPROACH, ParamIdE::FORE_SPREAD, ParamIdE::FORE_PROXIMITY,
                      ParamIdE::FORE_DRY, ParamIdE::FORE_DELAY2, ParamIdE::FORE_COSMOS } },
                  { "Sequence",
                    F::MOTION,
                    { ParamIdE::FORE_STEPS, ParamIdE::FORE_STEP, ParamIdE::FORE_STEP_SYNC, ParamIdE::FORE_MUTATION,
                      ParamIdE::FORE_SCATTER, ParamIdE::FORE_BLOOM, ParamIdE::FORE_GLIDE } } },
                live )
{
    for ( int i = 0; i < additiv::numNearPresets(); ++i )
    {   // a Clip preset plays a recording: shown, not yet playable (the recordings come in a later step)
        const bool clip = !additiv::nearPresetPlayable( i );   // its recording is not installed here
        m_box.addItem( juce::String( additiv::nearPresetName( i ) ) + ( clip ? "  (recording)" : "" ), i + 1 );
        if ( clip ) m_box.setItemEnabled( i + 1, false );
    }
    m_box.setTextWhenNothingSelected( "Near preset" );
    m_box.setTooltip( "Noctuary's near presets. Choosing one switches Auto off and keeps it." );
    m_box.onChange = [this]
    {
        const int id = m_box.getSelectedId();
        if ( id > 0 && id - 1 != m_proc.nearPreset() ) m_proc.applyNearPreset( id - 1 );
        m_shown = NotShown;   // whatever plays now is what the box shows next
    };
    addAndMakeVisible( m_box );
    addAndMakeVisible( m_params );
    m_autoWas = m_proc.value( static_cast<int>( ParamIdE::FORE_AUTO ) ) >= 0.5f;
    startTimerHz( 4 );
}

int NearPage::heightFor( int w ) const
{
    return HeaderHeight + m_params.heightFor( w );
}

void NearPage::resized()
{
    m_box.setBounds( 14, 10, std::min( 300, getWidth() / 3 ), 24 );
    m_params.setBounds( 0, HeaderHeight, getWidth(), std::max( 0, getHeight() - HeaderHeight ) );
}

void NearPage::paint( juce::Graphics &g )
{
    g.setColour( additivui::skin().m_dim );
    g.setFont( juce::FontOptions( 13.0f ) );
    const int x = m_box.getRight() + 14;
    g.drawText( m_line, x, 10, std::max( 0, getWidth() - x - 14 ), 24, juce::Justification::centredLeft, true );
}

juce::String NearPage::statusLine() const
{
    const int    k = m_proc.nearPreset();
    const bool   on = m_proc.value( static_cast<int>( ParamIdE::FORE_LEVEL ) ) > 0.0f;
    juce::String s;
    if ( k > 0 && m_proc.nearFromAuto() )
    {
        const int   p = m_proc.currentPreset();
        const char *pack = p >= 0 ? additiv::nearGroupPack( additiv::preset( p ).m_group ) : nullptr;
        s << "Auto: " << additiv::nearPresetName( k )
          << ( pack != nullptr ? " (" + juce::String( pack ) + "'s table)" : "" );
    }
    else if ( k == 0 && m_proc.nearFromAuto() )
        s << "Auto: no foreground for this preset";
    else if ( k > 0 )
        s << "By hand: " << additiv::nearPresetName( k );
    else
        s << ( on ? "Near events on" : "Near events off" );
    const int events = m_proc.engine().nearEvents(), sounding = m_proc.engine().nearSounding(),
              clips = m_proc.engine().nearClips();
    if ( clips > 0 ) s << ", " << clips << ( clips == 1 ? " recording" : " recordings" );
    s << "   |   " << events << ( events == 1 ? " event" : " events" ) << " so far";
    if ( sounding > 0 ) s << ", " << sounding << " voice" << ( sounding == 1 ? "" : "s" ) << " sounding";
    return s;
}

void NearPage::timerCallback()
{
    const bool autoOn = m_proc.value( static_cast<int>( ParamIdE::FORE_AUTO ) ) >= 0.5f;
    if ( autoOn && !m_autoWas && m_proc.currentPreset() >= 0 )
        m_proc.applyNearAuto( m_proc.currentPreset() );   // Auto switched on: the draw for the preset that plays
    m_autoWas = autoOn;
    // Only what has changed is shown: a box tells of a choice one message after it was made, and a timer that ran in
    // between set it back to what was still playing, so the choice was lost (01.01.2027, found in Noctuary).
    if ( const int k = m_proc.nearPreset(); k != m_shown )
    {
        m_shown = k;
        m_box.setSelectedId( k >= 0 ? k + 1 : 0, juce::dontSendNotification );
    }
    const juce::String line = statusLine();
    if ( line != m_line )
    {
        m_line = line;
        repaint( 0, 0, getWidth(), HeaderHeight );
    }
}

juce::String NearPage::describe() const
{
    juce::String s;
    s << "Near: Noctuary's near layer -- its scheduler, its voice and its bank of 512 near presets, exactly as "
         "Noctuary plays them. The box chooses a near preset by hand (Auto off); with Auto on, every factory preset "
         "brings the foreground its group's artist table gives it. "
      << statusLine() << ".\n";
    return s + m_params.describe();
}

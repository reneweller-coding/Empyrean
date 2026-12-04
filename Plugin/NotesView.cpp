/**
 * @file NotesView.cpp
 * @brief The notes as they happen (NotesView.h).
 * @author Rene Weller
 */
#include "NotesView.h"

#include "Theme.h"

#include <algorithm>

namespace
{

/**
 * @brief A sound's colour, as the Cast page draws its places: home in the conductor's family, the guests in three
 *        others.
 * @param[in] k  0 home, 1 .. 3 a guest
 * @return the colour
 */
juce::Colour soundColour( int k )
{
    const frame::Skin &skin = additivui::skin();
    switch ( k )
    {
    case 0: return skin.family( frame::FamilyE::MOTION );
    case 1: return skin.family( frame::FamilyE::SOURCE );
    case 2: return skin.family( frame::FamilyE::FILTER );
    default: return skin.family( frame::FamilyE::ENVELOPE );
    }
}

/**
 * @brief A note's name as the panel writes it.
 * @param[in] n  MIDI
 * @return "C4", "F#3" ...
 */
juce::String noteName( int n )
{
    return juce::MidiMessage::getMidiNoteName( n, true, true, 4 );
}

}   // namespace

NotesView::NotesView( AdditivProcessor &proc, WhoE who ) : m_proc( proc ), m_who( who )
{
    setInterceptsMouseClicks( false, false );
    for ( auto &c : m_hist ) c.fill( 0 );
    startTimerHz( 15 );
}

void NotesView::timerCallback()
{
    if ( !isShowing() ) return;
    auto &col = m_hist[static_cast<size_t>( m_head )];
    col.fill( 0 );
    if ( m_who == WhoE::ALL )   // every voice that sounds a key: played, the conductors' (home's sound until told)
        for ( int i = 0; i < additiv::MaxViewVoices; ++i )
        {
            const additiv::VoiceView v = m_proc.engine().voiceView( i );
            if ( v.m_note >= 0 && v.m_note < 128 && v.m_hz > 0.0f && v.m_gain > 0.02f && v.m_source != 3 )
                col[static_cast<size_t>( v.m_note )] = 1;
        }
    // the conductors' notes in the colour of the sound each plays (the cast)
    const additiv::CastPicture pic = m_proc.engine().castPicture();
    for ( int i = 0; i < pic.m_count && i < additiv::CastPicture::MaxNotes; ++i )
        if ( ( m_who == WhoE::ALL || pic.m_source[i] == 2 ) && pic.m_note[i] >= 0 && pic.m_note[i] < 128 )
            col[static_cast<size_t>( pic.m_note[i] )] = static_cast<std::uint8_t>( 1 + std::clamp( pic.m_sound[i], 0, 3 ) );
    for ( int n = 0; n < 128; ++n )
        if ( col[static_cast<size_t>( n )] != 0 )
        {
            m_lo = std::min( m_lo, n - 2 );
            m_hi = std::max( m_hi, n + 2 );
        }
    m_head = ( m_head + 1 ) % Cols;
    repaint();
}

void NotesView::paint( juce::Graphics &g )
{
    const frame::Skin &skin = additivui::skin();
    const auto         r = getLocalBounds().toFloat();
    g.setColour( skin.m_group.withAlpha( 0.92f ) );
    g.fillRoundedRectangle( r, skin.m_radius );
    g.setColour( skin.m_edge );
    g.drawRoundedRectangle( r.reduced( 0.5f ), skin.m_radius, 1.0f );
    g.setFont( juce::FontOptions( 13.0f, juce::Font::bold ) );
    g.setColour( skin.family( frame::FamilyE::MOTION ) );
    g.drawText( m_who == WhoE::SECOND ? "Brain 2: the second conductor's notes" : "Notes: what sounds, by its sound",
                juce::roundToInt( r.getX() ) + 18, juce::roundToInt( r.getY() ) + 4, getWidth() - 30, 20,
                juce::Justification::centredLeft );
    {   // the colours' key: home and the three guests (who they are: the Cast page)
        g.setFont( juce::FontOptions( 11.0f ) );
        float                    kx = r.getRight() - 4.0f * 62.0f - 10.0f;
        const float              ky = r.getY() + 8.0f;
        static const char *const Key[4] = { "home", "guest 1", "guest 2", "guest 3" };
        for ( int k = 0; k < 4; ++k )
        {
            g.setColour( soundColour( k ) );
            g.fillRect( kx, ky + 4.0f, 8.0f, 5.0f );
            g.setColour( skin.m_dim );
            g.drawText( Key[k], juce::roundToInt( kx + 11.0f ), juce::roundToInt( ky ), 48, 13,
                        juce::Justification::centredLeft );
            kx += 62.0f;
        }
    }
    const auto  plot = r.reduced( 14.0f, 8.0f ).withTrimmedTop( 22.0f ).withTrimmedRight( 34.0f );
    const int   span = std::max( 12, m_hi - m_lo );
    const float rowH = plot.getHeight() / static_cast<float>( span );
    const float colW = plot.getWidth() / static_cast<float>( Cols );
    auto        rowY = [&]( int n ) { return plot.getBottom() - ( static_cast<float>( n - m_lo ) + 0.5f ) * rowH; };
    // octave lines, faint, so the register can be read; a C named at its line
    g.setFont( juce::FontOptions( 10.0f ) );
    for ( int n = ( m_lo / 12 + 1 ) * 12; n < m_lo + span; n += 12 )
    {
        const float y = plot.getBottom() - static_cast<float>( n - m_lo ) * rowH;
        g.setColour( skin.m_faint.withAlpha( 0.5f ) );
        g.drawHorizontalLine( juce::roundToInt( y ), plot.getX(), plot.getRight() );
        g.setColour( skin.m_dim.withAlpha( 0.7f ) );
        g.drawText( noteName( n ), juce::roundToInt( plot.getX() ) + 2, juce::roundToInt( y ) - 12, 30, 11,
                    juce::Justification::centredLeft );
    }
    // the roll: the newest column at the right; a held note becomes a bar
    for ( int k = 0; k < Cols; ++k )
    {
        const auto &col = m_hist[static_cast<size_t>( ( m_head + k ) % Cols )];
        const float x = plot.getX() + static_cast<float>( k ) * colW;
        const float age = static_cast<float>( k ) / static_cast<float>( Cols );
        for ( int n = std::max( 0, m_lo ); n < std::min( 128, m_lo + span ); ++n )
            if ( const int s = col[static_cast<size_t>( n )]; s != 0 )
            {
                g.setColour( soundColour( s - 1 ).withAlpha( 0.25f + 0.7f * age ) );
                g.fillRect( x, plot.getBottom() - static_cast<float>( n - m_lo + 1 ) * rowH + rowH * 0.15f, colW + 0.6f,
                            rowH * 0.7f );
            }
    }
    // Every bar named where it begins (when it is long enough to read as a bar), on a small card so it reads over its
    // neighbours; a name that would cover another is left out. The notes sounding now named at the right edge first.
    const juce::Font font( juce::FontOptions( 10.0f ) );
    g.setFont( font );
    std::vector<juce::Rectangle<float>> taken;
    const auto &newest = m_hist[static_cast<size_t>( ( m_head + Cols - 1 ) % Cols )];
    float       lastY = 1.0e9f;
    for ( int n = std::max( 0, m_lo ); n < std::min( 128, m_lo + span ); ++n )
        if ( const int s = newest[static_cast<size_t>( n )]; s != 0 )
        {
            const float y = std::min( rowY( n ), lastY - 11.0f );   // upwards: no two on one line
            lastY = y;
            const juce::Rectangle<float> box( plot.getRight() + 4.0f, y - 5.5f, 30.0f, 11.0f );
            taken.push_back( box );
            g.setColour( soundColour( s - 1 ).brighter( 0.2f ) );
            g.drawText( noteName( n ), box, juce::Justification::centredLeft, false );
        }
    for ( int n = std::max( 0, m_lo ); n < std::min( 128, m_lo + span ); ++n )
    {
        int start = -1;
        for ( int k = 0; k <= Cols; ++k )
        {
            const int s = k < Cols ? m_hist[static_cast<size_t>( ( m_head + k ) % Cols )][static_cast<size_t>( n )] : 0;
            if ( s != 0 && start < 0 ) start = k;
            if ( s != 0 || start < 0 ) continue;
            if ( static_cast<float>( k - start ) * colW >= 24.0f )
            {
                const juce::String           name = noteName( n );
                const float                  tw = static_cast<float>( juce::GlyphArrangement::getStringWidthInt( font, name ) ) + 6.0f;
                const juce::Rectangle<float> box( plot.getX() + static_cast<float>( start ) * colW + 2.0f, rowY( n ) - 6.0f, tw,
                                                  12.0f );
                bool free = box.getRight() < plot.getRight();
                for ( const auto &t : taken ) free = free && !t.intersects( box );
                if ( free )
                {
                    taken.push_back( box );
                    const int   was = m_hist[static_cast<size_t>( ( m_head + start ) % Cols )][static_cast<size_t>( n )];
                    const float age = static_cast<float>( start ) / static_cast<float>( Cols );
                    g.setColour( skin.m_panel.withAlpha( 0.85f ) );
                    g.fillRoundedRectangle( box, 2.5f );
                    g.setColour( soundColour( was - 1 ).brighter( 0.3f ).withAlpha( 0.45f + 0.55f * age ) );
                    g.drawText( name, box, juce::Justification::centred, false );
                }
            }
            start = -1;
        }
    }
}

juce::String NotesView::describe() const
{
    return m_who == WhoE::SECOND
               ? "The second conductor's notes as they happen, scrolling left: a bar a note, its name where it begins, "
                 "the notes sounding now named at the right edge.\n"
               : "Every note as it happens, scrolling left: a bar a note in the colour of the sound it plays (home, "
                 "guest 1 .. 3, the Cast page), its name where it begins, the notes sounding now named at the right "
                 "edge.\n";
}

NotesPage::NotesPage( AdditivProcessor &proc, const frame::ControlActions &actions,
                      std::vector<ParamPage::Group> groups, const std::vector<NotesView::WhoE> &rolls,
                      frame::LiveRings *live )
    : m_params( proc, actions, std::move( groups ), live )
{
    addAndMakeVisible( m_params );
    for ( NotesView::WhoE w : rolls )
    {
        m_rolls.push_back( std::make_unique<NotesView>( proc, w ) );
        addAndMakeVisible( *m_rolls.back() );
    }
}

void NotesPage::resized()
{
    const int top = m_params.heightFor( getWidth() );
    m_params.setBounds( 0, 0, getWidth(), top );
    const int n = std::max<int>( 1, static_cast<int>( m_rolls.size() ) );
    const int h = std::max( RollMin, getHeight() - 10 - top ), w = ( getWidth() - 20 - ( n - 1 ) * 10 ) / n;
    for ( int i = 0; i < static_cast<int>( m_rolls.size() ); ++i )
        m_rolls[static_cast<size_t>( i )]->setBounds( 10 + i * ( w + 10 ), top, w, h );
}

juce::String NotesPage::describe() const
{
    juce::String out = m_params.describe();
    for ( const auto &r : m_rolls ) out << r->describe();
    return out;
}

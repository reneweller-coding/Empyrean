/**
 * @file CastView.cpp
 * @brief The Cast page and its picture (CastView.h).
 * @author Rene Weller
 */
#include "CastView.h"

#include "Theme.h"
#include "additiv/Presets.h"

#include <algorithm>
#include <cmath>

using additiv::ParamIdE;

namespace
{

constexpr int     ViewMin = 270;   ///< the picture's least height
constexpr int     LowNote = 24;    ///< the keyboard drawn: C1 ..
constexpr int     HighNote = 96;   ///< .. C7
const char *const Grades[4] = { "still", "field", "pendulum", "loop" };   ///< ClusterBrain's PieceStill .. PieceLoop

/**
 * @brief A place's colour: home in the conductor's family, the guests in three others.
 * @param[in] k  0 home, 1 .. 3 a guest
 * @return the colour
 */
juce::Colour seatColour( int k )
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
 * @brief A place's name as the picture writes it.
 * @param[in] k  0 home, 1 .. 3 a guest
 * @return "Home", "Guest 1" ...
 */
juce::String seatName( int k )
{
    return k <= 0 ? juce::String( "Home" ) : "Guest " + juce::String( k );
}

}   // namespace

CastView::CastView( AdditivProcessor &proc ) : m_proc( proc )
{
    read();
    startTimerHz( 15 );
}

void CastView::timerCallback()
{
    if ( !isShowing() ) return;
    read();
    repaint();
}

void CastView::read()
{
    m_pic = m_proc.engine().castPicture();
    auto nameOf = []( int i )
    { return i >= 0 && i < additiv::numPresets() ? juce::String( additiv::preset( i ).m_name ) : juce::String(); };
    const int home = m_proc.currentPreset();
    m_names[0] = home >= 0 ? nameOf( home ) : juce::String( "your own preset" );
    for ( int k = 1; k < 4; ++k ) m_names[static_cast<size_t>( k )] = nameOf( m_pic.m_preset[k] );
    // the form as the piece unfolds: a point whenever the phase has moved on
    if ( m_pic.m_piece != m_formPiece )
    {
        m_formPiece = m_pic.m_piece;
        m_form.clear();
    }
    if ( m_pic.m_grade >= 0 && ( m_form.empty() || m_pic.m_phase > m_form.back().x + 0.002f ) )
        m_form.push_back( { m_pic.m_phase, m_pic.m_arc } );
    if ( m_form.size() > 1200 ) m_form.erase( m_form.begin(), m_form.begin() + 600 );
}

void CastView::paint( juce::Graphics &g )
{
    const frame::Skin &skin = additivui::skin();
    const auto         b = getLocalBounds().toFloat();
    g.setColour( skin.m_group.withAlpha( 0.92f ) );
    g.fillRoundedRectangle( b, skin.m_radius );
    g.setColour( skin.m_edge );
    g.drawRoundedRectangle( b.reduced( 0.5f ), skin.m_radius, 1.0f );
    auto inner = b.reduced( 18.0f, 6.0f );
    g.setColour( skin.family( frame::FamilyE::MOTION ) );
    g.setFont( juce::FontOptions( 13.0f, juce::Font::bold ) );
    g.drawText( "Who plays what: home and its guests, this piece's two sounds, the conductors' notes as they sound",
                inner.removeFromTop( 20.0f ), juce::Justification::centredLeft );
    inner.removeFromTop( 6.0f );

    // The places: home and the three guests, A and B of this piece outlined, how many notes each sounds.
    int sounding[4] = {};
    for ( int i = 0; i < m_pic.m_count; ++i ) ++sounding[juce::jlimit( 0, 3, m_pic.m_sound[i] )];
    auto        seats = inner.removeFromTop( 62.0f );
    const float gap = 10.0f, w = ( seats.getWidth() - 3.0f * gap ) / 4.0f;
    for ( int k = 0; k < 4; ++k )
    {
        const auto r = juce::Rectangle<float>( seats.getX() + static_cast<float>( k ) * ( w + gap ), seats.getY(), w,
                                               seats.getHeight() );
        const bool filled = k == 0 || m_pic.m_preset[k] >= 0;
        const bool isA = m_pic.m_on && m_pic.m_a == k, isB = m_pic.m_on && m_pic.m_b == k;
        const juce::Colour c = seatColour( k );
        g.setColour( c.withAlpha( filled ? 0.16f : 0.05f ) );
        g.fillRoundedRectangle( r, 6.0f );
        g.setColour( c.withAlpha( isA || isB ? 1.0f : filled ? 0.5f : 0.25f ) );
        g.drawRoundedRectangle( r.reduced( 0.5f ), 6.0f, isA || isB ? 2.0f : 1.0f );
        auto t = r.reduced( 10.0f, 5.0f );
        auto title = t.removeFromTop( 17.0f );
        g.setFont( juce::FontOptions( 12.0f, juce::Font::bold ) );
        g.setColour( c );
        g.drawText( seatName( k ), title, juce::Justification::centredLeft );
        const juce::String badge = isA && isB ? "A B" : isA ? "A" : isB ? "B" : "";
        if ( badge.isNotEmpty() ) g.drawText( badge, title, juce::Justification::centredRight );
        g.setFont( juce::FontOptions( 12.0f ) );
        g.setColour( filled ? skin.m_ink : skin.m_dim );
        g.drawText( filled ? m_names[static_cast<size_t>( k )] : juce::String( "empty" ), t.removeFromTop( 18.0f ),
                    juce::Justification::centredLeft, true );
        juce::String role = !m_pic.m_on ? ( k == 0 ? "every note" : "Cast is off" )
                            : isA && isB ? "both conductors"
                            : isA        ? "conductor 1, low notes"
                            : isB        ? "conductor 2, high notes"
                            : filled     ? "rests this piece"
                                         : "";
        if ( m_pic.m_waiting[k] ) role = "a new guest waits";
        if ( sounding[k] > 0 ) role << "   " << sounding[k] << ( sounding[k] == 1 ? " note" : " notes" );
        g.setFont( juce::FontOptions( 11.0f ) );
        g.setColour( skin.m_dim );
        g.drawText( role, t.removeFromTop( 16.0f ), juce::Justification::centredLeft, true );
    }

    // The piece: which one, its kind, how far through, and its form as it has unfolded.
    inner.removeFromTop( 10.0f );
    auto piece = inner.removeFromTop( 30.0f );
    g.setFont( juce::FontOptions( 12.0f ) );
    g.setColour( skin.m_ink );
    const juce::String what = m_pic.m_grade < 0 ? juce::String( "No harmonic frame, no pieces" )
                                                : "Piece " + juce::String( std::max( 1, m_pic.m_piece ) ) + ", " +
                                                      Grades[juce::jlimit( 0, 3, m_pic.m_grade )];
    g.drawText( what, piece.removeFromLeft( 170.0f ), juce::Justification::centredLeft );
    const auto bar = piece.reduced( 0.0f, 3.0f );
    g.setColour( skin.m_faint.withAlpha( 0.45f ) );
    g.fillRoundedRectangle( bar, 3.0f );
    if ( m_pic.m_grade >= 0 )
    {
        const float phase = juce::jlimit( 0.0f, 1.0f, m_pic.m_phase );
        g.setColour( seatColour( 0 ).withAlpha( 0.22f ) );
        g.fillRoundedRectangle( bar.withWidth( bar.getWidth() * phase ), 3.0f );
        juce::Path form;
        for ( const auto &pt : m_form )
        {
            const float x = bar.getX() + bar.getWidth() * juce::jlimit( 0.0f, 1.0f, pt.x ),
                        y = bar.getBottom() - 2.0f - ( bar.getHeight() - 4.0f ) * juce::jlimit( 0.0f, 1.0f, pt.y );
            if ( form.isEmpty() )
                form.startNewSubPath( x, y );
            else
                form.lineTo( x, y );
        }
        g.setColour( skin.m_ink.withAlpha( 0.8f ) );
        g.strokePath( form, juce::PathStrokeType( 1.5f ) );
        g.setColour( skin.m_ink );
        g.drawVerticalLine( juce::roundToInt( bar.getX() + bar.getWidth() * phase ), bar.getY(), bar.getBottom() );
    }

    // The notes: each conductor's note that sounds, in the row of the sound it plays, along the keyboard.
    inner.removeFromTop( 10.0f );
    const auto foot = inner.removeFromBottom( 16.0f );
    auto       lane = inner.withTrimmedBottom( 14.0f );
    const auto labels = lane.removeFromLeft( 56.0f );
    const float rowH = lane.getHeight() / 4.0f;
    auto        xOf = [&]( float note )
    { return lane.getX() + lane.getWidth() * ( note - LowNote ) / static_cast<float>( HighNote - LowNote ); };
    g.setFont( juce::FontOptions( 11.0f ) );
    for ( int k = 0; k < 4; ++k )
    {
        const float y = lane.getY() + rowH * static_cast<float>( k );
        g.setColour( seatColour( k ).withAlpha( 0.07f ) );
        g.fillRect( lane.getX(), y + 1.0f, lane.getWidth(), rowH - 2.0f );
        g.setColour( seatColour( k ) );
        g.drawText( seatName( k ), juce::Rectangle<float>( labels.getX(), y, labels.getWidth(), rowH ),
                    juce::Justification::centredLeft );
    }
    for ( int n = LowNote; n <= HighNote; n += 12 )
    {
        const float x = xOf( static_cast<float>( n ) );
        g.setColour( skin.m_faint.withAlpha( 0.7f ) );
        g.drawVerticalLine( juce::roundToInt( x ), lane.getY(), lane.getBottom() );
        g.setColour( skin.m_dim );
        g.drawText( "C" + juce::String( n / 12 - 1 ), juce::Rectangle<float>( x - 16.0f, lane.getBottom() + 1.0f, 32.0f, 13.0f ),
                    juce::Justification::centred );
    }
    for ( int i = 0; i < m_pic.m_count; ++i )
    {
        const int   k = juce::jlimit( 0, 3, m_pic.m_sound[i] );
        const float gain = juce::jlimit( 0.0f, 1.0f, m_pic.m_gain[i] );
        const float x = xOf( static_cast<float>( juce::jlimit( LowNote, HighNote, m_pic.m_note[i] ) ) ),
                    y = lane.getY() + rowH * ( static_cast<float>( k ) + 0.5f ), r = 3.0f + 5.0f * gain;
        g.setColour( seatColour( k ).withAlpha( 0.4f + 0.6f * gain ) );
        if ( m_pic.m_source[i] == 2 )
            g.drawEllipse( x - r, y - r, 2.0f * r, 2.0f * r, 2.0f );   // the second conductor: a ring
        else
            g.fillEllipse( x - r, y - r, 2.0f * r, 2.0f * r );   // the first: a dot
    }
    g.setColour( skin.m_dim );
    g.setFont( juce::FontOptions( 11.5f ) );
    const float split = m_proc.value( static_cast<int>( ParamIdE::CAST_SPLIT ) );
    const float level = m_proc.value( static_cast<int>( ParamIdE::CAST_LEVEL ) );
    g.drawText( m_pic.m_on ? "Dot: conductor 1, ring: conductor 2.   A note goes by its register " +
                                 juce::String( juce::roundToInt( 100.0f * split ) ) +
                                 " % of the time, else by its conductor.   Guests " +
                                 ( level >= 0.0f ? "+" : "" ) + juce::String( level, 1 ) + " dB"
                           : juce::String( "Cast is off: every note plays home's sound." ),
                foot, juce::Justification::centredLeft );
}

juce::String CastView::describe() const
{
    juce::String s = "The cast's picture: ";
    if ( !m_pic.m_on )
        s << "Cast is off, every note plays home's sound (" << m_names[0] << "). ";
    else
    {
        s << "home plays " << m_names[0];
        for ( int k = 1; k < 4; ++k )
            s << ", guest " << k << " "
              << ( m_names[static_cast<size_t>( k )].isEmpty() ? juce::String( "is empty" )
                                                                : m_names[static_cast<size_t>( k )] );
        s << ". This piece's sound A is " << seatName( m_pic.m_a ) << ", B " << seatName( m_pic.m_b ) << ". ";
    }
    if ( m_pic.m_grade >= 0 )
        s << "Piece " << std::max( 1, m_pic.m_piece ) << " (" << Grades[juce::jlimit( 0, 3, m_pic.m_grade )] << "), "
          << juce::roundToInt( 100.0f * m_pic.m_phase ) << " % through. ";
    s << m_pic.m_count << " of the conductors' notes sound.\n";
    return s;
}

CastPage::CastPage( AdditivProcessor &proc, const frame::ControlActions &actions, frame::LiveRings *live )
    : m_params( proc, actions,
                { { "Cast",
                    frame::FamilyE::MOTION,
                    { ParamIdE::CAST_ON, ParamIdE::CAST_PIECES, ParamIdE::CAST_SPLIT, ParamIdE::CAST_LEVEL,
                      ParamIdE::NOTE_VARY },
                    { ParamIdE::CAST_ON } },
                  { "Pieces", frame::FamilyE::MOTION,
                    { ParamIdE::PIECE_FORM, ParamIdE::PIECE_SHAPE, ParamIdE::PIECE_RESTS, ParamIdE::PIECE_HARMONY,
                      ParamIdE::BRAIN2_ANSWER, ParamIdE::BRAIN_PACE } },
                  { "Floor", frame::FamilyE::ENVELOPE, { ParamIdE::FLOOR_SPREAD } } },
                live ),
      m_view( proc )
{
    addAndMakeVisible( m_params );
    addAndMakeVisible( m_view );
}

int CastPage::heightFor( int w ) const
{
    return m_params.heightFor( w ) + ViewMin + 10;
}

void CastPage::resized()
{
    const int top = m_params.heightFor( getWidth() );
    m_params.setBounds( 0, 0, getWidth(), top );
    m_view.setBounds( 10, top, getWidth() - 20, std::max( ViewMin, getHeight() - 10 - top ) );
}

juce::String CastPage::describe() const
{
    return m_params.describe() + m_view.describe();
}

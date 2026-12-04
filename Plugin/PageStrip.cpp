/**
 * @file PageStrip.cpp
 * @brief The pages' strip (PageStrip.h).
 * @author Rene Weller
 */
#include "PageStrip.h"

#include "Theme.h"

namespace
{

constexpr int Head = 12;   ///< the headings' row
constexpr int GapIn = 2;   ///< between the pages of a section

/** @brief The strip's measures at one packing: as drawn, tighter, tightest (when it would not fit). */
struct Packing
{
    float m_font;      ///< the names' size
    int   m_pad;       ///< room round a name
    int   m_gapOut;    ///< between the sections
    float m_dotSize;   ///< a dot's size
    int   m_dotStep;   ///< a dot's place
    bool  m_oneDot;    ///< one dot a page, lit when any of its groups is awake
};

/** @brief The three packings (fifteen pages overran 1280 pixels as drawn: Phase 28/29). */
constexpr Packing Packings[3] = { { 14.0f, 20, 22, 7.0f, 9, false },
                                  { 13.5f, 14, 14, 5.0f, 6, false },
                                  { 12.5f, 10, 10, 5.0f, 6, true } };

/**
 * @brief The pages' names' font at a packing.
 * @param[in] tight  the packing
 * @return it
 */
juce::Font nameFont( int tight )
{
    return juce::Font( juce::FontOptions( Packings[tight].m_font ) );
}

}   // namespace

void PageStrip::setPages( juce::StringArray names, std::vector<Section> sections )
{
    m_names = std::move( names );
    m_sections = std::move( sections );
    m_status.assign( static_cast<size_t>( m_names.size() ), Status{} );
    m_bounds.assign( static_cast<size_t>( m_names.size() ), {} );
    resized();
}

void PageStrip::setCurrent( int page )
{
    if ( page == m_current ) return;
    m_current = page;
    repaint();
}

void PageStrip::refresh()
{
    if ( !m_statusOf ) return;
    bool changed = false;
    for ( int p = 0; p < m_names.size(); ++p )
    {
        Status  s = m_statusOf( p );
        Status &was = m_status[static_cast<size_t>( p )];
        bool    same = s.m_badge == was.m_badge && s.m_quiet == was.m_quiet && s.m_dots.size() == was.m_dots.size();
        for ( size_t k = 0; same && k < s.m_dots.size(); ++k ) same = s.m_dots[k].m_on == was.m_dots[k].m_on;
        if ( !same ) changed = true;
        was = std::move( s );
    }
    if ( changed )
    {
        resized();
        repaint();
    }
}

int PageStrip::widthOf( int page ) const
{
    return widthAt( page, m_tight );
}

int PageStrip::widthAt( int page, int tight ) const
{
    const Status  &s = m_status[static_cast<size_t>( page )];
    const Packing &k = Packings[tight];
    int            w = juce::GlyphArrangement::getStringWidthInt( nameFont( tight ), m_names[page] ) + k.m_pad;
    if ( !s.m_dots.empty() ) w += 4 + ( k.m_oneDot ? 1 : static_cast<int>( s.m_dots.size() ) ) * k.m_dotStep;
    if ( s.m_badge.isNotEmpty() )
        w += 6 +
             juce::GlyphArrangement::getStringWidthInt( juce::Font( juce::FontOptions( 10.5f, juce::Font::bold ) ),
                                                        s.m_badge ) +
             8;
    return w;
}

int PageStrip::idealWidth() const
{
    return idealWidthAt( m_tight );
}

int PageStrip::idealWidthAt( int tight ) const
{
    int w = 0;
    for ( const Section &sec : m_sections )
    {
        for ( int p : sec.m_pages ) w += widthAt( p, tight ) + GapIn;
        w += Packings[tight].m_gapOut;
    }
    return w;
}

int PageStrip::heightFor( int width ) const
{
    if ( idealWidthAt( 2 ) <= width ) return Height;
    // Sections that would cross the edge go to the next row (resized places them so).
    int rows = 1, x = 0;
    for ( const Section &sec : m_sections )
    {
        int w = 0;
        for ( int p : sec.m_pages ) w += widthAt( p, 2 ) + GapIn;
        if ( x > 0 && x + w > width )
        {
            ++rows;
            x = 0;
        }
        x += w + Packings[2].m_gapOut - GapIn;
    }
    return rows * Height;
}

void PageStrip::resized()
{
    // The loosest packing that fits.
    for ( m_tight = 0; m_tight < 2 && idealWidth() > getWidth(); ++m_tight )
    {
    }
    m_heads.clear();
    // Two rows where even the tightest packing runs past the edge (heightFor gave the room): a section that would cross
    // it begins the next row.
    const bool wrap = idealWidth() > getWidth() && getHeight() >= 2 * Height;
    int        x = 0, y = 0;
    for ( const Section &sec : m_sections )
    {
        int need = 0;
        for ( int p : sec.m_pages ) need += widthOf( p ) + GapIn;
        if ( wrap && x > 0 && x + need > getWidth() )
        {
            x = 0;
            y += Height;
        }
        const int x0 = x;
        for ( int p : sec.m_pages )
        {
            const int w = widthOf( p );
            m_bounds[static_cast<size_t>( p )] = { x, y + Head, w, Height - Head };
            x += w + GapIn;
        }
        m_heads.emplace_back( x0, y, x - GapIn - x0, Head );
        x += Packings[m_tight].m_gapOut - GapIn;
    }
}

void PageStrip::paint( juce::Graphics &g )
{
    const frame::Skin &skin = additivui::skin();
    g.setColour( skin.m_edge );
    g.fillRect( 0, getHeight() - 1, getWidth(), 1 );
    // The headings: small capitals over their pages, a hairline from the name to the section's end.
    for ( size_t i = 0; i < m_sections.size() && i < m_heads.size(); ++i )
    {
        if ( m_sections[i].m_name.isEmpty() ) continue;
        const auto         h = m_heads[i];
        const juce::Font   f( juce::FontOptions( 10.0f, juce::Font::bold ) );
        const juce::String text = m_sections[i].m_name.toUpperCase();
        const int          tw = juce::GlyphArrangement::getStringWidthInt( f, text );
        g.setColour( skin.m_dim.withAlpha( 0.8f ) );
        g.setFont( f );
        g.drawText( text, h.getX() + 8, h.getY(), tw + 2, h.getHeight(), juce::Justification::centredLeft );
        g.setColour( skin.m_edge );
        g.fillRect( h.getX() + 8 + tw + 6, h.getCentreY(), std::max( 0, h.getRight() - 8 - ( h.getX() + 8 + tw + 6 ) ),
                    1 );
    }
    for ( int p = 0; p < m_names.size(); ++p )
    {
        const auto    r = m_bounds[static_cast<size_t>( p )];
        const Status &s = m_status[static_cast<size_t>( p )];
        const bool    front = p == m_current, hover = p == m_hover;
        if ( front )
        {
            g.setColour( skin.m_panel );
            g.fillRect( r );
            g.setColour( skin.m_accent );
            g.fillRect( static_cast<float>( r.getX() ) + 6.0f, static_cast<float>( r.getBottom() ) - 2.5f,
                        static_cast<float>( r.getWidth() ) - 12.0f, 2.5f );
        }
        else if ( hover )
        {
            g.setColour( skin.m_group.withAlpha( 0.8f ) );
            g.fillRect( r );
        }
        juce::Colour text = front ? skin.m_accent : ( hover ? skin.m_ink : skin.m_dim );
        if ( s.m_quiet && !front ) text = text.withAlpha( 0.5f );
        g.setColour( text );
        const Packing &k = Packings[m_tight];
        g.setFont( nameFont( m_tight ) );
        const int nameW = juce::GlyphArrangement::getStringWidthInt( nameFont( m_tight ), m_names[p] );
        int       x = r.getX() + k.m_pad / 2;
        g.drawText( m_names[p], x, r.getY(), nameW + 2, r.getHeight() - 3, juce::Justification::centredLeft );
        x += nameW + 4;
        // The groups: lit while awake, a faint ring while resting (packed tightest: one dot, lit when any is awake).
        const float cy = static_cast<float>( r.getY() ) + static_cast<float>( r.getHeight() - 3 ) * 0.5f;
        auto        drawDot = [&]( bool on, juce::Colour colour )
        {
            const juce::Rectangle<float> dot( static_cast<float>( x ) + 1.0f, cy - k.m_dotSize * 0.5f, k.m_dotSize,
                                              k.m_dotSize );
            if ( on )
            {
                g.setColour( colour );
                g.fillEllipse( dot );
            }
            else
            {
                g.setColour( skin.m_faint );
                g.drawEllipse( dot.reduced( 0.5f ), 1.0f );
            }
            x += k.m_dotStep;
        };
        if ( k.m_oneDot && !s.m_dots.empty() )
        {
            const Dot *lit = nullptr;
            for ( const Dot &d : s.m_dots )
                if ( d.m_on && lit == nullptr ) lit = &d;
            drawDot( lit != nullptr, lit != nullptr ? lit->m_colour : skin.m_faint );
        }
        else
            for ( const Dot &d : s.m_dots ) drawDot( d.m_on, d.m_colour );
        if ( s.m_badge.isNotEmpty() )
        {
            const juce::Font             f( juce::FontOptions( 10.5f, juce::Font::bold ) );
            const int                    bw = juce::GlyphArrangement::getStringWidthInt( f, s.m_badge ) + 8;
            const juce::Rectangle<float> b( static_cast<float>( x ) + 4.0f, cy - 7.0f, static_cast<float>( bw ),
                                            14.0f );
            g.setColour( skin.m_accent.withAlpha( 0.25f ) );
            g.fillRoundedRectangle( b, 7.0f );
            g.setColour( skin.m_ink );
            g.setFont( f );
            g.drawText( s.m_badge, b, juce::Justification::centred );
        }
    }
}

int PageStrip::pageAt( juce::Point<int> p ) const
{
    for ( size_t i = 0; i < m_bounds.size(); ++i )
        if ( m_bounds[i].contains( p ) ) return static_cast<int>( i );
    return -1;
}

void PageStrip::mouseDown( const juce::MouseEvent &e )
{
    const int p = pageAt( e.getPosition() );
    if ( p >= 0 && m_onSelect ) m_onSelect( p );
}

void PageStrip::mouseMove( const juce::MouseEvent &e )
{
    const int p = pageAt( e.getPosition() );
    if ( p != m_hover )
    {
        m_hover = p;
        repaint();
    }
}

void PageStrip::mouseExit( const juce::MouseEvent & )
{
    m_hover = -1;
    repaint();
}

juce::String PageStrip::getTooltip()
{
    if ( m_hover < 0 || static_cast<size_t>( m_hover ) >= m_status.size() ) return {};
    const Status &s = m_status[static_cast<size_t>( m_hover )];
    return m_names[m_hover] + ( s.m_tip.isNotEmpty() ? ": " + s.m_tip : juce::String() );
}

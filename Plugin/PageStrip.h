/**
 * @file PageStrip.h
 * @brief The pages' strip, in place of plain tabs: the pages in sections under small headings (Sound,
 *        Harmony, Space, Modulation, Explore), and each page with what is on in it -- a dot for every
 *        group with main controls, lit in the group's colour while it is awake, faint while it rests;
 *        a count where a page counts something (the matrix's rows); the page's name dimmed while all
 *        of its groups rest. Hovering a page tells which groups are on and which are off.
 * @author Rene Weller
 */
#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>
#include <vector>

/** @brief The pages' strip (see the file comment). */
class PageStrip final : public juce::Component, public juce::SettableTooltipClient
{
public:
    static constexpr int Height = 38;   ///< the strip's height: the headings and the pages

    /** @brief One group's mark. */
    struct Dot
    {
        juce::Colour m_colour;       ///< its group's colour
        bool         m_on = false;   ///< awake
    };
    /** @brief A page's state. */
    struct Status
    {
        std::vector<Dot> m_dots;            ///< its groups with main controls
        juce::String     m_badge;           ///< a count, "" none
        bool             m_quiet = false;   ///< everything on it rests
        juce::String     m_tip;             ///< which groups are on, which off
    };
    /** @brief A section: its heading ("" none) and its pages, by their index. */
    struct Section
    {
        juce::String     m_name;    ///< the heading
        std::vector<int> m_pages;   ///< the pages
    };

    /**
     * @brief The pages and their sections.
     * @param[in] names     every page's name, by index
     * @param[in] sections  the sections, in order
     */
    void setPages( juce::StringArray names, std::vector<Section> sections );
    /** @brief A page's state, asked for on refresh(). */
    std::function<Status( int )> m_statusOf;
    /** @brief A page was clicked. */
    std::function<void( int )> m_onSelect;
    /**
     * @brief The page in front.
     * @param[in] page  its index
     */
    void setCurrent( int page );
    /** @brief Asks every page's state anew; repaints when one changed. */
    void refresh();
    /** @brief The width the strip needs. @return pixels */
    int idealWidth() const;
    /**
     * @brief The height the strip takes at @p width: one row of Height, or two when even the tightest packing would run
     *        past the edge (04.12.2026: with the family's six headings the last pages, Journeys and Map, stood outside
     *        a window of 1280 pixels -- as Journey and Map did before).
     * @param[in] width  the strip's width
     * @return pixels
     * @author Rene Weller
     */
    int heightFor( int width ) const;

    /**
     * @brief The headings, the pages, their marks.
     * @param[in,out] g  where
     */
    void paint( juce::Graphics &g ) override;
    /** @brief The pages' places. */
    void resized() override;
    /**
     * @brief Shows the page clicked.
     * @param[in] e  the click
     */
    void mouseDown( const juce::MouseEvent &e ) override;
    /**
     * @brief The page under the mouse lights up.
     * @param[in] e  the move
     */
    void mouseMove( const juce::MouseEvent &e ) override;
    /**
     * @brief Nothing lights up.
     * @param[in] e  the exit
     */
    void mouseExit( const juce::MouseEvent &e ) override;
    /** @brief The page under the mouse: its groups on and off (the info line shows it). @return the text */
    juce::String getTooltip() override;

private:
    /**
     * @brief A page's width: its name, its dots, its count.
     * @param[in] page  its index
     * @return pixels
     */
    int widthOf( int page ) const;
    /**
     * @brief A page's width at a packing (widthOf at m_tight).
     * @param[in] page   its index
     * @param[in] tight  the packing, 0 .. 2
     * @return pixels
     * @author Rene Weller
     */
    int widthAt( int page, int tight ) const;
    /**
     * @brief The width the strip needs at a packing.
     * @param[in] tight  the packing, 0 .. 2
     * @return pixels
     * @author Rene Weller
     */
    int idealWidthAt( int tight ) const;
    /**
     * @brief The page at a point.
     * @param[in] p  the point
     * @return its index, -1 none
     */
    int pageAt( juce::Point<int> p ) const;

    juce::StringArray                 m_names;         ///< the pages' names
    std::vector<Section>              m_sections;      ///< the sections
    std::vector<Status>               m_status;        ///< every page's state as last asked
    std::vector<juce::Rectangle<int>> m_bounds;        ///< every page's place
    std::vector<juce::Rectangle<int>> m_heads;         ///< every section's heading's place
    int                               m_current = 0;   ///< the page in front
    int                               m_hover = -1;    ///< the page under the mouse
    int                               m_tight =
        0;   ///< how tightly it is packed: 0 as drawn, 1 smaller dots and gaps, 2 smaller names, one dot a page
};

/**
 * @file Browser.h
 * @brief The preset browser: every preset, the player's own and the bank's, found by name, by its
 *        section and group, by what sounds in it ("rain", "Glocken": additiv/Search.h, 25.12.2026; the row then says
 *        why it was found), by the favourites' star, the "never again" mark (dimmed, kept to be found and taken
 *        back) and the recent list, and by how it was measured to
 *        sound -- darker or brighter, stiller or more moving, narrower or wider, purer or airier -- and
 *        by who plays it (the conductor, or the hands). Hold a row's play mark to listen (the sound
 *        glides there and back), double-click or Enter to take it.
 * @author Rene Weller
 */
#pragma once

#include "BankSearch.h"
#include "PluginProcessor.h"

#include <functional>
#include <string>
#include <vector>

/** @brief The preset browser (see the file comment). */
class PresetBrowser final : public juce::Component,
                            private juce::ListBoxModel,
                            private juce::TextEditor::Listener,
                            private juce::ChangeListener
{
public:
    /** @brief A preset taken from the browser: its factory index, or the player's (index into userPresets()). */
    std::function<void( int factory, int user )> m_onChoose;
    /**
     * @brief The browser of @p proc's presets.
     * @param[in,out] proc  the processor
     */
    explicit PresetBrowser( AdditivProcessor &proc );
    /** @brief Lets go of the lists. */
    ~PresetBrowser() override;
    /** @brief Opens it: the lists anew, the search focused. */
    void open();
    /** @brief Closes it (a preset listened to is let go). */
    void close();
    /** @brief A preset of the bank found by what sounds in it. */
    struct BySound
    {
        int          m_factory;   ///< its index in the bank
        juce::String m_why;       ///< what was found of it
    };
    /**
     * @brief The bank's presets that a search finds by their sound and neither by name nor by group: for the palette.
     * @param[in] text  as typed
     * @param[in] most  at most so many, taken evenly from all there are
     * @return the presets; none until the index is built (which this begins)
     */
    std::vector<BySound> bySound( const juce::String &text, int most );
    /**
     * @brief The dimmed window and the panel.
     * @param[in,out] g  the graphics context
     */
    void paint( juce::Graphics &g ) override;
    /** @brief The search, the categories, the traits, the list. */
    void resized() override;
    /**
     * @brief A click beside the panel closes it.
     * @param[in] e  the click
     */
    void mouseDown( const juce::MouseEvent &e ) override;
    /**
     * @brief Esc closes, Enter takes the chosen one.
     * @param[in] key  the key
     * @return true when used
     */
    bool keyPressed( const juce::KeyPress &key ) override;

private:
    /** @brief One preset as the browser lists it. */
    struct Entry
    {
        int          m_factory = -1;   ///< its index in the bank, or -1
        int          m_user = -1;      ///< its index in the player's, or -1
        juce::String m_name;           ///< its name
        juce::String m_group;          ///< its group ("Yours" for the player's)
        int          m_section = 0;    ///< 0 .. 5 the bank's sections, 6 the player's
        float m_traits[4] = {};        ///< brightness, motion, width, noise in spreads (the player's: unknown, nought)
        bool  m_measured = false;      ///< the traits are measured
        bool  m_hands = false;         ///< made for the hands (the conductor rests)
        std::uint64_t m_parts = 0;             ///< the player's: its sounding parts (the bank's are in the index)
    };
    /** @brief One category on the left: All, Favourites, Never again, Recent, Yours, a section or a group. */
    struct Category
    {
        juce::String m_title;       ///< as listed
        int          m_kind = 0;    ///< 0 all, 1 favourites, 2 recent, 3 yours, 4 a section, 5 a group, 6 never again
        int          m_which = 0;   ///< the section's or group's number
    };
    /** @brief A row of the list: the play mark (held: listen), the star, never again, the name, the group, the traits. */
    class Row;
    /** @brief The categories' list. */
    class Categories;
    /** @brief A range over a trait, its two ends to drag. */
    class RangeBar;

    /** @brief The entries that pass every filter, in order. */
    void filter();
    /**
     * @brief Takes a shown entry.
     * @param[in] row  its row
     */
    void choose( int row );
    /** @brief The panel's rectangle. @return pixels */
    juce::Rectangle<int> panel() const;
    /** @brief How many pass. @return rows */
    int getNumRows() override;
    /** @brief Unused: the rows are components (Row). */
    void paintListBoxItem( int, juce::Graphics &, int, int, bool ) override {}
    /**
     * @brief A row's component.
     * @param[in]     row       the row
     * @param[in]     selected  true for the chosen row
     * @param[in,out] existing  the component to reuse, or null
     * @return the row's component
     */
    juce::Component *refreshComponentForRow( int row, bool selected, juce::Component *existing ) override;
    /**
     * @brief Double-click takes it.
     * @param[in] row  the row
     */
    void listBoxItemDoubleClicked( int row, const juce::MouseEvent & ) override { choose( row ); }
    /**
     * @brief Return takes it.
     * @param[in] row  the chosen row
     */
    void returnKeyPressed( int row ) override { choose( row ); }
    /** @brief Typing filters. */
    void textEditorTextChanged( juce::TextEditor & ) override { filter(); }
    /** @brief Return in the search takes the chosen one. */
    void textEditorReturnKeyPressed( juce::TextEditor & ) override { choose( m_list.getSelectedRow() ); }
    /** @brief Esc closes. */
    void textEditorEscapeKeyPressed( juce::TextEditor & ) override { close(); }
    /** @brief The index is built: what is typed already is looked for once more. */
    void changeListenerCallback( juce::ChangeBroadcaster * ) override
    {
        if ( isVisible() && m_search.getText().trim().isNotEmpty() ) filter();
    }

    AdditivProcessor     &m_proc;           ///< whose presets
    std::vector<Entry>    m_all;            ///< every preset
    std::vector<int>      m_shown;          ///< those that pass
    std::vector<std::string> m_why;            ///< per shown one what its sound was found by, "" by name or group
    BankSearch               m_bank;           ///< the search's index
    std::vector<Category> m_categories;     ///< the categories
    int                   m_category = 0;   ///< the one chosen
    juce::TextEditor         m_search;         ///< by name, group or sound
    std::unique_ptr<Categories>
        m_categoryModel;   ///< the categories' list's model (made before the list, gone after it)
    std::unique_ptr<juce::ListBox>           m_categoryList;       ///< the categories' list
    std::array<std::unique_ptr<RangeBar>, 4> m_traits;             ///< the traits' ranges
    std::array<juce::Label, 4>               m_traitNames;         ///< their ends' names
    juce::ComboBox                           m_who;                ///< who plays: anyone, the conductor, the hands
    juce::TextButton                         m_take{ "Take" };     ///< takes the chosen one
    juce::TextButton                         m_close{ "Close" };   ///< closes
    juce::Label                              m_count;              ///< how many pass
    juce::ListBox                            m_list;               ///< the presets that pass
};

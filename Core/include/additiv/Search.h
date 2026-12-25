/**
 * @file Search.h
 * @brief The search in the bank (25.12.2026): a preset is found by its name, by its group, and by what sounds in it.
 *
 * Until then a word had to stand in the name or in the group, and most of what is in the bank stood in neither:
 * chimes ring in 487 presets, eight of them say so. Now a preset is indexed once by
 * - its name and its group as they are written, and by the meaning of their words ("Meer" finds "Lunar Seas");
 * - the sounding parts its parameters switch on: the rain and the roof it falls on, the harp, the crickets, the wreck;
 * - the near events it would bring while Auto is on (nearAutoPick): their preset's name and what kind of thing it is.
 *
 * The words are those of a small vocabulary of classes, each the English and the German words for one thing; a word
 * typed that is in the vocabulary means its class and nothing else ("chor" the choirs, not the night chorus), a word
 * that is not yet one means every class with a word that begins so (from four letters on, so that three letters of a
 * name do not bring half the bank). Umlauts may be typed or not: "Flöte", "Floete".
 * What the matrix alone switches on (an LFO on a level of nought) is not looked at: a handful of presets.
 * @author Rene Weller
 */
#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

namespace additiv
{

/** @brief Where a search found a preset; the greater the better. */
enum class FoundE
{
    NOT = 0,   ///< nowhere
    EVENT,     ///< at least one word only in the near event it would bring now and then
    SOUND,     ///< at least one word only in what is switched on in it
    GROUP,     ///< every word in its name or its group, or the meaning of one ("Glocken" for the group Bells)
    NAME       ///< every word in its name
};

/** @brief The index over the bank (see the file comment); building it takes a moment (off the message thread). */
class PresetSearch
{
public:
    /** @brief One word of a search, looked up once. */
    struct Word
    {
        std::string               m_text;        ///< as typed, folded
        std::uint64_t             m_parts = 0;   ///< the sounding parts it names, a bit each
        std::vector<std::uint8_t> m_near;        ///< per near preset: whether it names it
        std::vector<std::uint8_t> m_said;        ///< per preset: whether a word of its name or its group means it
    };
    /** @brief A search, ready to be asked of every preset. */
    struct Query
    {
        std::string       m_text;    ///< the whole of it, folded; empty: everything passes
        std::vector<Word> m_words;   ///< its words
    };

    /**
     * @brief Indexes the bank.
     * @param[in] stop  asked now and then; true gives up (the index is then not whole: throw it away)
     */
    explicit PresetSearch( const std::function<bool()> &stop = {} );
    /** @brief How many presets it holds. @return the count */
    int size() const { return static_cast<int>( m_rows.size() ); }
    /**
     * @brief Looks the words of a search up.
     * @param[in] text  as typed (UTF-8)
     * @return the search
     */
    Query ask( std::string_view text ) const;
    /**
     * @brief Whether a search finds a preset of the bank.
     * @param[in]  q       the search
     * @param[in]  preset  the preset
     * @param[out] why     receives what was found of it when that is a sound ("rain, near: Night Flute"); may be null
     * @return where
     */
    FoundE find( const Query &q, int preset, std::string *why = nullptr ) const;
    /**
     * @brief Whether a search finds a preset that is not of the bank (the player's).
     * @param[in]  q      the search
     * @param[in]  name   its name, folded
     * @param[in]  parts  its sounding parts (partsOf)
     * @param[out] why    as find's
     * @return where
     */
    FoundE findOther( const Query &q, const std::string &name, std::uint64_t parts, std::string *why = nullptr ) const;
    /**
     * @brief The sounding parts a set of values switches on.
     * @param[in] values  NumParams values, in ParamIdE order
     * @return a bit each
     */
    static std::uint64_t partsOf( const float *values );
    /**
     * @brief A text as the search compares it: lower case, umlauts and accents as plain letters (ae, oe, ue, ss),
     *        everything but letters and digits a single space ("E-Bow" is "e bow").
     * @param[in] text  UTF-8
     * @return the folded text
     */
    static std::string fold( std::string_view text );

private:
    /** @brief What is known of one preset. */
    struct Row
    {
        std::string   m_name;        ///< its name, folded
        std::uint64_t m_parts = 0;   ///< its sounding parts
        std::int16_t  m_group = 0;   ///< its group
        std::int16_t  m_near = -1;   ///< the near preset it brings, -1 none
    };
    /**
     * @brief The classes of the vocabulary a word means.
     * @param[in] word  the word, folded
     * @param[in] open  a word that is no word of the vocabulary may be the beginning of one
     * @return their numbers
     */
    std::vector<int> classesOf( const std::string &word, bool open ) const;
    /**
     * @brief The classes of every word of a text (whole words only).
     * @param[in] text  folded
     * @return their numbers, some maybe twice
     */
    std::vector<int> classesOfText( const std::string &text ) const;

    std::vector<Row>                      m_rows;      ///< per preset
    std::vector<std::string>              m_groups;    ///< per group, folded
    std::vector<std::vector<std::string>> m_classes;   ///< the vocabulary: per class its words
    std::vector<std::vector<int>>         m_partIn;    ///< per sounding part its classes
    std::vector<std::vector<int>>         m_nearIn;    ///< per near preset its classes
    std::vector<std::vector<int>>         m_nameIn;    ///< per class the presets whose name means it
    std::vector<std::vector<int>>         m_groupIn;   ///< per group its classes
};

}   // namespace additiv

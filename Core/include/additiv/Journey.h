/**
 * @file Journey.h
 * @brief A journey: presets in a row, each held for a while and each glided into the next, round
 *        and round if it is meant to be endless -- a sleep concert for a whole night.
 *
 * Noctuary's (Core/include/ambient/Journey.h, 13.09.2026), the same file format and player; what
 * differs is what a step does. Noctuary crossfades two engines; here the engine glides its sound
 * from the preset that plays into the next one (Morph.h), so a step is one sound turning into
 * another, its partials moving into the new scale and its filter fading across.
 *
 * A plain text file, one preset a line, with the dwell and the glide as ranges the player draws
 * from, so the same journey never runs the same way twice and a night on it does not repeat:
 *
 * @code{.unparsed}
 *   # a comment
 *   journey Sleep Concert: Night
 *   cyclic on
 *   Velvet Dreaming  | 8:00-15:00 | 1:30-3:00
 *   Lunar Harbour    | 10:00      | 2:00
 * @endcode
 *
 * A line is \<preset\> | \<dwell\> | \<glide\>. Times are m:ss, h:mm:ss or plain seconds; a range is
 * two times with a dash between them, one time is a fixed value. (Noctuary's near=... field is
 * read and ignored: this instrument has no foreground presets.)
 *
 * Journey holds the file's content and its text form, JourneyPlayer plays it; both are
 * header-only and framework-free, so the plugin and the render tool share them. The journeys the
 * instrument comes with are compiled in (builtinJourneyText, made by Tools/presets/make_journeys.py).
 * @author Rene Weller
 */
#pragma once
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

namespace additiv
{

/**
 * @brief One line of a journey: the preset, how long it is held and how long the glide into it takes.
 *
 * Dwell and fade are ranges; JourneyPlayer draws a value from each when the step begins, so two
 * runs of the same journey differ. A single time in the file sets the two ends equal.
 */
struct JourneyStep
{
    std::string m_preset;   ///< the sound preset's name, as the bank spells it
    /** @var double m_dwellLo
     *  @brief the shortest dwell, in seconds */
    double m_dwellLo = 300.0, m_dwellHi = 600.0;   ///< seconds the preset is held (drawn between)
    /** @var double m_fadeLo
     *  @brief the shortest glide, in seconds */
    double m_fadeLo = 30.0, m_fadeHi = 90.0;   ///< seconds of the glide into it (drawn between)
};

/**
 * @brief A whole journey: its name, whether it cycles, and its steps in order -- with the text
 *        form it is read from and written to.
 *
 * A plain value: copy it, edit the steps, hand it to a JourneyPlayer. The static helpers parse
 * and print the times the file uses (m:ss, h:mm:ss or plain seconds, a range as two with a dash).
 */
struct Journey
{
    std::string              m_name;            ///< the "journey" line, "" when the file has none
    bool                     m_cyclic = true;   ///< the "cyclic" line (on, 1, true or yes); on when the file has none
    std::vector<JourneyStep> m_steps;           ///< the preset lines, in file order

    /**
     * @brief Seconds as the file writes them: m:ss, or h:mm:ss from an hour up.
     * @param[in] s  seconds, rounded to the nearest whole one
     * @return "5:00", "1:02:03" and the like
     */
    static std::string timeText( double s )
    {
        char      buf[32];
        const int t = static_cast<int>( s + 0.5 );
        if ( t >= 3600 )
            std::snprintf( buf, sizeof( buf ), "%d:%02d:%02d", t / 3600, ( t / 60 ) % 60, t % 60 );
        else
            std::snprintf( buf, sizeof( buf ), "%d:%02d", t / 60, t % 60 );
        return buf;
    }
    /**
     * @brief A range as the file writes it: one time when the ends agree, else the two with a dash.
     * @param[in] lo  the lower end in seconds
     * @param[in] hi  the upper end in seconds
     * @return timeText(lo), or timeText(lo) + "-" + timeText(hi)
     */
    static std::string rangeText( double lo, double hi )
    {
        return lo == hi ? timeText( lo ) : timeText( lo ) + "-" + timeText( hi );
    }
    /**
     * @brief m:ss, h:mm:ss or seconds; false when it is none of them.
     * @param[in]  s    the token, already trimmed
     * @param[out] out  receives the seconds it names; on failure what it holds is not to be trusted
     * @return true when the token parsed
     */
    static bool parseTime( const std::string &s, double &out )
    {
        // Up to three numbers joined by colons, each worth sixty of the next (strtod, not sscanf:
        // the same reading without the CRT's deprecation).
        const int colons = static_cast<int>( std::count( s.begin(), s.end(), ':' ) );
        if ( colons > 2 ) return false;
        const char *p = s.c_str();
        double      total = 0.0;
        for ( int part = 0; part <= colons; ++part )
        {
            char        *end = nullptr;
            const double v = std::strtod( p, &end );
            if ( end == p ) return false;
            total = total * 60.0 + v;
            p = end;
            if ( part < colons )
            {
                if ( *p != ':' ) return false;
                ++p;
            }
        }
        out = total;
        return true;
    }
    /**
     * @brief A dwell or fade field: one time, or two with a dash between them (swapped if reversed).
     * @param[in]  s   the field; trimmed here
     * @param[out] lo  receives the lower end in seconds
     * @param[out] hi  receives the upper end; equal to lo for a single time
     * @return false when either time fails to parse
     */
    static bool parseRange( std::string s, double &lo, double &hi )
    {
        s = trim( s );
        const size_t dash = s.find( '-', 1 );   // not a leading minus
        if ( dash == std::string::npos )
        {
            if ( !parseTime( s, lo ) ) return false;
            hi = lo;
            return true;
        }
        if ( !parseTime( trim( s.substr( 0, dash ) ), lo ) || !parseTime( trim( s.substr( dash + 1 ) ), hi ) )
            return false;
        if ( hi < lo ) std::swap( lo, hi );
        return true;
    }
    /**
     * @brief Strips spaces, tabs and line ends from both ends.
     * @param[in] s  any text
     * @return the trimmed copy
     */
    static std::string trim( const std::string &s )
    {
        size_t a = 0, b = s.size();
        while ( a < b && ( s[a] == ' ' || s[a] == '\t' || s[a] == '\r' || s[a] == '\n' ) ) ++a;
        while ( b > a && ( s[b - 1] == ' ' || s[b - 1] == '\t' || s[b - 1] == '\r' || s[b - 1] == '\n' ) ) --b;
        return s.substr( a, b - a );
    }

    /**
     * @brief The text form; false on the first bad line (the journey is then what was read up to it).
     *
     * Empty lines and lines beginning with the hash sign are skipped; "journey ..." and
     * "cyclic ..." set the two fields; everything else is a step, its fields split on '|': the
     * first the preset, the second the dwell, the third the glide (either may be empty and keeps
     * its default); a later field (Noctuary's near=...) is ignored. Clears the journey first.
     * @param[in] text  the whole file
     * @return true when every line was understood
     */
    bool parse( const char *text )
    {
        m_name.clear();
        m_cyclic = true;
        m_steps.clear();
        std::istringstream in( text );
        std::string        line;
        while ( std::getline( in, line ) )
        {
            line = trim( line );
            if ( line.empty() || line[0] == '#' ) continue;
            if ( line.compare( 0, 8, "journey " ) == 0 )
            {
                m_name = trim( line.substr( 8 ) );
                continue;
            }
            if ( line.compare( 0, 7, "cyclic " ) == 0 )
            {
                const std::string v = trim( line.substr( 7 ) );
                m_cyclic = v == "on" || v == "1" || v == "true" || v == "yes";
                continue;
            }
            std::vector<std::string> fields;
            size_t                   start = 0;
            while ( true )
            {
                const size_t bar = line.find( '|', start );
                fields.push_back(
                    trim( line.substr( start, bar == std::string::npos ? std::string::npos : bar - start ) ) );
                if ( bar == std::string::npos ) break;
                start = bar + 1;
            }
            if ( fields.empty() || fields[0].empty() ) return false;
            JourneyStep st;
            st.m_preset = fields[0];
            if ( fields.size() > 1 && !fields[1].empty() && !parseRange( fields[1], st.m_dwellLo, st.m_dwellHi ) )
                return false;
            if ( fields.size() > 2 && !fields[2].empty() && !parseRange( fields[2], st.m_fadeLo, st.m_fadeHi ) )
                return false;
            m_steps.push_back( st );
        }
        return true;
    }
    /**
     * @brief The journey as a file: a comment line naming the format, the name, the cyclic flag
     *        and one line per step.
     * @return text that parse() reads back to the same journey
     */
    std::string text() const
    {
        std::string out = "# Empyrean journey: <preset> | <dwell m:ss or a range> | <glide m:ss or a range>\n";
        out += "journey " + m_name + "\n";
        out += std::string( "cyclic " ) + ( m_cyclic ? "on" : "off" ) + "\n";
        for ( const JourneyStep &st : m_steps )
        {
            out += st.m_preset + " | " + rangeText( st.m_dwellLo, st.m_dwellHi ) + " | " +
                   rangeText( st.m_fadeLo, st.m_fadeHi ) + "\n";
        }
        return out;
    }
    /**
     * @brief Reads a journey file.
     * @param[in] path  the file
     * @return false when it cannot be opened or a line fails to parse
     */
    bool load( const char *path )
    {
        std::ifstream f( path, std::ios::binary );
        if ( !f ) return false;
        std::stringstream ss;
        ss << f.rdbuf();
        return parse( ss.str().c_str() );
    }
    /**
     * @brief Writes text() to a file.
     * @param[in] path  the file, overwritten
     * @return false when it cannot be opened or written
     */
    bool save( const char *path ) const
    {
        std::ofstream f( path, std::ios::binary );
        if ( !f ) return false;
        const std::string t = text();
        f.write( t.data(), static_cast<std::streamsize>( t.size() ) );
        return static_cast<bool>( f );
    }
    /**
     * @brief The dwell of a whole pass, at the middle of every range.
     * @return seconds; the glides are part of the dwells they belong to
     */
    double meanLength() const
    {
        double s = 0.0;
        for ( const JourneyStep &st : m_steps ) s += 0.5 * ( st.m_dwellLo + st.m_dwellHi );
        return s;
    }
};

/**
 * @brief The key a journey's step comes in (27.11.2026, Noctuary's rule): its own, unless that lies a semitone or a
 *        tritone from the step before -- then the same key, or the fifth. The two presets sound together for the
 *        length of the glide, and a semitone apart the notes handed over sounded in a key a semitone away.
 * @param[in] from  the step before's root, a pitch class
 * @param[in] own   the step's own root, a pitch class
 * @return the root it plays, a pitch class
 */
inline int journeyKey( int from, int own )
{
    from = ( ( from % 12 ) + 12 ) % 12;
    own = ( ( own % 12 ) + 12 ) % 12;
    const int d = ( own - from + 12 ) % 12;
    if ( d == 1 || d == 11 ) return from;   // a semitone: the same key
    if ( d == 6 ) return ( from + 7 ) % 12;   // a tritone: the fifth
    return own;
}

/**
 * @brief Plays a journey: which step is on, how long it has left, and what the next one asks for.
 *
 * The host advances it with the seconds that passed (a timer, or the render's blocks) and acts on
 * the step it is handed -- the preset to glide into, over how many seconds. Dwell and glide are
 * drawn from their ranges with the player's own generator, so a seed makes a run repeatable and
 * no seed makes a night. A step whose preset the player never wants again (setSkip) is passed
 * over: the journey glides from the step before it into the one after it.
 */
class JourneyPlayer
{
public:
    /**
     * @brief The presets passed over (20.11.2026: the player's "never again"): a step that names one is not played,
     *        the next one that does not is -- glided into from what sounds, as any step. Unless every step names one:
     *        then they are played as written (the player asked for this journey). May be called while it runs; it
     *        counts from the next step on.
     * @param[in] names  the presets' names, as the bank spells them
     */
    void setSkip( std::vector<std::string> names ) { m_skip = std::move( names ); }
    /**
     * @brief Whether a step is passed over (setSkip).
     * @param[in] i  the step's index
     * @return true when its preset is one of those passed over
     */
    bool skips( int i ) const
    {
        if ( m_skip.empty() || i < 0 || i >= static_cast<int>( m_journey.m_steps.size() ) ) return false;
        return std::find( m_skip.begin(), m_skip.end(), m_journey.m_steps[static_cast<size_t>( i )].m_preset ) !=
               m_skip.end();
    }
    /**
     * @brief How many of the journey's steps are played in a pass (setSkip): all of them when every one is passed over.
     * @return the count
     */
    int playedSteps() const
    {
        const int n = static_cast<int>( m_journey.m_steps.size() );
        int       played = 0;
        for ( int i = 0; i < n; ++i ) played += skips( i ) ? 0 : 1;
        return played > 0 ? played : n;
    }
    /**
     * @brief Begins a journey from its first step (or another), with the generator seeded.
     *
     * The first advance() after this begins the step at once, whatever dt it is given. A seed of
     * zero is replaced by a fixed constant, so the run is still repeatable; a host that wants an
     * night passes something that differs every time.
     * @param[in] j          the journey, copied
     * @param[in] seed       the xorshift generator's seed; 0 selects the default constant
     * @param[in] startStep  the index of the step to begin with, taken modulo the step count
     */
    void start( const Journey &j, uint64_t seed, int startStep = 0 )
    {
        m_journey = j;
        m_rng = seed ? seed : 0x9E3779B97F4A7C15ull;
        m_running = !m_journey.m_steps.empty();
        m_left = 0.0;
        m_passes = 0;
        m_pending = m_running;
        // The step before the first one asked for: the first advance() moves on to it, and a
        // journey that is not cyclic must not see that first move as its end (it did once).
        const int n = static_cast<int>( m_journey.m_steps.size() );
        m_step = m_running ? ( ( startStep % n + n ) % n ) - 1 : -1;
    }
    /** @brief Ends the journey; advance() then returns false until start() is called again. */
    void stop()
    {
        m_running = false;
        m_pending = false;
    }
    /**
     * @brief Makes the journey under way begin again at its end, or end there: the listener's word over the file's
     *        (NightDesk::goesRound()). Counts from its next step on; start() takes the journey's own again.
     * @param[in] on  true: round and round
     */
    void setCyclic( bool on ) { m_journey.m_cyclic = on; }
    /** @brief Whether a journey is under way: started, not stopped, and not run off the end of a non-cyclic one. @return true while running */
    bool running() const { return m_running; }
    /** @brief The index of the current step. @return 0 .. steps - 1, or -1 before the first has begun */
    int step() const { return m_step; }
    /** @brief How many times a cyclic journey has wrapped round to its first step. @return the count of completed passes */
    int passes() const { return m_passes; }
    /** @brief Seconds left in the current step's dwell (the glide included). @return seconds, 0 or below once it is due */
    double remaining() const { return m_left; }
    /**
     * @brief How long the step that plays is still heard (31.12.2026): its dwell, and half the glide into the step after
     *        it at its longest -- there its scale and its key give way to the next one's. What the conductor cuts its
     *        last piece to (Engine::setStay), so that a step does not end in the middle of one.
     * @return seconds; 0 while no journey runs, and in the last step of a journey that ends (it plays on)
     */
    double stay() const
    {
        const int n = static_cast<int>( m_journey.m_steps.size() );
        if ( !m_running || n == 0 || m_step < 0 ) return 0.0;
        const int next = m_step + 1 < n ? m_step + 1 : m_journey.m_cyclic ? 0 : -1;
        if ( next < 0 ) return 0.0;
        return std::max( 0.0, m_left ) + 0.5 * std::max( 0.0, m_journey.m_steps[static_cast<size_t>( next )].m_fadeHi );
    }
    /** @brief The journey being played, as start() copied it. @return the copy */
    const Journey &journey() const { return m_journey; }

    /**
     * @brief Advance by dt.
     *
     * Returns true when a step begins: `step` is it, `fade` the seconds drawn for
     * its glide. The first call after start() begins the first step at once.
     * @param[in]  dt    seconds since the previous call
     * @param[out] step  receives the step that begins, when one does
     * @param[out] fade  receives the glide's seconds drawn for it, when one does
     * @return true when a step begins; false while the current one is still held, and once a non-cyclic journey has run
     *         off its end (running() is then false)
     */
    bool advance( double dt, JourneyStep &step, double &fade )
    {
        if ( !m_running ) return false;
        if ( !m_pending )
        {
            m_left -= dt;
            if ( m_left > 0.0 ) return false;
        }
        m_pending = false;
        const int  n = static_cast<int>( m_journey.m_steps.size() );
        const bool passOver = playedSteps() < n;   // some step is passed over (and not every one)
        int        next = m_step;
        do
        {
            next = next + 1;
            if ( next >= n )
            {
                if ( !m_journey.m_cyclic )
                {
                    m_running = false;
                    return false;
                }
                next = 0;
                ++m_passes;
            }
        } while ( passOver && skips( next ) );
        m_step = next;
        const JourneyStep &st = m_journey.m_steps[static_cast<size_t>( m_step )];
        fade = draw( st.m_fadeLo, st.m_fadeHi );
        // The dwell counts from now: the glide is part of the stay.
        m_left = draw( st.m_dwellLo, st.m_dwellHi );
        step = st;
        return true;
    }

private:
    /**
     * @brief One draw from a range, from the player's own xorshift64 generator.
     * @param[in] lo  lower end
     * @param[in] hi  upper end
     * @return lo + (hi - lo) * u, u uniform in [0, 1)
     */
    double draw( double lo, double hi )
    {
        m_rng ^= m_rng << 13;
        m_rng ^= m_rng >> 7;
        m_rng ^= m_rng << 17;
        const double u = static_cast<double>( m_rng >> 11 ) * ( 1.0 / 9007199254740992.0 );
        return lo + ( hi - lo ) * u;
    }
    Journey                  m_journey;                       ///< the journey being played, copied in start()
    std::vector<std::string> m_skip;                          ///< presets passed over (setSkip)
    uint64_t                 m_rng = 0x9E3779B97F4A7C15ull;   ///< xorshift64 state; never zero
    /** @var int m_step
     *  @brief index of the current step, -1 before the first (start() puts it one before the step asked for) */
    int    m_step = -1, m_passes = 0;   ///< m_passes: completed cycles of a cyclic journey
    double m_left = 0.0;                ///< seconds left in the current dwell
    /** @var bool m_running
     *  @brief a journey is under way */
    bool
        m_running = false,
        m_pending =
            false;   ///< m_pending: the first step has been asked for but not begun; the next advance() begins it whatever its dt
};

/** @brief How many journeys come with the instrument. @return the count */
int numBuiltinJourneys();

/**
 * @brief One of the journeys that come with the instrument, as its file would read.
 * @param[in] i  0 .. numBuiltinJourneys()-1 (clamped)
 * @return the text (Journey::parse reads it)
 */
const char *builtinJourneyText( int i );

}   // namespace additiv

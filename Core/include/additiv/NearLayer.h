/**
 * @file NearLayer.h
 * @brief Noctuary's near layer in Empyrean (29.11.2026): its scheduler, its voices, its bank, its night guard.
 *
 * Rene, 29.11.2026, after the figures went: "wir nehmen dieselben Near-Toene wie in Noctuary" and "Wie bei Noctuary".
 * So nothing here is Empyrean's own sound: an event is decided by Noctuary's scheduler (Near.h) from what Empyrean's
 * conductors play, and sounds on Noctuary's voice (Voice.cpp) with its Near Source -- the bowed string, the tube, the
 * chime, the Krell's circuits, the drops -- its filter and its strike, exactly the code Noctuary runs (Core/near, a
 * byte copy, Tools/family/sync_near.py). The voices are rendered on the CPU beside the card: a near event is one to a
 * few voices of one slot each, a fraction of a core, and the models are feedback loops that run sample by sample.
 *
 * The bank is Noctuary's too: its 512 near presets, the artists' foreground tables (Auto: a share of each pack's
 * presets brings a near preset of its artist's list) and the night guard measured per near preset. A Clip preset plays
 * Noctuary's recordings -- the radio plays, the interviews, the missions -- from its library where it is installed
 * (Documents/Noctuary, ProgramData/Noctuary, AMBIENT_LIBRARY): a folder becomes a pool of up to 48 of them, an event
 * plays one, never the one before (loadClips). Empyrean's factory
 * groups are mapped onto Noctuary's packs (NearGroups.inc, Tools/presets/make_near_groups.py), so a group of lullabies
 * draws from the sleep concert's list and a group of radio voids from the shortwave's.
 *
 * Everything that touches Noctuary's types lives in NearLayer.cpp: this header names none of them.
 * @author Rene Weller
 */
#pragma once

#include "additiv/ScoreNotes.h"
#include <array>
#include <atomic>
#include <cstdint>
#include <memory>
#include <string>

namespace additiv
{

/** @brief What the near scheduler is told about the piece each block: the conductors' state (Noctuary's NearInputs). */
struct NearLayerInputs
{
    int    m_root = 50;            ///< the first conductor's root, MIDI
    int    m_cluster[12] = {};     ///< the conductors' sounding notes
    int    m_count = 0;            ///< how many of them
    double m_excitation = 0.0;     ///< the first conductor's excitation
    bool   m_silence = false;      ///< its planned pause
    double m_rootAge = 1.0e9;      ///< seconds since its root moved
    double m_bpm = 90.0;           ///< the tempo, for a synced step
    double m_sinceOnset = 1.0e9;   ///< seconds since it last began a note
    bool   m_releasing = false;    ///< a conductor's voice is letting go right now
    int    m_frameCentre = -1;     ///< its harmonic frame's centre, MIDI; -1 without one
    int    m_frameChord = 0;       ///< the frame's chord above the centre, bit k for k semitones
    float  m_welcome = -1.0f;      ///< the piece's say (ClusterBrain::pieceNear()): 1 in an episode, 0 between two, -1 none
};

/** @brief What the near layer asks of the instrument it plays in: its tuning and its ear. */
class NearHost
{
public:
    /**
     * @brief A key's pitch in the instrument's tuning.
     * @param[in] note  MIDI note
     * @return Hz
     */
    virtual double nearFrequencyOf( int note ) const = 0;
    /**
     * @brief How consonant two pitches sound together, as the conductor hears them.
     * @param[in] fa  Hz
     * @param[in] fb  Hz
     * @return the conductor's consonance
     */
    virtual double nearConsonance( double fa, double fb ) const = 0;

protected:
    ~NearHost() = default;
};

/** @brief The night guard's row of a near preset: a fade-in over an event's first seconds, and a level. */
struct NearGuardRowE
{
    float m_fade = 0.0f;     ///< seconds of fade-in from the event's beginning (0: none)
    float m_gainDb = 0.0f;   ///< the event's gain in dB (0 or less)
};

/** @brief What the near layer is told about the listener and the glide each block, beside its parameters. */
struct NearListener
{
    bool  m_gliding = false;   ///< the instrument glides into another preset, or stands between several (A/B, the map)
    float m_glide = 1.0f;      ///< how far, 0 .. 1 (1 when none runs)
    float m_dt = 0.0f;         ///< s since the last read
    float m_yaw = 0.0f;        ///< rad: the head's turn, held off the binaural near voices
};

/**
 * @brief Noctuary's near layer: the scheduler, twelve of Noctuary's voices, their parameters and the night guard.
 *
 * An event belongs to the preset that began it (25.12.2026). When the near preset changes under a glide, the event
 * that sounds keeps what it plays with -- its source, its recording, its switches and its numbers -- until it ends and
 * has rung out; the next one takes the new preset's. Only a preset without a foreground (Near Off) takes the running
 * event down with the glide, as before. Until then one set of parameters served every voice: at half the glide the
 * source turned into another inside a sounding note and started clean, and the recordings were exchanged at once.
 *
 * Audio thread: read(), step(), render(), reset(); setGuard() from any thread (atomics). prepare() allocates.
 */
class NearLayer
{
public:
    static constexpr int Voices = 12;   ///< near voices (a sequence's gates and ghosts overlap in their releases)

    NearLayer();
    ~NearLayer();
    NearLayer( const NearLayer & ) = delete;              ///< owns its voices: not copyable
    NearLayer &operator=( const NearLayer & ) = delete;   ///< owns its voices: not copyable

    /**
     * @brief Sizes the voices for a rate and seeds them.
     * @param[in] sampleRate  Hz
     * @param[in] seed        the instrument's seed
     */
    void prepare( double sampleRate, std::uint64_t seed );
    /**
     * @brief The beginning of a piece: every voice silent, the scheduler's first event twenty to forty seconds away.
     * @param[in] seed  the instrument's seed
     */
    void reset( std::uint64_t seed );
    /**
     * @brief Reads the Near Source and the Near Events from the instrument's current values, once per block.
     *
     * A near value that changes while a glide runs is another near preset's: the event that sounds is set aside with
     * what it plays (hold), and what is read here is for the next.
     * @param[in] cur     the values, indexed by ParamIdE (NumParams of them)
     * @param[in] rootHz  the conductor's root, Hz (the voices' glide gravity)
     * @param[in] ear     the glide and the head
     */
    void read( const float *cur, double rootHz, const NearListener &ear = {} );
    /**
     * @brief Steps the scheduler and carries its events out on the voices.
     * @param[in] dt    seconds
     * @param[in] in    the conductors' state
     * @param[in] host  the tuning and the ear
     */
    void step( double dt, const NearLayerInputs &in, const NearHost &host );
    /**
     * @brief Adds the sounding voices into the planes: near and far as their distance puts them (less the Dry share),
     *        the Dry share past the effects, and the two sends.
     * @param[in]     n       samples (any count; rendered in Noctuary's control blocks of 64)
     * @param[in,out] nearL   the near plane, left
     * @param[in,out] nearR   right
     * @param[in,out] farL    the far plane, left
     * @param[in,out] farR    right
     * @param[in,out] dryL    the dry bus, left (added after the effects)
     * @param[in,out] dryR    right
     * @param[in,out] sendL   the second delay's send, left
     * @param[in,out] sendR   right
     * @param[in,out] hallL   the hall's send (Noctuary's Cosmos send), left
     * @param[in,out] hallR   right
     * @param[in]     gFrom   the layers' mixer (18.12.2026): the layer's gain at the block's start, on everything it
     *                        adds (the voices faded before they reach the planes, the dry bus and the sends)
     * @param[in]     gTo     and at its end, on a straight line across the n samples (1 and 1: bit for bit as before)
     * @return whether any voice sounded
     */
    bool render( int n, float *nearL, float *nearR, float *farL, float *farR, float *dryL, float *dryR, float *sendL,
                 float *sendR, float *hallL, float *hallR, float gFrom = 1.0f, float gTo = 1.0f );
    /**
     * @brief The night guard's row for the near preset now loaded (applyNearPreset), any thread.
     * @param[in] g  the row; NearGuardRowE{} for none
     */
    void setGuard( const NearGuardRowE &g );
    /**
     * @brief The recordings a Clip near preset plays, as Noctuary's processor loads them (reads files, and waits for
     *        them): a library folder -- up to 48 of its recordings, every k-th of a larger one, each its first twenty
     *        seconds -- or one file, its first two minutes. They go into a pool nothing sounds from; an event that
     *        plays from another keeps that one until it has rung out.
     * @param[in] relative  the preset's clip as the bank names it ("Archive/Radio/Quiet-Please/"); nullptr or "" clears
     * @return the recordings now in the pool (0: none, the Clip models are then silent)
     */
    int loadClips( const char *relative );
    /**
     * @brief loadClips() on a thread of the layer's own (25.12.2026): returns at once. Until the recordings are there
     *        an event that would play one waits; a newer request ends an older one between two files. Message thread.
     * @param[in] relative  as for loadClips()
     */
    void requestClips( const char *relative );
    /**
     * @brief Waits until requested recordings are there (25.12.2026): the engine goes offline, and a rendering must not
     *        depend on how fast a drive is. Not from the audio thread.
     */
    void awaitClips() const;
    /** @return whether requested recordings are still being read (any thread) */
    bool loadingClips() const { return m_loadingView.load( std::memory_order_relaxed ); }
    /** @return the recordings in the pool now (any thread) */
    int clips() const { return m_clipsView.load( std::memory_order_relaxed ); }

    /** @return whether an event sounds */
    bool active() const;
    /** @return whether the conductors should begin nothing now (a Note or a Phrase speaks, Hold Brain on) */
    bool holding() const;
    /** @return whether a Sequence runs (the conductors keep their root and take twice as long) */
    bool sequenceRunning() const;
    /** @return the events begun since the reset */
    int events() const;
    /** @return how far the event in progress has come, 0 .. 1 */
    float progress() const;
    /** @return the voices sounding now (any thread) */
    int sounding() const { return m_soundingView.load( std::memory_order_relaxed ); }
    /** @return the notes begun since the reset (any thread) */
    int notesBegun() const { return m_notesView.load( std::memory_order_relaxed ); }
    /**
     * @brief The notes that sound, for a visualiser (25.12.2026, ScoreNotes.h). Any thread.
     * @param[out] out   receives them, their slots from 0
     * @param[in]  most  room in out
     * @return how many
     */
    int scoreNotes( ScoreNote *out, int most ) const;
    /**
     * @brief The source the running event plays, for the tests and the logs: a held event's own, else the parameters'.
     * @return the source type (fore_type's choice), -1 when no event runs
     */
    int eventSource() const { return m_sourceView.load( std::memory_order_relaxed ); }

private:
    /** @brief A voice as scoreNotes() shows it, written once a block. */
    struct ScoreView
    {
        std::atomic<float>         m_hz{ 0.0f };     ///< what it sounds at, 0 silent
        std::atomic<float>         m_gain{ 0.0f };   ///< how loud
        std::atomic<std::uint32_t> m_born{ 0 };      ///< which of its notes
        std::atomic<int>           m_kind{ 0 };      ///< 0 a Note, 1 a Phrase, 2 a sequence step, 3 a ghost
    };
    std::array<ScoreView, Voices> m_scoreView;   ///< the voices
    struct Impl;
    std::unique_ptr<Impl> m_impl;                ///< Noctuary's objects (NearLayer.cpp)
    std::atomic<float>    m_guardFade{ 0.0f };   ///< the night guard's row: seconds of fade-in
    std::atomic<float>    m_guardDb{ 0.0f };     ///< and its gain in dB
    std::atomic<int>      m_soundingView{ 0 };   ///< sounding(), for the panel
    std::atomic<int>      m_notesView{ 0 };      ///< notesBegun(), for the panel and the tests
    std::atomic<int>      m_clipsView{ 0 };      ///< clips(), for the panel and the tests
    std::atomic<int>      m_sourceView{ -1 };    ///< eventSource()
    std::atomic<bool>     m_loadingView{ false };   ///< loadingClips()
};

/** @name The near bank (Noctuary's NearPresets.inc, NearAuto.inc, NearNight.inc)
 * @{ */
/** @return how many near presets there are (Noctuary's 512, Near Off first) */
int numNearPresets();
/**
 * @brief A near preset's name.
 * @param[in] index  0 .. numNearPresets()-1
 * @return the name; "" out of range
 */
const char *nearPresetName( int index );
/**
 * @brief The library folder a near preset's clip comes from (a Clip preset), or nullptr for a synthetic one.
 * @param[in] index  0 .. numNearPresets()-1
 * @return the folder as Noctuary's bank names it, or nullptr
 */
const char *nearPresetClip( int index );
/**
 * @brief A near preset by its name.
 * @param[in] name  as the bank spells it
 * @return its index, -1 when there is none
 */
int findNearPreset( const char *name );
/**
 * @brief Writes a near preset into a set of values: every Near Source and Near Events parameter but Auto and Night,
 *        first back to its default, then the preset's settings over it (Noctuary's NEAR_LAYER scope).
 * @param[in]     index   0 .. numNearPresets()-1
 * @param[in,out] values  NumParams values, indexed by ParamIdE
 * @return false for an index out of range (nothing written)
 */
bool nearPresetValues( int index, float *values );
/**
 * @brief The night guard measured for a near preset.
 * @param[in] index  0 .. numNearPresets()-1
 * @return its row; none for Near Off, an index out of range, or a row that does not name the preset
 */
NearGuardRowE nearGuardOf( int index );
/**
 * @brief The foreground a factory preset brings while Auto is on: its group's artist table, drawn by the preset's
 *        name (Noctuary's nearAutoPick, the same hash, the same three questions).
 * @param[in]  presetIndex  the factory preset
 * @param[out] rateFactor   the factor on the near preset's Every (1 when none is drawn)
 * @return the near preset's index; 0 (Near Off) for a preset that brings none; -1 for a group without a table
 */
int nearAutoPick( int presetIndex, float &rateFactor );
/** @return whether Noctuary's library of recordings is installed where the near layer looks (its Archive folder) */
bool nearClipsReady();
/**
 * @brief Where a Clip preset's recordings are: the first library root that has them.
 * @param[in] relative  as the bank names it (a folder ends in '/')
 * @return the full path, "" when no root has it
 */
std::string resolveNearClip( const char *relative );
/**
 * @brief Whether a near preset can play here: a synthetic one always, a Clip one where its recordings are found.
 * @param[in] index  0 .. numNearPresets()-1
 * @return true when it can
 */
bool nearPresetPlayable( int index );
/**
 * @brief The artist's table (Noctuary's pack name) a factory group draws its foregrounds from.
 * @param[in] group  0 .. NumPresetGroups-1
 * @return the pack's name, nullptr for a group without one
 */
const char *nearGroupPack( int group );
/**
 * @brief Whether a parameter is the near layer's: presets of the sound never set it (Auto does, from the bank).
 * @param[in] id  the parameter's index (ParamIdE)
 * @return true for the Near Source and Near Events sections
 */
bool isNearParam( int id );
/** @} */

}   // namespace additiv

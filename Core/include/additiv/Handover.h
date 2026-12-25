/**
 * @file Handover.h
 * @brief What a step brings (25.12.2026): the one place that says what changes when a preset arrives -- on a journey,
 *        or chosen by hand.
 *
 * A preset arriving is more than its knobs: how long the sound glides, the chord filled when it does not, the matrix,
 * the near events its group brings (nearAutoPick) with their night guard and their recordings, the cast's guests; on a
 * journey the conductor playing on and the key the step comes in (journeyKey). The plug-in, the command line and the
 * journeys' renderer each did this by themselves, and the renderer had fallen behind: its journeys had no near events
 * at all. Now all three ask composeStep() and carry out what it says -- the plug-in through its host's parameters, the
 * two programs through Engine::applyStep().
 *
 * No engine and no card in here: composing is arithmetic on the bank's tables.
 * @author Rene Weller
 */
#pragma once
#include "additiv/Params.h"

#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace additiv
{

/** @brief The shortest glide of a journey's step, seconds: a step drawn shorter would be a cut. */
constexpr double StepGlideLeast = 0.5;

/** @brief Reads a knob as it stands before the step (the host's parameter, the engine's). */
using KnobReader = std::function<float( ParamIdE )>;

/** @brief What arrives, and how. */
struct StepRequest
{
    int          m_preset = -1;       ///< the factory preset, -1: a player's own (m_values)
    const float *m_values = nullptr;  ///< a player's own preset: its NumParams values
    std::string  m_mod;               ///< a player's own preset: its matrix, as text
    double       m_glide = 0.0;       ///< seconds of the glide; 0: at once
    bool         m_journey = false;   ///< a journey's step: glides StepGlideLeast at least, the conductor plays on
    bool         m_atOnce = false;    ///< a journey's step with nothing before it (a rendering's first): no glide
    bool         m_keyed = false;     ///< a journey's step has played before it: it comes in that one's key (journeyKey)
    std::vector<int> m_steps;         ///< a journey's steps as factory presets (-1 for one that is not), for the cast
    int              m_step = 0;      ///< which of them this is
    bool             m_cyclic = false;   ///< whether the journey begins again after its last
};

/** @brief What it changes, ready to be carried out. */
struct StepPlan
{
    bool                                     m_ok = false;       ///< something arrives (false: an unknown preset)
    int                                      m_preset = -1;      ///< the factory preset, -1 a player's own
    double                                   m_glide = 0.0;      ///< seconds of the glide, 0 at once
    bool                                     m_fill = false;     ///< the conductor fills its chord (nothing glides)
    std::vector<std::pair<ParamIdE, float>>  m_set;              ///< the parameters it sets, each once, in their order
    std::string                              m_mod;              ///< its matrix, as text
    int                                      m_near = -1;        ///< the near preset it brings, -1: the foreground stays
    std::vector<int>                         m_cast;             ///< the cast's guests, factory presets (Engine::castPool)
};

/**
 * @brief The foreground a factory preset brings (nearAutoPick), written into a plan: its near preset's knobs, its Every
 *        scaled by the draw, and its number (for the night guard and the recordings). Nothing with Auto off or for a
 *        group without a table: the foreground stays as it is.
 * @param[in]     preset  the factory preset
 * @param[in]     knob    the knobs as they stand
 * @param[in,out] plan    receives m_near and its parameters behind those already there
 * @return the near preset, 0 for none (Near Off), -1 when the foreground stays
 */
int composeNear( int preset, const KnobReader &knob, StepPlan &plan );

/**
 * @brief What a step brings, all of it.
 * @param[in] request  what arrives
 * @param[in] knob     the knobs as they stand before it
 * @return the plan (m_ok false for a preset nobody knows: nothing changes)
 */
StepPlan composeStep( const StepRequest &request, const KnobReader &knob );

}   // namespace additiv

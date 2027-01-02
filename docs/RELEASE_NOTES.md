# Release notes

## Unreleased: the foundation is back

**The floor holds what a recording's holds** (02.01.2027). Floor asked for a share of the power under 150 Hz that came to 9
to 16 per cent over the factory bank; 3,072 recordings of space and dark ambient keep 27 and 38 there (the medians). It
asks for 28 to 48 now. The balance's two lowest bands aim where those recordings have them, 6 and 3 dB higher than since
1.1.0, and the bank plays 2 dB louder. Over eight journeys the bass stands at -19.4 dB (until 1.8.0 about -25) and carries
42 per cent of the loudness, between space (30) and dark ambient (39) and a little over; the highs are darker than theirs.

**A bass that rests does not leave** (02.01.2027). Since 1.8.0 the floor could be gone for a minute or two in up to two
pieces of five. Now it rests in one piece of nine and sinks by 9 dB.

**The clip at the output leaves everything under 0.7 alone** (02.01.2027); it bent every sample a little before.

## 1.8.0 (01.01.2027): pieces of more than one form, and journeys composed anew

- **Pieces of more than one form** (31.12.2026). A piece used to be one arch: out, up, back. Measured on 2,800 pieces of dark
  ambient, space ambient, drone and ambient, three in ten are level, many only grow, some wear away, and brightness and
  density go ways of their own beside the loudness. **Shape** now draws one of eight forms for each piece, never the same
  twice running. **Rests** lets who plays step out for a while: the second conductor, the bass under 100 Hz for a minute or
  two before it comes back, the foreground between its episodes -- never all at once, and never silence: a piece goes over
  into the next on the tones both share. **Harmony** chooses among 29 written progressions, Deep, Mystic, Dark or Light;
  Auto lets not quite every second piece take one that suits its scale and rubs nowhere. A piece rises and falls about the
  level of its preset, so on the average it is as loud as before, and the first one sets out from the preset as it is. All three are the listener's; a
  factory preset leaves them alone. What it rests on: [Noctuary's docs/ARRANGEMENT.md](https://github.com/reneweller-coding/Noctuary/blob/master/docs/ARRANGEMENT.md).
- **The bass swells and recedes** (31.12.2026). In the measured pieces the share of the lowest octaves moves by five decibels
  from one part of a piece to another; here it lay at one level from end to end. It now swells and recedes on a course of
  its own, slower than half a decibel a second. **Form** sets how far, **Rests** too.
  The light and the width of the whole mix go such ways too, each its own: over 500 Hz up to 4 dB darker and 2 dB brighter, the
  sides 1.5 dB narrower and wider, over minutes. Until now only new notes had a piece's light, and nothing its width.
- **The journeys are composed anew** (31.12.2026). All 764 of them: along a course of energy and brightness with one height
  after the middle, in steps of about equal size and two or three contrasts instead of a chain of the nearest presets; a
  quiet, long end near the sound it began with; neighbours share most of their scales' tones (56 % of them before, 76 % now), and the
  jump in loudness between them fell from 3.4 to 1.2 dB.
- **A night whose fullest hours are early** (31.12.2026). The night director's waves were highest towards the morning. Sleep
  concerts do it the other way: rich in the first hours, emptiest after the middle, then the morning. So does it now, and
  the brightness has waves of its own, longer than the stillness's, so that no two hours are alike.
- **The key of a journey's step is heard** (31.12.2026). The conductor stayed in the key it began in, whatever a step asked
  for, and noticed a new tuning only with the next piece. Now it goes to the step's key together with its tuning.
- **48 kHz and ASIO from the first start** (30.12.2026). The standalone opens at 48 kHz, and on Windows through ASIO:
  Voicemeeter's output if Voicemeeter runs, else the ASIO driver of the device Windows plays through, else Windows' own
  output as before. A choice made in the audio settings stays; where Voicemeeter was chosen and does not run, its output is
  put aside until it does.
- **The library may lie anywhere** (01.01.2027). Noctuary's setup now asks where its sample library should go, and Empyrean reads
  the answer by itself for the near layer's recordings.
- **A near preset chosen stays chosen** (01.01.2027). The box on the Near page could fall back to the preset that was still
  playing in the quarter of a second after a choice, and nothing was loaded.

## 1.7.0 (26.12.2026): every journey has an end, and the pictures see each note

- **A journey has an end.** The built-in journeys went round until somebody stopped them. Now a night ends with its last
  step, as in Zodiacal: the sleep timer can follow it, and the night's curve knows when it is morning; the last preset plays
  on until you choose otherwise. "Journeys begin again at their end" (Settings, Night and listening) brings the endless ones
  back, and Empyrean Journeys goes round as often as you ask it to.
- **KaleidoscopeEnhanced plays along** (Settings, Score cues for a visualiser; as in Noctuary). On the same computer it is
  told the key, a scene for every new preset, every note -- when it begins, glides, swells and ends, how loud it is and what
  plays it -- and seven layers of the sound: the conductors, the keys, the near voices, the foundation, the world and the
  sounds of space. Off until you switch it on; the sound is the same either way. A rendering with `--cues` writes the notes
  into a file beside them, `name.notes.tsv`.
- **The menus look like the instrument**: the panel's colours and type instead of the toolkit's grey.

## 1.6.0 (25.12.2026): a night's listening

- **The sleep timer and the night's curve** (Settings, Night and listening; as in Noctuary). Silence in a quarter of an hour
  to eight hours, or with the end of the journey, faded over the last half hour or what you choose. A journey of three hours
  or more can sink by 3, 6 or 9 dB after its first hour and a quarter and come back before its end, as Robert Rich's sleep
  concerts do (6 dB on average over three of them). It starts even; Empyrean Journeys has the same choice. A night of the
  night director has an end; the built-in journeys begin again, unless you choose there that they end as well.
- **The last ten minutes are kept.** The standalone always has them in memory; F8 writes them to a FLAC file. It can record as
  well, as FLAC or WAV, with the minutes kept in front.
- **F6 likes what plays, F7 never wants it again**, and in the morning the list of the night says what played when.
- **Quiet listening** keeps the bass at bedroom level: a shelf after the equal-loudness contours, made as a cut of what lies
  above the bass.
- **A graphics card that fails in the night** no longer leaves a hum or a silence until the morning. If the driver was reset
  while Empyrean played, it repeated the last block for ever, a loud buzz at 375 Hz. Now the sound ends in a short fade, the
  panel says why, and the standalone starts itself again and plays on, the journey at its step. In a host the panel says to
  start the program again. A block the card does not finish in time fades as well, instead of cutting.
- **Empyrean Journeys renders what the instrument plays** (25.12.2026). A rendered journey had no near events at all: the
  flute, the bowl and the recordings every preset brings were missing. What a step of a journey brings -- its glide, its
  near events with their recordings, its key, the guests of its cast, the conductor playing on -- is said by one function
  now, for the instrument, the command line and the renderer. Some fields stepped once a block and so ran at a quarter of
  their speed in a rendering, and twice as fast at 96 kHz: the wind and its chimes, the gusts and showers, the physarum,
  video feedback, the pond's rain, the islands, and at their limit Turing, the fluid and Lenia. They go by time now. At
  48 kHz in the instrument nothing changes. In a whole journey the difference is small: of four compared, one with islands
  moved a little unlike the instrument before, and no longer does; in the others the notes cover it.
- **A sea for the whole night** (25.12.2026). A wave's place was its frequency times a clock: while a journey glided from
  a long swell to a short one, the waves raced, dozens a minute early in the night and hundreds later, instead of four to
  nine. And the clock added up in single precision: after a good hour it ran at 92 % of its speed, after five at 73 %,
  after ten at 146 %, and after eighteen it stood still. Every train of waves carries its own phase now. The same for a
  held note's drift, shimmer, grains, streams and lanes, the matrix' envelopes 1 and 2, Time Bend and the running
  pictures.
- **A near event keeps what it began with** (25.12.2026). At half the glide of a journey a sounding flute changed into
  the next preset's instrument, or fell silent, and a recording was exchanged under it. An event ends as it began --
  source, recording, filter and switches --, and the next one is the new preset's. The recordings of a step are read in
  the background, not by the window.
- **Front, back and height in Binaural** (25.12.2026). The folds of the ear were worked out and then divided out again:
  behind sounded like in front, above like below. Between 3 and 12 kHz they differ now, in narrow bands by ten dB and
  more, over a whole sound by up to five; dark sounds have little up there, so with them it is slight. No preset turns
  Binaural on, it is the listener's switch (Space, Binaural). Left and right stay, the loudness to half a dB, and
  without Binaural nothing changes. The near events have their place round the head too, and stay in the room when a
  headset turns. (The halo is still panned from side to side, with Binaural as without.)
- **The preset search finds what sounds** (25.12.2026). Rain, chimes, thunder, harp, sea, bells, choir, flute, frogs, ice,
  or Regen, Meer, Glocken, Chor, Flöte: the search finds the presets that have it switched on, and those whose near
  events bring it, behind those with the word in their name, and the row says why ("rain on a tin roof", "near: Night
  Flute"). "chimes" found 8 presets and finds 2955, "harp" 128 and 923, "Regen" none and 1207. The palette (Ctrl+K)
  lists up to twenty of them.
- **Corrected.** Night Arc slows the conductor now; it had quickened it. Pace moves the chords as well as the notes. When a
  journey's step changes the key, the conductor comes home to the new one, not to the key of the journey's first preset.

## 1.5.0 (24.12.2026): conductors that hear what sounds

- **The conductors hear their notes sound out** (22.12.2026, as in Noctuary). A note let go counts, by how loud it still
  is, when the next one is chosen: a tone a semitone, a minor ninth or a mistuned unison from it waits, up to sixteen
  seconds. Since 23.12.2026 so does the note an exchange is about to let go, and
  after a wait in vain a pitch rests half as long (Retrigger): better the note just gone than its neighbour.
- **The conductors hear the foundation** (24.12.2026). They weighed a note against their root and never knew that the root
  sounds: over a foundation on G, where the 7-limit scale on B has no fifth in tune, they settled on G# and what is pure
  with it. A minor second or ninth over the foundation or its octave is out now, and a foundation whose root moves waits
  for a note it would rub with, up to 45 seconds. Over 57 presets two notes rub 0.8 % of the time, before 1.4 %, and
  the conductors sound as many notes as they did.
- **The Master in the mixer** (24.12.2026, as in Noctuary, after a patch by Barry at Maximum Movement Theatre). The Mix
  window ends in a strip with the Master's fader and a stereo peak meter: amber from -12 dB, red from -3 dB, a line that
  holds the last peak for a second and a half.
- **The foundation's fifth gives way** (23.12.2026). It moved with the root whatever still sounded over it: a foundation
  gone to A brought an E under the F of the chord before. While a note rubs with the fifth -- a semitone, a minor ninth, a
  mistuned unison -- the foundation stands alone now, and for a second after. Over 57 presets two notes rubbed 4.4 % of
  the time and rub 1.4 % now; the fifth still sounds 57 % of the time, before 61 %.
- **In tune with itself** (22.12.2026, as in Noctuary). Purity draws the scale's tone, not the key: two keys of one
  degree had stood up to twenty cents apart.
- **Noctuary's faster transform and meters** (22.12.2026). The Fourier transform of the Near Source and the meters of the
  balance, image and floor stages go eight numbers at a time (AVX2). The sound is the same to the bit; the instrument's
  own load, most of which is on the card, hardly changes.

- **Inside** (24.12.2026): the files shared with Noctuary and Zodiacal have one home each and are copied by a script, and the
  sample rate, the reference pitch and pi are each written in one place.

## 1.4.0 (18.12.2026): a mixer, and names for the host

- **A mixer for the layers** (18.12.2026, as in Noctuary 1296098). Mix in the header (and "Mixer" in the search,
  Ctrl+K) opens a small window with five strips: the Cloud (the voices on the card, the cast's guests with them), the
  Floor (the foundation), Near (the Near Source and the Near Events), the World (chimes, rain, leaves, surf, the harp,
  thunder, the singing ice, the chorus) and Space (the star, wreck, magnetosphere, throats, pulsar, meteors, the
  primordial sound, rings, mergers) -- each with a Mute and a Solo, the Floor and Near with their level as a fader.
  Mute and Solo fade in a tenth of a second where the layer is made, so its echoes ring out; Mute wins over Solo.
  They are for listening only: not saved in presets or projects, not undone, never thrown by the dice, and they stay
  set while the window or the editor is closed. With nothing muted or soloed the instrument renders bit for bit as
  before.
- **Every parameter has a name of its own in the host** (18.12.2026, as in Noctuary). A host lists a parameter by its
  name alone, and 87 of the 455 shared theirs ("Spread" six times, "Drift" five). A shared name now has its section in
  front ("Cloud Width", "Near Source Decay"); presets, projects and automation find a parameter by its key and are
  untouched. The hall and the map no longer redraw while they are hidden.

## 1.3.0 (04.12.2026): one family of panels

- **The panel as the family's** (04.12.2026): Empyrean, Noctuary and Zodiacal lay out their pages alike -- the same
  headings in the same order (Sound, Worlds, Space, Modulation, Harmony, Journeys) and the same names for the same
  tasks. Worlds gathers Cosmos, Sky, Near and Near Source; Harmony holds Conductor, Autoplay, Cast and Tuning; the
  "Journey" tab is called Journeys, as in the other two. No knob was taken away.
- **Conductor and Autoplay, each with its roll of notes** (04.12.2026): the conductor's page is split as Noctuary's,
  and each half shows the notes as bars in the colour of the sound they play, named where they begin and at the right
  edge while they sound. Chords is a box on the Tuning page instead of a tab for one knob; MPE moved to Tuning. Every
  page fits a window of 1280 x 860 without scrolling.
- **Morph has a page of its own** under Modulation (Glide, Morph, the slots A and B); the Journeys page holds the
  journey box and the timeline, the night director opens under the journeys.
- **128 journeys through space** (04.12.2026): sixty-four places of the space groups -- the Sun, the inner planets,
  Mars, Jupiter, Saturn, the ice giants, stations, generation ships, probes, star birth, old stars, pulsars, nebulae,
  black holes, galaxies, comets -- each in four moods, each with a journey and a night: 764 journeys in all. The
  journey box sorts them under names: the space regions first, the whole nights, the families, and your own.

## 1.2.0 (03.12.2026): the sounds of space

- **Space: 3072 new presets in three sections** (02.12.2026): Worlds & Moons (Coronal Rain to Binary Suns), Ships &
  Voyages (Station Nights to Starship Wakes) and Deep Time (First Light to Last Stars) -- 48 groups, 19456 presets in
  all. Four new sound generators play in them: a **Pulsar** (dispersed pulses sweeping past, humming on the chord when
  fast, ticking when slow), **Meteors** (radio echoes of meteors: the head echo's Doppler, then the trail), the
  **Primordial** sound (noise through the acoustic peaks of the cosmic microwave background, sinking as the universe
  expands) and **Ring Particles** (ice grains of a planetary ring colliding in clumps that circle the listener). They
  have a page of their own, Sky (after Cosmos). Each was levelled in its own presets (each played with it and without),
  so it stays some 13 to 28 dB under the whole and is heard in its own octave.
- **Search, map and journeys hear the bank as it sounds now** (03.12.2026): the 16384 older presets were described
  again as the engine plays them since the frame, Tame, Key Dark and the near layer -- a little darker and about 2 dB
  quieter on average than in November -- and the search, the map, the journeys, the nudges and the nights were made
  anew from that.
- **Six Voyages and three whole nights** (02.12.2026): Through the Solar System, A Sun's Life, A Giant's Death, The
  Long Mission, Deep Time and Under the Night Sky tell a story group by group; 636 journeys in all.
- **The browser shows every section** (02.12.2026): it had listed only the first ten.
- **Near melodies as a change, not a constant** (02.12.2026; Noctuary's PLAN_MOTION M37): a near Sequence or Phrase
  plays for 32 seconds at the most, then the near layer rests at least three times as long.

## 1.1.0 (30.11.2026): near events, in tune, and lower

- **No chord for twenty minutes** (30.11.2026, afternoon; Noctuary's PLAN_MOTION M36): a piece that stays on one
  chord (a still or a field piece) lasts three to six minutes at the most.
- **The conductors' notes lower** (30.11.2026, midday; Noctuary's PLAN_MOTION M35): they had stood round A4 over
  the floor's bass, a quarter of them over the register's top; now round F4, none over C6. A pitch let go under C5
  rests fifteen seconds, a wide register escapes upward only after twenty silent seconds. About a fifth fewer onsets.
- **Sections** (30.11.2026, morning; Noctuary's PLAN_MOTION M34): a piece goes through sections of one to three
  and a half minutes, and at each the cast's second sound becomes another guest.
- **Harmonic and in tune, checked over the whole bank** (30.11.2026, night; Noctuary's PLAN_MOTION M32). A random
  journey (Labyrinths) had struck nine to eleven pitch classes a minute, as did nearly half the bank: the frame now
  keeps the mode at every step. No interval more than 40 cents off an equal-tempered one (the 7-limit's wolf fifth,
  the eleventh and thirteenth harmonics); nothing under 32 Hz (Bohlen-Pierce had put the foundation at 20 Hz, a
  second conductor two octaves down at 18); Bohlen-Pierce only in the Microtonal journeys.
- **The harmony moves again** (29.11.2026, night): over 200 Hz the conductors may sound the mode's tones beside the
  chord in force (the chord's own still first; Noctuary's M31). Measured against Robert Rich's recordings Lunar Hall's
  harmony had moved 0.6 times a minute (5.6 before the frame of 25.11.2026), now 3.4 .. 4.3; Looping Carousel 1.4 ->
  6.3. And a pitch let go rests thirty seconds again at any pace: at Rich's pace the rest had shrunk to eight, and up
  to 86 % of the conductors' notes were struck on a pitch just let go; now none.
- **Hold Brain at most twenty seconds** (29.11.2026, evening): a near event held the conductors for as long as it
  lasted -- Noctuary's Wind on Mars four minutes; now twenty seconds at the most, and a recording at its own pitch (a
  voice on the radio, wind) holds them not at all.
- **The near layer's recordings** (29.11.2026, part two): the 89 near presets that play Noctuary's recordings play
  them from its library where it is installed (AMBIENT_LIBRARY, Documents/Noctuary, ProgramData/Noctuary): a folder a
  pool of up to 48, each its first twenty seconds, a file its first two minutes; an event plays one, never the one
  before; the pool is swapped under the audio thread, never written there. Auto draws them only where they are found.
- **Every note arrives** (29.11.2026): the arrival repairs, off since 20.11.2026 when a Chords exchange came every
  minute, are on as in Noctuary -- at Rich's pace 45 % of the music audit's notes had gone before their attack was
  over; now 0.03 %. And the family conductor's top-up is never slower than its own clock (the cold start had come at
  four seconds a note where the conductor decides every two), and keeps the Onset Guard (Noctuary's M29).
- **The background stands still under the foreground, and a let-go pitch rests** (29.11.2026, Noctuary's M28): while a
  near Note or Phrase speaks the conductors neither begin nor let go a note, and an exchange that relaxes keeps the
  rest of the pitch just let go (it had come straight back).
- **Noctuary's near layer** (29.11.2026; Rene: "wir nehmen dieselben Near-Toene wie in Noctuary" and "Wie bei
  Noctuary"). In the figures' place: Noctuary's scheduler, its voice and its Near Source -- Flute, Bow, Bowl, Chime,
  Ice, Drops, Murmur, Tube, Krell, Beacon, Morse, Dial, Whistler, Additive, FM and the rest -- its filters and its
  strike, copied byte for byte from Noctuary's repository into Core/near (Tools/family/sync_near.py; ctest
  near_in_sync) and rendered on the processor beside the card: twelve voices of one slot each. Its 56 knobs with
  Noctuary's keys, its 512 near presets, its night guard, and Auto: each of the 256 groups borrows the artist table of
  the Noctuary pack closest to it (Tools/presets/make_near_groups.py), and 96 % of the bank brings a foreground. A new
  page, Near: the bank in a box, what Auto drew, the knobs. Level as Noctuary has it: an event stands about 4 dB over
  the background (measured by difference, the same seed with and without it). The near presets that play a
  recording (89 of 512) wait for the second step; until then Auto draws none of them. empy_render: --near-preset,
  --near-log; Auto where a preset is chosen (the plugin, the render tool), not in Engine::loadPreset, so the tests and
  the measuring tools play the bank as before. Selftest 130.
- **The chord moves again** (29.11.2026; Rene: "hart dominierende, kaum bewegliche Mitten"). Under the harmonic frame
  an exchange often found no note at all and the chord stood for minutes (Crimson Giant: 4 new notes of the first
  conductor in three minutes). The family conductor now relaxes where it found nothing -- the rests waived, the frame a
  leaning above 200 Hz, the register an octave wider -- and tries every voice that may go: 115 in three minutes. Of 41
  sampled presets 2 still barely move (low, narrow registers).
- **The figures and the synthetic near events are gone** (29.11.2026; Rene: "Das klingt einfach Mist. Das sollte wieder
  raus"). The figures (11.11.2026: motifs on loops of their own length in front of the chord; out of the bank since
  25.11.2026) and the near events voiced with their sound (27.11.2026: a Phrase, a Sequence) left the instrument with
  their 20 knobs, the Figures page (its one other knob, the harmonic frame, is on a page of its own, Chords), the
  engine's code, the panel's colour and legend for them, and six selftests. Noctuary's near layer -- its recorded
  tones -- is to come in their place. States that name the old knobs load as before (unknown names are skipped).
  Known: selftest 66 (a preset found by its own sound) fails until the bank is described again -- the pace and the
  mid dip changed how the presets sound, and the search compares against the old measurements.
- **The conductor at Robert Rich's pace, and fewer mids** (29.11.2026, after Noctuary): Chords mode had exchanged a
  voice every Autoplay "Every", a median 67 s -- a note lived about five minutes. Now Hold 6 .. 10 s and Event Rate and
  Every 8 / Density s (Tools/presets/rich_pace.py, run by make_presets.py; the defaults the same), and every note holds
  at least its attack and 4 s more, so it blooms before it goes. After the tonal balance a bell takes 6 dB at 775 Hz,
  times Balance (by ear the mids had carried 56 % of the loudness against Rich's 44 %).
- **A subsonic filter, and the sub as it is heard** (29.11.2026, after Noctuary): a fourth-order Butterworth at 25 Hz
  before the ceiling (there had been nothing but the DC blocker; under 16 Hz Vowel Choir now -61 dB of the whole,
  -37 in a render of 27.11.); the tonal balance and the floor measure the sub from 22.1 Hz, as their references do;
  the Foundation never under A0; the phrase shape Saw Up falls back over 7 % of its cycle instead of 0.5 % (a step).
- **Four voices, not two** (28.11.2026; Rene: "deutlich duenner ... teils nur zwei Noten gleichzeitig"): the family
  conductor tops up. Density had been a ceiling only -- what sounded settled at Hold over Event Rate, 2.8 voices in the
  median -- and after a journey's step the chord grew back one note per event. Under min(Density, 4) sounding voices
  the next note now comes within four seconds, one at a time.
- **The body between 100 and 400 Hz** (27.11.2026, late): the conductor draws a voice into 100 .. 200 Hz and one into
  200 .. 400 Hz where nothing sounds there yet; no preset plays fewer than four voices of the first conductor (2727 were
  raised); the sub and bass bands 3 dB lower; with Spread the chord begins a fifth over the foundation again, not an
  octave. The cast's two sounds no longer change together: B where a piece begins, A in its middle.
- **No steps in the balance and the tamer** (27.11.2026, late evening): the tonal balance's equaliser glides to its new
  trims over 100 ms instead of jumping every 100 ms, Tame's shelves across the block instead of at its edge -- faint
  steps in the highs, most of the jumps a click finder saw once the memory's ticks were gone (after both: none in
  seven minutes of the near events' Sequence, before 154).
- **No tick when the memory makes room** (27.11.2026, late evening). With every ghost place taken, a voice let go
  replaced the faintest ghost at once, though it still sounded: its partials stopped between two samples, a tick at the
  block's edge. Rare under the conductors' long notes, heard under the near events' Sequence (a note let go every half
  second, Lunar Hall's Memory Time 164 s): 3 audible in seven minutes, a step at almost every let-go. A ghost that
  still sounds now fades out over 50 ms and the new one begins after it (Engine::captureGhost); the steps at the
  let-go are gone (as at any other block), the click finder finds none.
- **Near events** (27.11.2026, evening; Noctuary's, as Zodiacal has them since 26.11.2026). A Phrase -- one note that
  slides and bends (its glide, then the meri's quarter tone), arriving from the horizon and going back into it -- or a
  Sequence, a ring of steps that slowly mutates, with ghosts between them and accents sent far. They are voices of
  their own with the figures' voice (Figure Attack, Release, Depth, Pure, Level); while a Phrase speaks the conductors
  begin nothing, under a Sequence the root holds. Nine knobs on the Figures page (Near Events, Rate, Length, Glide,
  Approach, Steps, Step, Mutation, Scatter), off by default and in no preset yet; their dice are their own, so with
  Near off the instrument plays as before. The ticker names their notes "Near".
- **The Cast page** (27.11.2026, evening): a page of its own in Harmony with the cast's knobs (Cast, Per Piece,
  Registers, Guest Level, Vary; Form, Answer, Pace; Spread) and a picture of who plays what -- home and its three
  guests by name, this piece's sounds A and B, the piece's progress with its form as it unfolds, and the conductors'
  notes that sound, each in the row of the sound it plays. The Figures page has the near events instead.
- **After the reviews of the cast** (27.11.2026, Noctuary's docs/PLAN_MOTION.md M16). The listener's knobs -- Cast,
  Per Piece, Registers, Guest Level, Vary, Form, Answer, Pace, Spread -- are kept across presets: a preset change, a
  journey's step and the map had set them back to their defaults, so Cast switched off came back on. A state saved
  before today loads them at their defaults (for now: nothing of this is released, and the listener is to hear what is
  new; before a release an old project may want them neutral). A new pool no longer makes every place wait: a guest that is seated already stays, wherever in the pool it
  comes (the cast had been off for minutes after each journey step, until the old guests' releases had rung out), and
  its level follows the new home. The render app has the cast too. The conductor's opening piece is one of the shorter
  ones (three to seven minutes; the root first moved after about fifteen), and Answer only ever draws the second
  conductor's decision in.
- **A floor of more than one tone.** Spread (0.6, on the Cast page since the evening; first beside the cast on the Figures page): the foundation shares its power with
  its fifth and its octave, both between 95 and 215 Hz, and the three trade slowly (the fifth up to 45 per cent at 1,
  the octave up to 30 and more where a piece stands high). The fifth sounds only where the tuning has one and the
  chord holds it or has no tone a semitone beside it, the octave only where no tone stands a semitone beside the bass.
  The chord begins an octave above the foundation, as with the Fifth knob. Measured against 23 reference pieces a
  single low tone owned too much of the sound (Lunar Hall: 38 % of the power, the same tone three frames in four;
  theirs 14 % and four in ten). At 0 the floor is as it was.
- **Panic.** A button beside Step (Shift+Esc, and in the search): everything is silent at once -- every voice, echo,
  loop, room and hall, a frozen one too -- and stays silent; a journey or a route stops. Play, a key played or a preset
  chosen wakes the instrument, and the conductor's chord arrives anew. MIDI's All Sound Off (controller 120) empties
  as deep but does not hold, because hosts send it when the transport stops.
- **Figures.** Something that happens in front of the chord: up to four short motifs, each on a loop of its own
  length, the lengths in no simple ratio -- so a figure is known again when it comes round, and the constellation of
  them never repeats (the way of Brian Eno's Music for Airports). They are drawn to the conductor's chord, follow the
  harmony when it moves, and have their own envelope, place and a narrower, rounder cloud: a clear line against the
  pad. Half of the bank's presets have them now (the Figures page, beside the Conductor's); 0 switches them off.
  Measured as played against 322 recordings (Ultimae, Robert Rich, Steve Roach, Brian Eno and others), the bank had
  one and a half onsets a minute where the recordings have twenty-five.
- **The tonal balance, corrected.** The Balance's table of 21.10.2026 had been worked out with the recordings'
  third-octave curve read as if it began at 40 Hz (it begins at 24.8 Hz): the sub was aimed 15 to 20 dB under the
  recordings', presence and air 2 to 5 dB over them. With the table as the recordings measure, presence and air come
  down to the recordings' median -- less of what was heard as hiss -- and the floor is allowed its sub.
- **A floor with a sub.** Sub Octave stands at 0.5 by default (0.12 before): under 56 Hz the bank now holds a median
  of -14 dB of the whole (-27 before; the recordings: -14 to -5).
- **Far Low Cut** (Space page, 160 Hz by default): under it the far plane stays out of the hall and is heard as it
  is -- a hall of half a minute made mud of the bass and the low mids. 20 Hz: as it was.
- **The bank levelled again** (12.11.2026). With the figures, the sub and the corrected balance, the presets played
  louder than their gains had been set for -- 0.7 dB at the median, more where a figure's note is the loudest moment.
  All 16384 were measured again as the panel plays them (the conductor on, the loudest three seconds) and levelled to
  -16.8 LUFS as before: 15657 gains moved, by -0.8 dB at the median and by more than 3 dB in 1384 presets (most of them
  with figures). The map and the search were measured anew with them.
- **The long loop on the panel and in the bank** (19.11.2026). Robert Rich's sleep-concert loop (Loop: a stereo
  tape of 4 to 16 seconds, the right side a 23rd longer, each round darker and softer; in the engine since 20.10.2026)
  was on no page and in no preset. It stands on the Rooms page now, beside the time mirror (on the Effects page it
  made a fourth row), and the help describes it. 1349 presets have it: a little more than half of the sleep music,
  somewhat less than half of the memories, dreams and phantoms, a third of the drones and halls; not what is struck,
  not the weather, not where the conductor hurries or an echo or the melt already smears the sound. They were measured
  again as played and levelled (median -0.1 dB; the loop itself adds 0.04 dB at the median to the loudest moment,
  1.9 dB at the most), and described again for Find and the map.
- **Figures that keep to the chord, in every tuning and with both conductors** (19.11.2026). A figure judged its notes
  by their keys against the first conductor only. In a just scale whose keys snap, a key is not the interval its
  number says (in 7-limit on D the G is played as an F#), and the second conductor, which chooses its own notes on
  its own root, was not heard at all: in 7-limit with the second conductor on the fifth, 33 of 302 figure notes began
  a semitone, a major seventh or a tritone from a note that sounded. They are judged in cents of what the tuning plays
  now, against both conductors: none of 302. In 12-TET without the second conductor they play as before, but for a
  note the harmony has moved under that now finds a fitting neighbour three keys off.
- **The two conductors hear each other** (19.11.2026, as in Noctuary). They shared a root and nothing else; each now
  weighs a candidate against the other's sounding notes as it weighs the root, to the power its Consonance asks, and
  one whose Consonance is at least a half does not take a note a semitone, a major seventh or a tritone (within two
  octaves) from one of the other's. With the second on the fifth and both in Free mode, such a pair stood across them
  46 % of the time and now does not. A preset without the second conductor (13286 of the bank's 16384)
  plays exactly as before.
- **A conductor hears its own notes** (19.11.2026, as in Noctuary). Free mode weighed a candidate against the root
  alone; a conductor whose Consonance is at least a half now takes no note a minor second or a minor ninth from one of
  the voices that stay (in Free mode, in Chords mode, against the deja vu ring and for a changeover's pivot tone); a
  major seventh and a tritone stay colours. A step of a minor second from the voice that leaves stays allowed, but the
  old voice goes within two seconds instead of the whole Overlap. Three notes at Consonance 0.95: a minor second or
  ninth among them 9.6 % of the time before, none now.
- **Journeys with stays of their own** (19.11.2026). Every step of a journey was held for six to twelve minutes, of a
  night ten to eighteen, of a whole night twelve to twenty. Now each preset stays as long as it carries by itself:
  the third that moves least (its motion, life, ripple, the conductor's pace, the figures) 1:30-3:00, the third that
  moves most 6-10 minutes, the rest between, never two long or two short ones in a row; nights and whole nights 3-6,
  6-10 and 10-15. A step lasts 4.8 minutes on average (9 before), in a night 8.2 (14), in a whole night 8.3 (16).
- **A figure never strikes the same pitch twice in a row** (20.11.2026). In a tuning whose keys snap, two keys can be
  one pitch -- Harmonic 8-16 plays A#4 and B4 both as 466 Hz -- and a figure's step was judged by the key: Velvet
  Dreaming's figure of two notes struck 466 Hz twice in every round, each for three seconds under an attack of one
  and a half, which was heard as the conductor hitting one note again and again. A figure's note is now drawn, moved
  to the harmony and changed by the pitch the tuning plays: never the pitch of the note before it or after it in the
  round, and a note that would sound the pitch just sounded is left out (where nothing else is left, a figure is
  shorter). Two figures of two notes and two of five in Harmonic 8-16, chords that move: 33 of 217 notes struck the
  pitch before them again, now none.
- **Journeys chosen by what the presets measure** (20.11.2026). Which twelve presets make a group's journey, in which
  order, and which are a night's stillest, was worked out from the presets' parameters alone; the bank has been
  measured all along (brightness, motion, width and noise, which the map and Find read). Now the measures make two
  thirds of the distance and the parameters a third (they tell a tuning, a hall or an effect apart, which four
  measures do not), the stillness and a stay's length are half measured, half set (the conductor's pace and the
  figures do not show in fourteen seconds), and the round is untangled so its way back to the first is no leap. By
  the measures: a journey's twelve stand 53 % further apart (they are more of its different faces), the steps between
  neighbours are 7 % shorter (p90 5 %), and the nights' presets move measurably less (-0.75 standard deviations
  against -0.32).
- **The conductor does not strike a note it has just let go, or that is sounding** (20.11.2026; Rene: "the same
  note struck several times, often briefly -- under these attacks that says nothing"). Four causes, measured over 30
  presets of the bank as played (`empy_render --note-log`, five minutes each, the conductors' 263 onsets):
  - *No rest after a release.* Noctuary's presets set a rest a pitch keeps before it may be chosen again; Empyrean
    had no knob for it and kept none. Now nine tenths of the rate (Every in Chords, Rate in Free), thirty seconds at
    the least -- four of its decisions where the conductor hurries -- and two minutes at the most; and the rest is
    the pitch's, not the key's (JI Pentatonic plays three neighbouring keys as one pitch). A conductor struck a pitch
    it had let go less than thirty seconds before in 61 of 248 onsets (24.6 %), the second in 2 of 15; now none of
    246 and 15.
  - *An exchange onto the same pitch.* Chords mode barred the note being replaced by its key alone. In a just scale
    the neighbouring key can stand two to nine cents from it (JI 7-limit, the default scale), and being the smallest
    move it won: the old voice let go and the same note began again. 22 of 59 exchanges in the new selftest 118, now
    none of 65.
  - *The other conductor's note.* The second conductor plays its own voices, so a pitch taken by both sounded
    twice, the second attack swelling over the first; hearing each other had made it likelier, a unison being the
    most consonant choice there is. Neither takes the pitch the other sounds now (an octave stays): 7 of 263 onsets
    before, none.
  - *The figures* (above). Of their 1162 onsets in the same presets, 218 had the pitch of the figure note before
    them; 121 still do, each the note of another figure or of the next round -- a motif coming round is what a
    figure is.
- **Inside:** `empy_render --note-log` prints every note begun and let go with its source (the conductors, the
  foundation, the figures) and its pitch; `Engine::M_NoteTrace` is the hook. Three selftests measured their own
  yardstick moving and were made to stand: Follow Light's conductor at a rate of two seconds (the rest's cap of four
  decisions), the figures' "comes round as it was" (the chord's last note arrives at 21 s; it passed at 40 s only
  while that exchange was the fault of 118), and the sub octave (under 55 Hz through 36 dB an octave instead of 12:
  a quarter of the foundation at 73 Hz had come through and moved with every chord; the threshold is 6 dB again).
- **Inside:** the sample rate is written in one place (`Rate.h`); the hall's prepare resets its send filter too.
- **Inside: the self-test picks its tests** (20.11.2026). A full run takes twenty minutes on the card, and it knew
  only `--from N`. `--list` numbers every test with its title, `--only 62,113-117` runs those alone, and every
  run prints each test's wall time and the five slowest; the last line stays `selftest passed`.
- **Inside: the conductors without the graphics card** (20.11.2026). Any look at what the conductors played needed a
  render on the card, 35 seconds a preset for five minutes. `Engine::auditConductor` steps the same code -- the
  conductors, the pedal, the foundation, the figures, and of the voices only whether they are free, fading or stolen
  -- on its own clock without opening the card, and `additiv_brain_audit` prints its notes: an hour of a preset in
  about three seconds. Against `empy_render --note-log` over ten presets of every kind (Chords and Free, the second
  conductor, figures, JI 7-limit, Harmonic 8-16, Subharmonic 16-8, Pentatonic, premonition, Timbre, Night Arc),
  five minutes each: 1012 notes of 1012 the same, at the same sample. A new selftest (119) keeps them together.
  What it cannot see: Follow Light over a living field (no preset of the bank has Follow Light), a modulation route
  from what the instrument hears (it reads silence), and Night Arc, which in a render follows the real sun at the
  hour it runs (the audit has no night; 415 presets have the arc, and the one among the ten agreed at 3 a.m.).
- **Inside: the music audit as a test** (20.11.2026, as Noctuary's). Every fault of the last days was found by ear
  and measured by a script thrown away after. `Tools/presets/music_audit.py` keeps the measures, in cents of what
  the tuning plays: rubs within a conductor and across the two, doublings, a pitch struck again within thirty
  seconds or while it still sounds, notes shorter than their attack, activity and silence, and of the figures a pitch
  repeated within a round or after the previous figure note, a rub against the chord, notes shorter than twice their
  attack. The ctest `music_audit` (label `slow`, five minutes) holds 200 presets for an hour each against
  `Tests/golden/music_audit.json`; with the conductors made deaf to each other it fails (doubling 0 -> 403 onsets,
  cross rub 0 % -> 10.3 % of the time). The whole bank, half an hour each, takes seven minutes: no doubling, no cross
  rub, no conductor on one note; own rub 0.01 % (19 presets over 5 %, most in the Timbre scale), conductors' onsets
  0.67 % struck again within thirty seconds (in Free mode with a fast rate, where the rest is four decisions), 0.62 %
  within 25 cents of a pitch the conductor still holds, 0.14 % shorter than their attack. The figures play 85 % of
  all onsets (4.09 million of 4.83 in the bank's half hours); 6.4 % repeat the previous figure note's pitch (another
  figure's or the next round's), 0.06 % rub, 2.1 % are shorter than twice their attack.
- **Who is playing?** (20.11.2026). The picture drew a figure's notes in the conductor's violet, so a fault of the
  figures looked like the conductor's. The figures have their own colour now, a rose, in the points, on the keys,
  in the names of the sounding notes and in the tuning's and the space's pictures; a legend in the picture's corner
  says which colour is whose, and the header's second line counts the figures' voices apart. On the Conductor and
  Figures pages the picture's corner lists who played what: the last notes the conductors and the figures began,
  newest on top, with the time on the instrument's clock, who it was in its colour and the key -- a conductor's
  exchange as the move, "D#2 -> A2". The engine hands them over through a ring of atomics: nothing on the audio
  thread waits or allocates.
- **A pitch is one voice** (20.11.2026, as in Noctuary). In a scale whose keys snap, the key beside a held note
  mostly plays a pitch two to ten cents from it, and a conductor took it as a second voice: two voices beating, the
  same note struck again (Satellite Circuit, JI 7-limit, 19 times in an hour). A conductor now takes no pitch within 25
  cents of one it holds, under whatever key -- in its free draw, an exchange, the deja vu ring and a changeover's
  pivot tone; it hears the other conductor's voices still sounding out an exchange's Overlap; a voice sounding out its
  Overlap a minor second from a new note goes within two seconds, as the replaced one already did; and a changeover
  in Free mode and the root's presence go by the pitch class the tuning plays, not by key. Over the music audit's 200
  presets, an hour each: 103 such onsets of 18026 before, 5 of 18013 after (all five in one preset in the Timbre scale);
  the pace stays (90.1 changes an hour; JI 7-limit 88.4 -> 88.3, Harmonic 8-16 and
  Subharmonic 16-8 unchanged).
- **Inside: the bank's measures in the repository** (20.11.2026). Find, the journeys and the map are made from what
  every preset measures (`additiv_presets --describe`, hours on the card), and that lay only in `work/`, which is not
  in the repository: a fresh clone could not make them again. `Tools/presets/descriptors.tsv` holds a copy, a preset a
  line; the scripts read the measurement where it is and the copy otherwise, and say which (Find, the journeys, the
  map and its routes come out byte for byte the same from either); `descriptors.py --check` (the ctest
  `descriptors`) compares the two, `--refresh` writes the copy anew. The music audit judged a figure's repeat by Hz
  printed to a thousandth, and 53 notes of the bank exactly 25 cents apart -- two keys Purity 0.75 sets there, two
  pitches to the engine -- were counted as repeats; with the rounding allowed for, none (the golden sample unchanged).
  And the ticker on the Conductor and Figures pages is checked against what was played: a new self-test (121) reads
  it twice in a render and finds the notes the trace logged, newest first, to the millisecond.
- **The night director** (20.11.2026). A Whole Night is twenty-four presets in a circle, a little over three hours,
  the same all through; a night has eight hours and a course. Night ..., beside the disk on the Journey page, writes
  one: until a time to wake or three to ten hours, from the groups the Whole Nights draw from (or one Whole Night's
  groups, or the whole bank), your favourites a little preferred. It has a form -- falling asleep over the first 30
  to 45 minutes, darker and stiller; a deep middle in waves of about ninety minutes, a little lighter and then deep
  again, the later waves a little higher; a morning over the last 30 to 45 minutes, brighter and a little more
  moving, ending in the Dawn Choruses -- drawn as a curve of measured movement and brightness, each a share of the
  presets it chooses from. Each step is the preset closest to the curve that still sounds like the one before, none
  twice; each stays as in the journeys' Nights, three to fifteen minutes by how much it moves by itself. New dice
  makes another. The night becomes the journey you are writing (the timeline shows it, the disk saves it under its
  name); nothing starts by itself, and at its end the last preset stays. Over nine nights of 3, 8 and 10 hours: the
  length within 0.05 % of what was asked, the movement in the curve's order (Spearman 0.93 at the least; a random
  choice -0.08), a step between neighbours of 0.43 spreads at the most where the Whole Nights take 1.04. Empyrean
  Journeys lists three of them (6, 8 and 10 hours) to render. `additiv_night` and `Tools/presets/night_plot.py`
  print a night as a table and draw it against its curve.
- **A figure never strikes a pitch that still sounds, and its notes arrive** (20.11.2026; Rene: "the same note
  struck several times, often briefly -- under the long attacks that seems pointless"). The conductors were mended
  the night before; what was left were the figures, 85 % of the bank's onsets. A figure only kept off the pitch of the
  notes either side of it in its round: 14.9 % of the bank's figure notes began on a pitch a figure still sounded --
  another figure's note, or one of its own round still ringing (a motif like C-E-C whose first C has not died away) --
  and 2.1 % were let go before their own attack had swelled in, wherever Figure Pace was shorter than about one and a
  quarter Figure Attacks (a sung line of a 2.6 s pace under a 2.6 s attack). Now no figure note begins within 25 cents
  of a figure note that is held or was let go less than half its release before (the release falls in five time
  constants, so half of it leaves the note 22 dB down, a tenth of its amplitude): a figure is composed so that its own
  round does not do it, and where another figure would, the note moves for that round to the nearest free note that
  fits the chord, or is left out where none is. And a figure's notes come at least twice its attack apart: under a long
  attack a line holds fewer notes rather than faster ones, and every note is held for twice its attack at the least.
  Over the whole bank (half an hour each, without the card): figure notes on a pitch still sounding 608428 -> 5, let go
  before they had arrived 86821 -> 0, the pitch of the figure note just before 6.3 % -> 2.3 % (the rest lies further
  back); 7.9 % of the figure notes are moved for their round, 1.0 % left out, and the figures play 1.4 % fewer notes
  (no group more than 7 % fewer). The conductors play exactly as before. 1160 presets play their figures at a slower
  pace than Figure Pace says (343 of them had let notes go early). The loudest moment of 40 presets with figures, as
  played: median 0.0 dB, at most -2.4 dB -- the bank's levels stand.
- **Never again** (20.11.2026). The browser had favourites; now it has their counterpart. Beside a row's star, a ring
  with a bar through it marks a preset never again: the arrows in the header step past it, the night director never
  takes it into a night (on the Journey page and Empyrean Journeys' three nights), and a journey passes over a step
  that names it -- it glides from the step before into the one after, without a cut (a journey all of whose presets are
  marked plays as written). The preset stays in the browser, dimmed, so it is still found by its name and taken when
  chosen; the category Never again lists them all, and a second click takes one back. The list is a plain text file
  beside the player's settings (never_again.txt next to player.settings, where the favourites are, one name a line),
  read when first needed, written at once and whole when it changes, never when the instrument starts; a missing or
  garbled file is an empty list or the names in it. A self-test (125) writes and reads it back, feeds it a garbled
  one, and checks that a night of eight hours takes none of 28 names from it and that a journey of eight steps with
  three of them marked -- once through, in circles, marked while it runs -- never plays them.
- **Inside: one conductor for the family** (20.11.2026, plan A1). The conductor lay three times, in Noctuary,
  Empyrean and Zodiacal, and every fix of 19./20.11. was carried across by hand. Empyrean's
  `Core/include/additiv/ClusterBrain.h` is now generated from the family's one canonical file (Noctuary's
  `Tools/family/ClusterBrain.h.in`, copied with its `sync_brain.py` into `Tools/family/`); the ctest `brain_in_sync`
  fails when the header is not what the sync writes, and the next change to the conductor arrives by copying the two
  files again. What came with it changes nothing that plays: Root Every as a parameter of the conductor at Empyrean's
  old 240 seconds (the 720 is three of it, exactly), and a reason for every note let go that only a tool reads. The
  music audit's 200 presets, an hour each, give the same numbers and the same line for every preset, byte for byte.
- **Journeys that do not rub where they glide** (20.11.2026, plan D2). That a journey's neighbours measure alike was
  a promise, not a check. What a glide does: at its middle the scale and its root change, every note that sounds keeps
  its key and slides into the new tuning within seconds, and the conductors go on with their chord -- in JI 7-limit,
  whose keys snap, a sixth of the keys move by about a semitone between two roots, between two scales half of them.
  Measured over all 6600 glides of the 531 journeys (the conductors without the card, `journey_transitions.py`): in
  1305 (19.8 %) a note of the chord leaving and one arriving stood a minor second apart for more than five seconds
  (12 s on average over all glides). The journeys are made anew with a cost for a glide between two tunings (another
  root of one scale, another scale; never a tritone between two roots) and the pairs measured as broken kept apart
  where another order allows (`Tools/presets/journey_bad_pairs.tsv`): 708 glides (10.7 %, 6.7 s on average), none
  between roots a tritone apart (319 before). The same presets in each journey; the step between neighbours by the
  measures is 5 % longer (median 4.6 %), a journey's spread and its stays are unchanged. The ctest `journeys` holds it.
  On the card, a sample of 78 glides: the level fell or rose more than 3 LU beyond what either preset does by itself
  in 16 of 67 before and 8 of 52 after; the deepest holes (13 to 53 LU at the glide's middle) belong to a few presets
  whatever their neighbour. They are the presets' own (plan D2b): played alone, without any glide, Travertine Atrium
  falls as deep over the same seconds (its conductor strikes at 25 s and next at 61 s, every note gone in seconds),
  Seething Eddy Light, Scintillant Rigel and Answering Reply likewise, and a glide of a single knob made the same
  hole; the yardstick, the first 25 seconds after the chord was filled, had not seen them. Counted against both
  presets played alone (`journey_transitions.py alone`), none of the 78 glides of the sample (all rendered now) falls
  or rises more than 3 LU beyond them -- 13 did by the old count; with the rubbing, 4 broken instead of 16.
- **Sounding notes keep their pitch where a glide changes the tuning** (20.11.2026, plan D2b; on since Rene heard
  it the same evening). At a glide's middle the scale, its root and the key mapping change, and every note that
  sounded slid to its key's pitch in the new tuning -- in more than half of the journeys' glides by a quarter tone or
  more. Now a note that sounds then keeps its pitch in hertz until it ends; notes struck afterwards are tuned anew. The
  conductors', the foundation's and the figures' notes, not a key a player holds; the conductors and the figures judge
  such a note by the pitch it really has. Over all glides of the journeys, without the card: a sounding note moves by
  a quarter tone or more in 11 of 6600 instead of 3475 (52.7 %), a semitone rubs between the leaving and the arriving
  chord for more than five seconds in 439 instead of 708 (6.7 s to 2.5 s on average) -- but in 317 glides a kept note,
  foreign to the new scale, rubs for longer than before. So the journeys were ordered anew for it (20.11.2026, the
  same presets in each, the same costs as in D2): every glide measured with sounding notes kept, the pairs that rub
  for more than five seconds so -- and the three whose level still falls or rises more than 3 LU beyond both presets
  alone -- kept apart (1075 pairs, from 4089 measured on the old instrument), measured again until no glide of the new
  order was unmeasured. Of the 6600 glides 154 rub for more than five seconds (439 in the order before, both judged
  with notes kept), 0.9 s on average (2.5 s); 484 of the 531 journeys play in another order, and the step between
  neighbours by the measures is 2 % shorter. The worst glide left: Pressure-Sung Cantors into Drowned-Voice Assembly
  (Abyssal Choirs - Night), 198 s.
  `Engine::setHoldPitch(0)` and the tools' `--hold-pitch 0` (`empy_render`, `additiv_brain_audit`,
  `journey_transitions.py`) play the instrument as it was, byte for byte; no knob or preset sets it.
- **The family hears itself: "Hear leader"** (20.11.2026, plan E3; on since Rene decided the same evening). A
  leader in the family jam now also says the notes its conductors sound (`/family/notes`, in hertz as they sound), and
  a follower with Hear leader on (Settings > Family jam; a settings file that stores the choice keeps it) weighs its
  choices against them and lets go of a held note the leader's new note stands a semitone or a tritone against.
  Measured offline over 13 preset pairs with Noctuary, an hour each way and 5 % of the messages lost: the two
  conductors stood a semitone apart 65 to 69 % of the time, with it 0.02 to 0.03 %. Without a leader on the network
  nothing changes. Not yet tried with two running instruments against each other.
- **A harmonic frame for the conductors** (25.11.2026, the family's conductor). Rene, after hearing all three ambient
  synths: the chord progressions -- the slow way from one chord to the next, which the conductor is there for -- did not
  fit. Measured, every note had been weighed on its own against the root: under Steel Span the second conductor laid the
  second degree under the root for two minutes and the notes above it held no chord at all. Both conductors now keep to
  one chord at a time (Frame, 1 by default; 0 plays as before). The bass follows the rule of thumb Rene sent: under 100
  Hz the root alone, up to 200 Hz the root and its fifth or octave, and no second or third whose lower note is under 200
  Hz. Above it stands one chord built on the scale's own degrees, of the kinds that float -- sus2, sus4, add9, minor
  add9, major and minor sevenths and ninths, 6/9, fourths or fifths stacked; never a dominant seventh; on a just scale
  the harmonic seventh 7/4 and the otonal 4:5:6:7:9. A chord stands four to eight units of a third of the event rate,
  uneven, then one or two of its tones move by a semitone or a whole tone, the parsimonious moves of Neo-Riemannian
  theory; now and then it comes home, and three roots in ten swing between two chords. The tones that left go one at a
  time, so one chord dissolves into the next. A scale of more than seven pitch classes gets a mode per root (Dorian,
  Aeolian, Lydian, Ionian, Mixolydian; the dark families Phrygian or Aeolian). The conductor is one source for the three
  instruments (Tools/family/ClusterBrain.h.in). The frame lets a voice go only once its attack is over: the conductor is
  told the attack now (the arrival repairs stay off, as decided on 20.11.), and over the music audit's 200 hours 5 notes
  went before it, 22 before the frame.
- **The figures are out of the bank** (25.11.2026). Rene: "Die Near-Melodien im Eno-Style klingen furchtbar ... Das
  sollten wir weglassen, wenn wir es nicht substantiell verbessern koennen." The 8430 presets that had figures have none
  now; nothing else in them moved. The Figures page stays, for a sound made by hand.
- **Darker highs** (25.11.2026). Rene: too noisy up high, low notes too bright, the whole too bright. Two new stages, on
  by default. Key Dark rolls off every partial on the card at 24 times its pitch, between 1.5 and 14 kHz, 12 dB an
  octave, so a low note loses the presence its harmonics, counted per note, put there. Tame Highs takes presence and air
  down where they stand over Robert Rich's calm recordings (159 measured: presence -23.6, air -39.9 dB of the whole; the
  aims a dB under), by second-order shelves at 1.8 and 6 kHz up to 15 dB, quick to cut and slow to give back --
  Zodiacal's tamer, now in all three. On twelve presets as played (five minutes each): presence -16.3 -> -23.5 dB of the
  whole (Rich -23.6), its loudest tenth -12.8 -> -21.5, the brightest preset (Leafy Fernbrake) -7.7 -> -15.4; the air
  -30.3 -> -44.4 (Rich -39.9). The bank's levels were measured before; it is measured again.
- **The Microshift ensemble clicked** (26.11.2026, found in Noctuary). Its right-hand shifter, the one tuned down, handed
  over to a tap 400 ms from where the old one stood at the end of every 200 ms ramp: a click every 40 or 50 seconds.
  The new tap now starts a ramp nearer going down, as it starts a ramp further back going up.
- **Chord changes you hear** (26.11.2026, the family conductor). The frame now likes two tones that move and a chord on
  another degree best, a chord stands three to five units instead of four to eight, and the tones the chord left go a
  sixth of the rate apart instead of a quarter. The second conductor, where its register held nothing the bass rule
  allows, looks an octave higher instead of staying a voice short.
- **Chords voiced open** (27.11.2026, the family conductor, found in Noctuary's Dream Depth: "sehr viele Sekunden").
  Under the frame no second stands close under C6, whichever conductor holds the other note: the ninth sounds as a ninth,
  the major seventh as a seventh. The old rule took a close second down only under middle C and only against the
  conductor's own notes, and the welcome of a chord tone not yet sounding won it back; the Seconds knob now seeks only
  the spread second under the frame.
- **The frame plays pieces** (27.11.2026, the family conductor, after Rene's paper "Harmonik im (Dark) Ambient" and its
  56 measured albums, whose pieces run into each other). A piece lasts what theirs do (seven minutes in the middle), the
  root moves only where one ends, and each moves its own way: still on one chord, a field of the mode's tones, a
  pendulum of two chords or a loop of three or four. The chord's third is voiced first and the Thirds knob picks the
  kinds (open chords under -0.3); the lowest voice stands on the root or its fifth; Mixolydian is the commonest mode and
  Lydian the rarest; a dark piece with a minor second in its scale may carry the spread minor ninth over the root.
- **A cast of sounds** (27.11.2026, plan "Motion"; Rene: "sehr, sehr statisch" -- one preset for the first conductor,
  another for the second). Up to three other presets lend their sound to some of the conductors' notes: in a journey
  its other steps (the next, the one before, the one after next), otherwise the 3rd, 8th and 16th nearest preset on the
  map. A guest brings what makes a note's timbre -- the cloud's spectrum, width, drift and shimmer, its streams, air,
  filter, motion, the harmonics' own lives, horizon, grains and lines; the envelope, the conductors, the planes, the
  space, every effect, the master and the modulation stay the preset's own. Every note keeps the sound it began with
  until it has rung out, and a guest's place is given to another preset only while none of its notes sound. A guest's
  notes are as loud as the voice's own, corrected by a quarter of the two presets' levelled gains (at most 6 dB).
  With every piece the frame plays, a new pair: the first conductor's notes one sound and the second's the other (or, one time in
  Registers, the low notes one and the high ones the other); at least one of the two changes, and the preset's own
  sound keeps coming back. A preset that needs what the engine holds once for every voice -- the seasons' rotation,
  Talbot's system, or a landscape for Aurora other than the playing preset's -- is no guest. The Figures page has the
  Cast row (Cast, Cast Pieces, Registers, Guest Level); a player's own preset has no guests. `empy_render --cast
  auto|off|"Name;Name;Name"` (off by default) and `--cast-force N`; `--note-log` prints the sound each conductor's note
  took (`C,<s>,<note>,<source>,<sound>`).
- **Every note a little different, and pieces with a form** (27.11.2026, plan "Motion"). Vary (0.3 by default, the
  Cast row): each conductor's note begins with its own brightness (+-15 % at 1), cloud width (+-25 %), attack (0.75 to
  1.5 times) and place (+-0.08), and a slow swell of its level (up to 2 dB, a period of 20 to 60 s) -- where the preset
  breathes, its breath's depth and rate are varied instead. Form (0.5): a piece sets out, rises and recedes -- at its
  edges the conductors play fewer notes, darker (by up to Form x 30 %) and farther (by up to Form x 0.2); at its height
  the preset as it is. Answer (0.5): the second conductor waits for the first to speak and answers shortly after. Pace
  (1): how often anything begins. A note keeps what it began with; the frame waits for the longest attack Vary allows.
  The frame's pieces stand still less often (still 10 and field 20 in a hundred, were 20 and 25).
- **Journeys keep their key** (27.11.2026, as in Noctuary). A journey's step came in its preset's own key, a semitone
  or a tritone from the step before as often as not, while both sounded through the glide. A step now keeps its own
  key unless it lies a semitone or a tritone from the one before; then it comes in the same key, or the fifth
  (`journeyKey`, Journey.h; the instrument, `empy_render --journey` and Empyrean Journeys). The first step keeps its own.

## 1.0.0 (17.10.2026)

The first public release: an additive synthesizer that does on a graphics card what no processor could -- and then
keeps going.

- **320,000 partials in real time.** Sixteen voices of twenty thousand sine waves each, every partial with its own
  frequency and glide, three envelopes (loudness, pitch, place), the filter's exact response at its frequency and its
  distance -- in one CUDA graph per block: on an RTX 5090, twelve voices sounding, 0.10 ms of GPU time per block of
  2.7 ms, 0.17 ms with every effect on. The sum in a fixed order, so a render is bit-identical every time.
- **A reverb made of the instrument's own stuff:** a modal hall of 65,536 decaying resonances on the card, tuned to the
  scale, that remembers what it heard over minutes to hours and rings longer there; a spectral echo of 500 bands.
- **Physics as sound:** a lattice-Boltzmann fluid the notes blow ink into, a room simulated as air (the wave equation
  on 250,000 cells, with a time-reversal mirror), Lenia and Turing fields, Kuramoto sync, chimeras and swarmalators,
  a slime mould between the harmonics, a gong's energy cascade, an Aeolian harp whose vortices lock onto a harmonic,
  thunder from a lightning channel laid out anew at every strike, a frozen lake cracking in its critical state, a
  night chorus of two thousand insects and frogs.
- **The sky and the deep:** a star's oscillations (asteroseismology: a sun, a red giant, a white dwarf), a black hole
  that redshifts the partials falling in and lenses the rest into a ring, black holes merging, hydrogen's spectral
  lines with their Zeeman triplets, twinkling through Fresnel turbulence, the ocean's deep sound channel traced ray by
  ray, whistlers in the magnetosphere, giant vocal tracts singing kargyraa.
- **The ear:** binaural per partial (head shadow, pinna, the time round the head, each of 20,000 partials at its own
  point), a melody heard only between the ears (dichotic pitch), streams that part and fuse by common fate, Risset's
  rhythm that slows for ever.
- **Tuning that listens:** a conductor in just intonation that changes one voice at a time; Self-Tune pulls nearly
  meeting harmonics together; Sethares' scales from the cloud's own spectrum; the root walking as a quantum wave on the
  Tonnetz.
- **A mind of its own:** a reservoir of 2048 neurons on the card as a modulation source, the instrument dreaming of
  what it played (a modern Hopfield network over its own spectra), macros taught by example, presets found by a
  recording, a preset map that grows itself (MAP-Elites).
- **16384 presets** in 256 groups, each levelled by its loudness as it is played (ITU-R BS.1770) and placed on a map
  by how it sounds; glides in which the partials themselves travel and filters move into each other by transport; 531
  journeys, nineteen of them whole nights.
- **Real time on Windows:** a render-ahead ring (two host blocks and ten milliseconds), MMCSS, and Windows' REALTIME
  GPU class, so another program's graphics cannot hold the card.
- **New since 0.26.0:** the render app writes its score cues and chapters beside a journey (`--cues`, `--chapters`)
  for KaleidoscopeEnhanced and Heliacal; the signal flow (`docs/flow.png`), the demos (`Tools/demo/make_demos.py`), the
  social preview, and the publish script.

## 0.26.0 (16.10.2026, not released)

Journeys to take along.

- **Empyrean Journeys:** a small program beside the instrument (Start menu, EmpyreanJourneys.exe) that renders
  journeys into files -- WAV or FLAC at 24 bits, Ogg Vorbis or MP3 at 320 kbit/s -- faster than real time, the
  instrument running offline as a journey plays it (every preset glided into, the conductor playing on). A table of
  every journey, the instrument's and yours, with its steps, its length and its shortest to longest, searched and
  sorted; several chosen are rendered one after another, with progress, speed and time left, and can be cancelled.
  The dice are cast before a rendering begins, so the panel tells its exact length; the passes of a cyclic journey,
  a fade over the last twenty seconds, the night arc as from 23:00. It sets every partial 94 times a second instead
  of the instrument's 375 -- about three times faster, the same sound (only Scintillation's quickest twinkle a little
  smoother); "Exactly as the instrument plays" renders sample for sample. The same from the command line
  (`--render NAME --format wav|flac|ogg|mp3`, `--list`), and a self-test of every format and the queue (ctest
  `renderapp`). Built on the family's render app (Tools/renderapp: RenderKit.h, the window, the queue, the files),
  which the other instruments share with their own sources.
- **Journey lengths:** the instrument's journey box shows every journey with its length (a pass at the middle of its
  ranges). The timeline under it counts a glide within its step, as a journey plays it -- it drew the glides ahead of
  the stays, and every journey looked longer by them (Whole Night - Plasma & Voice: 7:54:00 instead of 6:24:00).
- **The bank levelled as it is played:** every preset's level measured as the panel plays it -- its conductor on, the
  chord at once, 45 seconds for the halls, the floor and the conductor to build up -- instead of a fixed chord with the
  conductor off, which put presets up to 6 dB (in places 25) above or below their neighbours. The loudest were
  measured at their own gain, past the output's soft clip, which had made them seem quieter than they play (by up to
  10 dB). Only the master gain moves; the bank's middle stays where it was.
- **Time Mirror fixed:** with the conductor playing, 44 of the 48 mirror presets in a wave room rose to full scale
  within a minute -- the room's uniform pressure, never heard, sent back on every step of the window. The mirror's
  recording and the room's output are high-passed now, and a governor takes the mirror back should a room ring on.
  The mirror is subtler for it: much of its swell was that pressure.

## 0.25.0 (16.10.2026, not released)

Plasma and voice. 1024 presets; 16384 in all.

- **Magnetosphere** (Night): the Earth's magnetic field as a VLF radio hears it -- whistlers (a lightning click drawn
  out along a field line into a falling tone, with its echoes; every strike of Thunder sends one), the dawn chorus
  (rising tones in bursts, like birds), plasmaspheric hiss. Whistlers, Dispersion, Dawn Chorus, Gyrofrequency, Hiss.
- **Throat** (Dreams): the throat of the abyss -- up to four vocal tracts of a giant's length (Kelly-Lochbaum), singing
  the root, its fifth, its octave; Kargyraa closes the ventricular folds every other cycle, an octave below, as in
  Tuvan and Tibetan chant. Tract, Kargyraa, Vowel, Throats.
- **16384 presets:** sixteen new groups of plasma and voice (Whistler Nights, Sferic Storms, Dawn Choruses, Radio
  Auroras, Plasma Hiss, VLF Receivers, Monk Drones, Kargyraa Halls, Giant Throats, Vowel Tides, Abyssal Choirs,
  Overtone Caves, Throat & Thunder, Cosmic Chant, Ionosphere, Voices of the Void); 531 journeys, nineteen whole nights.

## 0.24.0 (16.10.2026, not released)

Light and depth. 1024 presets.

- **Scintillation** (Cosmos): the partials twinkle as starlight does -- a drifting screen of turbulence, every band
  heard through its own Fresnel zone, bright and dark patches wandering over pitch and time. Scattering, Drift.
- **Spectral Lines** (Cosmos): Lines draws every harmonic to a line of hydrogen's spectrum (Pfund at the note up to
  Lyman six octaves above); Heat is the lines' Doppler width; Zeeman splits them into slowly beating triplets;
  Absorption carves hydrogen's dark lines, on the key's tonic, into everything that sounds.
- **Wreck** (Cosmos): a derelict's structure -- hull, tank, truss, plate, its modes worked out from a mass-spring
  model (Tools/presets/make_wreck.py) -- struck by micrometeorites and creaking in thermal snaps, most at dusk and dawn
  with the night arc. Structure, Wreck Size, Hits, Snaps, Ring.
- **Deep Channel** (Rooms): the ocean's sound channel -- rays traced through Munk's profile; a sound comes back as a
  swell of arrivals that ends at once, darkened by the water. Range, Off Axis.
- **15360 presets:** sixteen new groups of light and depth (Twinkling Stars, Turbulent Light, Hydrogen Choirs, Balmer
  Bells, Zeeman Fields, Dark Lines, Nebula Glow, Derelict Hulls, Orbital Tanks, Broken Trusses, Perforated Plates,
  Thermal Snaps, Deep Channels, Ocean Crossings, Whale Roads, Lost Signals); 498 journeys, eighteen whole nights.

## 0.23.0 (16.10.2026, not released)

Stars and gravity: a page Cosmos, the redshift hall. 1024 presets.

- **Star** (Cosmos): a star's oscillations, as asteroseismology hears them, transposed into the audible -- hundreds of
  modes, each kept ringing by the convection's noise (a Lorentzian line). A Sun (an almost even comb, its pairs of
  lines drawing together with age), a Red Giant (clusters of narrow mixed modes), a White Dwarf (gravity modes evenly
  spaced in period: an undertone series). Star Age, Spin (the azimuthal orders, a slow chorus), Star Pitch.
- **Black Hole** (Cosmos): partials fall into it -- redshifted, dimmed, drawn to it, frozen at the horizon --, the
  light behind it is bent into an Einstein ring and brightened. Fall, Hole Place.
- **Merger** (Cosmos): now and then two black holes merge -- the wave rises for minutes from half a hertz (felt first
  as the field's width breathing faster and faster), becomes a tone in the bass and rings down in the hole's
  quasi-normal modes. Ringdown, Mass Ratio, Inspiral; the source Merger.
- **Redshift** (Hall): the modal hall's modes glide down for ever and are reborn at the top -- every tail sinks.
  Redshift Time.
- **14336 presets:** sixteen new groups of stars and gravity (Sun Songs, Red Giants, White Dwarfs, Spinning Stars,
  Ageing Stars, Star Choirs, Accretion Disks, Falling Light, Einstein Rings, Mergers, Distant Mergers, Redshift Halls,
  Receding Light, Cosmic Floors, Quiet Universe, Gravity's Choir); 465 journeys, seventeen whole nights.

## 0.22.0 (16.10.2026, not released)

The floor. Measured with the conductor playing, a quarter of the bank had a thin bass: its foundation went through
formant and band-pass filters, or rain and harps covered it. Now every preset stands on one. 1024 presets.

- **The foundation keeps its depth:** whatever filter the sound goes through, the foundation's fundamental and second
  harmonic come through it.
- **Floor** (Conductor): the share of the sound under 150 Hz the foundation holds at the least -- raised slowly, by
  up to 12 dB, while the rest covers it.
- **Pedal:** the foundation holds its note while the root moves, for up to three minutes, or for ever on the key's
  tonic: an organ point.
- **Pressure:** a share of the foundation's partials a beat above the rest -- the floor pulses slowly, as two organ
  pipes a hair apart do. Pressure Rate.
- **Sub Octave, Fifth, Breath:** a voice an octave under the foundation, one a fifth above it, swelling and ebbing.
- **Every preset has a floor:** a foundation wherever the conductor plays (2387 presets that floated got one) and
  Floor's share; nothing else changed.
- **13312 presets:** sixteen new groups of deep floors for dark ambient (Organ Points, Pressure Drones, Sub Abysses,
  Fifth Pillars, Breathing Floors, Cathedral Depths, Abyssal Plains, Black Monoliths, Iron Pedals, Tectonic Hum,
  Cavern Drones, Undertow, Low Chapels, Night Pressure, Deep Bells, Floors & Storms); 432 journeys, sixteen whole
  nights. The Nocturnes' "Nachtmusik" presets are now "Small-Hours Air".

## 0.21.0 (16.10.2026, not released)

A night chorus of insects and frogs, a time-reversal mirror in the wave room, a map that grows itself, and the whole
bank levelled anew by its loudness. 1024 presets.

- **Night Chorus** (Night): two thousand insects and frogs over the field, eight kinds -- field and tree crickets,
  katydids, mole crickets, peepers, tree frogs, bullfrogs, toads --, each calling in a band of its own (the acoustic
  niche). Every caller is a clock; a call of its own kind heard close enough resets it (Greenfield's inhibitory
  resetting), so neighbours fall into step or into turns, and a caller about to call into a louder one of another kind
  in its band waits for a gap. Who Calls (a meadow, the treetops, a pond, all), Warmth (warm insects call faster:
  Dolbear's law; the night arc cools the night), Answering, Tuned Calls.
- **Time Mirror** (Rooms): sixty-four cells round the listener in the wave room listen for a window, then send it back
  reversed -- the waves run back to where they came from (Fink's time-reversal mirror): every sound returns as a swell
  converging on its source. Two strokes, so it never hears itself. Time Mirror, Mirror Window.
- **The map grows itself:** `Tools/presets/grow.py` (MAP-Elites) keeps the best sound in every cell of the map,
  mutates them, renders and measures the children as the bank is measured (`additiv_presets --evaluate`) and keeps the
  new ones -- nearer the player's stars when there are any -- as user presets in Documents/Empyrean/Presets/Grown,
  levelled like the bank. The plugin now lists user presets from subfolders too.
- **Loudness:** the bank measured anew, every preset by its loudest three seconds weighted as the ear weighs them
  (ITU-R BS.1770, LUFS) rather than its loudest second's RMS, which weighed a wave room's bass as much as a rain's
  glints; measured by day, so the night arc does not count.
- **12288 presets:** sixteen new groups of choruses and mirrors (Cricket Meadows, Katydid Treetops, Frog Ponds, Summer
  Nights, Warm Evenings, Cool Nights, Answering Choirs, Tuned Choruses, Time Mirrors, Reverse Halls, Mirror Chapels,
  Converging Halos, Storm Choruses, Lake Nights, Night Concerts, Nocturnes); 399 journeys, fifteen whole nights.

## 0.20.0 (16.10.2026, not released; its presets came with 0.21.0)

The night: an Aeolian harp in the wind, thunder, singing ice; streams that part a voice or fuse it; Risset's rhythm;
the real night where you are; the dream's journal; the headset in the cloud. A page Night, 1024 presets.

- **Aeolian Harp** (the new page Night): twelve strings in the field's wind, tuned to the chord. Each sheds vortices
  that lock onto one of its harmonics -- Facchinetti's wake oscillator, a van der Pol oscillator coupled to the string
  -- and jump to the next as the wind changes. Harp Pitch, Gauge.
- **Thunder** (Night): every strike lays out a lightning channel of its own, tortuous at every scale and branched; each
  of its four thousand segments sends an N-wave (Few), clapping across the line of sight, rumbling along it, heard as
  late as it is far and with the air's absorption. Storm Distance, Rumble; the source Lightning flashes at the strike.
- **Singing Ice** (Night): a frozen lake as a sheet of slider blocks in its critical state (Olami, Feder and
  Christensen), cracking in avalanches of every size; each crack a chirp falling from the highs, as bending waves in
  ice are dispersive. Ice Thickness, Cold.
- **Streams** (Dreams): the partials parted into streams -- odd and even, by three, registers, members -- each with a
  vibrato and tremolo of its own, so the ear hears several sounds (Bregman's common fate); Fusion moves them as one
  again.
- **Risset** (Dreams): the voices pulse in Risset's rhythm that slows (or quickens) for ever and never arrives.
- **Night Arc** (Night): the sun's height where you are (Settings > Night arc; at first the main city of your time
  zone) as a night of 0 .. 1 that darkens, slows and widens the sound; the source Night for the matrix.
- **Dream Journal** (Dreams): the dream's newest thousand memories kept with the project, and dreamt on when it opens.
- **Headset** (Rooms) and **Empyrean for Meta Quest** (Quest/): the app sends the head's turn and the hands; Head
  Tracking keeps the binaural cloud and the thunder in place, Hands puts them into the wind, the halo, the wave room
  and the slime mould's trail. Built, not yet tried on a headset.
- **Faster:** a resting feature's kernels are switched off in the CUDA graph; the modal hall rings four modes a thread;
  the swarm's forces spread over 64 blocks; the presets measured in parallel. The kernels live in Core/src/gpu, a file
  a subject.
- **11264 presets:** sixteen new groups of night and illusions (Aeolian Harps, Harp Gardens, Distant Storms, Summer
  Storms, Rolling Thunder, Singing Lakes, Frozen Nights, Thin Ice, Twin Streams, Fusion Choirs, Parting Clouds, Endless
  Ritardando, Endless Accelerando, Night Arcs, Inside the Cloud, Night Weather).

## 0.19.0 (16.10.2026, not released)

A room simulated as air, a topological insulator of sound round the listener, and a conductor whose root walks as a
quantum wave on the Tonnetz. A page Rooms, 1024 presets.

- **Wave Room** (the new page Rooms): the voices sound in a room simulated as air -- the wave equation on a grid of a
  quarter of a million cells, eleven centimetres apart, six thousand steps a second, on the graphics card. Its modes,
  its standing waves and its flutter happen of themselves below about 1.5 kHz. Every voice stands where it is, the
  listener's two ears hear it; Room Size, Walls, and Listener -- walk through the room and the bass swells and thins.
- **Halo** (Rooms): a topological insulator made of sound (Qi, Wu and Zhang's Chern insulator on a disc of 441 sites
  round the listener). Every note of the chord strikes its rim from a direction of its own, and what it starts runs
  round you one way only, past any disorder inside (topological protection); made trivial, it stays where it was
  struck. Once Round, Way Round, Topology, Disorder.
- **Quantum Walk** (Conductor): the conductor's root moves as a continuous-time quantum walk on the Tonnetz (fifths
  and thirds): a wave over the twelve pitch classes that spreads and interferes, looked at every so often -- the root
  moves to where it is found and the wave partly collapses there, so it remembers where it might have gone.
- **10240 presets:** sixteen new groups of rooms and topology (Chapel Air, Stone Halls, Curtained Rooms, Walking Rooms,
  Standing Waves, Halo Rings, Counter Halos, Edge States, Still Halos, Halo Chapels, Quantum Harmony, Interference
  Nights, Tonnetz Walks, Quantum Halos, Resonant Spaces, Topologies); the presets before are as they were.
- **empy_render --log S:** a line of its numbers every S seconds (the halo's and the walk's among them).

## 0.18.0 (16.10.2026, not released; its presets came with 0.19.0)

The wind brings weather -- rain, leaves, a sea --, a plate everything rings blooms, the partials swarm round the
listener or crawl as a slime mould between the harmonics. A page Weather, 1024 presets.

- **Rain** (the new page Weather, with the Wind and the Chimes): drops fall over the field where the showers are, and
  the wind carries the showers across. On water each drop traps a bubble that sings (Minnaert's resonance, as van den
  Doel measured it, rising as it rises), on leaves it ticks, on stone it clicks, on a tin roof it rings the sheet; tuned,
  the bubbles and the roof sing the scale.
- **Leaves** (Weather): four thousand clusters over the field rustle as the wind where they stand blows, harder in its
  gusts -- broad leaves, pine needles, grass, dry leaves.
- **Surf** (Weather): sixty-four trains of swell run onto a shore along the field and come in sets; the crests foam where
  they break -- sand hisses, pebbles crackle in the backwash, rocks boom. The wind raises the waves.
- **Bloom** (Effects): a large plate of 32768 modes that the voices, the chimes and the weather ring. Its energy climbs
  into the high modes, as a tam-tam's shimmer blooms after the stroke (the cascade of weak wave turbulence, the energy
  kept), and its pitch rises with the energy like an opera gong's.
- **Swarmalators** (Motion): a thousand oscillators swarm in the plane round the listener while they synchronise; the
  partials ride them, placed and pulsing -- a ring whose pulse circles you, all pulsing as one, turning clusters, a still
  disc.
- **Physarum** (a mode of the Field): a share of the partials crawl as a slime mould over a trail the harmonics feed;
  veins grow between the harmonics and the partials glide along them.
- **The pages:** Ripple moved to Harmonics, Memory to Dreams.
- **9216 presets:** sixteen new groups of weather and growth (Rain on Water, Tin Roofs, Forest Rain, Stone Gardens,
  Rustling Woods, Pine Winds, Seashores, Pebble Beaches, Storm Coasts, Tam-Tam Halls, Thunder Sheets, Swarm Rings,
  Firefly Swarms, Slime Veins, Mycelium Nights, Weather Gardens); the presets before are as they were.

## 0.17.0 (16.10.2026, not released)

Four layers that are not notes, made for the night -- a field of chimes in a wind, a melody heard only between the ears,
a dream of what was played, the conductor's notes heard coming -- and timbres that come back. A page Dreams, 1024 presets.

- **Chimes** (the new page Dreams): 2048 tuned chimes hang over the field, left to right and near to far, in a real
  simulated wind (a lattice Boltzmann flow, vortex streets shed from three posts). Each clapper is a pendulum the wind
  swings; gusts cross the field and the chimes ring in waves. Tubes, glass, bamboo or bells, tuned to the scale; Wind
  and Gusts.
- **Phantom** (Dreams): noise the same in both ears except where a pitch turns the phase between them -- the brain
  hears a faint, clear tone there that is in neither ear (Huggins' pitch). With headphones. It carries a slow melody
  of its own, the notes that just ended, or the chord; heard dry, after the rooms and echoes.
- **Dream** (Dreams): every three seconds the instrument keeps what it heard, if it is new, and a dream wanders among
  these memories by association (a modern Hopfield network), sung far off: over a night the harmonies of hours ago
  come back, blurred and linked.
- **Premonition** (Dreams): the conductor's notes are heard coming -- their cloud swells wide and far before they
  begin, as a reverb backwards, and is drawn into them.
- **Talbot** (Harmonics): the first 24 harmonics evolve as a wave function. Revival: the timbre falls apart, stands
  upside down half way and is whole again after the period, lingering at each (Talbot's effect); Bloch: the energy
  climbs the harmonics and comes back.
- **8192 presets:** sixteen new groups of dreams and phantoms (Phantom Choirs, Inner Voices, Talbot Carpets, Bloch
  Tides, Glass Forests, Bamboo Groves, Wind Tubes, Temple Winds, Storm Gardens, Dreaming Rooms, Night Memories,
  Premonitions, Breathing In, Phantom Gardens, Lucid Dreams, Elsewhere); the presets before are as they were.
- **Icon:** the program carries the icon drawn for every size (Deploy/empyrean.ico); a build could keep the old one,
  JUCE making it only when CMake configures.

## 0.16.0 (15.10.2026, not released)

The harmonics get lives of their own: registers that overblow, seasons of overtone families, avalanches, a floor that
opens beneath a held chord. And grains, a horizon, breathers on the ripple, 1024 more presets.

- **Overblow** (the new page Harmonics): every note's registers -- its fundamental, its octave, its twelfth, its double
  octave -- compete for a breath, as in a flute. The register that sounds holds on, so a note jumps up later than it
  falls back, and one near the edge flickers between two. The breath: the knob, how hard the note is played, and MPE
  pressure (the new target Breath).
- **Subharmonics** (Harmonics): a loud harmonic pumps a cloud at half its frequency, and that one a cloud at half
  again -- the period doubles, as in a Faraday experiment. It grows from nothing, slowly near its threshold: hold a loud
  chord and a dark floor opens beneath it; let go and it closes. The power comes from the pumping harmonic.
- **Horizon** (Harmonics): the harmonics bend towards a horizon they never pass; the low ones stay, the high ones
  crowd below it into a halo. The conductors and Self-Tune hear the bent harmonics.
- **Seasons** (Harmonics): five families of harmonics -- the octaves, fifths, thirds, sevenths and ninths over the
  fundamental -- take turns in a slow round, as in rock-paper-scissors, never settling and never dying out.
- **Avalanche** (Harmonics): a rice pile on every note's harmonics (the Oslo model): mostly small glints, now and then a
  slide through a dozen harmonics, rarely one through all of them -- the statistics of sand piles and earthquakes.
- **Grain** (Harmonics): a share of the partials sounds in grains, each born at a new place in its cloud and the field.
  With the full twenty thousand partials it makes the cloud breathe and rustle; with a few hundred it glitters.
- **Breathers** (Motion > Ripple): the ripple's string as a sine-Gordon chain -- a note's strike stays where it fell as
  a breather, pulsing there and drifting slowly, instead of running off as a wave.
- **7168 presets:** sixteen new groups of harmonic lives (Overblown Flutes, Breath Registers, Four Seasons, Turning
  Years, Avalanches, Glacier Calving, Subterranea, Period Doubling, Halo Horizons, Aurora Curtains, Rainfall Grains,
  Breathing Grains, Breather Chains, Harmonic Ecology, Night Ecology, Wild Harmonics); 395 of the presets before took
  the new means where they fit -- only added: every value they had stays.

## 0.15.0 (14.10.2026, not released)

A hall that grows into the music played in it, each partial's own time, a ripple that lingers, orbits, and 1024 more
presets.

- **The growing hall** (new Hall page): with Grow the modal hall remembers what it hears, band by band over the
  octaves, over Memory (a minute to four hours), and rings longer where it heard much (growth) or shorter (erosion).
  The memory stays through presets, is kept with the session, and can be saved, loaded or begun anew
  (Documents/Empyrean/Halls); the page draws it.
- **Time Bend** (Motion > Time): each partial's clock -- its drift, shimmer and sync -- slower where the spectrum is
  dense, or, below nothing, faster.
- **Ripple Bend:** the ripple's wave slower where the notes sound, so it lingers and piles up there.
- **Orbit** (a field mode): the scale's pitches as wells in pitch and place, a magnetic field bending every move into
  circles -- fast small ones riding a slow one. Pull, Radius, Spring and Wander set wells, size, damping and field.
- **6144 presets:** sixteen new groups of halls and orbits (Growing Halls, Eroded Halls, Cathedral Years, Worn Stone,
  Slow Clocks, Quickened Air, Gravity Lenses, Lingering Waves, Orbits, Cyclotrons, Planetaria, Magnetic Choirs,
  Event Horizons, Memory Palaces, Celestial Mechanics, Living Architecture); 307 of the presets before took the new
  means where they fit (every value they had stays). A whole night of halls and orbits, a route over them.
- **The picture takes the hand:** it shows what the page in front edits, where it acts -- the filter's curve and the
  comb's notches, the air's band and the brightness' edge, the conductor's register over the keys, the ripple's
  string, the hall's memory and its lowest mode -- and the curve's point, the band, the edges and the bracket can be
  dragged.
- **Canvas:** the picture alone, the whole window, the landscape behind the partials and the four macros under them;
  a click in the spectrum plays the key under it.
- **Modulation at the knob:** every matrix row on a knob is an arc round it in its source's colour (its span, and a
  dot where it moves the knob now); a knob's right-click menu lists its rows with their depths and offers every
  source to modulate it with.
- **The groups:** a group's main controls are marked, and a group whose main controls stand at nothing rests, dimmed.
- **Follow Light** (Conductor): the conductors choose notes whose harmonics fall where the landscape (or the living
  field) is bright.
- **The Focus page**, the simple ways in, first among the pages: **Nudge** (darker/brighter, calmer/livelier,
  narrower/wider, purer/airier: every heard knob a little the measured way, the level held), **Focus** (the knobs that do
  the most for this sound), **Variations** (six near the sound, hold to listen, Keep to evolve it), **Teach** (a macro
  learns a gesture by example) and **Find** (the presets that sound like a recording, ringed on the map). Built on a
  measure of what every shaping knob does around 48 presets.
- **Your own presets:** save (Ctrl+S), save as, back to the preset; a star when the sound has moved from its preset, a
  notch on each knob where the preset had it; journeys play them by name.
- **The preset browser:** by name, section, group, stars, recent and the measured traits (darker/brighter,
  stiller/more moving, narrower/wider, purer/airier), and by who plays; hold to listen.
- **The command palette** (Ctrl+K): any knob (its page opens, it lights up; "cutoff 800" sets it), preset or action.
- **The info line:** what the control under the mouse does, its value and what moves it -- a sentence for all 210.
- **Macros as large knobs**, named by what they move; **snapshots** with pictures; **MPE seen at the keys**;
  a **night mode** for dark rooms; **first steps** on the first start.
- **ASIO** in the standalone's audio dialog (Windows), with Steinberg's ASIO SDK under its GPLv3 option.
- **The header tidied:** search, canvas, night and the MIDI marks as glyphs beside undo and help; a meter of the output
  with a clip mark; A | B held lets you hear the preset as it was; a line under Step runs down to the conductor's next
  exchange; the status tells what sounds (the GPU and the device in its tooltip, the GPU only when it is tight).
- **Focus, quieter:** the variations are there on their own (made anew whenever the sound moves), Keep once a tile was
  heard; a "+" in the first free snapshot; teaching in steps (Teach, then Set here or Cancel, a small x to forget).
- **One Modulation page:** the matrix and every source live; a click on a source opens it in the inspector, where the
  modulators' knobs live now. **Alt-drag** any knob: the inspector's source modulates it by the drag. **Undo** takes back
  every change to the matrix -- and a preset's matrix with the preset, which it did not before.
- **Spans and links:** Lowest - Highest and Hold Min - Max as one bar with two ends; a chain links an echo's Time L and R.
- **Tuning shows the tuning:** the octave over the root with the scale's pitches in cents off the steps, and the voices
  where they sound, Self-Tune's pull as a tail; a click on a line plays it, Shift-click holds it, so an interval can
  be heard locking. **Journeys** get a timeline of their steps: a click goes to a step; the journey being written is
  changed there by hand (a step's edge, its glide's ramp, its place; right-click removes it), and Edit a copy makes one
  of the instrument's journeys yours.
- **By hand:** the hall's memory painted with the mouse (Grow comes on at 0.4 when it was at nothing); the map's
  waypoints dragged (snapping to a preset) and removed with a right-click; a morph slot takes a snapshot of the Focus
  page.
- **The map zooms:** the wheel (or a pinch) zooms round the mouse up to 32 times, a right- or middle-drag moves the
  view; an overview in the corner, Whole map, the presets' names where few are in view, and the view follows the cursor
  (or the preset playing) when it walks out.
- **The window comes back where it was left:** the standalone keeps its place, its size and whether it was maximised,
  across screens; a size left on a screen larger than the main one is kept too.
- **Words in the palette:** "dark calm wide" (or dunkel, ruhig, breit ...) finds the presets measured so.
- **Zoom** (100 - 150 %) in the settings, beside the window's size; the last page comes back; the foundation's key is
  underlined in the picture.
- **A floor under the conductor (Foundation, Conductor > Register):** one voice holds the root in the octave from C2 up
  (from Lowest, when lower) while the root stands and moves with it; the chord is drawn from a fifth above. The conductor's notes
  had no bass of their own -- in Chords mode a candidate was scored by consonance and voice leading only, the root even
  halved. 4956 of the 6144 presets have a foundation now (drawn last: everything else they had stays); measured over 48
  of them, the lowest note is the root 82 % of the time instead of 22 %. Its level follows the chord.
- **Every page fits the window** (1280 x 860 and more, still at 800 high) without scrolling: the boxes fill the rows
  as tightly as they can, Focus stands in two columns, the matrix has a page of its own with every source live beside
  its rows, the space's and the hall's pictures take what is left, and the picture at the top gives way where a page
  needs the room. A test (ctest `layout`) keeps it so.
- **The window opens as large as the screen allows** (three quarters of its width, at least 1280 x 860) and comes back
  at the size it was left at; in a large window the picture grows.
- **The pages in sections, with what is on:** Focus; Sound (Cloud & Filter -- now one page --, Motion); Harmony;
  Space (Space, Effects, Hall); Modulation (Modulation, Matrix); Explore. A dot beside a page's name for every group
  with main controls, lit while it plays; a page whose groups all rest is dimmed; Matrix counts its rows.
- **The modulation dock** along the bottom: every source a chip with its live trace -- drag it onto any knob to
  modulate it; click it for the inspector: its trace, its own knobs, every knob it moves with depth and removal.
- **The whole bank levelled anew:** 3530 presets from before 0.14.0 measured again with today's engine (some had
  drifted by several dB); the map and the search read the new measures.
- **The space from above** on the Space page: the voices at their planes and pitches, Breath's wandering as trails;
  Depth and Keys Depth as rings to drag.
- **Its own look** (15.10.2026): a picture behind the panel, as the siblings have one -- a sea of clouds at night under
  streams of light -- and a new logo, the overtone ladder (the partials of one tone as lights on stalks, falling as the
  harmonic series does), in the header, the icon and the setup.

## 0.14.0 (14.10.2026, not released)

Swarms and chimeras, two living landscapes that answer the playing, turbulence, the filter morphing by transport,
MPE, and 1024 more presets.

- **Partial Sync's modes:** Chimera (each partial coupled to its neighbours round its cloud with a lag: an ordered,
  pulsing core beside a flickering mist, its border wandering) and Swarm (swarmalators: every partial also has a place
  on a circle in pitch and field, and place and phase pull each other -- a phase wave circling through the cloud at the
  rate, two groups pulsing against each other, broken waves, or each for itself), with Swarm, Reach and Lag.
- **Two living landscapes:** Fluid (a lattice Boltzmann fluid the notes blow ink and momentum into at their
  frequencies: plumes, eddies, vortex streets) and Islands (Cahn-Hilliard separation: a fine field gathers into a few
  large islands drifting across the spectrum).
- **Turbulence** (Cloud page): the energy cascade of a struck gong -- a loud harmonic hands its energy upwards, the
  louder the more, and the spectrum settles back over Settle. Brighter, not louder: a soft chord stays pure.
- **The filter morphs by transport:** in a glide, an A/B morph or on the map, different filters move into each other
  -- their power curves read as masses, the blend their Wasserstein barycentre -- so a pass band or a formant wanders
  to its new place instead of fading out while the other fades in.
- **MPE:** the lower zone, every note on channels 2 .. 16 with its own bend (48 semitones), pressure and slide
  (controller 74); channel 1 the master. Press and Slide each move a target: level, filter, brightness, width,
  nearness, shimmer or motion. RPN 0 sets the bend range, a host's MPE configuration switches it on or off.
- **5120 presets:** sixteen new groups of swarms and currents (Swarms, Splinters, Chimeras, Twin Swarms, Currents,
  Vortex Streets, Ink Plumes, Islands, Labyrinths, Archipelagos, Gong Blooms, Bronze Swells, Shimmer Cascades,
  Pressure Pads, Expressive Voices, Living Storms); 324 of the presets before took the new means where they fit (every
  value they had stays). 168 journeys, thirteen routes; the map measured anew.

## 0.13.1 (13.10.2026, not released)

Corrections after listening: the preset menu, the jumps in a morph with modulation, the map.

- **A preset you choose is the one you hear.** Under the A/B morph a preset from the list only moved
  the knobs, which the morph does not play; with the map on it only moved the cursor, and there a
  blend of six presets played. Now the list, the arrows, a program change and the headset play the
  preset: Morph switches off, a journey or a route stops, the map lets go (its cursor goes to the
  preset's point), and the sound glides in.
- **Morphing with modulation has no steps.** Each sound brings its own LFOs and envelopes: on the way
  the rows of the sound being left keep running on its modulators while they fade (before, LFO 1
  changed its shape at the middle, and a slow breath on the brightness quickened into the next
  sound's flutter). A motion, a living landscape or a field passes through nothing where its kind
  changes with whatever the matrix adds to its depth (before, 0.30 of a depth stood there), and a
  picture does so where its landscape changes. Following the map's cursor, a kind fades out before
  it changes, and whole numbers glide (before, a far jump moved the partials by 91 % of their range
  in one block).
- **The map as the presets sound.** Every preset was measured (its spectrum's centre, how much it
  changes over a quarter of a second, a second and three seconds): across darker to brighter, up
  still to moving, half rank and half value as in Noctuary. The first map ranked guesses from the
  parameters and filled the square evenly; its axes agreed with the measured ones by a correlation
  of 0.24 and 0.16. Now the bank's darker, gently moving middle is crowded and its edges thin.
- **Radius in the spacing of the presets** round the cursor (0.1 .. 4, default 0.4): on a preset's
  own point that preset plays (0.98 of the blend), half way to a neighbour the two share; in an empty
  stretch the blend widens with the distances. The blend's weights are continuous everywhere: a
  preset enters and leaves the blend at nothing.
- The Map page: the map from the top, as large as the window shows; the knobs and the routes beside it.
- **The keys** under the picture of the partials, each at its pitch on the same axis: the notes that sound lit in their
  colours (yours, the conductor's, the second conductor's), the conductor's root marked, their names in the corner.
- **A maximise button** on the standalone's window, as Noctuary and Totality have.

## 0.13.0 (13.10.2026, not released)

Spectral means, moving pictures, the preset map, and 1024 more presets.

- **Stretch** (Cloud page): every octave of the harmonics spans that many cents -- with the Timbre scale, which is
  made from the spectrum, a stretched spectrum gets the stretched tuning in which it is consonant again.
  **Shift** moves every partial by the same number of hertz: harmonic sounds turn metallic and bell-like.
- **The spectral comb** (Filter page): notches evenly spaced per octave, read at every partial; Sweep moves them
  through the spectrum without end (a phaser that rises or falls for ever), Stereo combs left and right apart. The
  level is kept over the sweep.
- **Your own landscape:** click the landscape beside the picture and open a picture or a recording.
- **Animated pictures** in the living landscape, after the continuous transforms of the Kaleidoscope visualizer:
  Kaleidoscope (your landscape folded into turning mirror wedges), Tunnel, Spiral (an endless zoom: patterns travel
  through the spectrum without end), Flow (like ink in water), Feedback, Rain (rings on a pond), Starfield and
  Moire, with Sides and Turn. Every partial reads the picture: across it is heard as the colour wandering, along
  it as the cloud's shimmer and width. They cost next to nothing on the GPU.
- **The preset map** (Map page): every preset on a square, across from darker to brighter, up from still to
  moving. With Map on, the sound is the blend of the presets round the cursor, followed over Map Glide. Click to go
  to a preset, drag to wander. **Routes** walk the cursor: waypoints with a travel time (how long the sound takes to
  turn into the next), a hold time and a radius; twelve come with it, yours are saved as text. empy_render plays
  them too (`--route`).
- **4096 presets:** sixteen new groups of visions (Kaleidoscopes, Tunnels, Spirals, Ink & Flow, Feedback Loops,
  Raindrops, Star Streams, Moire Veils, Stretched Worlds, Shifted Metals, Comb Phasers, Barber Poles, Painted
  Light, Prisms, Alien Harmony, Dream Machines); 899 of the presets before use the new means where they fit (every
  value they had stays). 135 journeys.
- Not built: a "coherent start" (every partial starting in phase). In a cloud the hundreds of members of a harmonic
  lie within cents of each other, so in phase they add in amplitude -- measured 19 dB louder for half a second, and
  a plain sine rather than a pulse.

## 0.12.0 (12.10.2026, not released)

Sleep concerts: 1024 more presets, sixteen groups made for the night.

- **Sixteen groups of sleep concerts:** Lullabies, Slow Breath, Deep Sleep, Dream Drift, Moonlight, Night Rain, Ocean
  Sleep, Cradle, Starfield, Hypnagogia, Twilight Choirs, Warm Drones, Snowfall, Forest Night, Slow Tides, Afterglow.
  Each starts from one of the sixteen sounds and is made slow (attacks of six seconds and more, releases of fifteen),
  darker, with a slow conductor (a change every one and a half to five minutes, few voices, low) and nothing sudden.
- **Modulations made for the night**, four or five a preset on top of the bank's own, every one slow and smooth: a
  breath of five to seven a minute (Slow Breath lets the room, the harmonics' pulse and the colour breathe at the same
  rate), tides of two to eight minutes, a smooth random wander, Lorenz and Roessler over ten to thirty minutes, the
  Kuramoto oscillators well in step, slow Lenia, the night deepening while the harmony stands (Root Age makes it darker
  and farther), calming answers to what is heard (louder becomes darker, change stills the shimmer, roughness tunes it
  purer), a reservoir with a long memory -- many of them through a via source.
- **102 journeys:** a Journey and a Night for every group, and six Whole Nights, two of them (Lullabies, Deep Sleep)
  from the sleep concerts.
- The 2048 presets before are unchanged; the new ones are measured and levelled like them.

## 0.11.0 (12.10.2026, not released)

Glide, morph and journeys: one sound becoming another, and sleep concerts for a whole night.

- **Glide** (Journey page): a preset chosen -- arrows, list, program change, headset -- travels from the sound before
  it over that many seconds instead of jumping. Every voice is a spectrum written afresh every block, so the sound
  itself moves: every number on its way in its own range, the partials sliding into a new scale, the voice filter
  (a gain at every partial) fading from one filter into the other, a motion or a living landscape fading out where
  it changes and in again, the matrix as two weighted sums. The knobs show where it is going; a knob turned on the
  way changes where it goes.
- **Morph A/B:** two slots (the sound as it plays, or a preset); with Morph on, A - B moves the whole instrument
  between them, the matrix included. Switching it on and off glides. The slots are kept with the project.
- **Journeys:** presets in a row, each held for a time drawn from its range and glided into the next, round and
  round -- Noctuary's format and player, but each step a glide rather than a crossfade of two engines. 68 come with
  the instrument: for each group a Journey (twelve of its different faces) and a Night (its twelve stillest, ten to
  eighteen minutes each, glides of two to four), and four Whole Nights across groups (about six and a half hours
  round). Write your own with + and save them; the files are plain text.
- **empy_render** plays journeys (`--journey`), and writes long renders as it goes, an hour a file: a whole night
  offline in about forty minutes.

## 0.10.0 (12.10.2026, not released)

Living systems: Noctuary's modulators, five new things on the GPU, and twice the presets.

- **Noctuary's sources** in the matrix: Lenia (a living field), Lorenz and Roessler (two strange attractors), four
  Kuramoto oscillators falling into step, the Beat (the rate the lowest interval beats: it turns in equal temperament,
  stands in just intonation), the conductor's Cascade, Root Age, Note, Distance, Random per Note. Every row of the
  matrix can now have a **via** source that scales its depth.
- **What it hears:** the instrument listens to itself on the GPU -- Loudness, Heard Brightness, Change and Roughness
  (Sethares' dissonance: a fifth reads 0.08, a second 0.54) are sources too.
- **The reservoir:** an echo state network of 2048 neurons on the GPU, listening to what is heard and played; its
  four readouts are smooth curves that never repeat and remember the music. Chaos (below 1 it forgets, above it runs
  on by itself), Memory, Input.
- **Living landscape** (Motion page): Lenia or a Turing pattern (spots, mitosis, coral, worms, mazes) grows on a
  256 x 128 field on the GPU, and every partial's loudness follows the field where it stands. The level is kept.
- **Partial sync:** each partial a Kuramoto oscillator coupled to the others of its harmonic: coupled, a harmonic's
  members pulse as one (the 8th harmonic swings 10.7 dB instead of 5.8).
- **Flock** (the field's fourth mode): each harmonic's cloud moves like a flock of birds on a Lorenz wind, keeping its
  width (its centre wandered 42.8 cents, its spread stayed 7.1).
- **Ripple:** every new note strikes a string stretched along the spectrum; the waves run up and down, reflect,
  cross, and every partial's loudness rides them.
- **Melt** (Effects page): the spectrum held and melting into the space between the notes -- 4096-point frames on
  the GPU, each band's energy held over Melt Time and diffused across the spectrum (Spread, in octaves after a
  second, energy kept), sung again by a phase vocoder at the frequencies it heard.
- **The sources, live:** the Modulation page draws every source's last four seconds.
- **2048 presets** in 32 groups. The first sixteen use the new systems where they fit (761 of them; every value they
  had stays). Sixteen new groups put one system in front each: Living Fields, Turing Gardens, Synchrony, Flocks,
  Ripples, Melting Spectra, Spectral Cascades, Resonant Halls, Ghosts & Memory, Strange Attractors, Reservoir Minds,
  Self-Listening, Gravity Wells, Smear & Dispersion, Lattices & Beats, Night Gardens. All measured and levelled again.
- GPU time with twelve voices: about 0.1 ms per block of 2.7 ms; the reservoir adds 0.0065 ms, the melt 0.007 ms.
- **No dropout at the start:** the engine renders a second latency's worth ahead before the first callback and lets
  the callbacks use it up, so a device that fills its buffer in a burst no longer finds the ring short (the
  standalone had one underrun in its first second). The latency the host is told stays.

## 0.9.1 (12.10.2026, not released)

- **The picture shows the partials themselves.** It used to draw each voice's shape from the knobs, one quiet bar per
  harmonic, so nothing of what the partials do was seen. Now the update kernel keeps every eighth partial's frequency
  and amplitude each block, the engine brings the 51,200 points down about thirty times a second (400 KB, behind the
  block, before the event the worker waits for), and the picture draws them as points with fading trails: loudness
  up, frequency across. Measured how much they move: with a preset that reads a landscape (Velvet Dreaming, Aurora)
  single harmonics' bands swing by 15 to 22 dB within twenty seconds, with the default Breathe motion 5 to 8 dB.

## 0.9.0 (12.10.2026, not released)

Five ideas for the GPU.

- **Binaural partial cloud** (Space page; headphones): every partial of the near plane at a place of its own round the
  head. Being a sine, a partial needs only one complex gain per ear -- the head's shadow and the pinna (Brown and
  Duda), the time round the head (Woodworth) as a phase -- so the render kernel adds a cosine to the sine it had.
  Surround, Height, Orbit. Measured at 90 degrees: the 8th harmonic 13 dB louder at the near ear, the fundamental
  0.85 ms sooner; in front 0.0 dB and 0.00 ms; the level as in stereo. Presets never switch it: it is the listener's.
- **Memory** (Effects page): every note let go leaves a ghost on four extra GPU voices -- it rises over Bloom after the
  note, fades over Memory Time, widens, drifts and darkens (Blur), recedes (Sink); its own phases and its own dice.
- **Self-Tune** (Tuning page): voices whose harmonics nearly meet (Reach) pull together, weighted by loudness and by
  how low the harmonics are; Anchor draws them back to the scale. An equal-tempered C major triad: third 400.0 ->
  386.8 cents, fifth 700.0 -> 701.9.
- **Painted hall**: the modal hall heard through the landscape at each mode's frequency (Paint).
- **Spectral echo** (Effects page): a 1024-point FFT in one CUDA block (no cuFFT: it would have added some hundred
  megabytes), every band of each ear through a delay line of its own with feedback; Time, Tilt, Scatter, Feedback,
  Damping, To Far.
- The presets use them where they fit (memory 189, spectral echo 181, self-tune 101, paint 94); the bank is levelled
  again. GPU time with twelve voices and Brain 2 sounding: 0.10 ms per block of 2.7 ms, 0.17 ms with every effect on.

## 0.8.0 (12.10.2026, not released)

Forces on the partials.

- **The field** (Motion page): every partial keeps an offset from its own place, moved each block by what pulls it
  and drawn back by a spring. *Scale* gathers the cloud onto the scale's pitches (a wide or stretched cloud collapses
  into the key, keeping a 2-cent shimmer around each pitch); *Swarm* lets up to eight attractors wander through the
  spectrum on Lorenz paths and gathers the partials near them; *Scatter* pushes the partials away from them. Pull,
  Radius, Spring, Wander, Attractors. The level stays (measured within 0.6 dB): partials that gather keep their
  phases and a narrow spread, so they do not fuse into one sine of a frozen random level.
- **Dispersion**: each partial's clock -- its envelopes, the landscape it reads and the voice's level, of which the GPU
  keeps a history -- runs late by its pitch, up to 1.5 s. Attacks and the landscapes' glints fall as cascades from
  the top (or rise, negative). A voice stays until its latest partial has heard the end of its envelope.
- **The modal hall breathes**: every resonance's decay wanders slowly by up to an octave, so the hall's colour moves.
- The factory presets use them where they fit (the field in 159, dispersion in 149, breath in 114), and the bank is
  levelled again. Neither costs measurable GPU time.

## 0.7.0 (12.10.2026, not released)

Echoes, rooms and a hall of its own.

- **The modal hall**, on the GPU in the same graph as the voices: 65,536 resonances, each a sine that dies away,
  woken by everything the voices play (near and far). Decay (0.5 to 60 s), Damping (the upper octaves die sooner),
  Tuned (the share of the resonances on the scale's pitches: the hall rings in key and retunes with the scale),
  Spread, Drift, Width, Lowest and Freeze. It costs about 0.025 ms of GPU time per block. White noise comes out at the
  level it went in, whatever the decay; tuned resonances are weighted by how close they stand, so Tuned colours the
  hall rather than making it louder (measured within 1 dB).
- **Echoes** (Noctuary's): two asymmetric delays in series, with Cross, Damping, Absorb, Duck and To Far.
- **The near room**: early reflections from a room that follows where the voices stand, and a small reverb.
- **The far hall** gains Noctuary's Diffusion, Pre-Delay, Unmask, its four networks (Colourless by default) and Freeze.
- A new page, *Effects*; every effect knob is a target of the modulation matrix (the switches and Far Mode are not).
  The factory presets have each group's echoes, room and hall (804 of 1024 a modal hall), and the bank is levelled
  again with them.

## 0.6.0 (12.10.2026, not released)

The whole instrument, and its name: **Empyrean** (the working name was AdditivAmbientSynth; the code keeps it).

- **The GPU engine:** 16 voices x 20,000 partials on an NVIDIA GeForce RTX card, every partial with envelopes of
  its own (loudness, pitch, place), 0.03 to 0.08 ms of GPU time per block of 2.7 ms. The standalone takes Windows'
  REALTIME GPU class. A card the build has no code for, or a computer without NVIDIA's driver, is named in the
  status line; the setup asks before installing there.
- **The sound:** Noctuary's spectral formula per partial, clouds, air, six motions and five landscapes, the filter as
  an exact response per partial (LP 6/12/24, HP, BP, Notch, Peak, Formant), Noctuary's tunings and the Timbre scale,
  Noctuary's space (near and far planes, far reverb, Breath, Doppler, Tide).
- **The conductor:** Noctuary's Autoplay (Chords) and Free modes, Step, and Brain 2. After a preset change both
  conductors fill their chords within seconds (as in Noctuary), rather than at their own event rate.
- **Modulation:** four LFOs without hard edges, two envelopes, four macros, mod wheel, pressure, velocity and a slow
  random curve through a sixteen-row matrix; live rings on the modulated knobs.
- **1024 presets** in sixteen groups, levelled by their loudest second to -20 dBFS (measured -30 .. -4 before).
- **The family:** the window frame, keys, the family jam (follow the leader's root and section energy, or lead) and
  the Meta Quest app's hands in bridge mode.
- **The release:** VST3, standalone, `empy_render` (now with `--preset` and `--dump-params`), the manual built out
  of the program, a setup and a portable zip (`Deploy/build_release.ps1`).

Found on the way: the preset generator wrote whole numbers that ended in zero without it (a cutoff of 180 Hz became
18 Hz): 24 presets had a cutoff a decade too low (seven Dark Drones were silent), 9 an air band a decade too narrow.

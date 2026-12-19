// WaveChip64 - chip drum tables (Drum Kit mode). By Nuxman, MIT.
//
// Chip drums, done the way 1980s home-computer musicians did them: one voice
// switches waveform and pitch every video frame (1/50 s) from a small table.
// A kick is mostly a pulse/triangle diving down in pitch, a snare alternates
// a noise burst with a pitched pulse, hats are short high noise. Noise alone
// only gives hats, cymbals and "air"; the body of kick, snare and toms comes
// from the pitched waveforms.
//
// Wave bits: 1 tri, 2 saw, 4 pulse (fixed 50 %), 8 noise, 0 = silent frame.
// Note: absolute MIDI note for that frame (noise: higher = brighter).
// After the last step the last frame keeps sounding until the envelope ends.
//
// Kits (parameter "Kit Type"); the key position counts from MIDI note 36:
//   Classic : 12 sounds, repeated every octave (the sound of 1.0 - 1.2)
//   Full    : 24 sounds, repeated every 2 octaves (kit + percussion)
//   Electro : 12 sounds, drum-machine style
//   Arcade  : 12 sounds, game effects played as drums
//   Game FX : 12 game sounds that are not drums (alarm, warp, boing ...)
//   Gem     : 12 short late-80s game-music drums (1.4), incl. a bass "Click" on G#
//   Racer   : late-80s racing-game drums (1.6.2): kick in 5 pitches (C, C#, D#, E, F), snare (D),
//             tom in 3 pitches (G, G#, A), guitar chug (B) and SID noise flutter hat (F#) / roll (A#)
//   Halfpipe: late-80s PAL skate-game drums (1.7): kick and snare step tables as such tunes ran
//             them (triangle, noise, pulse, then noise), plus variations, hats and toms
//   Rock    : late-80s PAL rock tunes (2.3): kick = noise click + pulse 50 -> 48, snare = the same
//             with a noise hit on frame 4, as the first tune plays them in front of its bass notes;
//             D# Snare 2, E Kick 2 and G# Noise Hat from the second tune of the same game
//   All     : (2.4.2) every drum of the bank, one kit per octave: from MIDI note 36 Full (2 octaves,
//             as the Full kit), then Electro, Arcade, Game FX, Gem, Racer, Halfpipe (to note 127);
//             below note 36 Classic (24-35), Rock (12-23) and Halfpipe (0-11)
// In every kit: C = kick, D = snare, F# = closed hat, A# = open hat.
#pragma once
#include <cstdint>

struct DrumStep { uint8_t wave; uint8_t note; };
struct DrumDef
{
    const char* name;
    uint8_t attack, decay;   // chip rate table indices (decay is also the release)
    uint8_t gateFrames;      // frames before the gate closes (then release)
    uint8_t numSteps;        // 1..12
    DrumStep steps[12];
    uint8_t hat = 0;         // 1 = closed hat (chokes open hats of its kit), 2 = open hat
};

enum DrumKitType { kKitClassic = 0, kKitFull, kKitElectro, kKitArcade, kKitGameFx, kKitGem, kKitRacer, kKitHalfpipe,
                   kKitRock, kKitAll, kNumKits };
constexpr int kKitBase[kNumKits] = { 0, 12, 36, 48, 60, 72, 84, 96, 108, 0 };
constexpr int kKitSize[kNumKits] = { 12, 24, 12, 12, 12, 12, 12, 12, 12, 120 };
constexpr int kNumDrumDefs = 120;
constexpr int kAllOctaves = kNumDrumDefs / 12;   // 2.4.2: octaves of the "All" kit (= the keymap pages)

constexpr DrumDef kDrumBank[kNumDrumDefs] = {
    // ---- Classic (unchanged from 1.0; Chip Drum Kit and Crushed Kit use it) ----
    { "Kick",       0, 7, 2, 8, { {8, 84}, {4, 55}, {4, 48}, {1, 43}, {1, 39}, {1, 36}, {1, 34}, {1, 33} } },        // C
    { "Boom Kick",  0, 9, 3, 8, { {4, 60}, {1, 50}, {1, 44}, {1, 40}, {1, 37}, {1, 35}, {1, 33}, {1, 32} } },        // C#
    { "Snare",      0, 7, 2, 6, { {8, 92}, {4, 57}, {8, 90}, {4, 52}, {8, 88}, {8, 86} } },                          // D
    { "Clap",       0, 6, 3, 6, { {8, 94}, {0, 0}, {8, 94}, {0, 0}, {8, 92}, {8, 90} } },                            // D#
    { "Hard Snare", 0, 6, 1, 4, { {8, 100}, {4, 62}, {8, 96}, {8, 92} } },                                           // E
    { "Low Tom",    0, 8, 2, 8, { {8, 80}, {1, 55}, {1, 52}, {1, 50}, {1, 48}, {1, 46}, {1, 45}, {1, 44} } },        // F
    { "Closed Hat", 0, 2, 1, 1, { {8, 110} }, 1 },                                                                   // F#
    { "Mid Tom",    0, 8, 2, 8, { {8, 84}, {1, 60}, {1, 57}, {1, 55}, {1, 53}, {1, 51}, {1, 50}, {1, 49} } },        // G
    { "Pedal Hat",  0, 3, 1, 1, { {8, 104} }, 1 },                                                                   // G#
    { "High Tom",   0, 8, 2, 8, { {8, 88}, {1, 67}, {1, 64}, {1, 62}, {1, 60}, {1, 58}, {1, 57}, {1, 56} } },        // A
    { "Open Hat",   0, 7, 3, 2, { {8, 108}, {8, 106} }, 2 },                                                         // A#
    { "Crash",      0, 10, 4, 3, { {8, 100}, {8, 98}, {8, 96} } },                                                   // B

    // ---- Full, lower octave: drum kit ----
    { "Kick",       0, 8, 3, 10, { {8, 80}, {4, 52}, {1, 45}, {1, 40}, {1, 37}, {1, 35}, {1, 33}, {1, 32}, {1, 31}, {1, 30} } }, // C
    { "Hard Kick",  0, 6, 2, 7, { {8, 96}, {4, 60}, {4, 50}, {4, 44}, {1, 38}, {1, 35}, {1, 33} } },                // C#
    { "Snare",      0, 7, 2, 7, { {8, 96}, {4, 59}, {8, 92}, {4, 55}, {8, 90}, {8, 88}, {8, 86} } },                // D
    { "Clap",       0, 7, 4, 7, { {8, 95}, {0, 0}, {8, 95}, {0, 0}, {8, 93}, {8, 91}, {8, 90} } },                  // D#
    { "Rimshot",    0, 3, 1, 3, { {4, 84}, {8, 100}, {4, 79} } },                                                    // E
    { "Low Tom",    0, 9, 2, 9, { {8, 78}, {1, 53}, {1, 51}, {1, 49}, {1, 47}, {1, 46}, {1, 45}, {1, 44}, {1, 43} } }, // F
    { "Closed Hat", 0, 2, 1, 1, { {8, 112} }, 1 },                                                                   // F#
    { "Mid Tom",    0, 9, 2, 9, { {8, 82}, {1, 58}, {1, 56}, {1, 54}, {1, 52}, {1, 51}, {1, 50}, {1, 49}, {1, 48} } }, // G
    { "Pedal Hat",  0, 3, 1, 2, { {8, 106}, {8, 104} }, 1 },                                                         // G#
    { "High Tom",   0, 9, 2, 9, { {8, 86}, {1, 65}, {1, 63}, {1, 61}, {1, 59}, {1, 58}, {1, 57}, {1, 56}, {1, 55} } }, // A
    { "Open Hat",   0, 8, 3, 3, { {8, 110}, {8, 108}, {8, 107} }, 2 },                                               // A#
    { "Crash",      0, 11, 5, 4, { {8, 104}, {8, 100}, {8, 98}, {8, 97} } },                                         // B
    // ---- Full, upper octave: percussion ----
    { "Cowbell",    0, 5, 2, 8, { {4, 79}, {4, 73}, {4, 79}, {4, 73}, {4, 79}, {4, 73}, {4, 79}, {4, 73} } },        // C
    { "Clave",      0, 2, 1, 1, { {1, 100} } },                                                                      // C#
    { "Side Stick", 0, 2, 1, 2, { {4, 88}, {8, 104} } },                                                             // D
    { "Tambourine", 0, 5, 2, 5, { {8, 116}, {8, 112}, {0, 0}, {8, 114}, {8, 110} } },                                // D#
    { "Shaker",     1, 3, 2, 3, { {8, 108}, {8, 110}, {8, 112} } },                                                  // E
    { "Low Conga",  0, 6, 1, 4, { {1, 67}, {1, 64}, {1, 63}, {1, 62} } },                                            // F
    { "High Conga", 0, 6, 1, 4, { {1, 74}, {1, 71}, {1, 70}, {1, 69} } },                                            // F#
    { "Bongo",      0, 4, 1, 3, { {1, 81}, {1, 78}, {1, 77} } },                                                     // G
    { "Agogo",      0, 6, 2, 2, { {4, 86}, {4, 85} } },                                                              // G#
    { "Woodblock",  0, 2, 1, 2, { {1, 93}, {1, 91} } },                                                              // A
    { "Triangle",   0, 10, 4, 1, { {1, 105} } },                                                                     // A#
    { "Ride",       0, 10, 4, 8, { {8, 100}, {5, 96}, {8, 99}, {5, 96}, {8, 99}, {5, 96}, {8, 98}, {5, 96} } },      // B

    // ---- Electro: drum-machine style ----
    { "Sub Kick",   0, 10, 4, 12, { {4, 72}, {1, 50}, {1, 45}, {1, 41}, {1, 38}, {1, 36}, {1, 34}, {1, 33}, {1, 32}, {1, 31}, {1, 30}, {1, 29} } }, // C
    { "Punch Kick", 0, 5, 1, 6, { {8, 90}, {4, 62}, {4, 52}, {1, 44}, {1, 38}, {1, 35} } },                          // C#
    { "E-Snare",    0, 6, 2, 6, { {8, 100}, {1, 62}, {8, 96}, {8, 94}, {8, 93}, {8, 92} } },                         // D
    { "Clap",       0, 7, 5, 9, { {8, 96}, {0, 0}, {8, 96}, {0, 0}, {8, 96}, {0, 0}, {8, 95}, {8, 93}, {8, 92} } },  // D#
    { "Rim Tick",   0, 1, 1, 2, { {4, 96}, {1, 84} } },                                                              // E
    { "Low Tom",    0, 10, 3, 12, { {1, 60}, {1, 55}, {1, 52}, {1, 50}, {1, 48}, {1, 46}, {1, 45}, {1, 44}, {1, 43}, {1, 42}, {1, 41}, {1, 40} } }, // F
    { "Closed Hat", 0, 1, 1, 1, { {8, 118} }, 1 },                                                                   // F#
    { "Zap Tom",    0, 7, 2, 8, { {2, 84}, {2, 76}, {2, 70}, {2, 65}, {2, 61}, {2, 58}, {2, 56}, {2, 54} } },        // G
    { "Cowbell",    0, 6, 2, 8, { {4, 81}, {4, 76}, {4, 81}, {4, 76}, {4, 81}, {4, 76}, {4, 81}, {4, 76} } },        // G#
    { "High Tom",   0, 9, 2, 9, { {1, 72}, {1, 67}, {1, 64}, {1, 62}, {1, 60}, {1, 59}, {1, 58}, {1, 57}, {1, 56} } }, // A
    { "Open Hat",   0, 7, 3, 3, { {8, 116}, {8, 114}, {8, 113} }, 2 },                                               // A#
    { "Zap Cymbal", 0, 10, 4, 8, { {8, 108}, {2, 100}, {8, 106}, {2, 94}, {8, 104}, {2, 88}, {8, 102}, {2, 82} } },  // B

    // ---- Arcade: game effects as drums ----
    { "Boom",       0, 9, 3, 8, { {4, 60}, {8, 70}, {8, 62}, {8, 56}, {8, 52}, {8, 48}, {8, 46}, {8, 44} } },        // C
    { "Bounce",     0, 5, 2, 6, { {4, 40}, {4, 44}, {4, 48}, {4, 52}, {4, 56}, {4, 60} } },                          // C#
    { "Laser Snare",0, 6, 2, 6, { {8, 98}, {2, 90}, {2, 82}, {2, 76}, {2, 72}, {2, 69} } },                          // D
    { "Hit",        0, 4, 1, 4, { {8, 90}, {4, 50}, {8, 80}, {4, 45} } },                                            // D#
    { "Jump",       0, 6, 4, 8, { {4, 60}, {4, 63}, {4, 66}, {4, 69}, {4, 72}, {4, 75}, {4, 78}, {4, 81} } },        // E
    { "Coin",       0, 8, 3, 2, { {4, 83}, {4, 88} } },                                                              // F
    { "Tick",       0, 1, 1, 1, { {8, 120} }, 1 },                                                                   // F#
    { "Power-up",   0, 7, 8, 10, { {4, 60}, {4, 64}, {4, 67}, {4, 72}, {4, 76}, {4, 79}, {4, 84}, {4, 88}, {4, 91}, {4, 96} } }, // G
    { "Pew",        0, 5, 3, 8, { {2, 100}, {2, 94}, {2, 89}, {2, 85}, {2, 82}, {2, 79}, {2, 77}, {2, 75} } },       // G#
    { "Bonus",      0, 9, 6, 6, { {1, 84}, {1, 88}, {1, 91}, {1, 96}, {1, 91}, {1, 96} } },                          // A
    { "Shot",       0, 5, 1, 4, { {8, 104}, {8, 96}, {8, 90}, {8, 86} }, 2 },                                        // A#
    { "Game Over",  0, 9, 10, 12, { {4, 72}, {4, 70}, {4, 68}, {4, 66}, {4, 64}, {4, 62}, {4, 60}, {4, 58}, {4, 56}, {4, 54}, {4, 52}, {4, 48} } }, // B

    // ---- Game FX (1.3.4): game sounds that are not drums ----
    { "Alarm",      0, 9, 12, 12, { {4, 76}, {4, 78}, {4, 80}, {4, 82}, {4, 84}, {4, 82}, {4, 80}, {4, 78}, {4, 76}, {4, 78}, {4, 80}, {4, 82} } }, // C
    { "Charge",     0, 8, 12, 12, { {2, 60}, {2, 62}, {2, 64}, {2, 66}, {2, 68}, {2, 70}, {2, 72}, {2, 74}, {2, 76}, {2, 78}, {2, 80}, {2, 84} } }, // C#
    { "Damage",     0, 6, 4, 8, { {8, 96}, {4, 55}, {8, 90}, {4, 50}, {8, 84}, {4, 46}, {8, 80}, {4, 43} } },         // D
    { "Warp",       0, 6, 8, 10, { {4, 96}, {4, 84}, {4, 72}, {4, 60}, {4, 52}, {4, 60}, {4, 72}, {4, 84}, {4, 96}, {4, 104} } }, // D#
    { "Boing",      0, 8, 8, 12, { {1, 55}, {1, 62}, {1, 57}, {1, 63}, {1, 58}, {1, 62}, {1, 59}, {1, 61}, {1, 60}, {1, 61}, {1, 60}, {1, 60} } }, // E
    { "Pickup",     0, 7, 4, 4, { {4, 72}, {4, 76}, {4, 79}, {4, 84} } },                                          // F
    { "Blip",       0, 2, 1, 1, { {4, 88} } },                                                                     // F#
    { "Bomb Fall",  0, 10, 12, 12, { {1, 96}, {1, 95}, {1, 94}, {1, 93}, {1, 92}, {1, 91}, {1, 90}, {1, 89}, {1, 88}, {1, 87}, {1, 86}, {1, 85} } }, // G
    { "UFO",        0, 10, 12, 12, { {4, 84}, {4, 87}, {4, 84}, {4, 87}, {4, 84}, {4, 87}, {4, 84}, {4, 87}, {4, 84}, {4, 87}, {4, 84}, {4, 87} } }, // G#
    { "Teleport",   0, 7, 8, 10, { {8, 70}, {4, 72}, {8, 80}, {4, 79}, {8, 90}, {4, 86}, {8, 100}, {4, 91}, {8, 110}, {4, 96} } }, // A
    { "Ricochet",   0, 6, 3, 8, { {2, 108}, {2, 103}, {2, 99}, {2, 96}, {2, 94}, {2, 92}, {2, 91}, {2, 90} } },     // A#
    { "Level Up",   0, 9, 12, 12, { {4, 72}, {4, 72}, {4, 76}, {4, 76}, {4, 79}, {4, 79}, {4, 84}, {4, 84}, {4, 84}, {4, 84}, {4, 84}, {4, 84} } }, // B

    // ---- Gem (1.4): late-80s game-music drums: very short, a triangle body under a
    //      noise burst, hats as a few frames of mid noise, the kick as low noise.
    //      Like the original they stay at full level for their frames and then stop
    //      dead: a slow decay plus a silent last frame (wave 0) cuts them off.
    { "Kick",       0, 7, 4, 4, { {8, 17}, {8, 17}, {8, 17}, {0, 0} } },                                           // C
    { "Low Kick",   0, 7, 4, 4, { {8, 13}, {8, 13}, {8, 13}, {0, 0} } },                                           // C#
    { "Snare",      0, 7, 4, 4, { {1, 61}, {8, 93}, {1, 61}, {0, 0} } },                                           // D
    { "Snap",       0, 7, 3, 3, { {1, 61}, {8, 93}, {0, 0} } },                                                    // D#
    { "Low Snap",   0, 7, 3, 3, { {1, 49}, {8, 81}, {0, 0} } },                                                    // E
    { "Tom",        0, 5, 3, 6, { {1, 45}, {8, 77}, {1, 45}, {1, 43}, {1, 41}, {1, 40} } },                        // F
    { "Closed Hat", 0, 7, 4, 4, { {8, 61}, {8, 61}, {8, 61}, {0, 0} }, 1 },                                         // F#
    { "Low Hat",    0, 7, 4, 4, { {8, 57}, {8, 57}, {8, 57}, {0, 0} }, 1 },                                         // G
    { "Click",      0, 7, 3, 3, { {4, 90}, {8, 90}, {0, 0} } },                                                    // G# (bass attack; the bass note starts 2 frames later)
    { "Long Snare", 0, 5, 4, 4, { {1, 57}, {8, 89}, {1, 57}, {8, 57} } },                                          // A
    { "Open Hat",   0, 6, 6, 6, { {8, 61}, {8, 61}, {8, 61}, {8, 61}, {8, 61}, {8, 61} }, 2 },                     // A#
    { "Crash",      0, 9, 4, 4, { {8, 93}, {8, 92}, {8, 91}, {8, 90} } },                                          // B

    // ---- Racer (1.6.2): late-80s racing-game drums. Kick, snare, tom and "tsch" imitate the
    //      4-bit sampled drums such tunes played through the volume register, each at the
    //      pitches the tune uses; F#/A# are the SID noise "flutter" hits that run alongside ----
    { "Kick",        0, 7, 4, 7, { {8, 66}, {4, 50}, {8, 62}, {4, 45}, {1, 41}, {1, 37}, {1, 34} } },  // C   (1.6.2: short and fat - low noise thump + pulse body, quick drop)
    { "Kick -5",     0, 7, 4, 7, { {8, 61}, {4, 45}, {8, 57}, {4, 40}, {1, 36}, {1, 32}, {1, 29} } },  // C#
    { "Snare",       0, 7, 4, 7, { {8, 92}, {1, 54}, {8, 90}, {8, 91}, {8, 89}, {8, 88}, {8, 86} } },  // D   (185 Hz body in noise)
    { "Kick -3",     0, 7, 4, 7, { {8, 63}, {4, 47}, {8, 59}, {4, 42}, {1, 38}, {1, 34}, {1, 31} } },  // D#
    { "Kick -1",     0, 7, 4, 7, { {8, 65}, {4, 49}, {8, 61}, {4, 44}, {1, 40}, {1, 36}, {1, 33} } },  // E
    { "Kick +4",     0, 7, 4, 7, { {8, 70}, {4, 54}, {8, 66}, {4, 49}, {1, 45}, {1, 41}, {1, 38} } },  // F
    { "Flut Hat",    0, 2, 10, 10, { {8, 96}, {8, 69}, {8, 96}, {8, 69}, {8, 84}, {8, 69}, {8, 96}, {8, 69}, {8, 84}, {8, 69} }, 1 },  // F#
    { "Tom",         0, 8, 3, 8, { {8, 78}, {1, 55}, {8, 72}, {1, 54}, {1, 53}, {8, 70}, {1, 52}, {1, 51} } },  // G   (about 200 -> 160 Hz, triangle with noise frames)
    { "Tom -3",      0, 8, 3, 8, { {8, 78}, {1, 52}, {8, 72}, {1, 51}, {1, 50}, {8, 70}, {1, 49}, {1, 48} } },  // G#
    { "Tom +4",      0, 8, 3, 8, { {8, 78}, {1, 59}, {8, 72}, {1, 58}, {1, 57}, {8, 70}, {1, 56}, {1, 55} } },  // A
    { "Flut Roll",   0, 7, 10, 10, { {8, 96}, {8, 69}, {8, 96}, {8, 69}, {8, 84}, {8, 69}, {8, 96}, {8, 69}, {8, 84}, {8, 69} }, 2 },  // A#
    { "Gtr Chug",    0, 9, 14, 12, { {2, 46}, {2, 53}, {2, 58}, {2, 46}, {2, 53}, {2, 58}, {2, 46}, {2, 53}, {2, 58}, {2, 46}, {2, 53}, {2, 58} } },  // B   (power chord A#1 as a fast saw arpeggio)

    // ---- Halfpipe (1.7): one voice, waveform + pitch per 1/50 s frame, as measured ----
    { "Kick",       0, 7, 4, 7, { {1, 55}, {8, 71}, {4, 51}, {4, 42}, {8, 78}, {8, 63}, {8, 71} } },                   // C
    { "Low Kick",   0, 8, 4, 7, { {1, 52}, {8, 68}, {4, 48}, {4, 39}, {8, 74}, {8, 60}, {8, 68} } },                   // C#
    { "Snare",      0, 9, 4, 10, { {1, 61}, {8, 78}, {4, 59}, {4, 55}, {8, 105}, {8, 106}, {8, 83}, {8, 59}, {8, 71}, {8, 71} } }, // D
    { "Short Snare",0, 6, 3, 6, { {1, 61}, {8, 78}, {4, 59}, {4, 55}, {8, 105}, {8, 100} } },                       // D#
    { "High Kick",  0, 7, 4, 7, { {1, 58}, {8, 74}, {4, 54}, {4, 45}, {8, 81}, {8, 66}, {8, 74} } },                   // E
    { "Low Tom",    0, 8, 3, 7, { {1, 52}, {8, 70}, {1, 50}, {1, 48}, {1, 47}, {1, 46}, {1, 45} } },                    // F
    { "Closed Hat", 0, 2, 1, 2, { {8, 106}, {8, 104} }, 1 },                                                         // F#
    { "Mid Tom",    0, 8, 3, 7, { {1, 57}, {8, 74}, {1, 55}, {1, 53}, {1, 52}, {1, 51}, {1, 50} } },                    // G
    { "Pedal Hat",  0, 3, 1, 2, { {8, 102}, {8, 100} }, 1 },                                                         // G#
    { "High Tom",   0, 8, 3, 7, { {1, 62}, {8, 78}, {1, 60}, {1, 58}, {1, 57}, {1, 56}, {1, 55} } },                    // A
    { "Open Hat",   0, 8, 4, 4, { {8, 106}, {8, 105}, {8, 104}, {8, 103} }, 2 },                                     // A#
    { "Crash",      0, 11, 6, 4, { {8, 105}, {8, 101}, {8, 98}, {8, 96} } },                                         // B

    // ---- Rock (2.3): late-80s PAL rock tune, measured frame by frame. The tune plays kick and
    //      snare on the bass voice: noise click (92), pulse 50 -> 48, then the bass note. Here the
    //      bass note is a short pulse drop; play the bass on its own track (Rock Bass). ----
    { "Kick",       0, 9, 5, 6, { {8, 92}, {4, 50}, {4, 48}, {4, 38}, {4, 36}, {0, 0} } },                           // C
    { "Boom Kick",  0, 7, 12, 4, { {8, 92}, {4, 50}, {4, 48}, {4, 26} } },                                          // C#  (the intro kick, long low tail)
    { "Snare",      0, 9, 5, 6, { {8, 92}, {4, 56}, {4, 54}, {8, 104}, {8, 104}, {0, 0} } },                         // D
    { "Snare 2",    0, 8, 7, 8, { {8, 83}, {4, 56}, {4, 54}, {8, 82}, {8, 82}, {8, 82}, {8, 82}, {0, 0} } },         // D#  (second tune: darker noise tail)
    { "Kick 2",     0, 8, 4, 5, { {8, 88}, {4, 52}, {4, 43}, {8, 106}, {0, 0} } },                                    // E   (second tune: pulse 52 -> 43, hiss)
    { "Low Tom",    0, 8, 6, 8, { {8, 92}, {4, 50}, {4, 48}, {4, 46}, {4, 44}, {4, 43}, {4, 42}, {4, 41} } },        // F
    { "Click Hat",  0, 9, 2, 3, { {8, 92}, {8, 92}, {0, 0} }, 1 },                                                  // F#  (the bare noise click)
    { "Mid Tom",    0, 8, 6, 8, { {8, 92}, {4, 55}, {4, 53}, {4, 51}, {4, 49}, {4, 48}, {4, 47}, {4, 46} } },        // G
    { "Noise Hat",  0, 8, 7, 8, { {8, 99}, {8, 99}, {8, 99}, {8, 99}, {8, 99}, {8, 99}, {8, 99}, {0, 0} }, 1 },      // G#  (second tune)
    { "High Tom",   0, 8, 6, 8, { {8, 92}, {4, 60}, {4, 58}, {4, 56}, {4, 54}, {4, 53}, {4, 52}, {4, 51} } },        // A
    { "Open Hat",   0, 8, 4, 4, { {8, 104}, {8, 104}, {8, 103}, {8, 102} }, 2 },                                     // A#
    { "Crash",      0, 11, 6, 4, { {8, 104}, {8, 102}, {8, 100}, {8, 98} } },                                        // B
};

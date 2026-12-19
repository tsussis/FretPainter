#pragma once

#include <array>

namespace fp
{
/**
    Measured / published data for the guitars FretPainter models.

    Each model is described the way a guitar tech would: scale length, where
    each pickup coil sits (measured from the bridge saddle, at the low-E and
    high-E string so slanted pickups work), the pickups' electrical values
    (inductance, resistance, capacitance), the pots they are wired to, the
    switch positions, and how the wood/neck affects sustain.

    Sources (summarised): Fender Pure Vintage '59/'65 Strat and '52 Tele pickup
    specs, Gibson Burstbucker / Custombucker and Seymour Duncan Antiquity / SH-55
    specs, S. Errede (UIUC PHYS406) pickup position measurements, Seymour Duncan
    slant-angle notes, D'Addario tension charts, Fleischer & Zwicker on neck
    dead spots. Values marked "est" in the research were estimated.

    Names are descriptive on purpose: these are models *of* classic designs, not
    affiliated with or endorsed by any guitar maker.
*/
struct CoilPosition
{
    float bassMm = 0, trebleMm = 0;   // distance from saddle to this coil's pole row
};

struct PickupDef
{
    bool  present = false;
    int   numCoils = 1;               // 1 = single coil, 2 = humbucker
    std::array<CoilPosition, 2> coils {};
    float inductanceH = 2.4f;
    float resistanceOhm = 6000.0f;
    float capacitancePf = 110.0f;
    float eddyOhm = 0.0f;             // covers / steel baseplates soak up highs; 0 = none
    bool  hasTone = true;             // vintage Strat bridge pickup had no tone pot
};

struct SwitchPosition
{
    const char* label;
    std::array<bool, 3> on;           // neck, middle, bridge
};

struct GuitarModel
{
    const char* name;
    const char* description;
    float scaleMm;
    std::array<PickupDef, 3> pickups; // neck, middle, bridge
    std::array<SwitchPosition, 5> switchPositions;
    int   numSwitchPositions;
    float volumePotOhm, tonePotOhm;
    bool  controlsPerPickup;          // Gibson: a volume + tone per pickup; Fender: shared
    float cablePf;                    // cable + wiring capacitance
    std::array<float, 6> stiffness;   // inharmonicity B of each open string (low E first)
    float sustain;                    // T60 multiplier (set necks ring longer)
    float darkness;                   // extra high-frequency loss in the string loop
    float tensionGlide;               // pitch "settle" after a hard pick, in cents (slinkier = more)
    std::array<float, 2> deadSpotHz;  // neck resonances that steal sustain from notes at that pitch
    std::array<float, 4> bodyModesHz; // semi-hollow body / air modes (0 = solid body, none)
    float bodyLevel;
};

namespace models
{
// 10-46 nickel strings. Plain G is the stiffest string; wound strings use their core.
inline constexpr std::array<float, 6> fenderStiffness { 7.0e-5f, 6.0e-5f, 8.0e-5f, 1.2e-4f, 4.0e-5f, 2.0e-5f };
// shorter scale at the same pitch means lower tension: B scales with (648/628)^4 ~ 1.13
inline constexpr std::array<float, 6> gibsonStiffness { 7.9e-5f, 6.8e-5f, 9.0e-5f, 1.36e-4f, 4.5e-5f, 2.3e-5f };

inline const std::array<GuitarModel, 4>& all()
{
    static const std::array<GuitarModel, 4> list {{
        // ---------------------------------------------------------------
        { "S-Style '62",
          "Three single coils, alder body, bolt-on maple neck. Glassy, bright, quacky in positions 2 and 4.",
          648.0f,
          {{ { true, 1, {{ { 155, 155 } }}, 2.4f, 5900, 110, 0, true },     // neck
             { true, 1, {{ {  99,  99 } }}, 2.4f, 5900, 110, 0, true },     // middle
             { true, 1, {{ {  47,  37 } }}, 2.5f, 6000, 110, 0, false } }}, // bridge, slanted 10 deg, no tone pot
          {{ { "1  Bridge",        { false, false, true } },
             { "2  Bridge + Mid",  { false, true,  true } },
             { "3  Middle",        { false, true,  false } },
             { "4  Mid + Neck",    { true,  true,  false } },
             { "5  Neck",          { true,  false, false } } }},
          5,
          250000.0f, 250000.0f, false, 500.0f,
          fenderStiffness,
          1.0f, 0.0f, 9.0f,
          {{ 185.0f, 0.0f }},             // the classic dead spot: D string, 4th fret
          {{ 0, 0, 0, 0 }}, 0.0f },

        // ---------------------------------------------------------------
        { "Single-Cut '59",
          "Two PAF-style humbuckers, mahogany body with maple top, set mahogany neck. Thick, warm, long sustain.",
          628.0f,
          {{ { true, 2, {{ { 137, 137 }, { 155, 155 } }}, 4.3f, 7600, 130, 350000, true },   // neck humbucker
             { false },
             { true, 2, {{ {  27,  27 }, {  45,  45 } }}, 4.8f, 8200, 130, 350000, true } }}, // bridge humbucker
          {{ { "Treble (Bridge)",  { false, false, true } },
             { "Both",             { true,  false, true } },
             { "Rhythm (Neck)",    { true,  false, false } },
             { "", {} }, { "", {} } }},
          3,
          500000.0f, 500000.0f, true, 500.0f,
          gibsonStiffness,
          1.18f, 0.05f, 6.0f,
          {{ 233.0f, 0.0f }},
          {{ 0, 0, 0, 0 }}, 0.0f },

        // ---------------------------------------------------------------
        { "T-Style '52",
          "Slanted bridge single coil on a steel plate, covered neck pickup, ash body. Twangy, cutting, snappy.",
          648.0f,
          {{ { true, 1, {{ { 155, 155 } }}, 2.4f, 7200, 120, 150000, true },   // neck, chrome cover = dark
             { false },
             { true, 1, {{ {  51,  34 } }}, 3.4f, 6600, 120, 450000, true } }}, // bridge, 15 deg slant, steel plate
          {{ { "Bridge",           { false, false, true } },
             { "Both",             { true,  false, true } },
             { "Neck",             { true,  false, false } },
             { "", {} }, { "", {} } }},
          3,
          250000.0f, 250000.0f, false, 500.0f,
          fenderStiffness,
          1.0f, -0.03f, 9.0f,
          {{ 0.0f, 0.0f }},
          {{ 0, 0, 0, 0 }}, 0.0f },

        // ---------------------------------------------------------------
        { "Semi-Hollow '63",
          "Two humbuckers in a semi-hollow body with a maple centre block. Warm, woody, a little air around the notes.",
          628.0f,
          {{ { true, 2, {{ { 137, 137 }, { 155, 155 } }}, 4.2f, 7600, 130, 350000, true },
             { false },
             { true, 2, {{ {  27,  27 }, {  45,  45 } }}, 4.2f, 7700, 130, 350000, true } }},
          {{ { "Treble (Bridge)",  { false, false, true } },
             { "Both",             { true,  false, true } },
             { "Rhythm (Neck)",    { true,  false, false } },
             { "", {} }, { "", {} } }},
          3,
          500000.0f, 500000.0f, true, 800.0f,  // long hollow-body wiring runs add capacitance
          gibsonStiffness,
          0.95f, 0.04f, 6.0f,
          {{ 175.0f, 0.0f }},
          {{ 110.0f, 215.0f, 400.0f, 560.0f }}, 0.16f },
    }};
    return list;
}

inline const GuitarModel& get (int index)
{
    const auto& l = all();
    return l[(size_t) (index < 0 ? 0 : (index >= (int) l.size() ? (int) l.size() - 1 : index))];
}
} // namespace models
} // namespace fp

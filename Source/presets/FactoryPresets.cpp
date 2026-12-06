#include "FactoryPresets.h"

namespace swell::presets
{
namespace
{
// Character indices (parameter "character")
enum { Clean = 0, FET, Opto, VCA, VariMu };

// Fluent builder over plain parameter values.
struct V
{
    std::vector<std::pair<juce::String, float>> v;
    V& set (const char* id, float x) { v.push_back ({ id, x }); return *this; }
    V& ch (int c)                 { return set ("character", (float) c); }
    V& thr (float db)             { return set ("threshold", db); }
    V& ratio (float r)            { return set ("ratio", r); }
    V& att (float ms)             { return set ("attack", ms); }
    V& rel (float ms)             { return set ("release", ms); }
    V& knee (float db)            { return set ("knee", db); }
    V& makeup (float db)          { return set ("makeup", db); }
    V& drive (float pct)          { return set ("drive", pct); }
    V& mix (float pct)            { return set ("mix", pct); }
    V& hpf (float hz)             { return set ("scHpf", hz); }
    V& lpf (float hz)             { return set ("scLpf", hz); }
    V& look (float ms)            { return set ("lookahead", ms); }
    V& link (float pct)           { return set ("link", pct); }
    V& autoT (float target, float startThr) { set ("autoThr", 1.0f); set ("threshold", startThr); return set ("autoTarget", target); }
    V& autoR()                    { return set ("autoRel", 1.0f); }
    V& ext()                      { return set ("extSc", 1.0f); }
    operator std::vector<std::pair<juce::String, float>>() const { return v; }
};

juce::String u8 (const char* s) { return juce::String::fromUTF8 (s); }

juce::String autoLevel (float target)
{
    return "Auto Threshold, target " + juce::String (target, 1) + " dB: follows your input level, no gain staging needed.";
}
juce::String fixedLevel (float thr, const char* target)
{
    return "Fixed threshold " + juce::String (thr, 0) + " dB, " + u8 (target) + " If your source is hotter or quieter, move Threshold until you get it.";
}

std::vector<FactoryPreset> makeBank()
{
    std::vector<FactoryPreset> b;
    auto add = [&b] (const char* name, const char* cat, const char* kw, const char* desc, juce::String level, const V& v, bool sc = false)
    { b.push_back ({ u8 (name), u8 (cat), u8 (kw), u8 (desc), std::move (level), sc, v }); };

    //======================================================================== Vocals (12)
    add ("Rap Upfront", "Vocals", "rap lead hip hop drill trap front beat aggressive firm words",
         "A rap lead that has to sit in front of the beat: every word held at the same height. Touch Target (big knob) first for more or less grip.",
         autoLevel (5.0f), V().ch (FET).autoT (5.0f, -20).ratio (5).att (2).rel (60).autoR().knee (3).makeup (4).drive (15).hpf (100));
    add ("R&B Intimate", "Vocals", "rnb soul sung soft breathy close intimate smooth",
         "Soft, close R&B singing: smooths the phrases and keeps the breaths natural. Touch Mix first if it feels too held.",
         autoLevel (3.0f), V().ch (Opto).autoT (3.0f, -24).ratio (3).att (15).rel (200).knee (10).makeup (2.5f).hpf (80));
    add ("Pop Dynamic Vocal", "Vocals", "pop lead verse chorus belt whisper dynamic range",
         "A pop lead that goes from whispered verse to belted chorus: keeps both in the same space. Touch Target first.",
         autoLevel (4.0f), V().ch (Clean).autoT (4.0f, -22).ratio (4).att (8).rel (120).autoR().knee (6).makeup (3.5f).hpf (90));
    add ("Consonant Peaks", "Vocals", "consonants t k p plosive peaks spikes harsh attack de-click",
         "Hard consonants (T, K, P) jump out of an otherwise even vocal: only those spikes get caught. Touch Threshold first.",
         fixedLevel (-12.0f, "aim for 3-6 dB of reduction on the hard consonants only, none on vowels."),
         V().ch (VCA).thr (-12).ratio (8).att (0.3f).rel (50).knee (2).look (2).hpf (1500));
    add ("Irregular Phrases", "Vocals", "level riding uneven phrases singer moving distance inconsistent",
         "A singer whose phrases come in at different levels (moving off the mic, tired takes): rides them closer together. Touch Target first.",
         autoLevel (6.0f), V().ch (Opto).autoT (6.0f, -26).ratio (4).att (20).rel (300).autoR().knee (10).makeup (4.5f).hpf (90));
    add ("Vocal Doubles", "Vocals", "doubles double track tight flat behind lead stack",
         "Doubled lead lines that must stay flat and tucked behind the main vocal. Touch Target first, then the fader.",
         autoLevel (6.0f), V().ch (Clean).autoT (6.0f, -24).ratio (6).att (5).rel (80).knee (4).makeup (5).hpf (150));
    add ("Backing Vocals", "Vocals", "backs backing vocals bvs choir group behind",
         "Backing vocals that should support without poking out: even and soft-edged. Touch Target first.",
         autoLevel (5.0f), V().ch (Opto).autoT (5.0f, -26).ratio (4).att (10).rel (250).knee (10).makeup (4).hpf (200));
    add ("Harmony Stack", "Vocals", "harmonies harmony stack chords blend glue vari mu",
         "Stacked harmonies that need to blend into one block: gentle, level-dependent glue. Touch Target first.",
         autoLevel (3.0f), V().ch (VariMu).autoT (3.0f, -24).ratio (3).att (25).rel (400).knee (6).makeup (2.5f).drive (10).hpf (120));
    add ("Ad-Libs Punch", "Vocals", "adlibs ad libs shouts hype interjections punch",
         "Ad-libs and shouts that must cut through briefly then get out of the way. Touch Drive (in •••) first for more edge.",
         autoLevel (6.0f), V().ch (FET).autoT (6.0f, -22).ratio (6).att (1).rel (50).knee (2).makeup (5).drive (25).hpf (150));
    add ("Spoken Voice", "Vocals", "spoken voice podcast voice over narration speech dialogue",
         "Speech, podcast or voice-over: keeps every sentence at a steady, readable level. Touch Target first.",
         autoLevel (5.0f), V().ch (Opto).autoT (5.0f, -26).ratio (3.5f).att (10).rel (250).autoR().knee (8).makeup (4).hpf (90));
    add ("SM7B \xc2\xb7 Close Take", "Vocals", "SM7B Shure dynamic close mic proximity stabilise steady swelling syllables",
         "A close SM7B take that swells on loaded syllables: steadies the level while the sidechain ignores proximity bass. Touch Target first.",
         autoLevel (3.5f), V().ch (Opto).autoT (3.5f, -24).ratio (3).att (12).rel (180).autoR().knee (8).makeup (3).hpf (150));
    add ("SM7B \xc2\xb7 Energetic Peaks", "Vocals", "SM7B Shure dynamic energetic loud shouting peaks hold back rap",
         "An energetic SM7B performance whose peaks jump out: holds them back fast and keeps the body. Touch Target first, then Attack.",
         autoLevel (4.0f), V().ch (VCA).autoT (4.0f, -18).ratio (6).att (1).rel (70).autoR().knee (3).makeup (3).look (1.5f).hpf (120));

    //======================================================================== Bass & 808 (8)
    add ("808 Long Sub", "Bass & 808", "808 sub long sustained bass trap drill steady no ripple",
         "Long 808 or sub notes that must stay steady from hit to tail; Auto Release holds the reduction flat over each cycle. Touch Target first.",
         autoLevel (3.0f), V().ch (Clean).autoT (3.0f, -18).ratio (3).att (15).rel (250).autoR().knee (6).makeup (2.5f));
    add ("808 Short Punch", "Bass & 808", "808 short punchy bass click attack bounce",
         "Short, bouncy 808s: the click passes, the body is held so every note lands at the same weight. Touch Attack first.",
         autoLevel (4.0f), V().ch (VCA).autoT (4.0f, -16).ratio (4).att (10).rel (70).knee (4).makeup (3.5f));
    add ("Uneven Bass Notes", "Bass & 808", "uneven bass notes inconsistent velocity even out",
         "Bass notes that come out at different levels: evens them so the low end stops jumping. Touch Target first.",
         autoLevel (6.0f), V().ch (Opto).autoT (6.0f, -22).ratio (5).att (8).rel (200).autoR().knee (8).makeup (5));
    add ("DI Bass Even", "Bass & 808", "DI bass direct input electric bass even fingerstyle",
         "A DI electric bass: controls string-to-string differences and keeps the attack defined. Touch Target first.",
         autoLevel (4.0f), V().ch (VCA).autoT (4.0f, -20).ratio (4).att (15).rel (120).knee (6).makeup (3.5f));
    add ("Slap Bass Control", "Bass & 808", "slap pop bass funk thumb peaks spikes",
         "Slap and pop spikes that are much louder than the thumb notes: catches them fast. Touch Target first.",
         autoLevel (5.0f), V().ch (FET).autoT (5.0f, -18).ratio (8).att (0.5f).rel (80).knee (2).makeup (4).look (1));
    add ("Picked Bass Drive", "Bass & 808", "picked bass pick rock grit drive",
         "Picked bass that needs grip and a little grit. Touch Drive (in •••) first.",
         autoLevel (4.0f), V().ch (FET).autoT (4.0f, -20).ratio (4).att (6).rel (90).knee (3).makeup (3.5f).drive (20));
    add ("Synth Bass Glue", "Bass & 808", "synth bass reese moog analog glue warm",
         "Synth bass lines: warm, level-dependent hold that keeps the line solid under the mix. Touch Target first.",
         autoLevel (3.0f), V().ch (VariMu).autoT (3.0f, -20).ratio (3).att (20).rel (200).knee (6).makeup (2.5f).drive (15));
    add ("Kick Duck Bass (SC)", "Bass & 808", "sidechain duck ducking kick bass pump external key",
         "Needs an external sidechain: route the kick to the sidechain input and the bass dips under each kick. Touch Threshold first.",
         fixedLevel (-24.0f, "aim for 4-8 dB of dip on each kick (key = kick)."),
         V().ch (Clean).thr (-24).ratio (6).att (1).rel (120).knee (3).ext().lpf (200), true);

    //======================================================================== Guitar (7)
    add ("Acoustic Arpeggio", "Guitar", "acoustic guitar arpeggio fingerpicking folk even",
         "Fingerpicked acoustic arpeggios: evens the notes without dulling the pick. Touch Target first.",
         autoLevel (3.0f), V().ch (Opto).autoT (3.0f, -24).ratio (3).att (15).rel (200).knee (8).makeup (2.5f).hpf (100));
    add ("Strumming Even", "Guitar", "strumming acoustic rhythm irregular strum even",
         "Irregular strumming where some strokes jump out: brings them in line. Touch Target first.",
         autoLevel (5.0f), V().ch (VCA).autoT (5.0f, -22).ratio (4).att (10).rel (120).autoR().knee (6).makeup (4).hpf (120));
    add ("Funk Clean Snap", "Guitar", "funk clean guitar chicken scratch rhythm snap tight",
         "Clean funk rhythm guitar: tight, with the snap of each stroke kept. Touch Attack first.",
         autoLevel (5.0f), V().ch (FET).autoT (5.0f, -20).ratio (5).att (4).rel (60).knee (3).makeup (4));
    add ("Picked Electric", "Guitar", "picked electric clean guitar single notes melody",
         "Picked clean electric parts: light control that keeps the dynamics of the playing. Touch Target first.",
         autoLevel (3.0f), V().ch (Clean).autoT (3.0f, -22).ratio (3).att (10).rel (100).knee (6).makeup (2.5f));
    add ("Sustained Lead", "Guitar", "lead guitar solo sustain singing notes long",
         "A lead guitar that should sing: more sustain on long notes, steady level. Touch Target first.",
         autoLevel (7.0f), V().ch (Opto).autoT (7.0f, -24).ratio (6).att (10).rel (400).autoR().knee (8).makeup (5.5f));
    add ("Distorted Guitar Tight", "Guitar", "distorted guitar heavy rock metal rhythm tight already compressed",
         "Distorted rhythm guitar (already dense): light, firm hold that tightens palm mutes. Touch Target first.",
         autoLevel (2.0f), V().ch (VCA).autoT (2.0f, -18).ratio (3).att (20).rel (80).knee (6).makeup (1.5f));
    add ("Guitar Bus Glue", "Guitar", "guitar bus group glue layers",
         "Several guitar layers on a bus: glues them into one wall. Touch Target first.",
         autoLevel (2.0f), V().ch (VariMu).autoT (2.0f, -20).ratio (2).att (30).rel (300).knee (8).makeup (1.5f));

    //======================================================================== Melody & Keys (14)
    add ("Pad Chord Steady", "Melody & Keys", "pad chords chord change stabilise steady synth pad",
         "A pad that gets louder or quieter on each chord change: keeps it stable across the progression. Touch Target first.",
         autoLevel (3.0f), V().ch (VariMu).autoT (3.0f, -24).ratio (3).att (40).rel (600).autoR().knee (8).makeup (2.5f));
    add ("Pad Movement Tamer", "Melody & Keys", "pad filter sweep movement swell modulation",
         "A moving pad (filter sweeps, swells) that pokes out at the top of each sweep: rounds those bumps. Touch Ratio first.",
         autoLevel (2.5f), V().ch (Opto).autoT (2.5f, -24).ratio (2.5f).att (30).rel (800).knee (10).makeup (2));
    add ("Bell Keep the Ting", "Melody & Keys", "bell bells glockenspiel ting attack transient keep",
         "Bells: the initial ting passes untouched while the ringing body is held. Touch Attack first (longer = more ting).",
         autoLevel (4.0f), V().ch (VCA).autoT (4.0f, -22).ratio (4).att (25).rel (150).knee (3).makeup (3));
    add ("Bell Tail Lift", "Melody & Keys", "bell tail ring sustain parallel lift mallet kalimba",
         "Bells or mallets whose tail disappears too fast: parallel compression lifts the ring. Touch Mix first.",
         autoLevel (10.0f), V().ch (Opto).autoT (10.0f, -30).ratio (8).att (1).rel (300).knee (6).makeup (6).mix (40));
    add ("Pluck Snap", "Melody & Keys", "pluck plucks synth pluck snap short notes",
         "Short synth plucks: keeps the snap of each note and evens the body. Touch Attack first.",
         autoLevel (4.0f), V().ch (FET).autoT (4.0f, -20).ratio (4).att (8).rel (60).knee (3).makeup (3.5f));
    add ("Pluck Tail Sustain", "Melody & Keys", "pluck tail sustain longer decay parallel",
         "Plucks that die too quickly: brings up the decay while the attack stays. Touch Mix first.",
         autoLevel (8.0f), V().ch (Clean).autoT (8.0f, -26).ratio (6).att (3).rel (200).knee (6).makeup (5).mix (50));
    add ("Synth Lead Upfront", "Melody & Keys", "synth lead melody topline upfront presence",
         "A synth lead that should stay in front at a constant level. Touch Target first.",
         autoLevel (4.0f), V().ch (Clean).autoT (4.0f, -20).ratio (4).att (5).rel (100).autoR().knee (6).makeup (3.5f));
    add ("Arp Even Steps", "Melody & Keys", "arp arpeggio arpeggiator sequence steps velocity even",
         "Arpeggiator or sequence whose steps vary in level: every step at the same height. Touch Target first.",
         autoLevel (5.0f), V().ch (VCA).autoT (5.0f, -20).ratio (5).att (2).rel (40).knee (3).makeup (4));
    add ("Brass Stab Tamer", "Melody & Keys", "brass stab horn hit peak tame bite",
         "Brass stabs whose first peak bites too hard: shaves that peak and keeps the stab energy. Touch Threshold first.",
         fixedLevel (-12.0f, "aim for 4-6 dB on the stab peaks and almost none on the tail."),
         V().ch (VCA).thr (-12).ratio (6).att (0.5f).rel (80).knee (3).look (1));
    add ("Brass Pad Swell", "Melody & Keys", "brass pad horn section sustained swell",
         "Sustained brass pads or sections that swell: keeps them smooth under the lead. Touch Target first.",
         autoLevel (3.0f), V().ch (Opto).autoT (3.0f, -22).ratio (3).att (20).rel (400).knee (8).makeup (2.5f));
    add ("Piano Natural", "Melody & Keys", "piano acoustic grand natural transparent classical ballad",
         "Acoustic piano that must keep its dynamics: gentle, transparent control of the loudest chords. Touch Target first.",
         autoLevel (2.5f), V().ch (Clean).autoT (2.5f, -22).ratio (2.5f).att (15).rel (200).knee (8).makeup (2));
    add ("Piano Pop Bright", "Melody & Keys", "piano pop upright bright forward dense",
         "Pop piano that needs to sit forward and dense in a busy mix. Touch Target first.",
         autoLevel (5.0f), V().ch (FET).autoT (5.0f, -20).ratio (4).att (8).rel (100).knee (4).makeup (4).drive (10));
    add ("Rhodes Warm", "Melody & Keys", "rhodes electric piano ep warm soft soul neo",
         "Rhodes or electric piano: warm, rounded hold that keeps the bell tone. Touch Drive (in •••) first.",
         autoLevel (3.0f), V().ch (Opto).autoT (3.0f, -22).ratio (3).att (10).rel (250).knee (8).makeup (2.5f).drive (20));
    add ("Rhodes Bark Control", "Melody & Keys", "rhodes bark hard playing growl peaks",
         "A Rhodes played hard whose bark jumps out: holds the barking notes back. Touch Target first.",
         autoLevel (4.0f), V().ch (VCA).autoT (4.0f, -20).ratio (5).att (3).rel (100).knee (4).makeup (3));

    //======================================================================== Drums & Percussion (9)
    add ("Kick Punch", "Drums & Percussion", "kick bass drum punch attack thump",
         "Kick drum: lets the beater attack through and firms up the thump. Touch Attack first.",
         autoLevel (4.0f), V().ch (VCA).autoT (4.0f, -16).ratio (4).att (15).rel (60).knee (3).makeup (3.5f));
    add ("Snare Crack", "Drums & Percussion", "snare crack body crisp drive",
         "Snare: brings up the crack and the body with a little grit. Touch Drive (in •••) first.",
         autoLevel (5.0f), V().ch (FET).autoT (5.0f, -16).ratio (5).att (5).rel (70).knee (3).makeup (4).drive (20));
    add ("Clap Snap", "Drums & Percussion", "clap claps snap layers tight",
         "Claps: keeps the snap tight and evens the layers. Touch Attack first.",
         autoLevel (4.0f), V().ch (VCA).autoT (4.0f, -16).ratio (4).att (3).rel (50).knee (3).makeup (3.5f));
    add ("Hats Smooth", "Drums & Percussion", "hi hats hats cymbals smooth even sharp",
         "Hi-hats with uneven or sharp hits: smooths them into a steady groove. Touch Target first.",
         autoLevel (3.0f), V().ch (Clean).autoT (3.0f, -20).ratio (3).att (1).rel (40).knee (4).makeup (2.5f));
    add ("Toms Body", "Drums & Percussion", "toms tom fills body sustain",
         "Toms: keeps the stick attack and brings forward the body of each fill. Touch Release first.",
         autoLevel (4.0f), V().ch (VCA).autoT (4.0f, -18).ratio (4).att (20).rel (120).knee (4).makeup (3.5f));
    add ("Overheads Glue", "Drums & Percussion", "overheads oh cymbals kit picture glue",
         "Overheads: glues the kit picture and tames cymbal swells. Touch Target first.",
         autoLevel (2.0f), V().ch (VariMu).autoT (2.0f, -22).ratio (2).att (20).rel (300).knee (8).makeup (1.5f));
    add ("Room Crush", "Drums & Percussion", "room mics crush smash ambience explode",
         "Room mics squashed hard for an exploding ambience; blend under the close mics. Touch Mix first.",
         autoLevel (12.0f), V().ch (FET).autoT (12.0f, -30).ratio (20).att (0.2f).rel (150).knee (2).makeup (9).drive (30));
    add ("Drum Bus Punch", "Drums & Percussion", "drum bus drums group punch glue",
         "Drum bus: punch and cohesion, the transients stay in front. Touch Attack first.",
         autoLevel (3.0f), V().ch (VCA).autoT (3.0f, -18).ratio (4).att (30).rel (100).autoR().knee (4).makeup (2.5f).hpf (80));
    add ("Parallel Drums", "Drums & Percussion", "parallel new york compression drums smash blend",
         "Parallel compression on drums: a crushed copy blended under the dry kit for density. Touch Mix first.",
         autoLevel (10.0f), V().ch (FET).autoT (10.0f, -28).ratio (12).att (0.5f).rel (120).knee (2).makeup (7).drive (25).mix (35));

    //======================================================================== Buses & Mix (6)
    add ("Vocal Bus Glue", "Buses & Mix", "vocal bus vocals group lead backs glue",
         "Vocal bus (lead, doubles, backs): ties the voices together. Touch Target first.",
         autoLevel (2.0f), V().ch (Opto).autoT (2.0f, -22).ratio (2).att (15).rel (250).knee (8).makeup (1.5f).hpf (100));
    add ("Melodic Bus", "Buses & Mix", "melodic bus music instruments keys guitars group",
         "Bus of melodic instruments: soft, level-dependent glue under the vocal. Touch Target first.",
         autoLevel (2.0f), V().ch (VariMu).autoT (2.0f, -22).ratio (2).att (25).rel (400).knee (8).makeup (1.5f));
    add ("Synth Bus", "Buses & Mix", "synth bus synths layers electronic group",
         "Synth layers on one bus: steady, firm and clean. Touch Target first.",
         autoLevel (2.5f), V().ch (VCA).autoT (2.5f, -20).ratio (3).att (15).rel (150).autoR().knee (6).makeup (2));
    add ("Subtle Glue", "Buses & Mix", "glue subtle master mix bus gentle cohesion",
         "Barely-there glue for a mix or a big group: 1 to 2 dB that makes it hold together. Touch Target first.",
         autoLevel (1.5f), V().ch (VCA).autoT (1.5f, -16).ratio (1.8f).att (30).rel (300).autoR().knee (10).makeup (1).hpf (90));
    add ("Mix Peak Control", "Buses & Mix", "mix master peaks light control safety",
         "Light peak control on a mix: only the loudest hits are touched. Touch Threshold first.",
         fixedLevel (-8.0f, "aim for 1-2 dB on the loudest hits only."),
         V().ch (Clean).thr (-8).ratio (4).att (1).rel (120).knee (4).look (2).hpf (60));
    add ("Group Parallel", "Buses & Mix", "parallel group bus density thick blend",
         "Parallel compression on a group: thickens it while the dry signal keeps the dynamics. Touch Mix first.",
         autoLevel (8.0f), V().ch (FET).autoT (8.0f, -26).ratio (8).att (3).rel (150).knee (3).makeup (5).mix (30));
    return b;
}
} // namespace

const std::vector<FactoryPreset>& bank()
{
    static const std::vector<FactoryPreset> b = makeBank();
    return b;
}

const juce::StringArray& categories()
{
    static const juce::StringArray c { "Vocals", "Bass & 808", "Guitar", "Melody & Keys", "Drums & Percussion", "Buses & Mix" };
    return c;
}

bool matches (const FactoryPreset& p, const juce::String& query)
{
    juce::StringArray tokens;
    tokens.addTokens (query.toLowerCase(), " \t", "");
    tokens.removeEmptyStrings();
    const auto hay = (p.name + " " + p.category + " " + p.keywords + " " + p.description + (p.needsSidechain ? " sidechain" : "")).toLowerCase();
    for (auto& t : tokens)
        if (! hay.contains (t)) return false;
    return true;
}

std::vector<int> search (const juce::String& query, const juce::String& category)
{
    std::vector<int> r;
    const auto& b = bank();
    for (int i = 0; i < (int) b.size(); ++i)
        if ((category.isEmpty() || b[(size_t) i].category == category) && matches (b[(size_t) i], query))
            r.push_back (i);
    return r;
}
} // namespace swell::presets

#include "FactoryPresets.h"
#include "../SwellLang.h"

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
    return swell::tr ("Auto Threshold, target {t} dB: follows your input level, no gain staging needed.",
                      "Seuil auto, cible {t} dB : suit ton niveau d'entrée, pas besoin de régler le gain avant.",
                      "Umbral auto, objetivo {t} dB: sigue tu nivel de entrada, sin ajustar la ganancia antes.")
        .replace ("{t}", juce::String (target, 1));
}
juce::String fixedLevel (float thr, const juce::String& target)
{
    return swell::tr ("Fixed threshold {t} dB, {aim} If your source is hotter or quieter, move Threshold until you get it.",
                      "Seuil fixe {t} dB, {aim} Si ta source est plus forte ou plus faible, bouge le Seuil jusqu'à y arriver.",
                      "Umbral fijo {t} dB, {aim} Si tu fuente es más fuerte o más débil, mueve el Umbral hasta conseguirlo.")
        .replace ("{t}", juce::String (thr, 0)).replace ("{aim}", target);
}

std::vector<FactoryPreset> makeBank()
{
    std::vector<FactoryPreset> b;
    // name, category and keywords are stable English keys (state, host program names, search); desc and level are displayed
    auto add = [&b] (const char* name, const char* cat, const char* kw, juce::String desc, juce::String level, const V& v, bool sc = false)
    { b.push_back ({ u8 (name), u8 (cat), u8 (kw), std::move (desc), std::move (level), sc, v }); };

    //======================================================================== Vocals (12)
    add ("Rap Upfront", "Vocals", "rap lead hip hop drill trap front beat aggressive firm words",
         swell::tr ("A rap lead that has to sit in front of the beat: every word held at the same height. Touch Target (big knob) first for more or less grip.",
                   "Un lead rap qui doit passer devant la prod : chaque mot tenu à la même hauteur. Règle d'abord la Cible (gros bouton) pour plus ou moins de tenue.",
                   "Una voz de rap que debe ir delante del beat: cada palabra a la misma altura. Ajusta primero el Objetivo (perilla grande) para más o menos agarre."),
         autoLevel (5.0f), V().ch (FET).autoT (5.0f, -20).ratio (5).att (2).rel (60).autoR().knee (3).makeup (4).drive (15).hpf (100));
    add ("R&B Intimate", "Vocals", "rnb soul sung soft breathy close intimate smooth",
         swell::tr ("Soft, close R&B singing: smooths the phrases and keeps the breaths natural. Touch Mix first if it feels too held.",
                   "Chant R&B doux et proche : lisse les phrases et garde des respirations naturelles. Règle d'abord le Mix si c'est trop tenu.",
                   "Canto R&B suave y cercano: alisa las frases y mantiene las respiraciones naturales. Ajusta primero el Mix si suena demasiado sujeto."),
         autoLevel (3.0f), V().ch (Opto).autoT (3.0f, -24).ratio (3).att (15).rel (200).knee (10).makeup (2.5f).hpf (80));
    add ("Pop Dynamic Vocal", "Vocals", "pop lead verse chorus belt whisper dynamic range",
         swell::tr ("A pop lead that goes from whispered verse to belted chorus: keeps both in the same space. Touch Target first.",
                   "Un lead pop qui passe du couplet chuchoté au refrain à pleine voix : garde les deux au même endroit. Règle d'abord la Cible.",
                   "Una voz pop que pasa de una estrofa susurrada a un estribillo a pleno pulmón: mantiene ambos en el mismo sitio. Ajusta primero el Objetivo."),
         autoLevel (4.0f), V().ch (Clean).autoT (4.0f, -22).ratio (4).att (8).rel (120).autoR().knee (6).makeup (3.5f).hpf (90));
    add ("Consonant Peaks", "Vocals", "consonants t k p plosive peaks spikes harsh attack de-click",
         swell::tr ("Hard consonants (T, K, P) jump out of an otherwise even vocal: only those spikes get caught. Touch Threshold first.",
                   "Les consonnes dures (T, K, P) ressortent d'une voix par ailleurs régulière : seuls ces pics sont rattrapés. Règle d'abord le Seuil.",
                   "Las consonantes duras (T, K, P) saltan en una voz por lo demás pareja: solo se atrapan esos picos. Ajusta primero el Umbral."),
         fixedLevel (-12.0f, swell::tr ("aim for 3-6 dB of reduction on the hard consonants only, none on vowels.",
                   "vise 3 à 6 dB de réduction sur les consonnes dures seulement, rien sur les voyelles.",
                   "busca 3 a 6 dB de reducción solo en las consonantes duras, nada en las vocales.")),
         V().ch (VCA).thr (-12).ratio (8).att (0.3f).rel (50).knee (2).look (2).hpf (1500));
    add ("Irregular Phrases", "Vocals", "level riding uneven phrases singer moving distance inconsistent",
         swell::tr ("A singer whose phrases come in at different levels (moving off the mic, tired takes): rides them closer together. Touch Target first.",
                   "Un chanteur dont les phrases arrivent à des niveaux différents (il s'éloigne du micro, prises fatiguées) : les rapproche. Règle d'abord la Cible.",
                   "Un cantante cuyas frases llegan a niveles distintos (se aleja del micro, tomas cansadas): las acerca entre sí. Ajusta primero el Objetivo."),
         autoLevel (6.0f), V().ch (Opto).autoT (6.0f, -26).ratio (4).att (20).rel (300).autoR().knee (10).makeup (4.5f).hpf (90));
    add ("Vocal Doubles", "Vocals", "doubles double track tight flat behind lead stack",
         swell::tr ("Doubled lead lines that must stay flat and tucked behind the main vocal. Touch Target first, then the fader.",
                   "Des doublages du lead qui doivent rester plats et en retrait derrière la voix principale. Règle d'abord la Cible, puis le fader.",
                   "Dobles de la voz principal que deben quedar planos y detrás de ella. Ajusta primero el Objetivo y luego el fader."),
         autoLevel (6.0f), V().ch (Clean).autoT (6.0f, -24).ratio (6).att (5).rel (80).knee (4).makeup (5).hpf (150));
    add ("Backing Vocals", "Vocals", "backs backing vocals bvs choir group behind",
         swell::tr ("Backing vocals that should support without poking out: even and soft-edged. Touch Target first.",
                   "Des chœurs qui soutiennent sans dépasser : réguliers et sans arêtes. Règle d'abord la Cible.",
                   "Coros que acompañan sin sobresalir: parejos y sin aristas. Ajusta primero el Objetivo."),
         autoLevel (5.0f), V().ch (Opto).autoT (5.0f, -26).ratio (4).att (10).rel (250).knee (10).makeup (4).hpf (200));
    add ("Harmony Stack", "Vocals", "harmonies harmony stack chords blend glue vari mu",
         swell::tr ("Stacked harmonies that need to blend into one block: gentle, level-dependent glue. Touch Target first.",
                   "Des harmonies empilées qui doivent former un seul bloc : une colle douce qui suit le niveau. Règle d'abord la Cible.",
                   "Armonías apiladas que deben fundirse en un solo bloque: cohesión suave que sigue el nivel. Ajusta primero el Objetivo."),
         autoLevel (3.0f), V().ch (VariMu).autoT (3.0f, -24).ratio (3).att (25).rel (400).knee (6).makeup (2.5f).drive (10).hpf (120));
    add ("Ad-Libs Punch", "Vocals", "adlibs ad libs shouts hype interjections punch",
         swell::tr ("Ad-libs and shouts that must cut through briefly then get out of the way. Touch Drive (in •••) first for more edge.",
                   "Des ad-libs et des cris qui doivent percer un instant puis laisser la place. Règle d'abord le Drive (dans •••) pour plus de mordant.",
                   "Ad-libs y gritos que deben atravesar un momento y luego apartarse. Ajusta primero el Drive (en •••) para más mordiente."),
         autoLevel (6.0f), V().ch (FET).autoT (6.0f, -22).ratio (6).att (1).rel (50).knee (2).makeup (5).drive (25).hpf (150));
    add ("Spoken Voice", "Vocals", "spoken voice podcast voice over narration speech dialogue",
         swell::tr ("Speech, podcast or voice-over: keeps every sentence at a steady, readable level. Touch Target first.",
                   "Parole, podcast ou voix off : garde chaque phrase à un niveau stable et lisible. Règle d'abord la Cible.",
                   "Voz hablada, pódcast o locución: mantiene cada frase a un nivel estable y claro. Ajusta primero el Objetivo."),
         autoLevel (5.0f), V().ch (Opto).autoT (5.0f, -26).ratio (3.5f).att (10).rel (250).autoR().knee (8).makeup (4).hpf (90));
    add ("SM7B \xc2\xb7 Close Take", "Vocals", "SM7B Shure dynamic close mic proximity stabilise steady swelling syllables",
         swell::tr ("A close SM7B take that swells on loaded syllables: steadies the level while the sidechain ignores proximity bass. Touch Target first.",
                   "Une prise SM7B de près qui gonfle sur les syllabes chargées : stabilise le niveau pendant que le sidechain ignore l'effet de proximité. Règle d'abord la Cible.",
                   "Una toma cercana con SM7B que se hincha en las sílabas cargadas: estabiliza el nivel mientras el sidechain ignora el efecto de proximidad. Ajusta primero el Objetivo."),
         autoLevel (3.5f), V().ch (Opto).autoT (3.5f, -24).ratio (3).att (12).rel (180).autoR().knee (8).makeup (3).hpf (150));
    add ("SM7B \xc2\xb7 Energetic Peaks", "Vocals", "SM7B Shure dynamic energetic loud shouting peaks hold back rap",
         swell::tr ("An energetic SM7B performance whose peaks jump out: holds them back fast and keeps the body. Touch Target first, then Attack.",
                   "Une interprétation SM7B énergique dont les crêtes ressortent : les retient vite et garde le corps. Règle d'abord la Cible, puis l'Attaque.",
                   "Una interpretación enérgica con SM7B cuyos picos saltan: los frena rápido y conserva el cuerpo. Ajusta primero el Objetivo y luego el Ataque."),
         autoLevel (4.0f), V().ch (VCA).autoT (4.0f, -18).ratio (6).att (1).rel (70).autoR().knee (3).makeup (3).look (1.5f).hpf (120));

    //======================================================================== Bass & 808 (8)
    add ("808 Long Sub", "Bass & 808", "808 sub long sustained bass trap drill steady no ripple",
         swell::tr ("Long 808 or sub notes that must stay steady from hit to tail; Auto Release holds the reduction flat over each cycle. Touch Target first.",
                   "Des notes de 808 ou de sub longues qui doivent rester stables de l'attaque à la queue ; le Release auto garde la réduction plate sur chaque cycle. Règle d'abord la Cible.",
                   "Notas largas de 808 o sub que deben mantenerse estables del golpe a la cola; el Release auto mantiene la reducción plana en cada ciclo. Ajusta primero el Objetivo."),
         autoLevel (3.0f), V().ch (Clean).autoT (3.0f, -18).ratio (3).att (15).rel (250).autoR().knee (6).makeup (2.5f));
    add ("808 Short Punch", "Bass & 808", "808 short punchy bass click attack bounce",
         swell::tr ("Short, bouncy 808s: the click passes, the body is held so every note lands at the same weight. Touch Attack first.",
                   "Des 808 courtes et rebondissantes : le clic passe, le corps est tenu pour que chaque note tombe avec le même poids. Règle d'abord l'Attaque.",
                   "808 cortas y saltarinas: el clic pasa y el cuerpo se sujeta para que cada nota caiga con el mismo peso. Ajusta primero el Ataque."),
         autoLevel (4.0f), V().ch (VCA).autoT (4.0f, -16).ratio (4).att (10).rel (70).knee (4).makeup (3.5f));
    add ("Uneven Bass Notes", "Bass & 808", "uneven bass notes inconsistent velocity even out",
         swell::tr ("Bass notes that come out at different levels: evens them so the low end stops jumping. Touch Target first.",
                   "Des notes de basse qui sortent à des niveaux différents : les égalise pour que le bas ne saute plus. Règle d'abord la Cible.",
                   "Notas de bajo que salen a niveles distintos: las iguala para que los graves dejen de saltar. Ajusta primero el Objetivo."),
         autoLevel (6.0f), V().ch (Opto).autoT (6.0f, -22).ratio (5).att (8).rel (200).autoR().knee (8).makeup (5));
    add ("DI Bass Even", "Bass & 808", "DI bass direct input electric bass even fingerstyle",
         swell::tr ("A DI electric bass: controls string-to-string differences and keeps the attack defined. Touch Target first.",
                   "Une basse électrique en DI : contrôle les écarts d'une corde à l'autre et garde une attaque nette. Règle d'abord la Cible.",
                   "Un bajo eléctrico por DI: controla las diferencias entre cuerdas y mantiene el ataque definido. Ajusta primero el Objetivo."),
         autoLevel (4.0f), V().ch (VCA).autoT (4.0f, -20).ratio (4).att (15).rel (120).knee (6).makeup (3.5f));
    add ("Slap Bass Control", "Bass & 808", "slap pop bass funk thumb peaks spikes",
         swell::tr ("Slap and pop spikes that are much louder than the thumb notes: catches them fast. Touch Target first.",
                   "Des pics de slap et de pop bien plus forts que les notes au pouce : les rattrape vite. Règle d'abord la Cible.",
                   "Picos de slap y pop mucho más fuertes que las notas con el pulgar: los atrapa rápido. Ajusta primero el Objetivo."),
         autoLevel (5.0f), V().ch (FET).autoT (5.0f, -18).ratio (8).att (0.5f).rel (80).knee (2).makeup (4).look (1));
    add ("Picked Bass Drive", "Bass & 808", "picked bass pick rock grit drive",
         swell::tr ("Picked bass that needs grip and a little grit. Touch Drive (in •••) first.",
                   "Une basse au médiator qui a besoin de tenue et d'un peu de grain. Règle d'abord le Drive (dans •••).",
                   "Bajo con púa que necesita agarre y algo de suciedad. Ajusta primero el Drive (en •••)."),
         autoLevel (4.0f), V().ch (FET).autoT (4.0f, -20).ratio (4).att (6).rel (90).knee (3).makeup (3.5f).drive (20));
    add ("Synth Bass Glue", "Bass & 808", "synth bass reese moog analog glue warm",
         swell::tr ("Synth bass lines: warm, level-dependent hold that keeps the line solid under the mix. Touch Target first.",
                   "Des lignes de basse synthé : une tenue chaude qui suit le niveau et garde la ligne solide sous le mix. Règle d'abord la Cible.",
                   "Líneas de bajo de sintetizador: control cálido que sigue el nivel y mantiene la línea sólida bajo la mezcla. Ajusta primero el Objetivo."),
         autoLevel (3.0f), V().ch (VariMu).autoT (3.0f, -20).ratio (3).att (20).rel (200).knee (6).makeup (2.5f).drive (15));
    add ("Kick Duck Bass (SC)", "Bass & 808", "sidechain duck ducking kick bass pump external key",
         swell::tr ("Needs an external sidechain: route the kick to the sidechain input and the bass dips under each kick. Touch Threshold first.",
                   "Demande un sidechain externe : envoie le kick sur l'entrée sidechain et la basse se creuse sous chaque kick. Règle d'abord le Seuil.",
                   "Necesita un sidechain externo: envía el bombo a la entrada sidechain y el bajo se hunde con cada bombo. Ajusta primero el Umbral."),
         fixedLevel (-24.0f, swell::tr ("aim for 4-8 dB of dip on each kick (key = kick).",
                   "vise 4 à 8 dB de creux sur chaque kick (clé = kick).",
                   "busca 4 a 8 dB de caída en cada bombo (clave = bombo).")),
         V().ch (Clean).thr (-24).ratio (6).att (1).rel (120).knee (3).ext().lpf (200), true);

    //======================================================================== Guitar (7)
    add ("Acoustic Arpeggio", "Guitar", "acoustic guitar arpeggio fingerpicking folk even",
         swell::tr ("Fingerpicked acoustic arpeggios: evens the notes without dulling the pick. Touch Target first.",
                   "Des arpèges acoustiques aux doigts : égalise les notes sans ternir le pincé. Règle d'abord la Cible.",
                   "Arpegios acústicos con los dedos: iguala las notas sin apagar el ataque. Ajusta primero el Objetivo."),
         autoLevel (3.0f), V().ch (Opto).autoT (3.0f, -24).ratio (3).att (15).rel (200).knee (8).makeup (2.5f).hpf (100));
    add ("Strumming Even", "Guitar", "strumming acoustic rhythm irregular strum even",
         swell::tr ("Irregular strumming where some strokes jump out: brings them in line. Touch Target first.",
                   "Une rythmique grattée irrégulière où certains coups ressortent : les remet dans le rang. Règle d'abord la Cible.",
                   "Rasgueo irregular en el que algunos golpes saltan: los pone en línea. Ajusta primero el Objetivo."),
         autoLevel (5.0f), V().ch (VCA).autoT (5.0f, -22).ratio (4).att (10).rel (120).autoR().knee (6).makeup (4).hpf (120));
    add ("Funk Clean Snap", "Guitar", "funk clean guitar chicken scratch rhythm snap tight",
         swell::tr ("Clean funk rhythm guitar: tight, with the snap of each stroke kept. Touch Attack first.",
                   "Guitare rythmique funk en son clair : serrée, en gardant le claquant de chaque coup. Règle d'abord l'Attaque.",
                   "Guitarra rítmica funk limpia: apretada, conservando el chasquido de cada golpe. Ajusta primero el Ataque."),
         autoLevel (5.0f), V().ch (FET).autoT (5.0f, -20).ratio (5).att (4).rel (60).knee (3).makeup (4));
    add ("Picked Electric", "Guitar", "picked electric clean guitar single notes melody",
         swell::tr ("Picked clean electric parts: light control that keeps the dynamics of the playing. Touch Target first.",
                   "Des parties de guitare électrique claire au médiator : un contrôle léger qui garde la dynamique du jeu. Règle d'abord la Cible.",
                   "Partes de eléctrica limpia con púa: control ligero que conserva la dinámica de la interpretación. Ajusta primero el Objetivo."),
         autoLevel (3.0f), V().ch (Clean).autoT (3.0f, -22).ratio (3).att (10).rel (100).knee (6).makeup (2.5f));
    add ("Sustained Lead", "Guitar", "lead guitar solo sustain singing notes long",
         swell::tr ("A lead guitar that should sing: more sustain on long notes, steady level. Touch Target first.",
                   "Une guitare lead qui doit chanter : plus de sustain sur les notes longues, niveau stable. Règle d'abord la Cible.",
                   "Una guitarra solista que debe cantar: más sustain en las notas largas y nivel estable. Ajusta primero el Objetivo."),
         autoLevel (7.0f), V().ch (Opto).autoT (7.0f, -24).ratio (6).att (10).rel (400).autoR().knee (8).makeup (5.5f));
    add ("Distorted Guitar Tight", "Guitar", "distorted guitar heavy rock metal rhythm tight already compressed",
         swell::tr ("Distorted rhythm guitar (already dense): light, firm hold that tightens palm mutes. Touch Target first.",
                   "Guitare rythmique saturée (déjà dense) : une tenue légère et ferme qui resserre les palm mutes. Règle d'abord la Cible.",
                   "Guitarra rítmica distorsionada (ya densa): control ligero y firme que aprieta los palm mutes. Ajusta primero el Objetivo."),
         autoLevel (2.0f), V().ch (VCA).autoT (2.0f, -18).ratio (3).att (20).rel (80).knee (6).makeup (1.5f));
    add ("Guitar Bus Glue", "Guitar", "guitar bus group glue layers",
         swell::tr ("Several guitar layers on a bus: glues them into one wall. Touch Target first.",
                   "Plusieurs couches de guitares sur un bus : les soude en un seul mur. Règle d'abord la Cible.",
                   "Varias capas de guitarra en un bus: las une en un solo muro. Ajusta primero el Objetivo."),
         autoLevel (2.0f), V().ch (VariMu).autoT (2.0f, -20).ratio (2).att (30).rel (300).knee (8).makeup (1.5f));

    //======================================================================== Melody & Keys (14)
    add ("Pad Chord Steady", "Melody & Keys", "pad chords chord change stabilise steady synth pad",
         swell::tr ("A pad that gets louder or quieter on each chord change: keeps it stable across the progression. Touch Target first.",
                   "Un pad qui monte ou descend à chaque changement d'accord : le garde stable sur toute la grille. Règle d'abord la Cible.",
                   "Un pad que sube o baja en cada cambio de acorde: lo mantiene estable en toda la progresión. Ajusta primero el Objetivo."),
         autoLevel (3.0f), V().ch (VariMu).autoT (3.0f, -24).ratio (3).att (40).rel (600).autoR().knee (8).makeup (2.5f));
    add ("Pad Movement Tamer", "Melody & Keys", "pad filter sweep movement swell modulation",
         swell::tr ("A moving pad (filter sweeps, swells) that pokes out at the top of each sweep: rounds those bumps. Touch Ratio first.",
                   "Un pad qui bouge (balayages de filtre, swells) et ressort en haut de chaque balayage : arrondit ces bosses. Règle d'abord le Ratio.",
                   "Un pad en movimiento (barridos de filtro, swells) que sobresale en lo alto de cada barrido: redondea esos bultos. Ajusta primero el Ratio."),
         autoLevel (2.5f), V().ch (Opto).autoT (2.5f, -24).ratio (2.5f).att (30).rel (800).knee (10).makeup (2));
    add ("Bell Keep the Ting", "Melody & Keys", "bell bells glockenspiel ting attack transient keep",
         swell::tr ("Bells: the initial ting passes untouched while the ringing body is held. Touch Attack first (longer = more ting).",
                   "Cloches : le « ting » initial passe intact pendant que la résonance est tenue. Règle d'abord l'Attaque (plus longue = plus de ting).",
                   "Campanas: el «ting» inicial pasa intacto mientras se sujeta la resonancia. Ajusta primero el Ataque (más largo = más ting)."),
         autoLevel (4.0f), V().ch (VCA).autoT (4.0f, -22).ratio (4).att (25).rel (150).knee (3).makeup (3));
    add ("Bell Tail Lift", "Melody & Keys", "bell tail ring sustain parallel lift mallet kalimba",
         swell::tr ("Bells or mallets whose tail disappears too fast: parallel compression lifts the ring. Touch Mix first.",
                   "Cloches ou mailloches dont la queue disparaît trop vite : la compression parallèle fait ressortir la résonance. Règle d'abord le Mix.",
                   "Campanas o mazas cuya cola desaparece demasiado rápido: la compresión en paralelo levanta la resonancia. Ajusta primero el Mix."),
         autoLevel (10.0f), V().ch (Opto).autoT (10.0f, -30).ratio (8).att (1).rel (300).knee (6).makeup (6).mix (40));
    add ("Pluck Snap", "Melody & Keys", "pluck plucks synth pluck snap short notes",
         swell::tr ("Short synth plucks: keeps the snap of each note and evens the body. Touch Attack first.",
                   "Des plucks synthé courts : garde le claquant de chaque note et égalise le corps. Règle d'abord l'Attaque.",
                   "Plucks de sintetizador cortos: conserva el chasquido de cada nota e iguala el cuerpo. Ajusta primero el Ataque."),
         autoLevel (4.0f), V().ch (FET).autoT (4.0f, -20).ratio (4).att (8).rel (60).knee (3).makeup (3.5f));
    add ("Pluck Tail Sustain", "Melody & Keys", "pluck tail sustain longer decay parallel",
         swell::tr ("Plucks that die too quickly: brings up the decay while the attack stays. Touch Mix first.",
                   "Des plucks qui s'éteignent trop vite : remonte la décroissance tout en gardant l'attaque. Règle d'abord le Mix.",
                   "Plucks que se apagan demasiado rápido: levanta el decaimiento sin perder el ataque. Ajusta primero el Mix."),
         autoLevel (8.0f), V().ch (Clean).autoT (8.0f, -26).ratio (6).att (3).rel (200).knee (6).makeup (5).mix (50));
    add ("Synth Lead Upfront", "Melody & Keys", "synth lead melody topline upfront presence",
         swell::tr ("A synth lead that should stay in front at a constant level. Touch Target first.",
                   "Un lead synthé qui doit rester devant, à niveau constant. Règle d'abord la Cible.",
                   "Un lead de sintetizador que debe quedar delante a nivel constante. Ajusta primero el Objetivo."),
         autoLevel (4.0f), V().ch (Clean).autoT (4.0f, -20).ratio (4).att (5).rel (100).autoR().knee (6).makeup (3.5f));
    add ("Arp Even Steps", "Melody & Keys", "arp arpeggio arpeggiator sequence steps velocity even",
         swell::tr ("Arpeggiator or sequence whose steps vary in level: every step at the same height. Touch Target first.",
                   "Arpégiateur ou séquence dont les pas varient en niveau : chaque pas à la même hauteur. Règle d'abord la Cible.",
                   "Arpegiador o secuencia cuyos pasos varían de nivel: cada paso a la misma altura. Ajusta primero el Objetivo."),
         autoLevel (5.0f), V().ch (VCA).autoT (5.0f, -20).ratio (5).att (2).rel (40).knee (3).makeup (4));
    add ("Brass Stab Tamer", "Melody & Keys", "brass stab horn hit peak tame bite",
         swell::tr ("Brass stabs whose first peak bites too hard: shaves that peak and keeps the stab energy. Touch Threshold first.",
                   "Des stabs de cuivres dont la première crête mord trop : rabote cette crête et garde l'énergie du stab. Règle d'abord le Seuil.",
                   "Stabs de metales cuyo primer pico muerde demasiado: recorta ese pico y conserva la energía del stab. Ajusta primero el Umbral."),
         fixedLevel (-12.0f, swell::tr ("aim for 4-6 dB on the stab peaks and almost none on the tail.",
                   "vise 4 à 6 dB sur les crêtes des stabs et presque rien sur la queue.",
                   "busca 4 a 6 dB en los picos de los stabs y casi nada en la cola.")),
         V().ch (VCA).thr (-12).ratio (6).att (0.5f).rel (80).knee (3).look (1));
    add ("Brass Pad Swell", "Melody & Keys", "brass pad horn section sustained swell",
         swell::tr ("Sustained brass pads or sections that swell: keeps them smooth under the lead. Touch Target first.",
                   "Des nappes ou sections de cuivres tenues qui gonflent : les garde lisses sous le lead. Règle d'abord la Cible.",
                   "Pads o secciones de metales sostenidos que se hinchan: los mantiene suaves bajo la voz principal. Ajusta primero el Objetivo."),
         autoLevel (3.0f), V().ch (Opto).autoT (3.0f, -22).ratio (3).att (20).rel (400).knee (8).makeup (2.5f));
    add ("Piano Natural", "Melody & Keys", "piano acoustic grand natural transparent classical ballad",
         swell::tr ("Acoustic piano that must keep its dynamics: gentle, transparent control of the loudest chords. Touch Target first.",
                   "Un piano acoustique qui doit garder sa dynamique : contrôle doux et transparent des accords les plus forts. Règle d'abord la Cible.",
                   "Piano acústico que debe conservar su dinámica: control suave y transparente de los acordes más fuertes. Ajusta primero el Objetivo."),
         autoLevel (2.5f), V().ch (Clean).autoT (2.5f, -22).ratio (2.5f).att (15).rel (200).knee (8).makeup (2));
    add ("Piano Pop Bright", "Melody & Keys", "piano pop upright bright forward dense",
         swell::tr ("Pop piano that needs to sit forward and dense in a busy mix. Touch Target first.",
                   "Un piano pop qui doit rester devant et dense dans un mix chargé. Règle d'abord la Cible.",
                   "Piano pop que debe quedar delante y denso en una mezcla cargada. Ajusta primero el Objetivo."),
         autoLevel (5.0f), V().ch (FET).autoT (5.0f, -20).ratio (4).att (8).rel (100).knee (4).makeup (4).drive (10));
    add ("Rhodes Warm", "Melody & Keys", "rhodes electric piano ep warm soft soul neo",
         swell::tr ("Rhodes or electric piano: warm, rounded hold that keeps the bell tone. Touch Drive (in •••) first.",
                   "Rhodes ou piano électrique : une tenue chaude et ronde qui garde le timbre cristallin. Règle d'abord le Drive (dans •••).",
                   "Rhodes o piano eléctrico: control cálido y redondo que conserva el timbre de campana. Ajusta primero el Drive (en •••)."),
         autoLevel (3.0f), V().ch (Opto).autoT (3.0f, -22).ratio (3).att (10).rel (250).knee (8).makeup (2.5f).drive (20));
    add ("Rhodes Bark Control", "Melody & Keys", "rhodes bark hard playing growl peaks",
         swell::tr ("A Rhodes played hard whose bark jumps out: holds the barking notes back. Touch Target first.",
                   "Un Rhodes joué fort dont le grognement ressort : retient les notes qui grognent. Règle d'abord la Cible.",
                   "Un Rhodes tocado fuerte cuyo gruñido salta: frena las notas que gruñen. Ajusta primero el Objetivo."),
         autoLevel (4.0f), V().ch (VCA).autoT (4.0f, -20).ratio (5).att (3).rel (100).knee (4).makeup (3));

    //======================================================================== Drums & Percussion (9)
    add ("Kick Punch", "Drums & Percussion", "kick bass drum punch attack thump",
         swell::tr ("Kick drum: lets the beater attack through and firms up the thump. Touch Attack first.",
                   "Grosse caisse : laisse passer l'attaque de la batte et raffermit le coffre. Règle d'abord l'Attaque.",
                   "Bombo: deja pasar el ataque del mazo y afirma el golpe. Ajusta primero el Ataque."),
         autoLevel (4.0f), V().ch (VCA).autoT (4.0f, -16).ratio (4).att (15).rel (60).knee (3).makeup (3.5f));
    add ("Snare Crack", "Drums & Percussion", "snare crack body crisp drive",
         swell::tr ("Snare: brings up the crack and the body with a little grit. Touch Drive (in •••) first.",
                   "Caisse claire : fait ressortir le claquant et le corps avec un peu de grain. Règle d'abord le Drive (dans •••).",
                   "Caja: realza el chasquido y el cuerpo con algo de suciedad. Ajusta primero el Drive (en •••)."),
         autoLevel (5.0f), V().ch (FET).autoT (5.0f, -16).ratio (5).att (5).rel (70).knee (3).makeup (4).drive (20));
    add ("Clap Snap", "Drums & Percussion", "clap claps snap layers tight",
         swell::tr ("Claps: keeps the snap tight and evens the layers. Touch Attack first.",
                   "Claps : garde le claquant serré et égalise les couches. Règle d'abord l'Attaque.",
                   "Palmas: mantiene el chasquido apretado e iguala las capas. Ajusta primero el Ataque."),
         autoLevel (4.0f), V().ch (VCA).autoT (4.0f, -16).ratio (4).att (3).rel (50).knee (3).makeup (3.5f));
    add ("Hats Smooth", "Drums & Percussion", "hi hats hats cymbals smooth even sharp",
         swell::tr ("Hi-hats with uneven or sharp hits: smooths them into a steady groove. Touch Target first.",
                   "Charleys aux coups irréguliers ou piquants : les lisse en un groove régulier. Règle d'abord la Cible.",
                   "Hi-hats con golpes irregulares o punzantes: los suaviza en un groove estable. Ajusta primero el Objetivo."),
         autoLevel (3.0f), V().ch (Clean).autoT (3.0f, -20).ratio (3).att (1).rel (40).knee (4).makeup (2.5f));
    add ("Toms Body", "Drums & Percussion", "toms tom fills body sustain",
         swell::tr ("Toms: keeps the stick attack and brings forward the body of each fill. Touch Release first.",
                   "Toms : garde l'attaque de la baguette et fait ressortir le corps de chaque break. Règle d'abord le Release.",
                   "Toms: conserva el ataque de la baqueta y adelanta el cuerpo de cada redoble. Ajusta primero el Release."),
         autoLevel (4.0f), V().ch (VCA).autoT (4.0f, -18).ratio (4).att (20).rel (120).knee (4).makeup (3.5f));
    add ("Overheads Glue", "Drums & Percussion", "overheads oh cymbals kit picture glue",
         swell::tr ("Overheads: glues the kit picture and tames cymbal swells. Touch Target first.",
                   "Overheads : soude l'image de la batterie et calme les montées de cymbales. Règle d'abord la Cible.",
                   "Overheads: une la imagen de la batería y doma las subidas de los platos. Ajusta primero el Objetivo."),
         autoLevel (2.0f), V().ch (VariMu).autoT (2.0f, -22).ratio (2).att (20).rel (300).knee (8).makeup (1.5f));
    add ("Room Crush", "Drums & Percussion", "room mics crush smash ambience explode",
         swell::tr ("Room mics squashed hard for an exploding ambience; blend under the close mics. Touch Mix first.",
                   "Micros de pièce écrasés fort pour une ambiance qui explose ; à mélanger sous les micros de proximité. Règle d'abord le Mix.",
                   "Micros de sala muy aplastados para un ambiente que explota; mézclalos bajo los micros cercanos. Ajusta primero el Mix."),
         autoLevel (12.0f), V().ch (FET).autoT (12.0f, -30).ratio (20).att (0.2f).rel (150).knee (2).makeup (9).drive (30));
    add ("Drum Bus Punch", "Drums & Percussion", "drum bus drums group punch glue",
         swell::tr ("Drum bus: punch and cohesion, the transients stay in front. Touch Attack first.",
                   "Bus batterie : punch et cohésion, les transitoires restent devant. Règle d'abord l'Attaque.",
                   "Bus de batería: pegada y cohesión, los transitorios quedan delante. Ajusta primero el Ataque."),
         autoLevel (3.0f), V().ch (VCA).autoT (3.0f, -18).ratio (4).att (30).rel (100).autoR().knee (4).makeup (2.5f).hpf (80));
    add ("Parallel Drums", "Drums & Percussion", "parallel new york compression drums smash blend",
         swell::tr ("Parallel compression on drums: a crushed copy blended under the dry kit for density. Touch Mix first.",
                   "Compression parallèle sur la batterie : une copie écrasée mélangée sous le kit sec pour la densité. Règle d'abord le Mix.",
                   "Compresión en paralelo en la batería: una copia aplastada mezclada bajo el kit seco para dar densidad. Ajusta primero el Mix."),
         autoLevel (10.0f), V().ch (FET).autoT (10.0f, -28).ratio (12).att (0.5f).rel (120).knee (2).makeup (7).drive (25).mix (35));

    //======================================================================== Buses & Mix (6)
    add ("Vocal Bus Glue", "Buses & Mix", "vocal bus vocals group lead backs glue",
         swell::tr ("Vocal bus (lead, doubles, backs): ties the voices together. Touch Target first.",
                   "Bus voix (lead, doublages, chœurs) : soude les voix entre elles. Règle d'abord la Cible.",
                   "Bus de voces (principal, dobles, coros): une las voces entre sí. Ajusta primero el Objetivo."),
         autoLevel (2.0f), V().ch (Opto).autoT (2.0f, -22).ratio (2).att (15).rel (250).knee (8).makeup (1.5f).hpf (100));
    add ("Melodic Bus", "Buses & Mix", "melodic bus music instruments keys guitars group",
         swell::tr ("Bus of melodic instruments: soft, level-dependent glue under the vocal. Touch Target first.",
                   "Bus d'instruments mélodiques : une colle douce qui suit le niveau, sous la voix. Règle d'abord la Cible.",
                   "Bus de instrumentos melódicos: cohesión suave que sigue el nivel, bajo la voz. Ajusta primero el Objetivo."),
         autoLevel (2.0f), V().ch (VariMu).autoT (2.0f, -22).ratio (2).att (25).rel (400).knee (8).makeup (1.5f));
    add ("Synth Bus", "Buses & Mix", "synth bus synths layers electronic group",
         swell::tr ("Synth layers on one bus: steady, firm and clean. Touch Target first.",
                   "Des couches de synthés sur un bus : stable, ferme et propre. Règle d'abord la Cible.",
                   "Capas de sintetizadores en un bus: estable, firme y limpio. Ajusta primero el Objetivo."),
         autoLevel (2.5f), V().ch (VCA).autoT (2.5f, -20).ratio (3).att (15).rel (150).autoR().knee (6).makeup (2));
    add ("Subtle Glue", "Buses & Mix", "glue subtle master mix bus gentle cohesion",
         swell::tr ("Barely-there glue for a mix or a big group: 1 to 2 dB that makes it hold together. Touch Target first.",
                   "Une colle à peine perceptible pour un mix ou un gros groupe : 1 à 2 dB qui font tenir l'ensemble. Règle d'abord la Cible.",
                   "Cohesión casi imperceptible para una mezcla o un grupo grande: 1 a 2 dB que lo mantienen unido. Ajusta primero el Objetivo."),
         autoLevel (1.5f), V().ch (VCA).autoT (1.5f, -16).ratio (1.8f).att (30).rel (300).autoR().knee (10).makeup (1).hpf (90));
    add ("Mix Peak Control", "Buses & Mix", "mix master peaks light control safety",
         swell::tr ("Light peak control on a mix: only the loudest hits are touched. Touch Threshold first.",
                   "Contrôle léger des crêtes sur un mix : seuls les coups les plus forts sont touchés. Règle d'abord le Seuil.",
                   "Control ligero de picos en una mezcla: solo se tocan los golpes más fuertes. Ajusta primero el Umbral."),
         fixedLevel (-8.0f, swell::tr ("aim for 1-2 dB on the loudest hits only.",
                   "vise 1 à 2 dB sur les coups les plus forts seulement.",
                   "busca 1 a 2 dB solo en los golpes más fuertes.")),
         V().ch (Clean).thr (-8).ratio (4).att (1).rel (120).knee (4).look (2).hpf (60));
    add ("Group Parallel", "Buses & Mix", "parallel group bus density thick blend",
         swell::tr ("Parallel compression on a group: thickens it while the dry signal keeps the dynamics. Touch Mix first.",
                   "Compression parallèle sur un groupe : l'épaissit pendant que le signal sec garde la dynamique. Règle d'abord le Mix.",
                   "Compresión en paralelo en un grupo: lo engorda mientras la señal seca conserva la dinámica. Ajusta primero el Mix."),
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

juce::String categoryLabel (const juce::String& key)
{
    if (key == "Vocals")             return swell::tr ("Vocals", "Voix", "Voces");
    if (key == "Bass & 808")         return swell::tr ("Bass & 808", "Basse & 808", "Bajo & 808");
    if (key == "Guitar")             return swell::tr ("Guitar", "Guitare", "Guitarra");
    if (key == "Melody & Keys")      return swell::tr ("Melody & Keys", "Mélodie & claviers", "Melodía & teclados");
    if (key == "Drums & Percussion") return swell::tr ("Drums & Percussion", "Batterie & percus", "Batería & percusión");
    if (key == "Buses & Mix")        return swell::tr ("Buses & Mix", "Bus & mix", "Buses & mezcla");
    if (key == "User")               return swell::tr ("User", "Perso", "Usuario");
    return key;
}

bool matches (const FactoryPreset& p, const juce::String& query)
{
    juce::StringArray tokens;
    tokens.addTokens (query.toLowerCase(), " \t", "");
    tokens.removeEmptyStrings();
    // English keys and keywords always match; the translated category and description match too
    const auto hay = (p.name + " " + p.category + " " + categoryLabel (p.category) + " " + p.keywords + " " + p.description
                      + (p.needsSidechain ? " sidechain" : "")).toLowerCase();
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

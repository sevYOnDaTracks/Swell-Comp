#include "Panels.h"
#include "../presets/FactoryPresets.h"
#include "../SwellLang.h"

using namespace swellui;
using namespace swell::comp;

void setupKnob (juce::Slider& s, const juce::String& style, const juce::String& title, const juce::String& tip)
{
    s.setName (style);
    s.setSliderStyle (juce::Slider::RotaryVerticalDrag);
    s.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    s.setRotaryParameters (arcStart, arcEnd, true);
    s.setTitle (title);
    s.setTooltip (tip);
    s.setPopupDisplayEnabled (false, false, nullptr);
}

namespace
{
void panelBackground (juce::Graphics& g, juce::Rectangle<float> r)
{
    g.setColour (juce::Colours::black.withAlpha (.35f)); g.fillRoundedRectangle (r.translated (0, 4), 10);
    g.setColour (panel); g.fillRoundedRectangle (r, 10);
    g.setColour (juce::Colours::white.withAlpha (.12f)); g.drawRoundedRectangle (r.reduced (.5f), 10, 1);
}
void heading (juce::Graphics& g, const juce::String& s, float x, float y, float w = 300)
{
    text1 (g, s, { x, y, w, 16 }, labelFont (11.5f), textDim, juce::Justification::centredLeft);
}
juce::Rectangle<int> knobBox (int cx, int cy, int size) { return { cx - size / 2, cy - size / 2, size, size }; }
}

//==============================================================================
// Advanced
//==============================================================================
AdvancedPanel::AdvancedPanel (SwellCompProcessor& p) : proc (p)
{
    setTitle (swell::tr ("Advanced settings", "Réglages avancés", "Ajustes avanzados"));
    setWantsKeyboardFocus (true);
    struct K { juce::Slider* s; const char* id; juce::String title, tip; };
    const K knobs[] {
        { &knee, ids::knee, swell::tr ("Knee", "Coude", "Codo"),
          swell::tr ("Knee: how gradually compression starts around the threshold. 0 dB = hard, 12 dB and more = very soft.",
                     "Coude : à quel point la compression démarre en douceur autour du seuil. 0 dB = franc, 12 dB et plus = très doux.",
                     "Codo: lo gradual que empieza la compresión alrededor del umbral. 0 dB = duro, 12 dB o más = muy suave.") },
        { &makeup, ids::makeup, swell::tr ("Makeup", "Compensation", "Compensación"),
          swell::tr ("Makeup gain on the compressed signal, to bring the level back up after reduction.",
                     "Gain de compensation sur le signal compressé, pour remonter le niveau après la réduction.",
                     "Ganancia de compensación sobre la señal comprimida, para recuperar el nivel tras la reducción.") },
        { &drive, ids::drive, "Drive",
          swell::tr ("Drive: harmonic colour of the active character (FET grit, opto and vari-mu warmth, VCA firmness). 0 % = clean.",
                     "Drive : couleur harmonique du caractère actif (grain du FET, chaleur de l'opto et du vari-mu, fermeté du VCA). 0 % = propre.",
                     "Drive: color armónico del carácter activo (suciedad del FET, calidez del opto y del vari-mu, firmeza del VCA). 0 % = limpio.") },
        { &lookahead, ids::lookahead, swell::tr ("Lookahead", "Anticipation", "Anticipación"),
          swell::tr ("Lookahead: the detector sees the signal this much earlier, so even the first edge of a peak is caught. Adds the same latency (reported to the host).",
                     "Anticipation : le détecteur voit le signal autant en avance, si bien que même le tout début d'une crête est rattrapé. Ajoute la même latence (signalée à l'hôte).",
                     "Anticipación: el detector ve la señal con este adelanto, así incluso el primer flanco de un pico se atrapa. Añade la misma latencia (comunicada al host).") },
        { &link, ids::link, swell::tr ("Stereo Link", "Lien stéréo", "Enlace estéreo"),
          swell::tr ("Stereo link: 100 % = both channels get the same reduction (image stays centred), 0 % = each side is compressed on its own.",
                     "Lien stéréo : 100 % = les deux canaux reçoivent la même réduction (l'image reste centrée), 0 % = chaque côté est compressé séparément.",
                     "Enlace estéreo: 100 % = ambos canales reciben la misma reducción (la imagen queda centrada), 0 % = cada lado se comprime por separado.") },
        { &hpf, ids::scHpf, swell::tr ("Sidechain High-Pass", "Passe-haut sidechain", "Pasa altos sidechain"),
          swell::tr ("Sidechain high-pass: the detector ignores the lows below this frequency (stops kicks, 808s or proximity bass from driving the compression).",
                     "Passe-haut sidechain : le détecteur ignore les graves sous cette fréquence (les kicks, 808 ou l'effet de proximité ne pilotent plus la compression).",
                     "Pasa altos sidechain: el detector ignora los graves por debajo de esta frecuencia (bombos, 808 o el efecto de proximidad dejan de mandar en la compresión).") },
        { &lpf, ids::scLpf, swell::tr ("Sidechain Low-Pass", "Passe-bas sidechain", "Pasa bajos sidechain"),
          swell::tr ("Sidechain low-pass: the detector ignores the highs above this frequency.",
                     "Passe-bas sidechain : le détecteur ignore les aigus au-dessus de cette fréquence.",
                     "Pasa bajos sidechain: el detector ignora los agudos por encima de esta frecuencia.") },
        { &rms, ids::cRms, swell::tr ("RMS Window", "Fenêtre RMS", "Ventana RMS"),
          swell::tr ("Custom: averaging window of the RMS detector. Short = reacts like peak, long = follows the loudness.",
                     "Custom : fenêtre de moyenne du détecteur RMS. Courte = réagit comme en crête, longue = suit le volume perçu.",
                     "Custom: ventana de promedio del detector RMS. Corta = reacciona como pico, larga = sigue el volumen percibido.") },
    };
    for (auto& k : knobs)
    {
        setupKnob (*k.s, "mini", k.title, k.tip);
        addAndMakeVisible (*k.s);
        sliderLinks.push_back (std::make_unique<SliderLink> (proc.apvts, k.id, *k.s));
    }
    knee.setDoubleClickReturnValue (true, 6.0); makeup.setDoubleClickReturnValue (true, 0.0); drive.setDoubleClickReturnValue (true, 0.0);
    lookahead.setDoubleClickReturnValue (true, 0.0); link.setDoubleClickReturnValue (true, 100.0);
    hpf.setDoubleClickReturnValue (true, 20.0); lpf.setDoubleClickReturnValue (true, 20000.0);

    ext.setName ("Round"); listen.setName ("Round");
    ext.setTitle (swell::tr ("External sidechain", "Sidechain externe", "Sidechain externo"));
    listen.setTitle (swell::tr ("Detector listen", "Écoute du détecteur", "Escucha del detector"));
    listen.setButtonText (swell::tr ("LISTEN", "ÉCOUTE", "ESCUCHA"));
    ext.setTooltip (swell::tr ("External sidechain: the compression follows the signal sent to the plugin's sidechain input (e.g. a kick to duck a bass). In FL Studio, route the key track to this mixer slot's sidechain.",
                               "Sidechain externe : la compression suit le signal envoyé sur l'entrée sidechain du plugin (par ex. un kick pour creuser une basse). Dans FL Studio, route la piste de déclenchement vers le sidechain de ce slot du mixer.",
                               "Sidechain externo: la compresión sigue la señal enviada a la entrada sidechain del plugin (p. ej. un bombo para hundir un bajo). En FL Studio, enruta la pista de disparo al sidechain de este slot del mezclador."));
    listen.setTooltip (swell::tr ("Listen to what the detector hears (after the sidechain filters). Only for setting the filters: turn it off afterwards.",
                                  "Écoute ce qu'entend le détecteur (après les filtres sidechain). Seulement pour régler les filtres : coupe-la ensuite.",
                                  "Escucha lo que oye el detector (tras los filtros sidechain). Solo para ajustar los filtros: apágalo después."));
    for (auto* b : { &ext, &listen }) { b->setClickingTogglesState (true); addAndMakeVisible (*b); }
    buttonLinks.push_back (std::make_unique<ButtonLink> (proc.apvts, ids::extSc, ext));
    buttonLinks.push_back (std::make_unique<ButtonLink> (proc.apvts, ids::listen, listen));

    makeChoice (detector, ids::cDetector, detectorLabels(),
                swell::tr ("Custom detector: Peak follows every edge, RMS follows the loudness.",
                           "Détecteur Custom : Crête suit chaque front, RMS suit le volume perçu.",
                           "Detector Custom: Pico sigue cada flanco, RMS sigue el volumen percibido."));
    makeChoice (curve, ids::cCurve, curveLabels(),
                swell::tr ("Custom static curve: Hard / Soft use the Knee as set, Progressive builds the ratio over 10 dB (opto-like), Rising keeps raising the ratio with level (vari-mu-like).",
                           "Courbe statique Custom : Dure / Douce utilisent le Coude réglé, Progressive monte le ratio sur 10 dB (façon opto), Montante fait grimper le ratio avec le niveau (façon vari-mu).",
                           "Curva estática Custom: Dura / Suave usan el Codo ajustado, Progresiva sube el ratio a lo largo de 10 dB (tipo opto), Creciente sigue subiendo el ratio con el nivel (tipo vari-mu)."));
    makeChoice (releaseLaw, ids::cRelease, releaseLawLabels(),
                swell::tr ("Custom release law: Smooth (exponential), Linear (constant dB per second, firm), Fast-first (quick start, slow end), Program (slower after long compression, opto-like).",
                           "Loi de release Custom : Douce (exponentielle), Linéaire (dB par seconde constants, ferme), Rapide-lente (départ vif, fin lente), Programme (plus lente après une longue compression, façon opto).",
                           "Ley de release Custom: Suave (exponencial), Lineal (dB por segundo constantes, firme), Rápida-lenta (inicio rápido, final lento), Programa (más lenta tras una compresión larga, tipo opto)."));
    makeChoice (colour, ids::cColour, colourNames(),
                swell::tr ("Custom character: which colour Drive adds.", "Caractère Custom : la couleur qu'ajoute le Drive.", "Carácter Custom: el color que añade el Drive."));

    customise.setTooltip (swell::tr ("Copies the active model into the Custom controls and switches to Custom, so you can change it and save it as a user preset.",
                                     "Copie le modèle actif dans les réglages Custom et passe en Custom, pour le modifier et l'enregistrer comme preset utilisateur.",
                                     "Copia el modelo activo en los controles Custom y pasa a Custom, para cambiarlo y guardarlo como preset de usuario."));
    customise.onClick = [this] { proc.copyModelToCustom(); refresh(); };
    close.setName ("Primary");
    close.setButtonText (swell::tr ("Close", "Fermer", "Cerrar"));
    close.setTooltip (swell::tr ("Close the advanced panel (Esc).", "Ferme le panneau avancé (Échap).", "Cierra el panel avanzado (Esc)."));
    close.onClick = [this] { if (onClose) onClose(); };
    addAndMakeVisible (customise); addAndMakeVisible (close);
    refresh();
}

void AdvancedPanel::makeChoice (Choice& c, const juce::String& id, const juce::StringArray& items, const juce::String& tip)
{
    c.id = id;
    for (int i = 0; i < items.size(); ++i)
    {
        auto* b = c.buttons.add (new juce::TextButton (items[i]));
        b->setName ("Seg");
        b->setTitle (items[i]);
        b->setTooltip (tip);
        b->onClick = [this, id, i]
        {
            if (auto* rp = proc.apvts.getParameter (id))
            {
                rp->beginChangeGesture();
                rp->setValueNotifyingHost (rp->convertTo0to1 ((float) i));
                rp->endChangeGesture();
            }
            refresh();
        };
        addAndMakeVisible (b);
    }
}

void AdvancedPanel::refresh()
{
    const auto ch = (Character) juce::jlimit (0, 5, (int) proc.getParam (ids::character));
    const bool custom = ch == Character::Custom;
    const ModelSpec spec = custom ? proc.readParams().custom : specFor (ch);
    auto show = [custom] (Choice& c, int index)
    {
        for (int i = 0; i < c.buttons.size(); ++i)
        {
            c.buttons[i]->setToggleState (i == index, juce::dontSendNotification);
            c.buttons[i]->setEnabled (custom);
        }
    };
    show (detector, (int) spec.detector);
    show (curve, (int) spec.curve);
    show (releaseLaw, (int) spec.release);
    show (colour, (int) spec.colour);
    rms.setEnabled (custom && spec.detector == Detector::RMS);
    if (custom) rms.getProperties().remove ("display");
    else rms.getProperties().set ("display", spec.detector == Detector::RMS ? juce::String (juce::roundToInt (spec.rmsMs)) + " ms" : juce::String ("-"));
    customise.setVisible (! custom);
    customise.setButtonText (swell::tr ("Customise ", "Personnaliser ", "Personalizar ") + characterNames()[(int) ch]);
    rms.repaint();
    repaint();
}

bool AdvancedPanel::keyPressed (const juce::KeyPress& k)
{
    if (k == juce::KeyPress::escapeKey) { if (onClose) onClose(); return true; }
    return false;
}

void AdvancedPanel::resized()
{
    const int W = getWidth();
    close.setBounds (W - 24 - 84, 10, 84, 28);
    const int cy = 108, ks = 58;
    knee.setBounds (knobBox (70, cy, ks)); makeup.setBounds (knobBox (165, cy, ks)); drive.setBounds (knobBox (260, cy, ks));
    lookahead.setBounds (knobBox (355, cy, ks)); link.setBounds (knobBox (450, cy, ks));
    hpf.setBounds (knobBox (585, cy, ks)); lpf.setBounds (knobBox (680, cy, ks));
    ext.setBounds (knobBox (780, cy, 46)); listen.setBounds (knobBox (880, cy, 46));
    customise.setBounds (W - 24 - 180, 196, 180, 28);

    auto row = [] (Choice& c, int x, int y, std::initializer_list<int> widths)
    {
        int i = 0;
        for (int w : widths) { if (i < c.buttons.size()) c.buttons[i]->setBounds (x, y, w, 26); x += w + 4; ++i; }
    };
    row (detector, 116, 236, { 60, 60 });
    rms.setBounds (knobBox (372, 249, 44));
    row (curve, 500, 236, { 64, 64, 100, 72 });
    row (releaseLaw, 116, 280, { 76, 70, 88, 84 });
    row (colour, 592, 280, { 62, 52, 58, 52, 74 });
}

void AdvancedPanel::paint (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat();
    panelBackground (g, r);
    const float W = r.getWidth();
    heading (g, swell::tr ("ADVANCED", "AVANCÉ", "AVANZADO"), 24, 16);
    heading (g, swell::tr ("DYNAMICS", "DYNAMIQUE", "DINÁMICA"), 24, 52);
    heading (g, "SIDECHAIN", 540, 52);
    g.setColour (juce::Colours::white.withAlpha (.08f));
    g.drawVerticalLine (515, 52, 170);
    g.drawHorizontalLine (186, 24, W - 24);

    auto label = [&g] (const juce::Component& c, const juce::String& s, bool hot = false)
    { drawControlLabel (g, s, (float) c.getBounds().getCentreX(), (float) c.getBottom() + 6, hot, 11.5f); };
    label (knee, swell::tr ("KNEE", "COUDE", "CODO"), knee.isMouseOverOrDragging());
    label (makeup, swell::tr ("MAKEUP", "COMPENSATION", "COMPENSACIÓN"), makeup.isMouseOverOrDragging());
    label (drive, "DRIVE", drive.isMouseOverOrDragging());
    label (lookahead, swell::tr ("LOOKAHEAD", "ANTICIPATION", "ANTICIPACIÓN"), lookahead.isMouseOverOrDragging());
    label (link, swell::tr ("LINK", "LIEN", "ENLACE"), link.isMouseOverOrDragging());
    label (hpf, swell::tr ("HIGH-PASS", "PASSE-HAUT", "PASA ALTOS"), hpf.isMouseOverOrDragging());
    label (lpf, swell::tr ("LOW-PASS", "PASSE-BAS", "PASA BAJOS"), lpf.isMouseOverOrDragging());
    label (ext, swell::tr ("EXTERNAL", "EXTERNE", "EXTERNO"), ext.getToggleState());
    label (listen, swell::tr ("LISTEN", "ÉCOUTE", "ESCUCHA"), listen.getToggleState());

    if (proc.getParam (ids::extSc) > 0.5f && ! proc.isSidechainConnected())
        text1 (g, swell::tr ("No signal on the sidechain input: the main input drives the detector.",
                             "Pas de signal sidechain : l'entrée principale pilote le détecteur.",
                             "Sin señal de sidechain: la entrada principal controla el detector."),
               { 540, 166, 440, 16 }, font (12.0f), caution, juce::Justification::centredLeft);
    else if (proc.getParam (ids::listen) > 0.5f)
        text1 (g, swell::tr ("Listening to the detector: turn LISTEN off before mixing.",
                             "Écoute du détecteur : coupe ÉCOUTE avant de mixer.",
                             "Escuchando el detector: apaga ESCUCHA antes de mezclar."),
               { 540, 166, 440, 16 }, font (12.0f), caution, juce::Justification::centredLeft);

    const bool custom = (int) proc.getParam (ids::character) == (int) Character::Custom;
    const auto customTitle = swell::tr ("CUSTOM MODEL", "MODÈLE CUSTOM", "MODELO CUSTOM");
    heading (g, customTitle, 24, 200);
    const float noteX = std::max (150.0f, 24.0f + juce::GlyphArrangement::getStringWidth (labelFont (11.5f), customTitle) + 18.0f);
    text1 (g, custom ? swell::tr ("Edit the model, then save it from the preset browser.",
                                  "Modifie le modèle, puis enregistre-le depuis les presets.",
                                  "Edita el modelo y guárdalo desde el navegador de presets.")
                     : swell::tr ("Showing the active model. Customise to edit it.",
                                  "Modèle actif affiché. Personnalise-le pour le modifier.",
                                  "Se muestra el modelo activo. Personalízalo para editarlo."),
           { noteX, 200, 420, 16 }, font (12.0f), textFaint, juce::Justification::centredLeft);
    heading (g, swell::tr ("DETECTOR", "DÉTECTEUR", "DETECTOR"), 24, 241, 90);
    heading (g, swell::tr ("WINDOW", "FENÊTRE", "VENTANA"), 268, 241, 80);
    heading (g, swell::tr ("CURVE", "COURBE", "CURVA"), 430, 241, 70);
    heading (g, "RELEASE", 24, 285, 90);
    heading (g, swell::tr ("CHARACTER", "CARACTÈRE", "CARÁCTER"), 480, 285, 110);
}

//==============================================================================
// Analyze
//==============================================================================
namespace
{
juce::String intentText (int i)
{
    switch (i)
    {
        case 0:  return swell::tr ("Evens out the differences between phrases.", "Égalise les écarts entre les phrases.", "Iguala las diferencias entre frases.");
        case 1:  return swell::tr ("Lets the initial attack through, holds the body.", "Laisse passer l'attaque, tient le corps du son.", "Deja pasar el ataque inicial y sujeta el cuerpo.");
        case 2:  return swell::tr ("A light, steady hold that ties the parts together.", "Un maintien léger et stable qui soude les parties.", "Un control ligero y estable que une las partes.");
        default: return swell::tr ("Contains isolated peaks, leaves the rest alone.", "Contient les crêtes isolées, laisse le reste intact.", "Contiene los picos aislados y deja el resto intacto.");
    }
}
juce::String valueText (SwellCompProcessor& p, const char* id, float v)
{
    auto* rp = p.apvts.getParameter (id);
    return rp != nullptr ? rp->getText (rp->convertTo0to1 (v), 16) : juce::String (v);
}
}

AnalyzePanel::AnalyzePanel (SwellCompProcessor& p) : proc (p)
{
    setTitle (swell::tr ("Analyze", "Analyse", "Análisis"));
    setWantsKeyboardFocus (true);
    for (int i = 0; i < 4; ++i)
    {
        auto* b = intents.add (new juce::TextButton (intentLabels()[i]));
        b->setName ("Seg");
        b->setTooltip (swell::tr ("Intent: ", "Intention : ", "Intención: ") + intentLabels()[i] + ". " + intentText (i));
        b->onClick = [this, i] { intent = i; for (int k = 0; k < intents.size(); ++k) intents[k]->setToggleState (k == i, juce::dontSendNotification); repaint(); };
        addAndMakeVisible (b);
    }
    intents[0]->setToggleState (true, juce::dontSendNotification);

    start.setName ("Primary"); apply.setName ("Primary");
    start.setButtonText (swell::tr ("Start", "Démarrer", "Iniciar"));
    cancel.setButtonText (swell::tr ("Cancel", "Annuler", "Cancelar"));
    apply.setButtonText (swell::tr ("Apply", "Appliquer", "Aplicar"));
    again.setButtonText (swell::tr ("Try again", "Réessayer", "Reintentar"));
    close.setButtonText (swell::tr ("Close", "Fermer", "Cerrar"));
    start.setTooltip (swell::tr ("Start listening: play 8 to 12 seconds of the passage you want to treat.",
                                 "Lance l'écoute : joue 8 à 12 secondes du passage à traiter.",
                                 "Empieza a escuchar: toca de 8 a 12 segundos del pasaje que quieres tratar."));
    cancel.setTooltip (swell::tr ("Cancel: stops the analysis and restores exactly your previous settings and Auto modes.",
                                  "Annuler : arrête l'analyse et remet exactement tes réglages et modes Auto d'avant.",
                                  "Cancelar: detiene el análisis y restaura exactamente tus ajustes y modos Auto anteriores."));
    preview.setTooltip (swell::tr ("Preview: hear the proposal (lit) or your own settings (off), at close perceived level.",
                                   "Pré-écoute : entends la proposition (allumé) ou tes propres réglages (éteint), à volume perçu proche.",
                                   "Escuchar: oye la propuesta (encendido) o tus propios ajustes (apagado), a un volumen percibido parecido."));
    apply.setTooltip (swell::tr ("Apply: keep the proposal. Auto Threshold and Auto Release switch to manual with these values.",
                                 "Appliquer : garde la proposition. Le Seuil auto et le Release auto passent en manuel avec ces valeurs.",
                                 "Aplicar: conserva la propuesta. El Umbral auto y el Release auto pasan a manual con estos valores."));
    again.setTooltip (swell::tr ("Listen again.", "Écouter à nouveau.", "Escuchar de nuevo."));
    close.setTooltip (swell::tr ("Close (Esc).", "Fermer (Échap).", "Cerrar (Esc)."));
    preview.setClickingTogglesState (false);
    start.onClick = [this] { proc.startAnalyze ((Intent) intent); refresh(); };
    again.onClick = [this] { proc.startAnalyze ((Intent) intent); refresh(); };
    cancel.onClick = [this] { proc.cancelAnalyze(); if (onClose) onClose(); };
    preview.onClick = [this] { proc.setPreview (! proc.isPreviewing()); refresh(); };
    apply.onClick = [this] { proc.applyProposal(); if (onClose) onClose(); };
    close.onClick = [this] { proc.cancelAnalyze(); if (onClose) onClose(); };
    for (auto* b : { &start, &cancel, &preview, &apply, &again, &close }) addChildComponent (*b);
    layoutFor (Analyzer::Idle);
}

void AnalyzePanel::openSetup()
{
    if (! proc.hasAnalyzeSession()) layoutFor (Analyzer::Idle);
    refresh();
}

bool AnalyzePanel::keyPressed (const juce::KeyPress& k)
{
    if (k == juce::KeyPress::escapeKey) { proc.cancelAnalyze(); if (onClose) onClose(); return true; }
    return false;
}

void AnalyzePanel::layoutFor (Analyzer::State s)
{
    shown = s;
    const bool idle = s == Analyzer::Idle, busy = s == Analyzer::Capturing || s == Analyzer::Analysing, done = s == Analyzer::Done;
    const bool okRes = done && proc.getAnalyzer().getResult().ok;
    for (auto* b : intents) b->setVisible (idle);
    start.setVisible (idle);
    close.setVisible (idle || (done && ! okRes));
    cancel.setVisible (busy || okRes);
    preview.setVisible (okRes);
    apply.setVisible (okRes);
    again.setVisible (done && ! okRes);
    resized();
    repaint();
}

void AnalyzePanel::refresh()
{
    auto s = proc.pollAnalyze();
    if (! proc.hasAnalyzeSession()) s = Analyzer::Idle;
    if (s != shown) layoutFor (s);
    preview.setToggleState (proc.isPreviewing(), juce::dontSendNotification);
    preview.setButtonText (proc.isPreviewing() ? swell::tr ("Previewing", "En écoute", "Escuchando") : swell::tr ("Preview", "Pré-écoute", "Escuchar"));
    if (s == Analyzer::Capturing || s == Analyzer::Analysing) repaint();
}

void AnalyzePanel::resized()
{
    const int W = getWidth(), H = getHeight();
    for (int i = 0; i < intents.size(); ++i) intents[i]->setBounds (20 + i * 97, 46, 93, 30);
    start.setBounds (W - 20 - 110, H - 52, 110, 32);
    close.setBounds (20, H - 52, 90, 32);
    again.setBounds (W - 20 - 110, H - 52, 110, 32);
    preview.setBounds (20, H - 52, 118, 32);
    apply.setBounds (W - 20 - 100, H - 52, 100, 32);
    if (shown == Analyzer::Done) cancel.setBounds (W - 20 - 100 - 8 - 92, H - 52, 92, 32);
    else cancel.setBounds (W - 20 - 100, H - 52, 100, 32);
}

void AnalyzePanel::paint (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat();
    panelBackground (g, r);
    const float W = r.getWidth();
    auto& an = proc.getAnalyzer();
    const auto& res = an.getResult();
    const auto analyzeTitle = swell::tr ("ANALYZE", "ANALYSE", "ANÁLISIS");
    const juce::String title = shown == Analyzer::Idle ? analyzeTitle : analyzeTitle + utf8 ("  \xc2\xb7  ") + intentLabels()[(int) an.getIntent()].toUpperCase();
    text1 (g, title, { 20, 16, W - 40, 16 }, labelFont (11.5f), textDim, juce::Justification::centredLeft);
    const auto left = juce::Justification::centredLeft;

    auto bar = [&g, W] (float y, float amount)
    {
        g.setColour (panelHi); g.fillRoundedRectangle (20, y, W - 40, 6, 3);
        g.setColour (cyan); g.fillRoundedRectangle (20, y, std::max (6.0f, (W - 40) * juce::jlimit (0.0f, 1.0f, amount)), 6, 3);
    };

    switch (shown)
    {
        case Analyzer::Idle:
            text1 (g, intentText (intent), { 20, 88, W - 40, 20 }, font (14.0f), text, left);
            {
                juce::AttributedString a;
                a.append (swell::tr ("Press Start, then play the passage you want to treat. About 10 seconds of signal are captured; "
                                     "your settings do not change until you preview or apply.",
                                     "Appuie sur Démarrer et joue le passage à traiter. Environ 10 s de signal sont capturées ; "
                                     "tes réglages ne changent qu'à la pré-écoute ou à l'application.",
                                     "Pulsa Iniciar y toca el pasaje que quieres tratar. Se capturan unos 10 s de señal; "
                                     "tus ajustes no cambian hasta que escuches o apliques."), font (13.0f), textDim);
                a.setWordWrap (juce::AttributedString::byWord);
                a.draw (g, { 20, 116, W - 40, 60 });
            }
            break;
        case Analyzer::Capturing:
        {
            const auto& cap = proc.getCapture();
            text1 (g, swell::tr ("Listening: play the passage now.", "Écoute : joue le passage maintenant.", "Escuchando: toca el pasaje ahora."),
                   { 20, 54, W - 40, 20 }, font (15.0f), text, left);
            bar (96, (float) cap.progress());
            text1 (g, juce::String (cap.usefulSeconds(), 1) + swell::tr (" / 10 s of useful signal", " / 10 s de signal utile", " / 10 s de señal útil"),
                   { 20, 110, W - 40, 18 }, font (13.0f), textDim, left);
            text1 (g, swell::tr ("Silences are skipped.", "Les silences sont ignorés.", "Los silencios se ignoran."), { 20, 132, W - 40, 18 }, font (12.5f), textFaint, left);
            break;
        }
        case Analyzer::Analysing:
            text1 (g, swell::tr ("Testing settings on the capture...", "Test des réglages sur la capture...", "Probando ajustes en la captura..."),
                   { 20, 54, W - 40, 20 }, font (15.0f), text, left);
            bar (96, an.getProgress (proc.getCapture()));
            text1 (g, swell::tr ("The real compressor runs each combination offline.",
                                 "Le vrai compresseur teste chaque combinaison en différé.",
                                 "El compresor real prueba cada combinación en diferido."),
                   { 20, 110, W - 40, 18 }, font (13.0f), textDim, left);
            break;
        case Analyzer::Done:
            if (! res.ok)
            {
                text1 (g, res.message, { 20, 62, W - 40, 26 }, font (18.0f), caution, left);
                text1 (g, swell::tr ("Analyze needs about 8 seconds of signal above -50 dBFS.",
                                     "Il faut environ 8 s de signal au-dessus de -50 dBFS.",
                                     "Hacen falta unos 8 s de señal por encima de -50 dBFS."),
                       { 20, 96, W - 40, 18 }, font (13.0f), textDim, left);
            }
            else
            {
                const auto& b = res.best;
                const juce::String names[] { swell::tr ("THRESHOLD", "SEUIL", "UMBRAL"), "RATIO", swell::tr ("ATTACK", "ATTAQUE", "ATAQUE"), "RELEASE" };
                const juce::String vals[] { valueText (proc, ids::threshold, b.threshold), valueText (proc, ids::ratio, b.ratio),
                                            valueText (proc, ids::attack, b.attack), valueText (proc, ids::release, b.release) };
                const float cw = (W - 40) / 4.0f;
                for (int i = 0; i < 4; ++i)
                {
                    text1 (g, names[i], { 20 + cw * (float) i, 42, cw, 14 }, labelFont (11.0f), textDim, left);
                    text1 (g, vals[i], { 20 + cw * (float) i, 58, cw, 24 }, font (17.5f), cyan, left);
                }
                text1 (g, swell::tr ("Typical ", "Typique ", "Típica ") + juce::String (b.grTypical, 1) + swell::tr (" dB   Max ", " dB   Max ", " dB   Máx ")
                              + juce::String (b.grMax, 1) + swell::tr (" dB   Makeup +", " dB   Compensation +", " dB   Compensación +") + juce::String (b.makeup, 1) + " dB",
                       { 20, 92, W - 40, 18 }, font (13.0f), text.withAlpha (.85f), left);
                juce::AttributedString a;
                a.append (res.sentence, font (13.5f), text);
                a.setWordWrap (juce::AttributedString::byWord);
                a.setLineSpacing (2.0f);
                a.draw (g, { 20, 116, W - 40, 44 });
                const bool autos = proc.getParam (ids::autoThr) > 0.5f || proc.getParam (ids::autoRel) > 0.5f;
                if (autos && ! proc.isPreviewing())
                    text1 (g, swell::tr ("Auto modes on: Preview and Apply use these fixed values.",
                                         "Modes Auto : Pré-écoute et Appliquer utilisent ces valeurs.",
                                         "Modos Auto: Escuchar y Aplicar usan estos valores fijos."),
                           { 20, 164, W - 40, 16 }, font (12.0f), textFaint, left);
            }
            break;
    }
}

//==============================================================================
// Preset browser
//==============================================================================
namespace { constexpr int kListX = 14, kListY = 54, kListW = 430, kRowH = 30; }

PresetBrowser::PresetBrowser (SwellCompProcessor& p) : proc (p)
{
    setTitle ("Presets");
    searchBox.setTextToShowWhenEmpty (swell::tr ("Search: SM7B, 808, pad, peaks, glue...", "Recherche : SM7B, 808, pad, crêtes...", "Buscar: SM7B, 808, pad, picos..."), textFaint);
    searchBox.setFont (font (14.0f));
    searchBox.setColour (juce::TextEditor::backgroundColourId, boxFill);
    searchBox.setColour (juce::TextEditor::textColourId, text);
    searchBox.setColour (juce::TextEditor::outlineColourId, juce::Colours::white.withAlpha (.14f));
    searchBox.setColour (juce::TextEditor::focusedOutlineColourId, cyan.withAlpha (.7f));
    searchBox.setColour (juce::CaretComponent::caretColourId, text);
    searchBox.setIndents (10, 7);
    searchBox.addListener (this);
    searchBox.setTitle (swell::tr ("Search presets", "Rechercher un preset", "Buscar presets"));
    searchBox.setTooltip (swell::tr ("Type a source or a problem: every word must match the name, category or description.",
                                     "Tape une source ou un problème : chaque mot doit se trouver dans le nom, la catégorie ou la description.",
                                     "Escribe una fuente o un problema: cada palabra debe estar en el nombre, la categoría o la descripción."));
    addAndMakeVisible (searchBox);

    juce::StringArray cats { "All" };
    cats.addArray (swell::presets::categories());
    cats.add ("User");
    for (auto& c : cats)   // c = stable English key; the chip shows its translation and keeps the key in its properties
    {
        auto* chip = chips.add (new juce::TextButton (c == "All" ? swell::tr ("All", "Tous", "Todos") : swell::presets::categoryLabel (c)));
        chip->setName ("Seg");
        chip->getProperties().set ("categoryKey", c == "All" ? juce::String() : c);
        chip->setTooltip (c == "All" ? swell::tr ("Every preset", "Tous les presets", "Todos los presets")
                                     : (c == "User" ? swell::tr ("Your saved presets", "Tes presets enregistrés", "Tus presets guardados")
                                                    : swell::tr ("Category: ", "Catégorie : ", "Categoría: ") + swell::presets::categoryLabel (c)));
        chip->onClick = [this, c] { selectCategory (c == "All" ? juce::String() : c); };
        addAndMakeVisible (chip);
    }

    list.setModel (this);
    list.setRowHeight (kRowH);
    list.setColour (juce::ListBox::backgroundColourId, plotBottom);
    list.setColour (juce::ListBox::outlineColourId, juce::Colours::white.withAlpha (.1f));
    list.setOutlineThickness (1);
    list.getVerticalScrollBar().setColour (juce::ScrollBar::thumbColourId, slate);
    list.setTitle (swell::tr ("Preset list", "Liste des presets", "Lista de presets"));
    addAndMakeVisible (list);

    saveButton.setButtonText (swell::tr ("Save...", "Enregistrer...", "Guardar..."));
    folderButton.setButtonText (swell::tr ("Folder", "Dossier", "Carpeta"));
    closeButton.setButtonText (swell::tr ("Close", "Fermer", "Cerrar"));
    initButton.setTooltip (swell::tr ("Load the neutral starting point.", "Charge le point de départ neutre.", "Carga el punto de partida neutro."));
    saveButton.setTooltip (swell::tr ("Save the current settings as a user preset.", "Enregistre les réglages actuels comme preset utilisateur.",
                                      "Guarda los ajustes actuales como preset de usuario."));
    folderButton.setTooltip (swell::tr ("Open the user preset folder in the Finder.", "Ouvre le dossier des presets utilisateur.", "Abre la carpeta de presets de usuario."));
    closeButton.setTooltip (swell::tr ("Close the browser (Esc).", "Ferme le navigateur (Échap).", "Cierra el navegador (Esc)."));
    closeButton.setName ("Primary");
    for (auto* b : { &initButton, &saveButton, &folderButton, &closeButton }) addAndMakeVisible (*b);
    initButton.onClick = [this] { proc.loadInitPreset(); rebuild(); };
    saveButton.onClick = [this] { if (onSaveRequest) onSaveRequest(); };
    folderButton.onClick = [this] { proc.getUserPresetFolder().createDirectory(); proc.getUserPresetFolder().revealToUser(); };
    closeButton.onClick = [this] { if (onClose) onClose(); };
    setWantsKeyboardFocus (true);
    selectCategory ({});
}

PresetBrowser::~PresetBrowser() { list.setModel (nullptr); }
void PresetBrowser::refresh() { rebuild(); }
void PresetBrowser::setQuery (const juce::String& q) { searchBox.setText (q, true); rebuild(); }

void PresetBrowser::selectCategory (const juce::String& c)
{
    category = c;
    for (auto* chip : chips) chip->setToggleState (chip->getProperties()["categoryKey"].toString() == c, juce::dontSendNotification);
    rebuild();
}

void PresetBrowser::rebuild()
{
    entries.clear();
    const auto query = searchBox.getText();
    if (category != "User")
    {
        const auto& bank = swell::presets::bank();
        for (int i : swell::presets::search (query, category))
        {
            const auto& pr = bank[(size_t) i];
            entries.push_back ({ false, i, {}, pr.name, pr.category, pr.description, pr.level, pr.needsSidechain });
        }
    }
    if (category.isEmpty() || category == "User")
    {
        juce::StringArray tokens;
        tokens.addTokens (query.toLowerCase(), " \t", "");
        tokens.removeEmptyStrings();
        for (auto& f : proc.getUserPresets())
        {
            const auto name = f.getFileNameWithoutExtension();
            bool all = true;
            const auto userWords = ("user " + swell::presets::categoryLabel ("User")).toLowerCase();
            for (auto& t : tokens) all = all && (name.toLowerCase().contains (t) || userWords.contains (t));
            if (all) entries.push_back ({ true, -1, f, name, "User",
                                          swell::tr ("Your preset, saved in ", "Ton preset, enregistré dans ", "Tu preset, guardado en ")
                                              + proc.getUserPresetFolder().getFullPathName() + ".", {}, false });
        }
    }
    list.updateContent();
    detailRow = -1;
    for (int i = 0; i < (int) entries.size(); ++i)
        if (entries[(size_t) i].name == proc.getPresetName()) detailRow = i;
    loadingFromSelection = true;
    if (detailRow >= 0) { list.selectRow (detailRow); list.scrollToEnsureRowIsOnscreen (detailRow); }
    else list.deselectAllRows();
    loadingFromSelection = false;
    repaint();
}

void PresetBrowser::loadEntry (int row)
{
    if (! juce::isPositiveAndBelow (row, (int) entries.size())) return;
    const auto& e = entries[(size_t) row];
    if (e.user) proc.loadUserPreset (e.file);
    else proc.loadFactoryPreset (e.index);
    detailRow = row;
    repaint();
}

void PresetBrowser::paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool selected)
{
    if (! juce::isPositiveAndBelow (row, (int) entries.size())) return;
    const auto& e = entries[(size_t) row];
    if (selected)
    {
        g.setColour (panelHi); g.fillRect (0, 0, w, h);
        g.setColour (cyan); g.fillRect (0, 0, 3, h);
    }
    text1 (g, e.name, { 14, 0, (float) w - 150, (float) h }, font (14.0f, selected), selected ? text : text.withAlpha (.86f), juce::Justification::centredLeft);
    const auto cat = swell::presets::categoryLabel (e.category);
    text1 (g, e.sc ? utf8 ("SC  \xc2\xb7  ") + cat : cat, { (float) w - 150, 0, 138, (float) h }, font (11.5f), e.sc ? caution.withAlpha (.85f) : textFaint,
           juce::Justification::centredRight);
}

void PresetBrowser::listBoxItemClicked (int row, const juce::MouseEvent&) { loadEntry (row); }
void PresetBrowser::selectedRowsChanged (int row) { if (! loadingFromSelection && row >= 0 && row != detailRow) loadEntry (row); }
void PresetBrowser::textEditorReturnKeyPressed (juce::TextEditor&) { if (! entries.empty()) { list.selectRow (0); loadEntry (0); list.grabKeyboardFocus(); } }

bool PresetBrowser::keyPressed (const juce::KeyPress& k)
{
    if (k == juce::KeyPress::escapeKey) { if (onClose) onClose(); return true; }
    return false;
}

void PresetBrowser::paint (juce::Graphics& g)
{
    panelBackground (g, getLocalBounds().toFloat());
    const juce::Rectangle<int> d (kListX + kListW + 16, kListY, getWidth() - (kListX + kListW + 16) - 14, getHeight() - kListY - 60);
    g.setColour (plotBottom); g.fillRoundedRectangle (d.toFloat(), 6);
    auto area = d.reduced (20, 18);
    if (juce::isPositiveAndBelow (detailRow, (int) entries.size()))
    {
        const auto& e = entries[(size_t) detailRow];
        text1 (g, swell::presets::categoryLabel (e.category).toUpperCase(), area.removeFromTop (16).toFloat(), labelFont (11.5f), cyan, juce::Justification::centredLeft);
        text1 (g, e.name, area.removeFromTop (34).toFloat(), font (21.0f, true), text, juce::Justification::centredLeft);
        area.removeFromTop (8);
        auto para = [&g, &area] (const juce::String& title, const juce::String& body, juce::Colour c)
        {
            if (body.isEmpty()) return;
            text1 (g, title, area.removeFromTop (16).toFloat(), labelFont (11.5f), textDim, juce::Justification::centredLeft);
            juce::AttributedString as;
            as.append (body, font (14.0f), c);
            as.setLineSpacing (3.0f);
            as.setWordWrap (juce::AttributedString::byWord);
            juce::TextLayout tl;
            tl.createLayout (as, (float) area.getWidth());
            tl.draw (g, area.removeFromTop ((int) std::ceil (tl.getHeight())).toFloat());
            area.removeFromTop (14);
        };
        para (swell::tr ("WHEN TO USE IT", "QUAND L'UTILISER", "CUÁNDO USARLO"), e.description, text);
        para (swell::tr ("INPUT LEVEL", "NIVEAU D'ENTRÉE", "NIVEL DE ENTRADA"), e.level, text.withAlpha (.78f));
        if (e.sc) para ("SIDECHAIN", swell::tr ("Needs an external sidechain: send the key signal to the plugin's sidechain input.",
                                                "Demande un sidechain externe : envoie le signal de déclenchement sur l'entrée sidechain du plugin.",
                                                "Necesita un sidechain externo: envía la señal de disparo a la entrada sidechain del plugin."), caution);
    }
    else
        text1 (g, entries.empty() ? swell::tr ("No preset matches this search.", "Aucun preset ne correspond à cette recherche.", "Ningún preset coincide con esta búsqueda.")
                                  : swell::tr ("Click a preset to load it while the music plays. Arrows browse, Esc closes.",
                                               "Clique sur un preset pour le charger pendant la lecture. Flèches pour parcourir, Échap pour fermer.",
                                               "Haz clic en un preset para cargarlo mientras suena la música. Flechas para recorrer, Esc para cerrar."),
               area.removeFromTop (40).toFloat(), font (14.0f), textDim, juce::Justification::topLeft);

    text1 (g, juce::String ((int) entries.size()) + " preset" + (entries.size() == 1 ? "" : "s"),
           { (float) kListX, (float) getHeight() - 40, (float) kListW, 18 }, font (11.5f), textFaint, juce::Justification::centredLeft);
}

void PresetBrowser::resized()
{
    // chip widths: the English design widths, wider when a translated label needs it (the search box gives up the room)
    const int widths[] { 40, 62, 88, 58, 104, 138, 92, 50 };
    std::vector<int> w;
    int total = 0;
    for (int i = 0; i < chips.size(); ++i)
    {
        const int textW = juce::roundToInt (juce::GlyphArrangement::getStringWidth (font (12.5f), chips[i]->getButtonText())) + 14;
        w.push_back (std::max (widths[juce::jmin (i, 7)], textW));
        total += w.back() + 5;
    }
    const int searchW = juce::jlimit (180, 280, getWidth() - 14 - kListX - 10 - total + 5);
    searchBox.setBounds (kListX, 12, searchW, 32);
    int x = kListX + searchW + 10;
    for (int i = 0; i < chips.size(); ++i) { chips[i]->setBounds (x, 14, w[(size_t) i], 28); x += w[(size_t) i] + 5; }
    list.setBounds (kListX, kListY, kListW, getHeight() - kListY - 48);
    const int bx = kListX + kListW + 16, by = getHeight() - 46;
    initButton.setBounds (bx, by, 70, 32);
    saveButton.setBounds (bx + 78, by, 112, 32);
    folderButton.setBounds (bx + 198, by, 92, 32);
    closeButton.setBounds (getWidth() - 14 - 90, by, 90, 32);
}

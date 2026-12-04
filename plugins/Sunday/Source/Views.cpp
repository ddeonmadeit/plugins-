#include "Views.h"

namespace
{
namespace sunset = dd::gui::sunset;
using LnF = dd::gui::LookAndFeel;

// Scenes and the console stay dark in both themes, so their text has its own warm light colours.
const juce::Colour kCream { 0xfff3e6d0 }, kCreamDim { 0xffb8a790 }, kCreamFaint { 0xff75695a };

int paramIndex (const juce::RangedAudioParameter* p)
{
    return p == nullptr ? 0 : (int) std::lround (p->convertFrom0to1 (p->getValue()));
}

void setIndex (juce::RangedAudioParameter* p, int index)
{
    p->beginChangeGesture();
    p->setValueNotifyingHost (p->convertTo0to1 ((float) index));
    p->endChangeGesture();
}

/** 0 ready, 1 loading, 2 no library. */
int libraryStatus (const SundayProcessor& p)
{
    return ! p.libraryInstalled() ? 2 : p.libraryLoading() ? 1 : 0;
}
} // namespace

//==============================================================================
LoftView::LoftView (SundayProcessor& p) : proc (p)
{
    size = p.apvts.getParameter ("size");
    group = p.apvts.getParameter ("group");
    setOpaque (true);
    dd::gui::setHelp (*this, "Choir",
                      "The singers on every note: women in front, men behind. Drag up or down for more or fewer singers per note. "
                      "Right-click to automate Size or Voices.");
    dd::gui::markAutomatable (*this);
    startTimerHz (30);
}

std::vector<LoftView::Seat> LoftView::seats() const
{
    const int n = juce::jlimit (1, 10, paramIndex (size));
    const float w = (float) getWidth(), h = (float) getHeight();
    std::vector<Seat> out;
    auto row = [&] (int count, float y, float scale, float span, bool women, int salt)
    {
        for (int i = 0; i < count; ++i)
        {
            const float t = count == 1 ? 0.5f : (float) i / (float) (count - 1);
            const float x = w * 0.5f + (t - 0.5f) * span * w * std::min (1.0f, 0.3f + 0.075f * (float) count);
            const float bow = (t - 0.5f) * 2.0f;
            out.push_back ({ { x, y + bow * bow * h * 0.035f }, scale, women, (float) ((i * 7 + salt * 13) % 17) / 17.0f });
        }
    };
    row (n, h * 0.55f, 0.78f, 0.74f, false, 1);              // men, back riser
    row (n / 2, h * 0.68f, 0.9f, 0.68f, true, 2);            // women, middle
    row (n - n / 2, h * 0.82f, 1.0f, 0.78f, true, 3);        // women, front
    return out;
}

void LoftView::paintRoom (juce::Graphics& g) const
{
    const auto b = getLocalBounds().toFloat();
    const float w = b.getWidth(), h = b.getHeight();
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff120c08), 0.0f, 0.0f, juce::Colour (0xff060403), 0.0f, h, false));
    g.fillRect (b);

    // Ashlar courses on the back wall, catching the window's light.
    for (float y = h * 0.05f; y < h * 0.6f; y += h * 0.055f)
    {
        g.setColour (juce::Colour (0xff000000).withAlpha (0.35f));
        g.fillRect (0.0f, y, w, 1.0f);
        g.setColour (sunset::amber.withAlpha (0.025f));
        g.fillRect (0.0f, y + 1.0f, w, 1.0f);
    }

    // The window: a tall pointed arch, three lancets and a rose, lit from outside.
    const float cx = w * 0.5f, ww = w * 0.2f, top = h * 0.06f, bottom = h * 0.5f, spring = top + ww * 0.75f;
    juce::Path arch;
    arch.startNewSubPath (cx - ww * 0.5f, bottom);
    arch.lineTo (cx - ww * 0.5f, spring);
    arch.quadraticTo (cx - ww * 0.5f, top + ww * 0.15f, cx, top);
    arch.quadraticTo (cx + ww * 0.5f, top + ww * 0.15f, cx + ww * 0.5f, spring);
    arch.lineTo (cx + ww * 0.5f, bottom);
    arch.closeSubPath();

    g.setGradientFill (juce::ColourGradient (sunset::amber.withAlpha (0.16f), cx, (top + bottom) * 0.5f,
                                             sunset::amber.withAlpha (0.0f), cx + w * 0.42f, (top + bottom) * 0.5f, true));
    g.fillRect (b);
    // Light falling from the window to the floor.
    juce::Path rays;
    rays.startNewSubPath (cx - ww * 0.5f, bottom);
    rays.lineTo (cx + ww * 0.5f, bottom);
    rays.lineTo (cx + ww * 1.6f, h);
    rays.lineTo (cx - ww * 1.6f, h);
    rays.closeSubPath();
    g.setGradientFill (juce::ColourGradient (sunset::amber.withAlpha (0.07f), cx, bottom, sunset::amber.withAlpha (0.0f), cx, h, false));
    g.fillPath (rays);

    g.setGradientFill (juce::ColourGradient (sunset::yellow.withAlpha (0.75f), cx, top, sunset::orange.withAlpha (0.45f), cx, bottom, false));
    g.fillPath (arch);
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xffffe2b8).withAlpha (0.5f), cx, top + (bottom - top) * 0.3f,
                                             juce::Colour (0xffffe2b8).withAlpha (0.0f), cx + ww * 0.6f, top + (bottom - top) * 0.3f, true));
    g.fillPath (arch);
    // Tracery: mullions, a transom, the rose.
    const juce::Colour stone (0xff140d09);
    g.setColour (stone);
    for (float k : { -1.0f / 6.0f, 1.0f / 6.0f })
        g.fillRect (cx + k * ww - 1.5f, spring - ww * 0.05f, 3.0f, bottom - spring + ww * 0.05f);
    g.fillRect (cx - ww * 0.5f, spring + (bottom - spring) * 0.45f, ww, 2.5f);
    const float roseR = ww * 0.17f;
    const juce::Point<float> rose (cx, top + ww * 0.36f);
    g.drawEllipse (juce::Rectangle<float> (roseR * 2.0f, roseR * 2.0f).withCentre (rose), 2.5f);
    for (int k = 0; k < 6; ++k)
    {
        const float a = (float) k * juce::MathConstants<float>::pi / 3.0f;
        g.drawLine (rose.x, rose.y, rose.x + std::cos (a) * roseR, rose.y + std::sin (a) * roseR, 1.5f);
    }
    g.setColour (juce::Colour (0xff1d140e));
    g.strokePath (arch, juce::PathStrokeType (4.0f));
    g.setColour (sunset::amber.withAlpha (0.12f));
    g.strokePath (arch, juce::PathStrokeType (9.0f));

    // Pillars at the sides.
    for (float x : { w * 0.06f, w * 0.94f })
    {
        const juce::Rectangle<float> pillar (x - w * 0.025f, 0.0f, w * 0.05f, h);
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff0b0806), pillar.getX(), 0.0f, juce::Colour (0xff17100b), pillar.getRight(), 0.0f, false));
        g.fillRect (pillar);
        g.setColour (sunset::amber.withAlpha (x < cx ? 0.06f : 0.02f));
        g.fillRect (x < cx ? pillar.getRight() - 1.0f : pillar.getX(), 0.0f, 1.0f, h);
    }

    // Two pendant lamps hanging from the vault.
    for (float lx : { w * 0.2f, w * 0.8f })
    {
        const float ly = h * 0.24f;
        g.setColour (juce::Colour (0xff1c130d));
        g.fillRect (lx - 0.5f, 0.0f, 1.0f, ly - 6.0f);
        g.setGradientFill (juce::ColourGradient (sunset::amber.withAlpha (0.22f), lx, ly, sunset::amber.withAlpha (0.0f), lx + w * 0.16f, ly, true));
        g.fillEllipse (juce::Rectangle<float> (w * 0.32f, w * 0.32f).withCentre ({ lx, ly }));
        juce::Path shade;
        shade.startNewSubPath (lx - 9.0f, ly + 2.0f);
        shade.quadraticTo (lx - 8.0f, ly - 8.0f, lx, ly - 9.0f);
        shade.quadraticTo (lx + 8.0f, ly - 8.0f, lx + 9.0f, ly + 2.0f);
        shade.closeSubPath();
        g.setColour (juce::Colour (0xff201610));
        g.fillPath (shade);
        g.setColour (sunset::yellow.withAlpha (0.9f));
        g.fillEllipse (juce::Rectangle<float> (9.0f, 4.0f).withCentre ({ lx, ly + 2.5f }));
        g.setGradientFill (juce::ColourGradient (sunset::amber.withAlpha (0.12f), lx, ly, sunset::amber.withAlpha (0.0f), lx, h * 0.7f, false));
        juce::Path pool;
        pool.startNewSubPath (lx - 9.0f, ly + 2.0f);
        pool.lineTo (lx + 9.0f, ly + 2.0f);
        pool.lineTo (lx + w * 0.09f, h * 0.7f);
        pool.lineTo (lx - w * 0.09f, h * 0.7f);
        pool.closeSubPath();
        g.fillPath (pool);
    }

    // Three risers, bowing toward the room.
    for (int k = 0; k < 3; ++k)
    {
        const float y = h * (0.6f + 0.14f * (float) k), span = w * (0.82f + 0.05f * (float) k);
        juce::Path step;
        step.startNewSubPath (cx - span * 0.5f, y + h * 0.03f);
        step.quadraticTo (cx, y - h * 0.02f, cx + span * 0.5f, y + h * 0.03f);
        step.lineTo (cx + span * 0.5f, h);
        step.lineTo (cx - span * 0.5f, h);
        step.closeSubPath();
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff1a110b), cx, y, juce::Colour (0xff070504), cx, y + h * 0.14f, false));
        g.fillPath (step);
        juce::Path lip;
        lip.startNewSubPath (cx - span * 0.5f, y + h * 0.03f);
        lip.quadraticTo (cx, y - h * 0.02f, cx + span * 0.5f, y + h * 0.03f);
        g.setColour (sunset::amber.withAlpha (0.18f - 0.04f * (float) k));
        g.strokePath (lip, juce::PathStrokeType (1.2f));
    }
}

void LoftView::paintSingers (juce::Graphics& g, const std::vector<Seat>& list) const
{
    const int grp = paramIndex (group);
    const float cx = (float) getWidth() * 0.5f;
    for (const auto& s : list)
    {
        const bool singing = grp == 0 || (grp == 1) == s.women;
        const float u = 27.0f * s.scale * (float) getHeight() / 420.0f;
        const juce::Colour body = s.women ? juce::Colour (0xff0e0907) : juce::Colour (0xff0b0705);
        const float a = singing ? 1.0f : 0.5f;
        const float x = s.p.x, y = s.p.y;

        // Shoulders and robe (the riser in front hides the rest), neck, head; women's hair a little fuller.
        juce::Path bust;
        bust.startNewSubPath (x - 1.05f * u, y + 2.0f * u);
        bust.lineTo (x - 1.0f * u, y + 0.85f * u);
        bust.quadraticTo (x - 0.95f * u, y + 0.32f * u, x - 0.28f * u, y + 0.22f * u);
        bust.lineTo (x - 0.2f * u, y - 0.02f * u);
        bust.lineTo (x + 0.2f * u, y - 0.02f * u);
        bust.lineTo (x + 0.28f * u, y + 0.22f * u);
        bust.quadraticTo (x + 0.95f * u, y + 0.32f * u, x + 1.0f * u, y + 0.85f * u);
        bust.lineTo (x + 1.05f * u, y + 2.0f * u);
        bust.closeSubPath();
        const juce::Rectangle<float> head (x - (s.women ? 0.43f : 0.38f) * u, y - 0.95f * u, (s.women ? 0.86f : 0.76f) * u, 0.98f * u);
        g.setColour (body.withAlpha (a));
        g.fillPath (bust);
        g.fillEllipse (head);
        // The stole: two bands from the collar down the front, faintly lit.
        for (float side : { -1.0f, 1.0f })
        {
            juce::Path band;
            band.startNewSubPath (x + side * 0.24f * u, y + 0.24f * u);
            band.lineTo (x + side * 0.4f * u, y + 0.28f * u);
            band.lineTo (x + side * 0.36f * u, y + 2.0f * u);
            band.lineTo (x + side * 0.22f * u, y + 2.0f * u);
            band.closeSubPath();
            g.setGradientFill (juce::ColourGradient (sunset::red.withAlpha (0.2f * a), x, y + 0.2f * u,
                                                     sunset::red.withAlpha (0.04f * a), x, y + 1.8f * u, false));
            g.fillPath (band);
        }
        const juce::Rectangle<float> torso (x - u, y + 0.2f * u, 2.0f * u, 1.3f * u);
        const float rim = (singing ? 0.42f : 0.15f) * (1.0f - std::min (1.0f, std::abs (s.p.x - cx) / (cx * 1.2f)) * 0.5f);
        g.setColour (sunset::yellow.withAlpha (rim));
        juce::Path edge;
        edge.addCentredArc (head.getCentreX(), head.getCentreY(), head.getWidth() * 0.5f, head.getHeight() * 0.5f, 0.0f,
                            -1.2f, 1.2f, true);
        g.strokePath (edge, juce::PathStrokeType (1.3f));
        juce::Path shoulder;
        shoulder.addCentredArc (torso.getCentreX(), torso.getY() + u * 0.62f, torso.getWidth() * 0.47f, u * 0.5f, 0.0f, -1.45f, 1.45f, true);
        g.setColour (sunset::yellow.withAlpha (rim * 0.6f));
        g.strokePath (shoulder, juce::PathStrokeType (1.1f));
    }
}

void LoftView::paint (juce::Graphics& g)
{
    const auto list = seats();
    const int n = paramIndex (size), grp = paramIndex (group);
    dd::gui::paintCached (g, getProperties(), "ddLoft", getLocalBounds(), (juce::int64) (n * 8 + grp),
                          [this, &list] (juce::Graphics& ig)
    {
        paintRoom (ig);
        paintSingers (ig, list);
        dd::gui::paintGrain (ig, getLocalBounds(), 0.15f);
    });

    // Faces warm up while their section sings.
    for (const auto& s : list)
    {
        const float level = s.women ? levelW : levelM;
        if (level < 0.01f)
            continue;
        const float u = 27.0f * s.scale * (float) getHeight() / 420.0f;
        const float flicker = 0.82f + 0.18f * std::sin (time * (1.7f + s.phase) + s.phase * 6.283f);
        const juce::Point<float> face (s.p.x, s.p.y - u * 0.42f);
        g.setGradientFill (juce::ColourGradient (sunset::amber.withAlpha (0.55f * level * flicker), face,
                                                 sunset::amber.withAlpha (0.0f), face.translated (u * 1.6f, 0.0f), true));
        g.fillEllipse (juce::Rectangle<float> (u * 3.2f, u * 3.2f).withCentre (face));
        g.setColour (sunset::yellow.withAlpha (0.6f * level * flicker));
        g.fillEllipse (juce::Rectangle<float> (u * 0.22f, u * 0.14f).withCentre (face.translated (0.0f, u * 0.05f)));
    }

    // What sings and where, printed on the scene.
    const auto font = LnF::font (10.5f, 700).withExtraKerningFactor (0.14f);
    auto top = getLocalBounds().toFloat().reduced (16.0f, 12.0f).removeFromTop (16.0f);
    const auto groupText = proc.apvts.getParameter ("group")->getCurrentValueAsText().toUpperCase();
    g.setFont (font);
    g.setColour (kCreamDim);
    g.drawText (groupText + "  /  " + juce::String (n) + (n == 1 ? " SINGER" : " SINGERS") + " PER NOTE", top, juce::Justification::centredLeft, false);
    g.drawText (proc.apvts.getParameter ("room")->getCurrentValueAsText().toUpperCase()
                    + "  /  " + proc.apvts.getParameter ("style")->getCurrentValueAsText().toUpperCase(),
                top, juce::Justification::centredRight, false);

    const int status = libraryStatus (proc);
    if (status != 0)
    {
        const auto box = getLocalBounds().toFloat().withSizeKeepingCentre (std::min (520.0f, (float) getWidth() - 40.0f), 56.0f);
        g.setColour (juce::Colour (0xcc0a0705));
        g.fillRoundedRectangle (box, 8.0f);
        dd::gui::drawGlowing (g, status == 1 ? "Loading the singers..." : "The choir library is not installed: run the Sunday installer.",
                              box, sunset::amber, LnF::font (14.0f, 600));
    }
}

void LoftView::timerCallback()
{
    const float w = juce::jlimit (0.0f, 1.0f, proc.sectionLevel (true));
    const float m = juce::jlimit (0.0f, 1.0f, proc.sectionLevel (false));
    // Rise quickly, fade like a lamp.
    levelW = w > levelW ? levelW + (w - levelW) * 0.5f : levelW * 0.9f;
    levelM = m > levelM ? levelM + (m - levelM) * 0.5f : levelM * 0.9f;
    time += 1.0f / 30.0f;
    const int n = paramIndex (size), grp = paramIndex (group), status = libraryStatus (proc);
    const bool changed = n != lastSize || grp != lastGroup || status != lastStatus;
    lastSize = n;
    lastGroup = grp;
    lastStatus = status;
    if (changed || levelW > 0.005f || levelM > 0.005f)
        repaint();
}

void LoftView::mouseDown (const juce::MouseEvent& e)
{
    popup = e.mods.isPopupMenu();
    if (popup)
    {
        dd::gui::showParamMenu (*this, { "size", "group" });
        return;
    }
    dragging = true;
    dragY = (float) e.y;
    dragSize = paramIndex (size);
    size->beginChangeGesture();
}

void LoftView::mouseDrag (const juce::MouseEvent& e)
{
    if (popup || ! dragging)
        return;
    const int n = juce::jlimit (1, 10, dragSize + (int) std::lround ((dragY - (float) e.y) / 16.0f));
    if (n != paramIndex (size))
        size->setValueNotifyingHost (size->convertTo0to1 ((float) n));
}

void LoftView::mouseUp (const juce::MouseEvent&)
{
    if (dragging)
        size->endChangeGesture();
    dragging = false;
    popup = false;
}

void LoftView::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu())
        return;
    size->beginChangeGesture();
    size->setValueNotifyingHost (size->getDefaultValue());
    size->endChangeGesture();
}

//==============================================================================
VowelKeys::VowelKeys (SundayProcessor& p)
{
    vowel = p.apvts.getParameter ("vowel");
    dd::gui::tagParam (*this, "vowel", "Vowel");
    timerCallback();
    startTimerHz (15);
}

juce::Rectangle<float> VowelKeys::keyBounds (int index) const
{
    // Six vowel keys, then a wider WORDS key.
    auto r = getLocalBounds().toFloat().reduced (8.0f, 7.0f);
    const float gap = 6.0f, unit = (r.getWidth() - gap * 6.0f) / 7.6f;
    const float x = r.getX() + (float) index * (unit + gap);
    return { x, r.getY(), index == 6 ? unit * 1.6f : unit, r.getHeight() };
}

void VowelKeys::paint (juce::Graphics& g)
{
    const auto& t = dd::gui::tokens();
    dd::gui::paintTray (g, getLocalBounds().toFloat(), 10.0f);
    const auto& names = sunday::vowelNames();
    for (int i = 0; i < names.size(); ++i)
    {
        const auto r = keyBounds (i);
        const auto f = LnF::font (12.0f, 700).withExtraKerningFactor (0.08f);
        if (i == shown)
        {
            dd::gui::paintLitKey (g, r, 6.0f, true, 1.0f, 3.0f, 6.0f);
            dd::gui::drawGlowing (g, names[i], r.translated (0.0f, 1.0f), juce::Colour (0xffffd9a0), f);
        }
        else
        {
            dd::gui::paintKeycap (g, r, 6.0f, false, 3.0f);
            dd::gui::drawPrinted (g, names[i], r.withTrimmedBottom (3.0f), t.cream300, f);
        }
    }
}

void VowelKeys::mouseDown (const juce::MouseEvent& e)
{
    if (dd::gui::paramPopup (*this, e))
        return;
    for (int i = 0; i < sunday::vowelNames().size(); ++i)
        if (keyBounds (i).expanded (3.0f).contains (e.position))
        {
            setIndex (vowel, i);
            timerCallback();
            return;
        }
}

void VowelKeys::timerCallback()
{
    const int v = paramIndex (vowel);
    if (v != shown)
    {
        shown = v;
        repaint();
    }
}

//==============================================================================
LyricConsole::LyricConsole (SundayProcessor& p) : proc (p)
{
    dd::gui::setHelp (*this, "Lyrics",
                      "What the choir sings with WORDS lit: one syllable per note, chords share one. It starts from the top "
                      "when the song plays. Double-click (or EDIT) to type it.");
    timerCallback();
    startTimerHz (20);
}

void LyricConsole::editLyrics()
{
    auto* w = new juce::AlertWindow ("Lyrics",
                                     "One syllable per note (a chord shares one), from the top when the song plays.\n"
                                     "Hyphens split a word into notes: A-ma-zing. A lone - holds the vowel over another note.\n"
                                     "Sounds can be typed in brackets: [AA M EH N].",
                                     juce::MessageBoxIconType::NoIcon, this);
    w->setLookAndFeel (&getLookAndFeel());
    w->addTextEditor ("lyrics", proc.getLyrics(), "Lyric");
    w->addButton ("Sing it", 1, juce::KeyPress (juce::KeyPress::returnKey));
    w->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    juce::Component::SafePointer<LyricConsole> safe (this);
    w->enterModalState (true, juce::ModalCallbackFunction::create ([safe, w] (int result)
    {
        if (result != 1 || safe == nullptr)
            return;
        safe->proc.setLyrics (w->getTextEditorContents ("lyrics"));
        // Typing a lyric means "sing it".
        if (auto* v = safe->proc.apvts.getParameter ("vowel"))
            setIndex (v, sunday::ChoirSettings::kWords);
    }), true);
}

void LyricConsole::timerCallback()
{
    const int v = proc.getLyricVersion(), s = proc.getLyricSung(), nx = proc.getLyricNext();
    const int vw = paramIndex (proc.apvts.getParameter ("vowel")), st = libraryStatus (proc);
    if (v != version)
        display = proc.getLyricDisplay();
    if (v != version || s != sung || nx != next || vw != vowel || st != status)
    {
        version = v;
        sung = s;
        next = nx;
        vowel = vw;
        status = st;
        repaint();
    }
}

void LyricConsole::paint (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat();
    dd::gui::paintConsole (g, r, 8.0f, 0.6f);
    auto inner = r.reduced (18.0f, 14.0f);
    auto statusLine = inner.removeFromBottom (18.0f);
    inner.removeFromBottom (6.0f);

    const bool words = vowel == sunday::ChoirSettings::kWords;
    const auto f = LnF::font (18.0f, 600);
    const float lineH = 27.0f, space = juce::GlyphArrangement::getStringWidth (f, " ") * 1.6f, joinW = juce::GlyphArrangement::getStringWidth (f, "-") + 4.0f;

    // Lay the syllables out in lines, a faint joiner inside words.
    struct Placed { juce::Rectangle<float> box; juce::String text; bool joined; };
    std::vector<Placed> placed;
    float x = inner.getX(), y = inner.getY();
    int line = 0, sungLine = 0;
    for (int i = 0; i < display.syllables.size(); ++i)
    {
        const auto text = display.syllables[i] == "~" ? juce::String (juce::CharPointer_UTF8 ("\xe2\x80\x94")) : display.syllables[i];
        const bool joined = i > 0 && ! display.startsWord[i];
        const float gap = i == 0 ? 0.0f : joined ? joinW : space;
        const float tw = juce::GlyphArrangement::getStringWidth (f, text);
        if (x + gap + tw > inner.getRight() && x > inner.getX())
        {
            x = inner.getX();
            y += lineH;
            ++line;
        }
        else
            x += gap;
        placed.push_back ({ { x, y, tw, lineH }, text, joined && x > inner.getX() });
        if (i == std::max (0, sung >= 0 ? sung : next))
            sungLine = line;
        x += tw;
    }
    // Keep the syllable being sung in view.
    const int visible = std::max (1, (int) (inner.getHeight() / lineH));
    const float scroll = (float) std::max (0, sungLine - (visible - 2)) * lineH;

    g.saveState();
    g.reduceClipRegion (inner.toNearestInt());
    g.setFont (f);
    for (int i = 0; i < (int) placed.size(); ++i)
    {
        const auto& p = placed[(size_t) i];
        const auto box = p.box.translated (0.0f, -scroll);
        if (box.getBottom() < inner.getY() || box.getY() > inner.getBottom())
            continue;
        if (p.joined)
        {
            g.setColour (kCreamFaint.withAlpha (words ? 1.0f : 0.5f));
            g.drawText ("-", box.withX (box.getX() - joinW).withWidth (joinW), juce::Justification::centred, false);
        }
        if (! words)
        {
            g.setColour (kCreamFaint);
            g.drawText (p.text, box, juce::Justification::centredLeft, false);
        }
        else if (i == sung)
            dd::gui::drawGlowing (g, p.text, box, sunset::amber, f, juce::Justification::centredLeft);
        else
        {
            g.setColour (i == next ? kCream : i < sung ? kCreamFaint : kCreamDim);
            g.drawText (p.text, box, juce::Justification::centredLeft, false);
            if (i == next)
            {
                g.setColour (sunset::orange.withAlpha (0.8f));
                g.fillRect (box.getX(), box.getBottom() - 4.0f, box.getWidth(), 1.5f);
            }
        }
    }
    if (display.syllables.isEmpty())
    {
        g.setColour (kCreamDim);
        g.drawText ("Double-click to type a lyric", inner, juce::Justification::centred, false);
    }
    g.restoreState();

    juce::String note;
    if (status == 2)
        note = "No choir library: run the Sunday installer";
    else if (status == 1)
        note = "Loading the singers...";
    else if (! words)
        note = "Singing " + sunday::vowelNames()[juce::jlimit (0, 5, vowel)] + ": light WORDS to sing the lyric";
    else
        note = "One syllable per note. Chords share one.";
    g.setFont (LnF::font (10.5f, 700).withExtraKerningFactor (0.1f));
    g.setColour (status != 0 ? sunset::amber : kCreamFaint);
    g.drawText (note.toUpperCase(), statusLine, juce::Justification::centredLeft, false);
}

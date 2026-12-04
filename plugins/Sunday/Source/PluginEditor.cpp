#include "PluginEditor.h"

namespace
{
dd::gui::Palette palette()
{
    dd::gui::Palette p;   // house style: colours come from the DARK / LITE theme tokens
    p.accent = dd::gui::sunset::orange;
    return p;
}

std::map<juce::String, juce::String> helpTable()
{
    return {
        { "vowel",     "What the choir sings: a vowel (OOH, OH, AH, EH, EE), a closed-mouth hum (MM), or WORDS, the lyric on the display." },
        { "style",     "Vibrato: the singers' own vibrato, soft takes swelling into full ones as you play harder. Straight: pure, still tone (pop, ambient, modern gospel stacks)." },
        { "group",     "Who sings. Mixed: women above the middle of the keyboard, men below, both around middle C. Women or Men: one section everywhere (out-of-reach notes an octave over)." },
        { "size",      "Singers on every note, 1 to 10. Few is intimate and you hear each voice; many is a big wash. Same loudness either way." },
        { "dynamics",  "How hard the choir sings: soft and dark to full and bright. The mod wheel rides it too (until you move the knob)." },
        { "velSens",   "How much harder keys make the choir sing louder and fuller. 0: every note the same." },
        { "attack",    "Extra fade-in on top of the singers' own entry. Up for slow swells; words stay clear." },
        { "release",   "How long the voices take to die away after you let go (the room rings on after that)." },
        { "looseness", "How together the choir is: 0 is tight and in tune, up adds late entries, tuning spread and drift. A real choir lives around 30 %." },
        { "vibrato",   "Adds vibrato on top, coming in after the start of the note. Mostly for the Straight style." },
        { "breath",    "Air in the voices, and the breath before each entry." },
        { "diction",   "How strongly consonants are sung (S, T, K, M...) in WORDS mode. Down for soft, smeared words; up for crisp ones." },
        { "legato",    "On: a note that follows another (touching or overlapping) moves the same singers there, sliding and singing the next syllable without a new attack." },
        { "glide",     "How long a legato move takes to slide to the new note." },
        { "tone",      "Tilt: left is darker and fuller, right is brighter and airier." },
        { "room",      "Where the choir sings: Studio, Chapel, Church, Cathedral or Hall." },
        { "roomMix",   "How much of the room you hear: up puts the choir further back." },
        { "width",     "How wide the choir stands, from one point in the middle to across the stereo field." },
        { "outGain",   "Output level." },
        { "perfTapeStop", "Tape stop: the choir slows to a halt like a stopped tape. Stays as you set it when you change presets." },
        { "perfTapeTime", "How long the tape stop takes." },
    };
}
} // namespace

//==============================================================================
SundayEditor::Content::Content (SundayProcessor& p)
    : topBar (p.presets, "SUN", "DAY", "Choir / Gospel"),
      description (topBar.presets()),
      tapeStop (p.apvts),
      loft (p), vowels (p), lyrics (p),
      choir ("Choir", 3, 2, palette().accent),
      singing ("Singing", 2, 2, palette().accent),
      voice ("Voice", 2, 2, palette().accent),
      room ("Room", 2, 2, palette().accent)
{
    auto& s = p.apvts;
    const auto a = palette().accent;
    choir.add<dd::gui::Choice> (s, "group", "Voices");
    choir.add<dd::gui::Choice> (s, "style", "Style");
    choir.add<dd::gui::Knob> (s, "size", "Size", a);
    choir.add<dd::gui::Knob> (s, "dynamics", "Dynamics", a);
    choir.add<dd::gui::Knob> (s, "velSens", "Velocity", a);
    choir.add<dd::gui::Knob> (s, "looseness", "Loose", a);
    singing.add<dd::gui::Knob> (s, "attack", "Attack", a);
    singing.add<dd::gui::Knob> (s, "release", "Release", a);
    singing.add<dd::gui::Toggle> (s, "legato", "Legato");
    singing.add<dd::gui::Knob> (s, "glide", "Glide", a);
    voice.add<dd::gui::Knob> (s, "diction", "Diction", a);
    voice.add<dd::gui::Knob> (s, "breath", "Breath", a);
    voice.add<dd::gui::Knob> (s, "tone", "Tone", a);
    voice.add<dd::gui::Knob> (s, "vibrato", "Vibrato", a);
    room.add<dd::gui::Choice> (s, "room", "Room");
    room.add<dd::gui::Knob> (s, "roomMix", "Mix", a);
    room.add<dd::gui::Knob> (s, "width", "Width", a);
    room.add<dd::gui::Knob> (s, "outGain", "Output", a);

    description.setHint (juce::String ("ddeonmadeit  v") + DD_PLUGIN_VERSION);
    description.setHelpTable (helpTable());
    editButton.onClick = [this] { lyrics.editLyrics(); };
    topButton.onClick = [&p] { p.restartLyrics(); };
    dd::gui::setHelp (editButton, "Edit", "Type the lyric the choir sings with WORDS lit.");
    dd::gui::setHelp (topButton, "From the top", "Start the lyric again from its first syllable (it also does when the song starts).");
    editButton.setWantsKeyboardFocus (false);
    topButton.setWantsKeyboardFocus (false);

    topBar.addRight (tapeStop, 196);
    for (juce::Component* c : { (juce::Component*) &topBar, (juce::Component*) &description, (juce::Component*) &loft,
                                (juce::Component*) &vowels, (juce::Component*) &lyrics, (juce::Component*) &editButton,
                                (juce::Component*) &topButton, (juce::Component*) &choir, (juce::Component*) &singing,
                                (juce::Component*) &voice, (juce::Component*) &room })
        addAndMakeVisible (*c);
    addAndMakeVisible (atmosphere);
}

void SundayEditor::Content::paint (juce::Graphics& g)
{
    dd::gui::paintCached (g, getProperties(), "ddBack", getLocalBounds(), 1, [this] (juce::Graphics& ig)
    {
        dd::gui::paintBackdrop (ig, getLocalBounds(), palette());
        dd::gui::paintPanelShadows (ig, *this);
        // The loft is a screen set into the chassis; the lyrics sit on their own raised plate.
        dd::gui::paintBezel (ig, loft.getBounds().toFloat(), 10.0f, 7.0f);
        const auto plate = lyricPlate.toFloat();
        dd::gui::paintRaisedShadow (ig, plate, 14.0f);
        dd::gui::paintFaceplate (ig, plate, palette());
        dd::gui::drawCaption (ig, "Sing", { plate.getX() + 18.0f, plate.getY() + 10.0f, 200.0f, 18.0f });
        dd::gui::drawCaption (ig, "Lyric", { plate.getX() + 18.0f, (float) lyrics.getY() - 22.0f, 200.0f, 18.0f });
    });
}

void SundayEditor::Content::resized()
{
    topBar.setBounds (0, 8, getWidth(), dd::gui::TopBar::kHeight);
    description.setBounds (26, topBar.getBottom() + 6, getWidth() - 52, 22);
    atmosphere.setBounds (getLocalBounds());

    auto r = getLocalBounds().reduced (14, 0).withTrimmedTop (description.getBottom() + 12).withTrimmedBottom (22);
    auto deck = r.removeFromBottom (choir.preferredSize().y);
    r.removeFromBottom (16);

    // Panels share the deck's width in proportion to their grids.
    const std::array<dd::gui::Panel*, 4> panels { &choir, &singing, &voice, &room };
    int natural = 0;
    for (auto* pnl : panels)
        natural += pnl->preferredSize().x;
    const int gap = 14, spare = deck.getWidth() - natural - gap * 3;
    for (auto* pnl : panels)
    {
        const int w = pnl->preferredSize().x + spare * pnl->preferredSize().x / natural;
        pnl->setBounds (deck.removeFromLeft (w));
        deck.removeFromLeft (gap);
    }

    lyricPlate = r.removeFromRight (420);
    r.removeFromRight (16);
    loft.setBounds (r.reduced (4));

    auto plate = lyricPlate.reduced (16, 0).withTrimmedTop (34).withTrimmedBottom (16);
    vowels.setBounds (plate.removeFromTop (48));
    plate.removeFromTop (34);
    auto buttons = plate.removeFromBottom (30);
    plate.removeFromBottom (10);
    lyrics.setBounds (plate);
    topButton.setBounds (buttons.removeFromRight (132));
    buttons.removeFromRight (10);
    editButton.setBounds (buttons.removeFromRight (80));
}

//==============================================================================
SundayEditor::SundayEditor (SundayProcessor& p)
    : AudioProcessorEditor (p), proc (p), lnf (palette())
{
    setLookAndFeel (&lnf);
    content = std::make_unique<Content> (p);
    content->setBounds (0, 0, kBaseW, kBaseH);
    addAndMakeVisible (*content);

    // setResizeLimits() triggers resized(), so read the saved zoom first.
    const float savedScale = dd::gui::openingScale (kBaseW, kBaseH, proc.editorScale);
    setResizable (true, true);
    setResizeLimits ((int) (kBaseW * 0.5f), (int) (kBaseH * 0.5f), (int) (kBaseW * 1.8f), (int) (kBaseH * 1.8f));
    if (auto* c = getConstrainer())
        c->setFixedAspectRatio ((double) kBaseW / (double) kBaseH);
    setSize ((int) std::round (kBaseW * savedScale), (int) std::round (kBaseH * savedScale));
    constructed = true;
}

SundayEditor::~SundayEditor()
{
    content.reset();
    setLookAndFeel (nullptr);
}

void SundayEditor::paint (juce::Graphics& g)
{
    g.fillAll (lnf.palette().background);
}

void SundayEditor::resized()
{
    const float scale = (float) getWidth() / (float) kBaseW;
    content->setTransform (juce::AffineTransform::scale (scale));
    if (constructed)
        proc.editorScale = scale;
}

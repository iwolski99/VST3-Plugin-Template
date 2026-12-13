#include "PluginEditor.h"

using namespace cw::ui;

//==============================================================================
void CombwarpAudioProcessorEditor::Content::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    g.setColour (col::shell);
    g.fillRoundedRectangle (r.reduced (1.0f), 12.0f);
}

CombwarpAudioProcessorEditor::CombwarpAudioProcessorEditor (CombwarpAudioProcessor& p)
    : AudioProcessorEditor (&p), proc (p), header (p), mainPage (p), fxPage (p), lfo (p)
{
    setLookAndFeel (&lnf);
    juce::LookAndFeel::setDefaultLookAndFeel (&lnf);

    addAndMakeVisible (content);
    content.setBounds (0, 0, kBaseWidth, kBaseHeight);
    content.addAndMakeVisible (header);
    content.addAndMakeVisible (mainPage);
    content.addChildComponent (fxPage);
    content.addAndMakeVisible (lfo);

    header.setBounds (10, 10, 600, 150);
    mainPage.setBounds (10, 168, 600, 348);
    fxPage.setBounds (10, 168, 600, 352);
    lfo.setBounds (10, 526, 600, 206);

    header.pageSwitch.onChange = [this] (int page) { showPage (page); };
    header.gear.onClick = [this] { showSettings(); };

    auto& s = settings();
    mainPage.getSpectrogram().setPalette (s.getIntValue ("palette", 0));
    mainPage.getSpectrogram().setSpeed ((float) s.getDoubleValue ("speed", 85.0));

    setResizable (true, true);
    setResizeLimits (kBaseWidth / 2, kBaseHeight / 2, kBaseWidth * 3, kBaseHeight * 3);
    if (auto* c = getConstrainer())
        c->setFixedAspectRatio ((double) kBaseWidth / (double) kBaseHeight);
    const float scale = (float) s.getDoubleValue ("uiScale", kDefaultScale);
    setSize (juce::roundToInt (kBaseWidth * scale), juce::roundToInt (kBaseHeight * scale));

    startTimerHz (30);
}

CombwarpAudioProcessorEditor::~CombwarpAudioProcessorEditor()
{
    stopTimer();
    juce::LookAndFeel::setDefaultLookAndFeel (nullptr);
    setLookAndFeel (nullptr);
}

juce::PropertiesFile& CombwarpAudioProcessorEditor::settings()
{
    if (props == nullptr)
    {
        juce::PropertiesFile::Options o;
        o.applicationName = "Combwarp";
        o.filenameSuffix = ".settings";
        o.folderName = "Combwarp";
        o.osxLibrarySubFolder = "Application Support";
        props = std::make_unique<juce::PropertiesFile> (o);
    }
    return *props;
}

void CombwarpAudioProcessorEditor::paint (juce::Graphics& g)
{
    g.fillAll (col::bg);
}

void CombwarpAudioProcessorEditor::resized()
{
    const float scale = (float) getWidth() / (float) kBaseWidth;
    content.setTransform (juce::AffineTransform::scale (scale));
}

void CombwarpAudioProcessorEditor::setUiScale (float scale)
{
    settings().setValue ("uiScale", scale);
    setSize (juce::roundToInt (kBaseWidth * scale), juce::roundToInt (kBaseHeight * scale));
}

void CombwarpAudioProcessorEditor::showPage (int page)
{
    mainPage.setVisible (page == 0);
    fxPage.setVisible (page == 1);
    header.pageSwitch.setSelected (page, false);
}

void CombwarpAudioProcessorEditor::showSettings()
{
    juce::PopupMenu m, size, palette, speed;
    const float cur = (float) getWidth() / (float) kBaseWidth;
    const float scales[] = { 0.6f, 0.78f, 1.0f, 1.25f, 1.5f, 2.0f };
    for (int i = 0; i < 6; ++i)
        size.addItem (100 + i, juce::String (juce::roundToInt (scales[i] * 100)) + "%", true, std::abs (cur - scales[i]) < 0.02f);
    const char* palettes[] = { "Ice", "Aurora", "Ember", "Mono" };
    for (int i = 0; i < 4; ++i)
        palette.addItem (200 + i, palettes[i], true, mainPage.getSpectrogram().getPalette() == i);
    const float speeds[] = { 45.0f, 85.0f, 160.0f };
    const char* speedNames[] = { "Slow", "Normal", "Fast" };
    for (int i = 0; i < 3; ++i)
        speed.addItem (300 + i, speedNames[i], true, std::abs (mainPage.getSpectrogram().getSpeed() - speeds[i]) < 1.0f);

    m.addSubMenu ("Interface size", size);
    m.addSubMenu ("Spectrogram colours", palette);
    m.addSubMenu ("Spectrogram speed", speed);
    m.addSeparator();
    m.addSectionHeader ("Modulation");
    m.addItem (1, "Drag an LFO or macro dial onto a control", false);
    m.addItem (2, "Drag the outer ring (or alt-drag) to set depth", false);
    m.addItem (3, "Right-click a control to remove or invert", false);
    m.addSeparator();
    m.addItem (4, "Clear all modulation");

    juce::Component::SafePointer<CombwarpAudioProcessorEditor> safe (this);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&header.gear), [safe, scales, speeds] (int r)
    {
        if (safe == nullptr || r <= 0) return;
        if (r >= 300)      { safe->mainPage.getSpectrogram().setSpeed (speeds[r - 300]); safe->settings().setValue ("speed", speeds[r - 300]); }
        else if (r >= 200) { safe->mainPage.getSpectrogram().setPalette (r - 200); safe->settings().setValue ("palette", r - 200); }
        else if (r >= 100) safe->setUiScale (scales[r - 100]);
        else if (r == 4)   safe->proc.mods.clear();
        safe->repaint();
    });
}

void CombwarpAudioProcessorEditor::tickTree (juce::Component& c)
{
    for (auto* child : c.getChildren())
    {
        if (! child->isVisible()) continue;
        if (auto* a = dynamic_cast<Animated*> (child))
            a->tick();
        tickTree (*child);
    }
}

void CombwarpAudioProcessorEditor::timerCallback()
{
    const int sv = proc.stateVersion.load();
    if (sv != lastStateVersion)
    {
        lastStateVersion = sv;
        header.refresh();
        fxPage.layoutRows (false);
        content.repaint();
    }
    tickTree (content);
}

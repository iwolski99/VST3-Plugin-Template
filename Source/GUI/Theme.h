#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace cw::ui
{
    namespace col
    {
        const juce::Colour bg          { 0xff111316 };
        const juce::Colour shell       { 0xff16181c };
        const juce::Colour panel       { 0xff1b1e22 };
        const juce::Colour panelHi     { 0xff212429 };
        const juce::Colour strip       { 0xff141619 };
        const juce::Colour border      { 0xff2c3036 };
        const juce::Colour well        { 0xff0e1012 };
        const juce::Colour track       { 0xff353a41 };
        const juce::Colour accent      { 0xff6ee2f0 };
        const juce::Colour accentDim   { 0xff3c9eab };
        const juce::Colour accentDeep  { 0xff1d5960 };
        const juce::Colour macroMod    { 0xffa98bff };
        const juce::Colour text        { 0xffd8dee5 };
        const juce::Colour textDim     { 0xff8b929b };
        const juce::Colour textFaint   { 0xff5b6169 };
    }

    inline juce::Font font (float size, bool bold = false)
    {
        return juce::Font (juce::FontOptions (size, bold ? juce::Font::bold : juce::Font::plain));
    }

    inline juce::Font mono (float size, bool bold = false)
    {
        return juce::Font (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), size,
                                              bold ? juce::Font::bold : juce::Font::plain));
    }

    /** Rounded panel with a 1px border. */
    inline void drawPanel (juce::Graphics& g, juce::Rectangle<float> r, float radius = 8.0f,
                           juce::Colour fill = col::panel)
    {
        g.setColour (fill);
        g.fillRoundedRectangle (r, radius);
        g.setColour (col::border);
        g.drawRoundedRectangle (r.reduced (0.5f), radius, 1.0f);
    }

    /** The dotted grip used as a drag handle. */
    inline void drawDots (juce::Graphics& g, juce::Rectangle<float> r, juce::Colour c = col::track)
    {
        g.setColour (c);
        for (float y = r.getY() + 2.0f; y < r.getBottom(); y += 4.0f)
            for (float x = r.getX() + 2.0f; x < r.getRight(); x += 4.0f)
                g.fillRect (x - 0.75f, y - 0.75f, 1.5f, 1.5f);
    }

    /** Small all-caps section label. */
    inline void drawCaption (juce::Graphics& g, const juce::String& s, juce::Rectangle<int> r,
                             juce::Colour c = col::textDim, float size = 11.5f,
                             juce::Justification j = juce::Justification::centred)
    {
        g.setColour (c);
        g.setFont (font (size));
        g.drawText (s, r, j, false);
    }
}

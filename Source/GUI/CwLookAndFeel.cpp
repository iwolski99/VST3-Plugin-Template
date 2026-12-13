#include "CwLookAndFeel.h"

namespace cw::ui
{
CwLookAndFeel::CwLookAndFeel()
{
    setColour (juce::PopupMenu::backgroundColourId, col::panel);
    setColour (juce::PopupMenu::textColourId, col::text);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, col::accentDeep);
    setColour (juce::PopupMenu::highlightedTextColourId, juce::Colours::white);
    setColour (juce::TextEditor::backgroundColourId, col::well);
    setColour (juce::TextEditor::textColourId, col::text);
    setColour (juce::TextEditor::outlineColourId, col::border);
    setColour (juce::TextEditor::focusedOutlineColourId, col::accentDim);
    setColour (juce::AlertWindow::backgroundColourId, col::panel);
    setColour (juce::AlertWindow::textColourId, col::text);
    setColour (juce::AlertWindow::outlineColourId, col::border);
    setColour (juce::TextButton::buttonColourId, col::panelHi);
    setColour (juce::TextButton::textColourOffId, col::text);
    setColour (juce::TooltipWindow::backgroundColourId, col::well);
    setColour (juce::TooltipWindow::textColourId, col::text);
    setColour (juce::Label::textColourId, col::text);
}

void CwLookAndFeel::drawPopupMenuBackground (juce::Graphics& g, int w, int h)
{
    g.fillAll (col::panel);
    g.setColour (col::border);
    g.drawRect (0, 0, w, h);
}

void CwLookAndFeel::drawPopupMenuItem (juce::Graphics& g, const juce::Rectangle<int>& area, bool isSeparator,
                                       bool isActive, bool isHighlighted, bool isTicked, bool hasSubMenu,
                                       const juce::String& text, const juce::String& shortcut,
                                       const juce::Drawable* icon, const juce::Colour* textColour)
{
    if (isSeparator)
    {
        g.setColour (col::border);
        g.fillRect (area.reduced (6, 0).withHeight (1).withY (area.getCentreY()));
        return;
    }
    auto r = area.reduced (2, 0);
    if (isHighlighted && isActive)
    {
        g.setColour (col::accentDeep);
        g.fillRoundedRectangle (r.toFloat(), 3.0f);
    }
    if (isTicked)
    {
        g.setColour (col::accent);
        g.fillEllipse (r.getX() + 6.0f, r.getCentreY() - 3.0f, 6.0f, 6.0f);
    }
    g.setColour (textColour != nullptr ? *textColour : (isActive ? col::text : col::textFaint));
    g.setFont (getPopupMenuFont());
    g.drawText (text, r.withTrimmedLeft (20).withTrimmedRight (hasSubMenu ? 18 : 6), juce::Justification::centredLeft);
    if (hasSubMenu)
    {
        juce::Path p;
        const float x = (float) r.getRight() - 12.0f, y = (float) r.getCentreY();
        p.addTriangle (x, y - 4, x, y + 4, x + 5, y);
        g.fillPath (p);
    }
    if (shortcut.isNotEmpty())
    {
        g.setColour (col::textDim);
        g.drawText (shortcut, r.withTrimmedRight (8), juce::Justification::centredRight);
    }
    juce::ignoreUnused (icon);
}

void CwLookAndFeel::drawTooltip (juce::Graphics& g, const juce::String& text, int w, int h)
{
    g.fillAll (col::well);
    g.setColour (col::border);
    g.drawRect (0, 0, w, h);
    g.setColour (col::text);
    g.setFont (font (12.0f));
    g.drawText (text, 0, 0, w, h, juce::Justification::centred);
}

juce::Rectangle<int> CwLookAndFeel::getTooltipBounds (const juce::String& tipText, juce::Point<int> pos,
                                                      juce::Rectangle<int> parent)
{
    const int w = juce::GlyphArrangement::getStringWidthInt (font (12.0f), tipText) + 16, h = 22;
    return juce::Rectangle<int> (pos.x > parent.getCentreX() ? pos.x - (w + 12) : pos.x + 18,
                                 pos.y > parent.getCentreY() ? pos.y - (h + 6) : pos.y + 6, w, h)
        .constrainedWithin (parent);
}
}

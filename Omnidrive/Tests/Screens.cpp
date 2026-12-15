// Draws the plug-in's screen to PNG files without opening a window. Run: OmnidriveScreens <folder>
#include "../Source/PluginEditor.h"
#include <iostream>
int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init; juce::File dir (argc > 1 ? juce::String (argv[1]) : juce::File::getCurrentWorkingDirectory().getFullPathName()); dir.createDirectory();
    {   // the app icon: a clean wave that gets driven harder as it crosses the bands
        const int n = 1024; juce::Image im (juce::Image::RGB, n, n, true); juce::Graphics g (im);
        g.setGradientFill ({ juce::Colour (0xff2a2130), 0, 0, juce::Colour (0xff0e0c12), 0, (float) n, false }); g.fillAll();
        const juce::Colour cs[] = { juce::Colour (0xffff5f5f), juce::Colour (0xffffa03c), juce::Colour (0xffe8d44d), juce::Colour (0xff5fd98a) };
        juce::Path all; for (int x = -80; x <= n + 80; x += 4) { const float t = (float) x / n, d = 1 + 5 * t * t, s = std::sin (t * juce::MathConstants<float>::twoPi * 2.5f), y = 512 - 270 * std::tanh (d * s) / std::tanh (d); x > -80 ? all.lineTo ((float) x, y) : all.startNewSubPath ((float) x, y); }
        for (int b = 0; b < 4; ++b) { juce::Graphics::ScopedSaveState st (g); g.reduceClipRegion (b * n / 4, 0, n / 4, n); g.setColour (cs[b].withAlpha (0.10f)); g.fillRect (b * n / 4 + 5, 0, n / 4 - 10, n);
            auto f = all; f.lineTo (n + 80.0f, (float) n); f.lineTo (-80, (float) n); f.closeSubPath(); g.setGradientFill ({ cs[b].withAlpha (0.42f), 0, 240, cs[b].withAlpha (0.0f), 0, (float) n, false }); g.fillPath (f);
            for (auto w : { 120.0f, 88.0f }) { g.setColour (cs[b].withAlpha (0.13f)); g.strokePath (all, juce::PathStrokeType (w, juce::PathStrokeType::curved)); }
            g.setColour (cs[b]); g.strokePath (all, juce::PathStrokeType (58, juce::PathStrokeType::curved)); }
        auto f = dir.getChildFile ("icon.png"); f.deleteFile(); juce::FileOutputStream o (f); juce::PNGImageFormat().writeImageToStream (im, o);
    }
    OmnidriveProcessor p; p.setPlayConfigDetails (2, 2, 48000, 512); p.prepareToPlay (48000, 512);
    auto play = [&] { juce::MidiBuffer m; juce::Random r (2); double ph = 0; for (int i = 0; i < 90; ++i) { juce::AudioBuffer<float> b (2, 512); for (int s = 0; s < 512; ++s) { ph += 82.4 / 48000; const float v = 0.35f * (float) (2 * (ph - std::floor (ph)) - 1) + 0.05f * (r.nextFloat() - 0.5f); b.setSample (0, s, v); b.setSample (1, s, v); } p.processBlock (b, m); } };
    auto shot = [&] (const char* name, int w, int h, bool touch, std::function<void (OmnidriveEditor&)> f) { std::unique_ptr<OmnidriveEditor> e (static_cast<OmnidriveEditor*> (p.createEditor())); e->setSize (w, h); if (touch) e->setTouch (true); if (f) f (*e); for (int i = 0; i < 12; ++i) { play(); e->tick(); } auto im = e->createComponentSnapshot (e->getLocalBounds(), true, 2.0f); auto file = dir.getChildFile (juce::String (name) + ".png"); file.deleteFile(); juce::FileOutputStream o (file); juce::PNGImageFormat().writeImageToStream (im, o); std::cout << name << "\n"; };
    auto load = [&] (const char* n) { for (int i = 0; i < p.getNumPrograms(); ++i) if (p.getProgramName (i) == n) p.loadFactory (i); };
    { OmnidriveProcessor fresh; std::unique_ptr<juce::AudioProcessorEditor> e (fresh.createEditor()); std::cout << "opens at " << e->getWidth() << " x " << e->getHeight() << (e->getWidth() == 1180 && e->getHeight() == 780 ? " (right)\n" : " (WRONG)\n"); }
    load ("Start Here"); shot ("mac_start", 1180, 780, false, nullptr);
    load ("Four Band Chase"); shot ("mac_chase", 1180, 780, false, [] (auto& e) { e.shared.band = 2; e.shared.rebuild(); });
    shot ("mac_small", 920, 580, false, nullptr); shot ("mac_limit", 1000, 680, false, nullptr); shot ("ipad_small", 1024, 748, true, nullptr); shot ("ipad_tall", 820, 1140, true, nullptr);
    shot ("mac_types", 1180, 780, false, [] (auto& e) { e.openTypes(); }); shot ("mac_presets", 1180, 780, false, [] (auto& e) { e.openPresets(); });
    load ("Wobble Machine"); shot ("ipad", 1180, 820, true, [] (auto& e) { e.shared.band = 1; e.shared.rebuild(); });
    for (int t = 0; t < 5; ++t) { shot (("phone_wide_" + juce::String (t)).toRawUTF8(), 780, 370, true, [t] (auto& e) { e.shared.band = 1; e.showTab (t); e.shared.rebuild(); }); shot (("phone_tall_" + juce::String (t)).toRawUTF8(), 390, 750, true, [t] (auto& e) { e.shared.band = 1; e.showTab (t); e.shared.rebuild(); }); }
    shot ("phone_types", 390, 750, true, [] (auto& e) { e.openTypes(); });
    auto sheet = [&] (juce::StringArray n, int cols, const char* out)
    {
        juce::Array<juce::Image> im; for (auto& k : n) im.add (juce::ImageFileFormat::loadFrom (dir.getChildFile (k + ".png"))); const int w = im[0].getWidth() / 2 + 10, h = im[0].getHeight() / 2 + 10, rows = (n.size() + cols - 1) / cols;
        juce::Image s (juce::Image::RGB, w * cols, h * rows, true); { juce::Graphics g (s); g.fillAll (juce::Colours::grey); g.setImageResamplingQuality (juce::Graphics::highResamplingQuality); for (int i = 0; i < n.size(); ++i) g.drawImage (im[i], juce::Rectangle<float> ((float) (i % cols * w), (float) (i / cols * h), (float) w - 10, (float) h - 10)); }
        auto f = dir.getChildFile (out); f.deleteFile(); juce::FileOutputStream o (f); juce::PNGImageFormat().writeImageToStream (s, o);
    };
    sheet ({ "phone_tall_0", "phone_tall_1", "phone_tall_2", "phone_tall_3", "phone_tall_4", "phone_types" }, 3, "sheet_tall.png");
    sheet ({ "phone_wide_0", "phone_wide_1", "phone_wide_2", "phone_wide_3", "phone_wide_4" }, 2, "sheet_wide.png");
    return 0;
}

#include "GuidePage.h"

using namespace juce;

GuidePage::GuidePage()
{
    content.sections = {
        { "What is an impulse response?",
          "Every space answers a sound. Clap in a bathroom and you hear a short, bright ring; clap in a church and it blooms for seconds. "
          "An impulse response (IR) is a recording of exactly how a space answers one instant, perfectly short sound: the direct hit, "
          "every early bounce off the walls, and the long smooth tail as it fades. It's the room's sonic fingerprint." },

        { "How does that become a reverb?",
          "A convolution reverb treats every tiny sample of your guitar, vocal or drum as its own little clap, plays the room's "
          "fingerprint for each one, and adds them all up. Thousands of overlapping \"claps\" per second rebuild what that instrument would "
          "sound like if it were played in that room. That's why IR reverbs sound like real places instead of effects." },

        { "Why a clap, a balloon or a starter pistol?",
          "To fingerprint a room you need a sound that is as short and as full-range as possible, so the room's answer is all you hear.\n"
          "\xe2\x80\xa2 Hand clap: always with you, but a bit quiet and thin in the bass. Roomprint compensates with EQ or your reference clap.\n"
          "\xe2\x80\xa2 Balloon pop: louder with more low end. Pop it with a pin where the instrument would be. Great DIY choice.\n"
          "\xe2\x80\xa2 Starter pistol: the loudest and sharpest, which is why pros used it. Ear protection, and only where it's legal and safe.\n"
          "\xe2\x80\xa2 Sine sweep: the modern pro method. A speaker plays a tone gliding from 20 Hz to 20 kHz; maths then compresses the whole sweep "
          "back into one perfect impulse. It has much less noise and the fullest bass, but the IR includes your speaker's tone." },

        { "What Roomprint does with your claps",
          "1. Finds each clap in the recording and ignores the noise between them.\n"
          "2. Picks the cleanest clap (loudest above the background noise, not clipped, full tail), or averages several if you ask.\n"
          "3. Corrects the clap's own tone. With a reference clap (recorded right at the mic, where the room can't be heard), Roomprint "
          "divides the clap's sound out of the room recording. That's called deconvolution, and what's left is only the room.\n"
          "4. Finds where the tail sinks into the background hiss, gently removes that hiss, cuts and fades the end.\n"
          "5. Measures RT60, the time it takes the reverb to fall by 60 dB. A small room is about 0.3 s, a hall about 2 s, a cathedral 5 s or more.\n"
          "6. Phones record in mono, so the reverb page spreads the tail into stereo while keeping the direct sound centred." },

        { "Tips for a great capture",
          "\xe2\x80\xa2 Quiet matters most: turn off fans, AC, fridges, and wait for traffic to pass. Noise is what limits a clap capture.\n"
          "\xe2\x80\xa2 Mic where the listener is; clap where the instrument would be. 2\xe2\x80\x93" "4 m apart is a good start.\n"
          "\xe2\x80\xa2 Clap sharply with slightly cupped hands. Be consistent.\n"
          "\xe2\x80\xa2 Wait for total silence between claps. In a big space, count to five.\n"
          "\xe2\x80\xa2 Set the gain as high as you can without the meter going red.\n"
          "\xe2\x80\xa2 On iPhone/iPad, keep the device still and make sure the case isn't covering the mic. The bottom mic is used by default.\n"
          "\xe2\x80\xa2 Capture the same room from a few spots. Each one sounds different: corners are boomy, the centre is smoother." },

        { "Using Roomprint in your DAW",
          "Mac: insert Roomprint (Audio Unit) on a track, or better, on an aux/send bus with Mix at 100% so several instruments can share the room.\n"
          "iPhone/iPad: Roomprint appears as an AUv3 effect in hosts such as AUM, Logic Pro for iPad, GarageBand and Cubasis.\n"
          "The standalone app is for capturing rooms and playing an instrument live through them.\n\n"
          "Knobs: Mix (dry/wet), Pre-delay (gap before the reverb starts; adds clarity), Size (stretches the room bigger or smaller), "
          "Decay (shortens or lengthens the tail), Length (trims the IR), Low/High Cut (EQ on the reverb only), Width (stereo spread), Output. "
          "Reverse flips the IR for swelling, ghostly effects." },

        { "Exporting IRs for other apps",
          "Export IR writes a standard 24-bit WAV that any convolution reverb can load, for example Logic Pro's Space Designer, "
          "Ableton Live's Hybrid Reverb or REAPER's ReaVerb. On the Reverb page you can export it as you hear it (with Size/Decay/Length) "
          "or the original. On iPhone/iPad the file goes wherever you choose in the Files app." },

        { "Words you'll see",
          "RT60: reverb time, seconds to fade by 60 dB.   Pre-delay: delay before the reverb.   Dry/Wet: original vs. reverb signal.   "
          "Signal-to-noise (the Quality rating): how far the clap stands above the background noise. Over 40 dB is good and over 55 dB is excellent.   "
          "Early reflections: the first few distinct bounces that tell your ear how big the room is." }
    };

    viewport.setViewedComponent (&content, false);
    viewport.setScrollBarsShown (true, false);
    addAndMakeVisible (viewport);
}

int GuidePage::Content::layout (int width)
{
    blocks.clear();
    float y = 8.0f;
    const float w = (float) width - 24.0f;
    for (auto& raw : sections)
    {
        const String heading = String::fromUTF8 (raw.heading), bodyText = String::fromUTF8 (raw.text);
        AttributedString head;
        head.append (heading, rpui::font (18.0f, true), rpui::Colours::accent);
        TextLayout hl; hl.createLayout (head, w);
        blocks.push_back ({ { 12.0f, y, w, hl.getHeight() }, hl });
        y += hl.getHeight() + 6.0f;

        AttributedString text;
        text.setLineSpacing (3.0f);
        text.append (bodyText, rpui::font (15.0f), rpui::Colours::text);
        TextLayout tl; tl.createLayout (text, w);
        blocks.push_back ({ { 12.0f, y, w, tl.getHeight() }, tl });
        y += tl.getHeight() + 22.0f;
    }
    return (int) y;
}

void GuidePage::Content::paint (Graphics& g)
{
    for (auto& [r, tl] : blocks) tl.draw (g, r);
}

void GuidePage::paint (Graphics& g) { g.fillAll (rpui::Colours::bg); }

void GuidePage::resized()
{
    auto r = getLocalBounds().reduced (12, 8);
    viewport.setBounds (r);
    const int w = jmin (820, r.getWidth() - viewport.getScrollBarThickness());
    content.setSize (w, content.layout (w));
}

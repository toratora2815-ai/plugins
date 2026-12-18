#import <AppKit/AppKit.h>   // JuceHeader より先に（Point・Component の名前がぶつかるため）
#include "HostWindow.h"

static NSWindow* hostWindowOf (juce::Component& c)
{
    auto* peer = c.getPeer();
    if (peer == nullptr) return nil;
    auto* v = (NSView*) peer->getNativeHandle();
    return v != nil ? [v window] : nil;
}

gr::HostFit gr::hostFit (juce::Component& c)
{
    HostFit f;
    NSWindow* w = hostWindowOf (c);
    if (w == nil || c.getWidth() <= 0 || c.getHeight() <= 0) return f;
    NSScreen* s = [w screen] != nil ? [w screen] : [NSScreen mainScreen];
    if (s == nil) return f;
    const NSRect vis = [s visibleFrame], fr = [w frame];
    // 窓の大きさ − エディターの大きさ = 窓枠・タイトル・Logic の上の欄（プリセット・比較など）
    const double chromeW = fr.size.width - c.getWidth(), chromeH = fr.size.height - c.getHeight();
    if (chromeW < 0 || chromeH < 0 || chromeH > 400) return f;   // まだ窓とずれている
    f.maxW = (int) std::floor (vis.size.width - chromeW);
    f.maxH = (int) std::floor (vis.size.height - chromeH);
    f.ok = f.maxW > 200 && f.maxH > 200;
    return f;
}

bool gr::hostWindowTopLeft (juce::Component& c, double& x, double& y)
{
    NSWindow* w = hostWindowOf (c);
    if (w == nil) return false;
    const NSRect fr = [w frame];
    x = fr.origin.x; y = fr.origin.y + fr.size.height;
    return true;
}

void gr::setHostWindowTopLeft (juce::Component& c, double x, double y)
{
    if (NSWindow* w = hostWindowOf (c)) [w setFrameTopLeftPoint: NSMakePoint (x, y)];
}

void gr::moveHostWindowToScreenTopLeft (juce::Component& c)
{
    NSWindow* w = hostWindowOf (c);
    if (w == nil) return;
    NSScreen* s = [w screen] != nil ? [w screen] : [NSScreen mainScreen];
    if (s == nil) return;
    const NSRect vis = [s visibleFrame];
    [w setFrameTopLeftPoint: NSMakePoint (vis.origin.x, vis.origin.y + vis.size.height)];
}

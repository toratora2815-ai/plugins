#import <AppKit/AppKit.h>   // JuceHeader より先に（Point・Component の名前がぶつかるため）
#include "HostWindow.h"

static NSWindow* hostWindowOf (juce::Component& c)
{
    auto* peer = c.getPeer();
    if (peer == nullptr) return nil;
    auto* v = (NSView*) peer->getNativeHandle();
    return v != nil ? [v window] : nil;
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

juce::StringArray gr::screenNames()
{
    juce::StringArray out;
    for (NSScreen* s in [NSScreen screens])
    {
        NSString* n = nil;
        if (@available (macOS 10.15, *)) n = [s localizedName];
        out.add (n != nil ? juce::String::fromUTF8 ([n UTF8String]) : juce::String ("Screen ") + juce::String (out.size() + 1));
    }
    return out;
}

void gr::moveHostWindowToScreen (juce::Component& c, int n)
{
    NSWindow* w = hostWindowOf (c);
    NSArray<NSScreen*>* all = [NSScreen screens];
    if (w == nil || n < 0 || n >= (int) [all count]) return;
    const NSRect vis = [[all objectAtIndex: (NSUInteger) n] visibleFrame];
    [w setFrameTopLeftPoint: NSMakePoint (vis.origin.x, vis.origin.y + vis.size.height)];
}

int gr::hostScreenIndex (juce::Component& c)
{
    NSWindow* w = hostWindowOf (c);
    if (w == nil || [w screen] == nil) return -1;
    return (int) [[NSScreen screens] indexOfObject: [w screen]];
}

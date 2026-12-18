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

static juce::NSViewComponent* findNSViewComponent (juce::Component& c)
{
    if (auto* n = dynamic_cast<juce::NSViewComponent*> (&c)) return n;
    for (auto* ch : c.getChildren())
        if (auto* n = findNSViewComponent (*ch)) return n;
    return nullptr;
}

bool gr::pluginViewFollows (juce::Component& hosted, juce::Point<int>& inner)
{
    auto* nvc = findNSViewComponent (hosted);
    if (nvc == nullptr) return true;
    auto* v = (NSView*) nvc->getView();
    if (v == nil) return true;
    NSArray<NSView*>* subs = [v subviews];
    if ([subs count] != 1) return true;   // 中身が 1 枚の時だけ見る（JUCE で作ったプラグインはこの形）
    const NSRect vf = [v frame], sf = [[subs objectAtIndex: 0] frame];
    if (std::abs (sf.origin.x) > 1 || std::abs (sf.origin.y) > 1) return true;
    if (std::abs (sf.size.width - vf.size.width) <= 2 && std::abs (sf.size.height - vf.size.height) <= 2) return true;
    inner = { (int) sf.size.width, (int) sf.size.height };
    return false;
}

@interface GodRackClipView_1 : NSView
@end
@implementation GodRackClipView_1
- (BOOL) isFlipped { return YES; }
- (NSView*) hitTest: (NSPoint) p
{
    NSView* v = [super hitTest: p];
    return v == self ? nil : v;   // 何もない所のクリックは下の God Rack へ
}
@end

void* gr::clipCreate()
{
    GodRackClipView_1* v = [[GodRackClipView_1 alloc] initWithFrame: NSMakeRect (0, 0, 1, 1)];
    if ([v respondsToSelector: @selector (setClipsToBounds:)])
        [v setValue: @YES forKey: @"clipsToBounds"];   // macOS 14 から既定で切り抜かないので
    return (void*) v;
}

void gr::clipDestroy (void* c)
{
    auto* v = (NSView*) c;
    if (v == nil) return;
    [v removeFromSuperview];
    [v release];
}

void gr::clipUpdate (void* c, juce::Component& any, juce::Rectangle<int> r, juce::Component* hosted)
{
    auto* clip = (NSView*) c;
    auto* peer = any.getPeer();
    if (clip == nil || peer == nullptr) return;
    auto* peerView = (NSView*) peer->getNativeHandle();
    if ([clip superview] != peerView) [peerView addSubview: clip];
    r = r.withWidth (juce::jmax (0, r.getWidth())).withHeight (juce::jmax (0, r.getHeight()));
    [clip setFrame: NSMakeRect (r.getX(), r.getY(), r.getWidth(), r.getHeight())];
    [clip setBoundsOrigin: NSMakePoint (r.getX(), r.getY())];   // 中の座標 = 画面全体の座標
    [clip setHidden: r.isEmpty()];
    if (hosted != nullptr)
        if (auto* nvc = findNSViewComponent (*hosted))
            if (auto* v = (NSView*) nvc->getView(); v != nil && [v superview] != clip && [v superview] != nil)
                [clip addSubview: v];
}

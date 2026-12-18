// God Rack が入っている Logic のプラグインの窓（NSWindow）を見るための小さな道具
#pragma once
#include <JuceHeader.h>

namespace gr
{
// 今の画面（メニューバーと Dock を除く）に、窓の枠・Logic の上の欄ごと収まる「エディターの最大の大きさ」
struct HostFit { bool ok = false; int maxW = 0, maxH = 0; };
HostFit hostFit (juce::Component& editor);

// 窓の左上の位置（Mac の画面の座標）。取れなければ false
bool hostWindowTopLeft (juce::Component& editor, double& x, double& y);
void setHostWindowTopLeft (juce::Component& editor, double x, double y);
// 窓の左上を、今の画面の使える所の左上へ
void moveHostWindowToScreenTopLeft (juce::Component& editor);
}

// God Rack が入っている Logic のプラグインの窓（NSWindow）を見るための小さな道具
#pragma once
#include <JuceHeader.h>

namespace gr
{

// 窓の左上の位置（Mac の画面の座標）。取れなければ false
bool hostWindowTopLeft (juce::Component& editor, double& x, double& y);
void setHostWindowTopLeft (juce::Component& editor, double x, double y);
// 窓の左上を、今の画面の使える所の左上へ
void moveHostWindowToScreenTopLeft (juce::Component& editor);
}

namespace gr
{
// つながっている画面（MacBook の画面・Sidecar の iPad など）の名前
juce::StringArray screenNames();
// 窓を n 番目の画面の左上へ
void moveHostWindowToScreen (juce::Component& editor, int n);
// 窓が今いる画面の番号（分からなければ -1）
int hostScreenIndex (juce::Component& editor);
}

namespace gr
{
// 中のプラグインの画面が、外から頼んだ大きさについてきたか。
// ついてこない（中身が元の大きさのまま＝はみ出しが切れる）なら false と、中身の本当の大きさ
bool pluginViewFollows (juce::Component& hostedEditor, juce::Point<int>& innerSize);
}

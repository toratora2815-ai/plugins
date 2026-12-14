// この Mac に入っている AU エフェクトの一覧（JUCE を使わず AudioToolbox から直接。読み込みはしないので一瞬で終わる）
#pragma once
#include <string>
#include <vector>

namespace gr
{
struct AuEntry
{
    std::string name, manufacturer;
    std::string identifier;   // JUCE の PluginDescription::fileOrIdentifier と同じ形 "AudioUnit:Effects/aufx,xxxx,yyyy"
    bool isMusicEffect = false;
    std::vector<std::string> tags;   // Logic のプラグインマネージャで付けたカテゴリ（「プラグインお気に入り」など）
};

// selfSubType / selfManu = 自分自身（入れ子にしない）
std::vector<AuEntry> listAuEffects (const char* selfSubType, const char* selfManu);

// Logic のカテゴリ（~/Music/Audio Music Apps/Databases/Tags/<種類>-<コード>-<メーカー>.tagset）を読んで tags に入れる。
// 戻り値 = 使われているカテゴリ名を Logic の並び順で
std::vector<std::string> readLogicTags (std::vector<AuEntry>& list);
}

#include "AuList.h"
#include <AudioToolbox/AudioToolbox.h>
#include <algorithm>
#include <CoreFoundation/CoreFoundation.h>
#include <cstdlib>
#include <map>
#include <set>

namespace
{
    std::string osTypeToString (OSType t)
    {
        char c[5] = { (char) (t >> 24), (char) (t >> 16), (char) (t >> 8), (char) t, 0 };
        return c;
    }
    OSType stringToOSType (const char* s)
    {
        OSType t = 0;
        for (int i = 0; i < 4; ++i) t = (t << 8) | (OSType) (unsigned char) (s[i] ? s[i] : ' ');
        return t;
    }
    std::string cfToStd (CFStringRef s)
    {
        if (s == nullptr) return {};
        char buf[512] = {};
        if (CFStringGetCString (s, buf, sizeof (buf), kCFStringEncodingUTF8)) return buf;
        return {};
    }
}

std::vector<gr::AuEntry> gr::listAuEffects (const char* selfSubType, const char* selfManu)
{
    std::vector<AuEntry> out;
    const OSType selfSub = stringToOSType (selfSubType), selfM = stringToOSType (selfManu);

    for (OSType type : { (OSType) kAudioUnitType_Effect, (OSType) kAudioUnitType_MusicEffect })
    {
        AudioComponentDescription want {};
        want.componentType = type;
        AudioComponent comp = nullptr;
        while ((comp = AudioComponentFindNext (comp, &want)) != nullptr)
        {
            AudioComponentDescription d {};
            if (AudioComponentGetDescription (comp, &d) != noErr) continue;
            if (d.componentSubType == selfSub && d.componentManufacturer == selfM) continue;

            AuEntry e;
            CFStringRef cf = nullptr;
            if (AudioComponentCopyName (comp, &cf) == noErr && cf != nullptr)
            {
                const std::string full = cfToStd (cf);
                CFRelease (cf);
                const auto colon = full.find (':');
                if (colon != std::string::npos)
                {
                    e.manufacturer = full.substr (0, colon);
                    e.name = full.substr (colon + 1);
                    while (! e.name.empty() && e.name.front() == ' ') e.name.erase (e.name.begin());
                }
                else e.name = full;
            }
            if (e.name.empty()) e.name = osTypeToString (d.componentSubType);
            if (e.manufacturer.empty()) e.manufacturer = osTypeToString (d.componentManufacturer);

            e.isMusicEffect = type == kAudioUnitType_MusicEffect;
            e.identifier = "AudioUnit:Effects/" + osTypeToString (d.componentType) + "," + osTypeToString (d.componentSubType)
                         + "," + osTypeToString (d.componentManufacturer);
            out.push_back (std::move (e));
        }
    }

    std::sort (out.begin(), out.end(), [] (const AuEntry& a, const AuEntry& b)
    {
        if (a.manufacturer != b.manufacturer) return a.manufacturer < b.manufacturer;
        return a.name < b.name;
    });
    return out;
}

namespace
{
    CFPropertyListRef readPlist (const std::string& path)
    {
        CFURLRef url = CFURLCreateFromFileSystemRepresentation (nullptr, (const UInt8*) path.c_str(), (CFIndex) path.size(), false);
        if (url == nullptr) return nullptr;
        CFPropertyListRef pl = nullptr;
        CFReadStreamRef st = CFReadStreamCreateWithFile (nullptr, url);
        if (st != nullptr && CFReadStreamOpen (st))
        {
            pl = CFPropertyListCreateWithStream (nullptr, st, 0, kCFPropertyListImmutable, nullptr, nullptr);
            CFReadStreamClose (st);
        }
        if (st != nullptr) CFRelease (st);
        CFRelease (url);
        return pl;
    }
    std::string hex8 (OSType t)
    {
        char b[9];
        std::snprintf (b, sizeof (b), "%08x", (unsigned) t);
        return b;
    }
}

std::vector<std::string> gr::readLogicTags (std::vector<AuEntry>& list)
{
    const char* home = std::getenv ("HOME");
    if (home == nullptr) return {};
    const std::string dir = std::string (home) + "/Music/Audio Music Apps/Databases/Tags/";
    std::set<std::string> used;

    for (auto& e : list)
    {
        e.tags.clear();
        // identifier = "AudioUnit:Effects/aufx,xxxx,yyyy"
        const auto slash = e.identifier.find ('/');
        if (slash == std::string::npos || e.identifier.size() < slash + 15) continue;
        const std::string ty = e.identifier.substr (slash + 1, 4), su = e.identifier.substr (slash + 6, 4), ma = e.identifier.substr (slash + 11, 4);
        const std::string path = dir + hex8 (stringToOSType (ty.c_str())) + "-" + hex8 (stringToOSType (su.c_str())) + "-" + hex8 (stringToOSType (ma.c_str())) + ".tagset";
        CFPropertyListRef pl = readPlist (path);
        if (pl == nullptr) continue;
        if (CFGetTypeID (pl) == CFDictionaryGetTypeID())
        {
            auto tags = (CFDictionaryRef) CFDictionaryGetValue ((CFDictionaryRef) pl, CFSTR ("tags"));
            if (tags != nullptr && CFGetTypeID (tags) == CFDictionaryGetTypeID())
            {
                const CFIndex n = CFDictionaryGetCount (tags);
                std::vector<const void*> keys ((size_t) n), vals ((size_t) n);
                CFDictionaryGetKeysAndValues (tags, keys.data(), vals.data());
                for (CFIndex i = 0; i < n; ++i)
                {
                    if (CFGetTypeID (keys[(size_t) i]) != CFStringGetTypeID() || CFGetTypeID (vals[(size_t) i]) != CFStringGetTypeID()) continue;
                    if (CFStringCompare ((CFStringRef) vals[(size_t) i], CFSTR ("user"), 0) != kCFCompareEqualTo) continue;   // "default" / "deleted" は使わない
                    std::string name = cfToStd ((CFStringRef) keys[(size_t) i]);
                    while (! name.empty() && name.front() == ' ') name.erase (name.begin());
                    if (name.empty()) continue;
                    e.tags.push_back (name);
                    used.insert (name);
                }
            }
        }
        CFRelease (pl);
    }

    // 並び順は Logic と同じ（MusicApps.properties の sorting）。載っていないものは後ろに
    std::vector<std::string> order;
    if (CFPropertyListRef pl = readPlist (dir + "MusicApps.properties"))
    {
        if (CFGetTypeID (pl) == CFDictionaryGetTypeID())
            if (auto arr = (CFArrayRef) CFDictionaryGetValue ((CFDictionaryRef) pl, CFSTR ("sorting")); arr != nullptr && CFGetTypeID (arr) == CFArrayGetTypeID())
                for (CFIndex i = 0; i < CFArrayGetCount (arr); ++i)
                    if (auto v = CFArrayGetValueAtIndex (arr, i); v != nullptr && CFGetTypeID (v) == CFStringGetTypeID())
                    {
                        std::string name = cfToStd ((CFStringRef) v);
                        while (! name.empty() && name.front() == ' ') name.erase (name.begin());
                        if (used.count (name) != 0 && std::find (order.begin(), order.end(), name) == order.end()) order.push_back (name);
                    }
        CFRelease (pl);
    }
    for (auto& u : used) if (std::find (order.begin(), order.end(), u) == order.end()) order.push_back (u);
    return order;
}

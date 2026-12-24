#include "Converter.h"
#include "PluginProcessor.h"
#include <algorithm>
#include <cstring>
#include <map>
#include <set>

namespace ins
{
namespace
{
constexpr size_t kMaxBlob = 32u * 1024u * 1024u;
constexpr size_t kMaxHarvest = 20000;

// =============================================================================
//  Small helpers
// =============================================================================
struct Param
{
    juce::StringArray path;      // context elements, outermost first, e.g. { "Compressor", "Threshold" }
    double value = 0.0;
    juce::String unit;           // "db", "ms", "s", "hz", "khz", "%" or empty
    int order = 0;               // position in the file
    juce::String display() const { return path.joinIntoString (" / "); }
};

bool texty (unsigned char c) { return c == 9 || c == 10 || c == 13 || (c >= 32 && c < 127) || c >= 0x80; }

juce::int64 fingerprint (const char* b, size_t n)
{
    juce::uint64 h = 1469598103934665603ull;
    for (size_t i = 0; i < n; ++i) { h ^= (unsigned char) b[i]; h *= 1099511628211ull; }
    return (juce::int64) (h ^ (juce::uint64) n);
}

juce::uint32 be32 (const unsigned char* p) { return ((juce::uint32) p[0] << 24) | ((juce::uint32) p[1] << 16) | ((juce::uint32) p[2] << 8) | p[3]; }
juce::uint32 le32 (const unsigned char* p) { return ((juce::uint32) p[3] << 24) | ((juce::uint32) p[2] << 16) | ((juce::uint32) p[1] << 8) | p[0]; }
juce::uint64 le64 (const unsigned char* p) { return (juce::uint64) le32 (p) | ((juce::uint64) le32 (p + 4) << 32); }

juce::String ascii4 (const unsigned char* p)
{
    juce::String s;
    for (int i = 0; i < 4; ++i) s += (p[i] >= 32 && p[i] < 127) ? juce::String::charToString ((juce::juce_wchar) p[i]) : juce::String ("?");
    return s;
}

// "EQBand2_GainDb" -> { "eq", "band", "2", "gain", "db" }
juce::StringArray splitTokens (juce::String s)
{
    s = s.replace ("pre-delay", "predelay", true).replace ("pre_delay", "predelay", true).replace ("pre delay", "predelay", true)
         .replace ("de-ess", "deess", true).replace ("de_ess", "deess", true).replace ("de ess", "deess", true)
         .replace ("make-up", "makeup", true).replace ("make up", "makeup", true).replace ("make_up", "makeup", true);

    juce::StringArray out;
    juce::String cur;
    auto flush = [&] { if (cur.isNotEmpty()) out.add (cur.toLowerCase()); cur = {}; };

    const int n = s.length();
    for (int i = 0; i < n; ++i)
    {
        const auto c = s[i];
        if (! juce::CharacterFunctions::isLetterOrDigit (c)) { flush(); continue; }
        if (cur.isNotEmpty())
        {
            const auto p = cur[cur.length() - 1];
            const bool lowerToUpper = juce::CharacterFunctions::isLowerCase (p) && juce::CharacterFunctions::isUpperCase (c);
            const bool acronymEnd = juce::CharacterFunctions::isUpperCase (p) && juce::CharacterFunctions::isUpperCase (c)
                                    && i + 1 < n && juce::CharacterFunctions::isLowerCase (s[i + 1]);
            const bool digitChange = juce::CharacterFunctions::isDigit (p) != juce::CharacterFunctions::isDigit (c);
            if (lowerToUpper || acronymEnd || digitChange) flush();
        }
        cur += juce::String::charToString (c);
    }
    flush();
    return out;
}

bool isNumberToken (const juce::String& t) { return t.isNotEmpty() && t.containsOnly ("0123456789"); }

// "-18.5", "250 ms", "true" ...
bool parseNumber (const juce::String& textIn, double& v, juce::String& unit)
{
    auto t = textIn.trim();
    unit = {};
    if (t.isEmpty() || t.length() > 40) return false;
    if (t.equalsIgnoreCase ("true") || t.equalsIgnoreCase ("on"))   { v = 1.0; return true; }
    if (t.equalsIgnoreCase ("false") || t.equalsIgnoreCase ("off")) { v = 0.0; return true; }

    const int n = t.length();
    int i = 0;
    if (t[i] == '-' || t[i] == '+') ++i;
    bool dot = false;
    int digits = 0;
    while (i < n && (juce::CharacterFunctions::isDigit (t[i]) || (t[i] == '.' && ! dot)))
    {
        if (t[i] == '.') dot = true; else ++digits;
        ++i;
    }
    if (digits == 0) return false;
    if (i + 1 < n && (t[i] == 'e' || t[i] == 'E')
        && (juce::CharacterFunctions::isDigit (t[i + 1])
            || ((t[i + 1] == '-' || t[i + 1] == '+') && i + 2 < n && juce::CharacterFunctions::isDigit (t[i + 2]))))
    {
        i += 2;
        while (i < n && juce::CharacterFunctions::isDigit (t[i])) ++i;
    }

    v = t.substring (0, i).getDoubleValue();
    if (! std::isfinite (v)) return false;

    const auto rest = t.substring (i).trim().toLowerCase();
    if (rest.isEmpty()) return true;
    if (rest == "db" || rest == "ms" || rest == "s" || rest == "hz" || rest == "khz" || rest == "%") { unit = rest; return true; }
    if (rest == "sec" || rest == "secs") { unit = "s"; return true; }
    return false;
}

std::unique_ptr<juce::MemoryBlock> decodeBase64 (const char* s, size_t n)
{
    auto val = [] (char c) -> int
    {
        if (c >= 'A' && c <= 'Z') return c - 'A';
        if (c >= 'a' && c <= 'z') return c - 'a' + 26;
        if (c >= '0' && c <= '9') return c - '0' + 52;
        if (c == '+') return 62;
        if (c == '/') return 63;
        return -1;
    };
    auto out = std::make_unique<juce::MemoryBlock>();
    juce::MemoryOutputStream os (*out, false);
    juce::uint32 acc = 0;
    int bits = 0;
    for (size_t i = 0; i < n; ++i)
    {
        if (s[i] == '=') break;
        const int v = val (s[i]);
        if (v < 0) return nullptr;
        acc = (acc << 6) | (juce::uint32) v;
        bits += 6;
        if (bits >= 8) { bits -= 8; os.writeByte ((char) ((acc >> bits) & 0xff)); }
    }
    os.flush();
    return out->getSize() >= 16 ? std::move (out) : nullptr;
}

bool inflateAt (const char* b, size_t n, size_t off, bool zlibFormat, juce::MemoryBlock& out)
{
    juce::MemoryInputStream in (b + off, n - off, false);
    juce::GZIPDecompressorInputStream gz (&in, false, zlibFormat ? juce::GZIPDecompressorInputStream::zlibFormat
                                                                 : juce::GZIPDecompressorInputStream::gzipFormat);
    out.reset();
    juce::MemoryOutputStream os (out, false);
    char buf[16384];
    size_t total = 0;
    for (;;)
    {
        const int got = gz.read (buf, (int) sizeof (buf));
        if (got <= 0) break;
        os.write (buf, (size_t) got);
        total += (size_t) got;
        if (total > kMaxBlob) break;
    }
    os.flush();
    return out.getSize() >= 16;
}

// =============================================================================
//  Harvester: finds every NAMED number in the file, wherever it hides.
// =============================================================================
class Harvester
{
public:
    std::vector<Param> params;
    juce::StringArray hints, signatures, notes;
    int unnamedParams = 0;          // parameter lists without names (FXP programs)
    int textBlobs = 0;

    void scan (const char* b, size_t n, int depth)
    {
        if (b == nullptr || n < 8 || depth > 3 || n > kMaxBlob || params.size() > kMaxHarvest) return;
        if (! done.insert (fingerprint (b, n)).second) return;

        scanContainers (b, n, depth);
        scanText (b, n, depth);
        scanBinaryXml (b, n);
        scanCompressed (b, n, depth);
        scanBase64 (b, n, depth);
    }

private:
    std::set<juce::int64> done;
    int order = 0;

    // ---- adding values ---------------------------------------------------------------
    void add (const juce::StringArray& path, double v, const juce::String& unit)
    {
        if (params.size() >= kMaxHarvest || path.isEmpty() || ! std::isfinite (v)) return;
        Param p;
        p.path = path; p.value = v; p.unit = unit; p.order = order++;
        params.push_back (std::move (p));
    }

    static bool isGenericTag (const juce::String& t)
    {
        static const char* generic[] = { "param", "parameter", "parameters", "params", "value", "values", "item", "items", "preset",
                                         "presets", "state", "settings", "setting", "data", "root", "program", "programs", "entry", "node" };
        for (auto* g : generic) if (t.equalsIgnoreCase (g)) return true;
        return false;
    }

    // ---- XML ---------------------------------------------------------------------------
    static juce::String firstAttr (const juce::XmlElement& e, std::initializer_list<const char*> names)
    {
        for (auto* n : names)
            if (e.hasAttribute (n)) return e.getStringAttribute (n);
        return {};
    }

    void harvestXml (const juce::XmlElement& e, juce::StringArray ctx, int depth)
    {
        if (depth > 40 || params.size() >= kMaxHarvest) return;

        const auto tag = e.getTagName();
        const auto nameAttr = firstAttr (e, { "id", "name", "paramID", "paramId", "param", "key", "Name", "ID", "Id", "identifier" });
        const auto valAttr  = firstAttr (e, { "value", "val", "v", "Value", "current" });

        double v = 0; juce::String unit;
        bool namedParam = false;
        if (nameAttr.isNotEmpty() && valAttr.isNotEmpty() && parseNumber (valAttr, v, unit))
        {
            auto path = ctx;
            path.add (nameAttr);
            add (path, v, unit);
            namedParam = true;
        }

        if (! namedParam)
        {
            // each numeric attribute is a setting named after the element and the attribute
            for (int i = 0; i < e.getNumAttributes(); ++i)
            {
                const auto an = e.getAttributeName (i);
                if (parseNumber (e.getAttributeValue (i), v, unit))
                {
                    auto path = ctx;
                    if (! isGenericTag (tag)) path.add (tag);
                    path.add (an);
                    add (path, v, unit);
                }
            }
            if (e.getNumChildElements() == 0 && parseNumber (e.getAllSubText(), v, unit))
            {
                auto path = ctx;
                path.add (tag);
                add (path, v, unit);
            }
        }

        // context for the children: this element's tag plus a descriptive attribute ("type", "name" ...)
        auto childCtx = ctx;
        if (! isGenericTag (tag)) childCtx.add (tag);
        if (! namedParam)
            for (auto* key : { "type", "name", "effect", "module", "plugin", "Name", "Type", "label" })
            {
                const auto s = e.getStringAttribute (key);
                if (s.isNotEmpty() && ! parseNumber (s, v, unit) && s.length() < 48) { childCtx.add (s); break; }
            }

        if (depth == 0)
            for (auto* key : { "pluginName", "plugin", "PluginName", "productName", "plugin_name" })
                if (e.getStringAttribute (key).isNotEmpty()) hints.addIfNotAlreadyThere (e.getStringAttribute (key));

        for (auto* c : e.getChildIterator())
            harvestXml (*c, childCtx, depth + 1);
    }

    // ---- JSON ----------------------------------------------------------------------------
    void harvestVar (const juce::var& v, juce::StringArray ctx, int depth)
    {
        if (depth > 40 || params.size() >= kMaxHarvest) return;

        if (auto* o = v.getDynamicObject())
        {
            juce::String nameVal, valueText;
            for (auto& kv : o->getProperties())
            {
                const auto k = kv.name.toString();
                if (kv.value.isString() || kv.value.isInt() || kv.value.isInt64() || kv.value.isDouble() || kv.value.isBool())
                {
                    if (nameVal.isEmpty() && (k == "id" || k == "name" || k == "param" || k == "paramID" || k == "key" || k == "identifier")
                        && kv.value.isString())
                        nameVal = kv.value.toString();
                    if (valueText.isEmpty() && (k == "value" || k == "val" || k == "v" || k == "current"))
                        valueText = kv.value.toString();
                }
            }
            double num; juce::String unit;
            if (nameVal.isNotEmpty() && valueText.isNotEmpty() && parseNumber (valueText, num, unit))
            {
                auto path = ctx; path.add (nameVal);
                add (path, num, unit);
                return;
            }

            auto childCtx = ctx;
            for (auto key : { "type", "name", "effect", "module" })
            {
                const auto s = o->getProperty (key).toString();
                if (o->hasProperty (key) && s.isNotEmpty() && ! parseNumber (s, num, unit) && s.length() < 48) { childCtx.add (s); break; }
            }

            for (auto& kv : o->getProperties())
            {
                const auto k = kv.name.toString();
                if (kv.value.isObject() || kv.value.isArray())
                {
                    auto c = childCtx; if (! isGenericTag (k)) c.add (k);
                    harvestVar (kv.value, c, depth + 1);
                }
                else if (parseNumber (kv.value.toString(), num, unit) && ! kv.value.toString().isEmpty())
                {
                    auto path = childCtx; path.add (k);
                    add (path, num, unit);
                }
            }
        }
        else if (auto* arr = v.getArray())
        {
            int i = 0;
            for (auto& item : *arr)
            {
                ++i;
                auto c = ctx;
                if (c.size() > 0) c.set (c.size() - 1, c[c.size() - 1] + juce::String (i));   // "bands" -> "bands2"
                harvestVar (item, c, depth + 1);
            }
        }
    }

    // ---- "name = value" lines ----------------------------------------------------------------
    void harvestKeyValues (const juce::String& text)
    {
        int hits = 0;
        std::vector<std::pair<juce::String, std::pair<double, juce::String>>> found;
        for (auto line : juce::StringArray::fromLines (text))
        {
            line = line.trim();
            int sep = line.indexOfChar ('=');
            if (sep < 0) sep = line.indexOfChar (':');
            if (sep <= 0 || sep > 60) continue;
            double v; juce::String unit;
            if (parseNumber (line.substring (sep + 1), v, unit))
            {
                found.push_back ({ line.substring (0, sep).trim(), { v, unit } });
                ++hits;
            }
        }
        if (hits < 3) return;
        for (auto& f : found) add (juce::StringArray (f.first), f.second.first, f.second.second);
    }

    // ---- text runs -----------------------------------------------------------------------------
    void scanText (const char* b, size_t n, int depth)
    {
        // UTF-16: every other byte is zero
        if (n >= 64)
        {
            size_t zeroEven = 0, zeroOdd = 0;
            const size_t probe = std::min<size_t> (n, 4096);
            for (size_t i = 0; i < probe; ++i)
                if (b[i] == 0) { if (i & 1) ++zeroOdd; else ++zeroEven; }
            const bool le  = zeroOdd  > probe * 35 / 100 / 1 && zeroEven < probe / 20;
            const bool le1 = zeroEven > probe * 35 / 100 / 1 && zeroOdd  < probe / 20;
            if (le || le1)
            {
                const size_t start = le ? 0 : 1;
                std::vector<juce::uint16> units;
                for (size_t i = start; i + 1 < n; i += 2) units.push_back ((juce::uint16) ((unsigned char) b[i] | ((unsigned char) b[i + 1] << 8)));
                juce::String s;
                for (auto u : units)
                {
                    if (u == 0) continue;
                    const bool ok = u == 9 || u == 10 || u == 13 || (u >= 32 && u < 0xd800) || u >= 0xe000;
                    s += juce::String::charToString (ok ? (juce::juce_wchar) u : (juce::juce_wchar) ' ');
                }
                const auto utf8 = s.toStdString();
                signatures.add ("UTF-16 text (" + juce::String ((int) utf8.size()) + " chars)");
                scan (utf8.data(), utf8.size(), depth + 1);
            }
        }

        size_t i = 0;
        while (i < n)
        {
            if (! texty ((unsigned char) b[i])) { ++i; continue; }
            size_t j = i;
            while (j < n && texty ((unsigned char) b[j])) ++j;
            if (j - i >= 24) textRun (b + i, j - i);
            i = j;
        }
    }

    void textRun (const char* b, size_t n)
    {
        const auto text = safeUtf8String (b, n);

        const int lt = text.indexOfChar ('<');
        if (lt >= 0)
            if (auto xml = juce::XmlDocument::parse (text.substring (lt)))
            {
                ++textBlobs;
                signatures.add ("XML <" + xml->getTagName() + ">");
                harvestXml (*xml, {}, 0);
                return;
            }

        for (auto open : { '{', '[' })
        {
            const int p = text.indexOfChar (open);
            if (p < 0) continue;
            juce::var v;
            auto body = text.substring (p);
            if (juce::JSON::parse (body, v).failed())
            {
                const int last = std::max (body.lastIndexOfChar ('}'), body.lastIndexOfChar (']'));
                if (last <= 0 || juce::JSON::parse (body.substring (0, last + 1), v).failed()) continue;
            }
            if (v.isObject() || v.isArray())
            {
                ++textBlobs;
                signatures.add ("JSON");
                harvestVar (v, {}, 0);
                return;
            }
        }

        const auto before = params.size();
        harvestKeyValues (text);
        if (params.size() > before) { ++textBlobs; signatures.add ("name = value text"); }
    }

    // ---- JUCE binary XML ("VC2!") ------------------------------------------------------------------
    void scanBinaryXml (const char* b, size_t n)
    {
        for (size_t off = 0; off + 8 < n; ++off)
            if (b[off] == 'V' && b[off + 1] == 'C' && b[off + 2] == '2' && b[off + 3] == '!')
                if (auto xml = juce::AudioProcessor::getXmlFromBinary (b + off, (int) std::min<size_t> (n - off, 0x7fffffff)))
                {
                    signatures.add ("JUCE binary XML <" + xml->getTagName() + "> at offset " + juce::String ((juce::int64) off));
                    harvestXml (*xml, {}, 0);
                }
    }

    // ---- gzip / zlib -----------------------------------------------------------------------------------
    void scanCompressed (const char* b, size_t n, int depth)
    {
        int attempts = 0;
        for (size_t i = 0; i + 8 < n && attempts < 96; ++i)
        {
            const auto c0 = (unsigned char) b[i], c1 = (unsigned char) b[i + 1];
            bool gz = c0 == 0x1f && c1 == 0x8b && (unsigned char) b[i + 2] == 8;
            bool zl = c0 == 0x78 && (c1 == 0x01 || c1 == 0x5e || c1 == 0x9c || c1 == 0xda);
            if (! gz && ! zl) continue;
            ++attempts;
            juce::MemoryBlock out;
            if (inflateAt (b, n, i, zl, out))
            {
                signatures.add (juce::String (gz ? "gzip" : "zlib") + " stream at offset " + juce::String ((juce::int64) i)
                                + " (" + juce::String ((juce::int64) out.getSize()) + " bytes unpacked)");
                scan (static_cast<const char*> (out.getData()), out.getSize(), depth + 1);
            }
        }
    }

    // ---- base64 -----------------------------------------------------------------------------------------
    void scanBase64 (const char* b, size_t n, int depth)
    {
        if (n > 16u * 1024u * 1024u) return;
        auto isB64 = [] (char c) { return std::isalnum ((unsigned char) c) || c == '+' || c == '/' || c == '='; };
        int runs = 0;
        size_t i = 0;
        while (i < n && runs < 48)
        {
            if (! isB64 (b[i])) { ++i; continue; }
            size_t j = i;
            while (j < n && isB64 (b[j])) ++j;
            if (j - i >= 64)
            {
                ++runs;
                if (auto dec = decodeBase64 (b + i, j - i))
                {
                    signatures.add ("base64 block (" + juce::String ((juce::int64) dec->getSize()) + " bytes)");
                    scan (static_cast<const char*> (dec->getData()), dec->getSize(), depth + 1);
                }
                else
                {
                    juce::MemoryBlock out;
                    juce::MemoryOutputStream os (out, false);
                    if (juce::Base64::convertFromBase64 (os, juce::String::fromUTF8 (b + i, (int) (j - i))))
                    {
                        os.flush();
                        scan (static_cast<const char*> (out.getData()), out.getSize(), depth + 1);
                    }
                }
            }
            i = j;
        }
    }

    // ---- VST containers ----------------------------------------------------------------------------------
    void scanContainers (const char* bytes, size_t n, int depth)
    {
        auto* p = reinterpret_cast<const unsigned char*> (bytes);

        for (size_t off = 0; off + 60 < n; ++off)
        {
            if (p[off] == 'C' && p[off + 1] == 'c' && p[off + 2] == 'n' && p[off + 3] == 'K')
                scanFxp (p + off, n - off, depth);
            else if (p[off] == 'V' && p[off + 1] == 'S' && p[off + 2] == 'T' && p[off + 3] == '3' && off + 48 < n)
                scanVst3 (p + off, n - off, depth);
        }
    }

    void scanFxp (const unsigned char* p, size_t n, int depth)
    {
        if (n < 60) return;
        const auto kind = ascii4 (p + 8);
        const auto id = ascii4 (p + 16);
        if (kind == "FPCh")
        {
            signatures.add ("FXP chunk program (plug-in id '" + id + "')");
            hints.addIfNotAlreadyThere ("VST plug-in id '" + id + "'");
            const auto size = be32 (p + 56);
            if ((size_t) size + 60 <= n) scan (reinterpret_cast<const char*> (p + 60), size, depth + 1);
        }
        else if (kind == "FBCh" && n >= 164)
        {
            signatures.add ("FXB chunk bank (plug-in id '" + id + "')");
            hints.addIfNotAlreadyThere ("VST plug-in id '" + id + "'");
            const auto size = be32 (p + 156);
            if ((size_t) size + 160 <= n) scan (reinterpret_cast<const char*> (p + 160), size, depth + 1);
        }
        else if (kind == "FxCk" || kind == "FxBk")
        {
            signatures.add ("FXP/FXB plain parameter list (plug-in id '" + id + "', " + juce::String (be32 (p + 24)) + " values)");
            hints.addIfNotAlreadyThere ("VST plug-in id '" + id + "'");
            unnamedParams += (int) be32 (p + 24);
        }
    }

    void scanVst3 (const unsigned char* p, size_t n, int depth)
    {
        const auto listOff = le64 (p + 40);
        if (listOff < 48 || listOff + 8 > n) return;
        const auto* l = p + listOff;
        if (std::memcmp (l, "List", 4) != 0) return;
        const auto count = le32 (l + 4);
        if (count == 0 || count > 32 || listOff + 8 + (juce::uint64) count * 20 > n) return;

        signatures.add ("VST3 preset (class " + safeUtf8String (reinterpret_cast<const char*> (p + 8), 32) + ")");
        for (juce::uint32 i = 0; i < count; ++i)
        {
            const auto* e = l + 8 + i * 20;
            const auto off = le64 (e + 4), size = le64 (e + 12);
            if (off + size <= n && size > 0)
                scan (reinterpret_cast<const char*> (p + off), (size_t) size, depth + 1);
        }
    }
};

// =============================================================================
//  Classification
// =============================================================================
struct EffectHint { int type; std::vector<const char*> words; std::vector<const char*> parts; };

// whole-token matches (short words) and substring matches (long, unambiguous words)
const std::vector<EffectHint>& effectHints()
{
    static const std::vector<EffectHint> h = {
        { kNoiseGate,  { "gate", "expander", "noisegate" },                       { "noisegate" } },
        { kDeEsser,    { "deess", "deesser", "desser", "ess", "sibilance" },       { "deess", "sibilan" } },
        { kLimiter,    { "limiter", "limit", "maximizer", "maxim", "clipper" },    { "limiter", "maximi" } },
        { kCompressor, { "comp", "compressor", "compression" },                    { "compress" } },
        { kChorus,     { "chorus", "ensemble" },                                   { "chorus" } },
        { kFlanger,    { "flanger", "flange" },                                    { "flang" } },
        { kConvolver,  { "ir", "convolver", "convolution", "impulse" },            { "convol" } },
        { kReverb,     { "reverb", "verb", "room", "hall", "plate" },              { "reverb" } },
        { kDelay,      { "delay", "echo" },                                        {} },
        { kDynEQ,      { "eq", "equalizer", "equaliser", "parametric", "band", "bands", "shelf", "lowshelf", "highshelf" }, { "equaliz", "equalis" } },
    };
    return h;
}

bool isWordOfEffect (const juce::String& tok, int type)
{
    for (auto& e : effectHints())
        if (e.type == type)
            for (auto* w : e.words) if (tok == w) return true;
    return false;
}

int effectOfElement (const juce::String& element)
{
    const auto tokens = splitTokens (element);
    const auto compact = element.toLowerCase().retainCharacters ("abcdefghijklmnopqrstuvwxyz");
    for (auto& e : effectHints())
    {
        for (auto* w : e.words)  if (tokens.contains (w)) return e.type;
        for (auto* s : e.parts)  if (compact.contains (s)) return e.type;
    }
    return kEmpty;
}

bool isUnitWord (const juce::String& t)
{
    return t == "ms" || t == "db" || t == "hz" || t == "khz" || t == "sec" || t == "seconds" || t == "percent" || t == "pct" || t == "s";
}

struct Classified
{
    const Param* p = nullptr;
    int effect = kEmpty;
    juce::StringArray keys;      // tokens left after removing effect words / units / numbers
    juce::String unit;           // unit hint from the value or the name
    juce::String bandNumber;     // EQ band index, if any
    bool used = false;
};

struct Syn { int param; std::vector<const char*> keys; };

const std::vector<Syn>& synonymsFor (int type)
{
    using namespace idx;
    static const std::map<int, std::vector<Syn>> table = {
        { kCompressor, {
            { Comp::Thr,    { "threshold", "thresh", "thr" } },
            { Comp::Ratio,  { "ratio" } },
            { Comp::Atk,    { "attack", "atk" } },
            { Comp::Rel,    { "release", "rel" } },
            { Comp::Knee,   { "knee" } },
            { Comp::Makeup, { "makeup", "makeupgain", "outgain", "outputgain", "output", "gain" } },
            { Comp::Mix,    { "mix", "wet", "blend", "parallel" } },
            { Comp::ScHpf,  { "sidechain", "schpf", "scfilter", "hpf" } } } },
        { kDeEsser, {
            { Ess::Freq,  { "freq", "frequency", "center", "centre", "hz" } },
            { Ess::Width, { "width", "q", "bandwidth" } },
            { Ess::Thr,   { "threshold", "thresh", "thr" } },
            { Ess::Range, { "range", "reduction", "maxreduction" } },
            { Ess::Atk,   { "attack", "atk" } },
            { Ess::Rel,   { "release", "rel" } } } },
        { kReverb, {
            { Rev::Size,     { "size", "roomsize" } },
            { Rev::Decay,    { "decay", "time", "rt60", "length", "decaytime" } },
            { Rev::PreDelay, { "predelay" } },
            { Rev::Damp,     { "damp", "damping", "dampening", "hfdamp" } },
            { Rev::LowCut,   { "lowcut", "locut", "hpf", "highpass" } },
            { Rev::HighCut,  { "highcut", "hicut", "lpf", "lowpass" } },
            { Rev::WidthP,   { "width", "stereo" } },
            { Rev::Mod,      { "mod", "modulation" } },
            { Rev::Mix,      { "mix", "wet", "amount", "level", "blend", "send" } } } },
        { kFlanger, {
            { Fla::Rate,   { "rate", "speed", "freq", "frequency" } },
            { Fla::Depth,  { "depth", "amount", "intensity" } },
            { Fla::Delay,  { "delay", "manual", "offset" } },
            { Fla::Fb,     { "feedback", "fb", "resonance", "regen" } },
            { Fla::Stereo, { "stereo", "phase", "width" } },
            { Fla::Mix,    { "mix", "wet", "blend" } } } },
        { kConvolver, {
            { Conv::Mix,      { "mix", "wet", "blend" } },
            { Conv::PreDelay, { "predelay" } },
            { Conv::Gain,     { "gain", "level", "volume" } },
            { Conv::LowCut,   { "lowcut", "locut", "hpf" } },
            { Conv::HighCut,  { "highcut", "hicut", "lpf" } },
            { Conv::Reverse,  { "reverse", "reversed", "rev" } } } },
        { kDelay, {
            { Dly::TimeL,    { "time", "timel", "timeleft", "left", "delaytime" } },
            { Dly::TimeR,    { "timer", "timeright", "right" } },
            { Dly::Fb,       { "feedback", "fb", "repeats", "regen" } },
            { Dly::PingPong, { "pingpong", "ping", "pong" } },
            { Dly::LowCut,   { "lowcut", "locut", "hpf" } },
            { Dly::HighCut,  { "highcut", "hicut", "lpf", "tone" } },
            { Dly::Mix,      { "mix", "wet", "level", "amount", "blend" } } } },
        { kNoiseGate, {
            { Gate::Thr,   { "threshold", "thresh", "thr", "open" } },
            { Gate::Range, { "range", "floor", "reduction", "depth" } },
            { Gate::Atk,   { "attack", "atk" } },
            { Gate::Hold,  { "hold" } },
            { Gate::Rel,   { "release", "rel", "decay" } },
            { Gate::Hyst,  { "hysteresis", "hyst" } },
            { Gate::ScHpf, { "hpf", "highpass", "schpf" } },
            { Gate::ScLpf, { "lpf", "lowpass", "sclpf" } } } },
        { kChorus, {
            { Cho::Rate,    { "rate", "speed", "freq", "frequency" } },
            { Cho::Depth,   { "depth", "amount", "intensity" } },
            { Cho::Delay,   { "delay", "predelay" } },
            { Cho::Voices,  { "voices", "voice" } },
            { Cho::Spread,  { "spread", "stereo", "width" } },
            { Cho::Fb,      { "feedback", "fb" } },
            { Cho::LowCut,  { "lowcut", "locut", "hpf" } },
            { Cho::HighCut, { "highcut", "hicut", "lpf" } },
            { Cho::Mix,     { "mix", "wet", "level", "blend" } } } },
        { kLimiter, {
            { Lim::Ceiling, { "ceiling", "outputceiling", "maxlevel", "output", "out", "limit" } },
            { Lim::Gain,    { "gain", "input", "inputgain", "drive", "threshold", "thresh" } },
            { Lim::Rel,     { "release", "rel" } } } },
    };
    static const std::vector<Syn> none;
    auto it = table.find (type);
    return it == table.end() ? none : it->second;
}

// Keys that belong to exactly one effect, used when the name carries no effect word at all ("ratio", "predelay" ...).
int effectFromUniqueKey (const juce::StringArray& keys)
{
    static const std::map<juce::String, int> unique = {
        { "ratio", kCompressor }, { "knee", kCompressor }, { "makeup", kCompressor }, { "makeupgain", kCompressor },
        { "predelay", kReverb }, { "roomsize", kReverb }, { "damping", kReverb }, { "damp", kReverb }, { "rt60", kReverb },
        { "hold", kNoiseGate }, { "hysteresis", kNoiseGate }, { "ceiling", kLimiter }, { "voices", kChorus },
        { "pingpong", kDelay }, { "sibilance", kDeEsser },
    };
    for (auto& k : keys) { auto it = unique.find (k); if (it != unique.end()) return it->second; }
    return kEmpty;
}

Classified classify (const Param& p)
{
    Classified c;
    c.p = &p;
    c.unit = p.unit;

    for (auto& element : p.path)
    {
        if (c.effect == kEmpty) c.effect = effectOfElement (element);
        for (auto& tok : splitTokens (element))
        {
            if (isUnitWord (tok)) { if (c.unit.isEmpty()) c.unit = (tok == "seconds" || tok == "sec") ? "s" : (tok == "percent" || tok == "pct" ? "%" : tok); continue; }
            if (isNumberToken (tok)) continue;
            if (c.effect != kEmpty && isWordOfEffect (tok, c.effect)) continue;
            c.keys.add (tok);
        }
    }

    // band number: "band 3", "b3", "eq3"
    for (auto& element : p.path)
    {
        const auto toks = splitTokens (element);
        for (int i = 0; i + 1 < toks.size(); ++i)
            if ((toks[i] == "band" || toks[i] == "b" || toks[i] == "eq" || toks[i] == "bnd" || toks[i] == "filter") && isNumberToken (toks[i + 1]))
                c.bandNumber = toks[i + 1];
        if (c.bandNumber.isEmpty() && element.length() < 12)
            for (int i = 0; i + 1 < toks.size(); ++i)
                if (toks[i] == "bands" && isNumberToken (toks[i + 1])) c.bandNumber = toks[i + 1];
    }

    if (c.effect == kEmpty) c.effect = effectFromUniqueKey (c.keys);
    return c;
}

// =============================================================================
//  Value conversion
// =============================================================================
bool convertValue (const ParamSpec& sp, const Classified& c, const juce::String& key, float& out, juce::String& why)
{
    double v = c.p->value;
    const juce::String u (sp.unit);
    const auto unit = c.unit;

    if (sp.kind == Kind::Toggle) { out = v >= 0.5 ? 1.f : 0.f; return true; }

    if (sp.kind == Kind::Choice)
    {
        if (juce::String (sp.name) == "Voices") v -= 1.0;                     // "3 voices" -> choice index 2
        if (v < -0.001 || v > sp.maxV + 0.001) { why = "value outside the choices"; return false; }
        out = (float) std::round (v);
        return true;
    }

    // units
    if (u.contains ("ms"))
    {
        if (unit == "s") v *= 1000.0;
    }
    else if (u == " s")
    {
        if (unit == "ms") v /= 1000.0;
    }
    else if (u.contains ("Hz"))
    {
        if (unit == "khz") v *= 1000.0;
    }
    else if (u == "%")
    {
        if (unit != "%" && v >= 0.0 && v <= 1.0) v *= 100.0;                  // 0..1 fraction -> percent
    }

    // a limiter "threshold" is the opposite of input gain
    if (juce::String (sp.name) == "Gain" && key == "threshold" && sp.maxV == 18.f)
        v = -v;

    // feedback written as a fraction
    if (u == "%" && juce::String (sp.name) == "Feedback" && std::abs (c.p->value) <= 1.0 && unit != "%")
        v = c.p->value * 100.0;

    if (v < sp.minV || v > sp.maxV)
    {
        const bool looksNormalised = c.p->value >= 0.0 && c.p->value <= 1.0 && unit.isEmpty();
        why = looksNormalised ? "looks like a 0-1 value without a unit, so its real value is unknown"
                              : "outside the range of the matching Insomnia control";
        return false;
    }
    out = (float) v;
    return true;
}

// =============================================================================
//  EQ
// =============================================================================
struct EqGroup { double f = -1, g = 0, q = -1; bool hasG = false, hasF = false; int order = 0; };

const char* canonicalEqWord (const juce::String& t)
{
    if (t == "low" || t == "lf" || t == "bass" || t == "lowshelf" || t == "lo")                return "low";
    if (t == "lowmid" || t == "lmf" || t == "lm")                                               return "lowmid";
    if (t == "mid" || t == "mf" || t == "midrange" || t == "middle")                            return "mid";
    if (t == "highmid" || t == "hmf" || t == "hm")                                              return "highmid";
    if (t == "high" || t == "hf" || t == "treble" || t == "highshelf" || t == "hishelf" || t == "hi") return "high";
    if (t == "presence")                                                                        return "presence";
    if (t == "air")                                                                             return "air";
    return nullptr;
}

double defaultFreqForWord (const juce::String& w)
{
    if (w == "low") return 100;  if (w == "lowmid") return 400; if (w == "mid") return 1000;
    if (w == "highmid") return 3000; if (w == "presence") return 5000; if (w == "high") return 8000;
    return 12000;
}

// =============================================================================
//  Diagnostics
// =============================================================================
juce::String describeFile (const char* b, size_t n, const Harvester& h, const std::vector<Param>& params)
{
    juce::String d;
    d << "Size: " << (juce::int64) n << " bytes\n";
    d << "First bytes: ";
    for (size_t i = 0; i < std::min<size_t> (n, 32); ++i) d << juce::String::toHexString ((int) (unsigned char) b[i]).paddedLeft ('0', 2) << " ";
    d << "\n               ";
    for (size_t i = 0; i < std::min<size_t> (n, 32); ++i) d << juce::String::charToString (texty ((unsigned char) b[i]) && b[i] >= 32 && b[i] < 127 ? (juce::juce_wchar) b[i] : (juce::juce_wchar) '.');
    d << "\n\nContainers / wrappers recognised:\n";
    juce::StringArray sigs = h.signatures;
    sigs.removeDuplicates (false);
    if (sigs.isEmpty()) d << "  (none)\n";
    for (int i = 0; i < std::min (sigs.size(), 40); ++i) d << "  - " << sigs[i] << "\n";
    if (h.unnamedParams > 0) d << "  - " << h.unnamedParams << " parameter values stored WITHOUT names\n";

    d << "\nNamed numeric settings found: " << (int) params.size() << "\n";
    for (size_t i = 0; i < std::min<size_t> (params.size(), 80); ++i)
        d << "  " << params[i].display() << " = " << params[i].value << (params[i].unit.isNotEmpty() ? " " + params[i].unit : juce::String()) << "\n";

    d << "\nReadable strings:\n";
    std::set<juce::String> seen;
    size_t i = 0;
    int shown = 0;
    while (i < n && shown < 50)
    {
        if (! (b[i] >= 32 && b[i] < 127)) { ++i; continue; }
        size_t j = i;
        while (j < n && b[j] >= 32 && b[j] < 127) ++j;
        if (j - i >= 5)
        {
            auto s = juce::String::fromUTF8 (b + i, (int) std::min<size_t> (j - i, 90));
            if (seen.insert (s).second) { d << "  \"" << s << "\"\n"; ++shown; }
        }
        i = j;
    }
    return d;
}

juce::String fmtValue (int type, int idxParam, float real)
{
    const auto& specs = specsFor (type);
    return juce::String (specs[(size_t) idxParam].name) + " " + formatValue (specs[(size_t) idxParam], real);
}

} // namespace

// =============================================================================
//  Public entry point
// =============================================================================
ConvertResult convertForeignPreset (const void* data, size_t size, const juce::String& fileName)
{
    ConvertResult result;
    const auto* bytes = static_cast<const char*> (data);

    Harvester h;
    h.scan (bytes, size, 0);
    result.found = (int) h.params.size();
    if (h.hints.size() > 0) result.sourceHint = h.hints.joinIntoString (", ");

    // ---- classify ------------------------------------------------------------------------------
    std::vector<Classified> cls;
    cls.reserve (h.params.size());
    for (auto& p : h.params) cls.push_back (classify (p));

    // names without an effect word: when a compressor was recognised, generic dynamics names belong to it
    bool haveCompressor = false;
    for (auto& c : cls) if (c.effect == kCompressor) { haveCompressor = true; break; }
    if (haveCompressor)
        for (auto& c : cls)
            if (c.effect == kEmpty)
                for (auto& k : c.keys)
                    if (k == "threshold" || k == "thresh" || k == "attack" || k == "release" || k == "knee" || k == "ratio")
                    { c.effect = kCompressor; break; }

    std::map<int, std::map<int, float>> mapped;               // effect -> param index -> real value
    std::map<int, int> firstOrder;                            // effect -> first position in the file
    std::map<int, juce::StringArray> onOff;
    std::map<int, bool> enabled;
    std::map<int, std::vector<std::pair<int, juce::String>>> skipped;
    juce::StringArray ignored;

    // ---- EQ bands --------------------------------------------------------------------------------
    std::map<juce::String, EqGroup> eq;
    for (auto& c : cls)
    {
        if (c.effect != kDynEQ) continue;

        juce::String group;
        if (c.bandNumber.isNotEmpty()) group = "n" + c.bandNumber;
        else for (auto& k : c.keys) if (auto* w = canonicalEqWord (k)) { group = juce::String ("w:") + w; break; }

        double v = c.p->value;
        juce::String role;
        for (auto& k : c.keys)
        {
            if (k == "freq" || k == "frequency" || k == "hz" || k == "f" || k == "cutoff") { role = "f"; break; }
            if (k == "gain" || k == "db" || k == "level" || k == "g")                      { role = "g"; break; }
            if (k == "q" || k == "res" || k == "resonance")                                { role = "q"; break; }
            if (k == "bypass" || k == "enable" || k == "enabled" || k == "on" || k == "active") { role = "on"; break; }
        }
        if (role.isEmpty())
        {
            if (c.unit == "hz" || c.unit == "khz") role = "f";
            else if (c.unit == "db")               role = "g";
        }
        if (role == "on") { enabled[kDynEQ] = (juce::String (c.keys.joinIntoString (" ")).contains ("bypass")) ? v < 0.5 : v >= 0.5; c.used = true; firstOrder.emplace (kDynEQ, c.p->order); continue; }
        if (group.isEmpty() || role.isEmpty()) continue;

        auto& g = eq[group];
        if (g.order == 0) g.order = c.p->order + 1;
        if (role == "f")
        {
            if (c.unit == "khz") v *= 1000.0;
            if (v >= 20.0 && v <= 20000.0) { g.f = v; g.hasF = true; c.used = true; }
        }
        else if (role == "g")
        {
            if (v >= -30.0 && v <= 30.0) { g.g = v; g.hasG = true; c.used = true; }
        }
        else if (role == "q")
        {
            if (v >= 0.1 && v <= 20.0) { g.q = v; c.used = true; }
        }
        firstOrder.emplace (kDynEQ, c.p->order);
    }

    if (! eq.empty())
    {
        static const double targets[kEqBands] = { 80, 200, 500, 1200, 3000, 6500, 11000 };
        struct Item { juce::String key; EqGroup g; };
        std::vector<Item> items;
        for (auto& kv : eq)
        {
            Item it { kv.first, kv.second };
            if (! it.g.hasF && kv.first.startsWith ("w:")) { it.g.f = defaultFreqForWord (kv.first.substring (2)); it.g.hasF = true; }
            if (it.g.hasF && it.g.hasG && std::abs (it.g.g) >= 0.05) items.push_back (it);
        }
        // largest changes get first choice of band
        std::sort (items.begin(), items.end(), [] (const Item& a, const Item& b) { return std::abs (a.g.g) > std::abs (b.g.g); });
        bool taken[kEqBands] = {};
        for (auto& it : items)
        {
            int best = -1; double bestD = 1e9;
            for (int b = 0; b < kEqBands; ++b)
            {
                if (taken[b]) continue;
                const double d = std::abs (std::log (it.g.f / targets[b]));
                if (d < bestD) { bestD = d; best = b; }
            }
            if (best < 0) break;
            taken[best] = true;
            mapped[kDynEQ][best * 4 + 0] = (float) it.g.f;
            mapped[kDynEQ][best * 4 + 1] = (float) it.g.g;
            if (it.g.q > 0) mapped[kDynEQ][best * 4 + 2] = (float) it.g.q;
        }
    }

    // ---- other effects ------------------------------------------------------------------------------
    for (auto& c : cls)
    {
        if (c.effect == kEmpty || c.effect == kDynEQ) continue;

        const auto joined = c.keys.joinIntoString ("");
        const bool isBypass = c.keys.contains ("bypass") || c.keys.contains ("bypassed");
        const bool isEnable = c.keys.contains ("enable") || c.keys.contains ("enabled") || c.keys.contains ("active") || c.keys.contains ("on");
        if (isBypass || isEnable)
        {
            enabled[c.effect] = isBypass ? c.p->value < 0.5 : c.p->value >= 0.5;
            firstOrder.emplace (c.effect, c.p->order);
            c.used = true;
            continue;
        }

        const auto& syns = synonymsFor (c.effect);
        int match = -1;
        juce::String matchedKey;
        for (auto& s : syns)
        {
            for (auto* k : s.keys)
            {
                if (c.keys.contains (k) || joined == k) { match = s.param; matchedKey = k; break; }
            }
            if (match >= 0) break;
        }
        if (match < 0) continue;

        float real = 0.f;
        juce::String why;
        const auto& specs = specsFor (c.effect);
        if (match >= (int) specs.size()) continue;
        if (convertValue (specs[(size_t) match], c, matchedKey, real, why))
        {
            if (mapped[c.effect].count (match) == 0)          // first value wins
            {
                mapped[c.effect][match] = real;
                c.used = true;
                if (! firstOrder.count (c.effect)) firstOrder[c.effect] = c.p->order;
            }
        }
        else
            skipped[c.effect].push_back ({ c.p->order, c.p->display() + " = " + juce::String (c.p->value) + " (" + why + ")" });
    }

    // ---- build the chain ---------------------------------------------------------------------------------
    std::vector<int> types;
    for (auto& kv : mapped) if (! kv.second.empty()) types.push_back (kv.first);
    for (auto& kv : enabled) if (std::find (types.begin(), types.end(), kv.first) == types.end() && mapped.count (kv.first)) types.push_back (kv.first);
    std::sort (types.begin(), types.end(), [&] (int a, int b)
    {
        const int oa = firstOrder.count (a) ? firstOrder[a] : 1 << 30, ob = firstOrder.count (b) ? firstOrder[b] : 1 << 30;
        return oa != ob ? oa < ob : a < b;
    });
    if ((int) types.size() > kNumSlots) types.resize ((size_t) kNumSlots);

    for (auto& c : cls)
        if (c.used) ++result.mapped;

    const auto base = fileName.isNotEmpty() ? fileName + ": " : juce::String();

    if (types.empty())
    {
        if (h.unnamedParams > 0 && result.found == 0)
            result.report.add (base + "this file only stores a list of unnamed numbers (an FXP/FXB program), so there is no way to tell which number is a threshold, "
                                      "a decay time and so on. Nothing was imported.");
        else if (result.found == 0)
            result.report.add (base + "no readable settings found. The plug-in that made this file keeps its data in a private binary format "
                                      "(or it is encrypted), which Insomnia Studio cannot decode. Nothing was imported.");
        else
            result.report.add (base + juce::String (result.found) + " settings were readable, but none could be matched to an Insomnia effect "
                                      "(names like threshold, ratio, decay, band gain ...). Nothing was imported.");
        result.diagnostics = describeFile (bytes, size, h, h.params);
        return result;
    }

    auto xml = std::make_unique<juce::XmlElement> ("INSOMNIA_STUDIO");
    xml->setAttribute ("ver", InsomniaProcessor::kStateVersion);
    auto addParam = [&] (const juce::String& id, double value)
    {
        auto* p = xml->createNewChildElement ("PARAM");
        p->setAttribute ("id", id);
        p->setAttribute ("value", value);
    };
    addParam ("in_gain", 0.0); addParam ("out_gain", 0.0); addParam ("bypass", 0.0);

    juce::StringArray detail;
    for (int s = 0; s < kNumSlots; ++s)
    {
        const int type = s < (int) types.size() ? types[(size_t) s] : (int) kEmpty;
        addParam (InsomniaProcessor::typeId (s), type);
        const bool on = type != kEmpty && (! enabled.count (type) || enabled[type]);
        addParam (InsomniaProcessor::onId (s), on ? 1.0 : 0.0);

        const auto& specs = specsFor (type);
        for (int k = 0; k < kMaxParams; ++k)
        {
            float norm = 0.f;
            if (k < (int) specs.size())
            {
                float real = specs[(size_t) k].defV;
                if (type != kEmpty && mapped.count (type) && mapped[type].count (k)) real = mapped[type][k];
                norm = toNorm (specs[(size_t) k], real);
            }
            addParam (InsomniaProcessor::paramId (s, k), norm);
        }

        if (type != kEmpty)
        {
            juce::StringArray parts;
            for (auto& kv : mapped[type])
                if (parts.size() < 10) parts.add (type == kDynEQ ? juce::String ("B") + juce::String (kv.first / 4 + 1) + " " + fmtValue (type, kv.first, kv.second).fromFirstOccurrenceOf (" ", false, false)
                                                                 : fmtValue (type, kv.first, kv.second));
            detail.add ("    " + juce::String (fxName (type)) + (on ? "" : " (off)") + ": " + parts.joinIntoString (", "));
        }
    }

    juce::StringArray names;
    for (int t : types) names.add (fxName (t));
    juce::String head = base + "converted from another plug-in" + (result.sourceHint.isNotEmpty() ? " (" + result.sourceHint + ")" : juce::String())
                      + ": " + juce::String (result.mapped) + " of " + juce::String (result.found) + " settings carried over into "
                      + names.joinIntoString (", ") + ".";
    result.report.add (head);
    result.report.addArray (detail);

    juce::StringArray notUsed;
    for (auto& c : cls) if (! c.used && notUsed.size() < 8) notUsed.add (c.p->display());
    int left = 0;
    for (auto& c : cls) if (! c.used) ++left;
    if (left > 0)
        result.report.add ("    Not converted (" + juce::String (left) + "): " + notUsed.joinIntoString (", ") + (left > notUsed.size() ? " ..." : ""));
    for (auto& kv : skipped)
    {
        auto v = kv.second;
        for (size_t i = 0; i < v.size() && i < 3; ++i) result.report.add ("    Skipped: " + v[i].second);
    }
    result.report.add ("    Converted presets are a starting point: check the values by ear, the original plug-in's sound cannot be reproduced exactly.");

    result.state = std::move (xml);
    return result;
}

juce::String safeUtf8String (const char* data, size_t n)
{
    std::string s;
    s.reserve (n);
    size_t i = 0;
    while (i < n)
    {
        const auto c = (unsigned char) data[i];
        if (c < 0x80) { s.push_back (c == 0 ? ' ' : (char) c); ++i; continue; }

        const size_t len = (c >= 0xc2 && c <= 0xdf) ? 2 : (c >= 0xe0 && c <= 0xef) ? 3 : (c >= 0xf0 && c <= 0xf4) ? 4 : 0;
        bool ok = len > 0 && i + len <= n;
        for (size_t k = 1; ok && k < len; ++k) ok = ((unsigned char) data[i + k] & 0xc0) == 0x80;
        if (ok && len == 3)
        {
            const unsigned cp = ((c & 0x0fu) << 12) | (((unsigned char) data[i + 1] & 0x3fu) << 6) | ((unsigned char) data[i + 2] & 0x3fu);
            ok = cp >= 0x800 && ! (cp >= 0xd800 && cp <= 0xdfff);
        }
        if (ok && len == 4)
        {
            const unsigned cp = ((c & 0x07u) << 18) | (((unsigned char) data[i + 1] & 0x3fu) << 12)
                              | (((unsigned char) data[i + 2] & 0x3fu) << 6) | ((unsigned char) data[i + 3] & 0x3fu);
            ok = cp >= 0x10000 && cp <= 0x10ffff;
        }
        if (ok) { s.append (data + i, len); i += len; }
        else    { s.push_back ('?'); ++i; }
    }
    return juce::String::fromUTF8 (s.data(), (int) s.size());
}

} // namespace ins

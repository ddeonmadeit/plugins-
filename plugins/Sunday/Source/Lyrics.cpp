#include "Lyrics.h"

namespace sunday
{
namespace
{
// Choral pronunciations: how a church choir sings these, not how the dictionary speaks them
// (pure vowels, "Ah-men", "Hah-leh-loo-yah").
const std::unordered_map<std::string, std::string>& churchWords()
{
    static const std::unordered_map<std::string, std::string> words {
        { "amen", "AA M EH N" }, { "hallelujah", "HH AA L EH L UW Y AA" }, { "halleluyah", "HH AA L EH L UW Y AA" },
        { "alleluia", "AA L EH L UW Y AA" }, { "hosanna", "HH OW Z AA N AA" }, { "kyrie", "K IY R IY EH" },
        { "eleison", "EH L EH IY S OW N" }, { "gloria", "G L OW R IY AA" }, { "sanctus", "S AA NG K T UH S" },
        { "deo", "D EH OW" }, { "dei", "D EH IY" }, { "ave", "AA V EH" }, { "maria", "M AA R IY AA" },
        { "dominus", "D OW M IY N UH S" }, { "domine", "D OW M IY N EH" }, { "agnus", "AA N Y UH S" },
        { "pacem", "P AA CH EH M" }, { "dona", "D OW N AA" }, { "nobis", "N OW B IY S" }, { "excelsis", "EH K S CH EH L S IY S" },
        { "in", "IH N" }, { "oh", "OW" }, { "ooh", "UW" }, { "oo", "UW" }, { "ah", "AA" }, { "ahh", "AA" }, { "aah", "AA" },
        { "eh", "EH" }, { "ee", "IY" }, { "mm", "M" }, { "hmm", "HH M" }, { "hm", "HH M" }, { "mmm", "M" },
        { "hum", "HH AH M" }, { "nn", "N" }, { "whoa", "W OW" }, { "woah", "W OW" }, { "wo", "W OW" },
        { "yeah", "Y EH" }, { "yea", "Y EH" }, { "ya", "Y AA" }, { "la", "L AA" }, { "na", "N AA" }, { "da", "D AA" },
        { "doo", "D UW" }, { "du", "D UW" }, { "ba", "B AA" }, { "bah", "B AA" }, { "dah", "D AA" }, { "lah", "L AA" },
        { "nah", "N AA" }, { "ooo", "UW" }, { "uh", "AH" }, { "lord", "L AO D" }, { "lawd", "L AO D" },
        { "jesus", "JH IY Z AH S" }, { "glory", "G L OW R IY" }, { "holy", "HH OW L IY" }, { "heaven", "HH EH V EH N" },
    };
    return words;
}

bool isVowelPhone (const juce::String& p)
{
    static const juce::StringArray v { "AA", "AE", "AH", "AO", "AW", "AY", "EH", "ER", "EY", "IH", "IY", "OW", "OY", "UH", "UW" };
    return v.contains (p);
}

int consonantId (const juce::String& p)
{
    static const juce::StringArray c { "B", "CH", "D", "DH", "F", "G", "HH", "JH", "K", "L", "M", "N", "NG", "P", "R", "S",
                                       "SH", "T", "TH", "V", "W", "Y", "Z", "ZH" };
    return c.indexOf (p);
}

VowelShape shape (Vowel a, Vowel b = vA, float mix = 0.0f)
{
    VowelShape s;
    s.a = a;
    s.b = mix > 0.0f ? b : a;
    s.mix = mix;
    return s;
}

/** Choir vowel for an ARPAbet vowel: the pure vowel, and the second vowel of a diphthong. */
void mapVowel (const juce::String& p, VowelShape& main, bool& glide, VowelShape& second)
{
    glide = false;
    if      (p == "AA") main = shape (vA);
    else if (p == "AE") main = shape (vA, vE, 0.45f);
    else if (p == "AH") main = shape (vA, vO, 0.40f);
    else if (p == "AO") main = shape (vO, vA, 0.35f);
    else if (p == "AW") { main = shape (vA); glide = true; second = shape (vU); }
    else if (p == "AY") { main = shape (vA); glide = true; second = shape (vI); }
    else if (p == "EH") main = shape (vE);
    else if (p == "ER") main = shape (vE, vO, 0.45f);
    else if (p == "EY") { main = shape (vE); glide = true; second = shape (vI); }
    else if (p == "IH") main = shape (vI, vE, 0.35f);
    else if (p == "IY") main = shape (vI);
    else if (p == "OW") { main = shape (vO); glide = true; second = shape (vU); }
    else if (p == "OY") { main = shape (vO); glide = true; second = shape (vI); }
    else if (p == "UH") main = shape (vU, vO, 0.35f);
    else                main = shape (vU);
}

bool legalOnset (const juce::StringArray& c, int from, int to)
{
    const int n = to - from;
    if (n == 0)
        return true;
    auto at = [&] (int i) { return c[from + i]; };
    if (n == 1)
        return at (0) != "NG";
    const auto pair = at (0) + " " + at (1);
    static const juce::StringArray two { "P R", "P L", "B R", "B L", "T R", "D R", "K R", "K L", "G R", "G L", "F R", "F L",
                                         "TH R", "SH R", "S P", "S T", "S K", "S M", "S N", "S L", "S W", "K W", "T W",
                                         "D W", "G W", "P Y", "B Y", "K Y", "F Y", "M Y", "HH Y", "V Y", "G Y", "HH W" };
    if (n == 2)
        return two.contains (pair);
    if (n == 3)
    {
        static const juce::StringArray three { "S P R", "S P L", "S T R", "S K R", "S K W", "S K Y", "S P Y" };
        return three.contains (pair + " " + at (2));
    }
    return false;
}

juce::String cleanWord (const juce::String& token)
{
    juce::String w;
    for (auto ch : token.toLowerCase())
        if (juce::CharacterFunctions::isLetter (ch) || ch == '\'')
            w << juce::String::charToString (ch);
    // "mmmm" -> "mm", "ooooh" -> "ooh": nobody's dictionary spells a held vowel.
    juce::String out;
    int run = 0;
    for (int i = 0; i < w.length(); ++i)
    {
        run = (i > 0 && w[i] == w[i - 1]) ? run + 1 : 0;
        if (run < 2)
            out << juce::String::charToString (w[i]);
    }
    return out;
}

/** Splits a word's letters into n display pieces at vowel groups (cosmetic: the sound comes from the phones). */
juce::StringArray splitLetters (const juce::String& word, int n)
{
    juce::StringArray out;
    if (n <= 1 || word.length() <= 1)
    {
        out.add (word);
        while (out.size() < n) out.add ("-");
        return out;
    }
    auto isV = [] (juce::juce_wchar ch) { return juce::String ("aeiouyAEIOUY").containsChar (ch); };
    juce::Array<int> groupStart, groupEnd;
    for (int i = 0; i < word.length();)
    {
        if (isV (word[i]) && ! (i == word.length() - 1 && (word[i] == 'e' || word[i] == 'E') && groupStart.size() > 0))
        {
            int j = i;
            while (j < word.length() && isV (word[j])) ++j;
            groupStart.add (i);
            groupEnd.add (j);
            i = j;
        }
        else
            ++i;
    }
    if (groupStart.size() != n)
    {
        const int len = word.length();
        for (int k = 0; k < n; ++k)
            out.add (word.substring (len * k / n, len * (k + 1) / n));
        return out;
    }
    int start = 0;
    for (int k = 0; k < n; ++k)
    {
        int end = word.length();
        if (k + 1 < n)
        {
            const int cons = groupStart[k + 1] - groupEnd[k];
            end = groupEnd[k] + (cons <= 1 ? 0 : cons / 2);
        }
        out.add (word.substring (start, end));
        start = end;
    }
    return out;
}
} // namespace

VowelShape shapeForChoice (int choice)
{
    switch (choice)
    {
        case 0:  return shape (vU);                     // OOH
        case 1:  return shape (vO);                     // OH
        case 2:  return shape (vA);                     // AH
        case 3:  return shape (vE);                     // EH
        case 4:  return shape (vI);                     // EE
        default: { auto s = shape (vU); s.hum = true; return s; }   // MM
    }
}

void Lyricist::loadDictionary (const juce::File& dictFile)
{
    if (dictFile == loadedFrom && ! dict.empty())
        return;
    dict.clear();
    loadedFrom = dictFile;
    juce::StringArray lines;
    dictFile.readLines (lines);
    dict.reserve ((size_t) lines.size());
    for (auto& line : lines)
    {
        const int sp = line.indexOfChar (' ');
        if (sp > 0)
            dict.emplace (line.substring (0, sp).toStdString(), line.substring (sp + 1).trim().toStdString());
    }
}

juce::StringArray Lyricist::phonesFor (const juce::String& rawWord) const
{
    const auto word = cleanWord (rawWord);
    if (word.isEmpty())
        return {};
    const auto key = word.toStdString();
    juce::StringArray phones;
    if (auto it = churchWords().find (key); it != churchWords().end())
        phones.addTokens (juce::String (it->second), " ", "");
    else if (auto d = dict.find (key); d != dict.end())
        phones.addTokens (juce::String (d->second), " ", "");
    else if (word.endsWith ("in'") && dict.count ((word.dropLastCharacters (1) + "g").toStdString()) > 0)
    {
        phones.addTokens (juce::String (dict.at ((word.dropLastCharacters (1) + "g").toStdString())), " ", "");
        if (phones[phones.size() - 1] == "NG") phones.set (phones.size() - 1, "N");
    }
    else
        phones = letterRules (word);
    phones.removeEmptyStrings();
    for (auto& p : phones)
        p = p.retainCharacters ("ABCDEFGHIJKLMNOPQRSTUVWXYZ");
    return phones;
}

juce::StringArray Lyricist::letterRules (const juce::String& w) const
{
    juce::StringArray p;
    auto isV = [] (juce::juce_wchar ch) { return juce::String ("aeiou").containsChar (ch); };
    const int n = w.length();
    auto at = [&] (int i) -> juce::juce_wchar { return i >= 0 && i < n ? w[i] : 0; };
    auto starts = [&] (int i, const char* s) { return w.substring (i).startsWith (s); };
    for (int i = 0; i < n;)
    {
        const auto ch = at (i);
        if (ch == '\'') { ++i; continue; }
        if (i == 0 && starts (0, "kn")) { p.add ("N"); i += 2; continue; }
        if (i == 0 && starts (0, "wr")) { p.add ("R"); i += 2; continue; }
        if (starts (i, "tch")) { p.add ("CH"); i += 3; continue; }
        if (starts (i, "dge")) { p.add ("JH"); i += 3; continue; }
        if (starts (i, "igh")) { p.add ("AY"); i += 3; continue; }
        if (starts (i, "ch")) { p.add ("CH"); i += 2; continue; }
        if (starts (i, "sh")) { p.add ("SH"); i += 2; continue; }
        if (starts (i, "th")) { p.add ("TH"); i += 2; continue; }
        if (starts (i, "ph")) { p.add ("F"); i += 2; continue; }
        if (starts (i, "wh")) { p.add ("W"); i += 2; continue; }
        if (starts (i, "ck")) { p.add ("K"); i += 2; continue; }
        if (starts (i, "qu")) { p.add ("K"); p.add ("W"); i += 2; continue; }
        if (starts (i, "ng") && ! isV (at (i + 2))) { p.add ("NG"); i += 2; continue; }
        if (starts (i, "gh")) { if (i == 0) p.add ("G"); i += 2; continue; }
        if (isV (ch) || (ch == 'y' && i > 0 && ! isV (at (i + 1))))
        {
            static const std::pair<const char*, const char*> groups[] = {
                { "ee", "IY" }, { "ea", "IY" }, { "oo", "UW" }, { "ou", "AW" }, { "oa", "OW" }, { "oe", "OW" },
                { "ai", "EY" }, { "ay", "EY" }, { "ei", "EY" }, { "ey", "EY" }, { "oi", "OY" }, { "oy", "OY" },
                { "au", "AO" }, { "aw", "AO" }, { "ue", "UW" }, { "ew", "UW" }, { "ie", "IY" } };
            bool done = false;
            for (auto& g : groups)
                if (starts (i, g.first))
                {
                    p.add (g.second);
                    i += 2;
                    done = true;
                    break;
                }
            if (done) continue;
            if (starts (i, "ow")) { p.add (i + 2 >= n ? "OW" : "AW"); i += 2; continue; }
            // A final e is silent when the word has another vowel.
            if (ch == 'e' && i == n - 1 && p.size() > 0) { ++i; continue; }
            // Magic e: vowel, one consonant, final e -> long vowel.
            const bool magic = i + 2 == n - 1 && at (n - 1) == 'e' && ! isV (at (i + 1));
            if (ch == 'y')      p.add (n <= 3 ? "AY" : "IY");
            else if (ch == 'a') p.add (magic ? "EY" : "AE");
            else if (ch == 'e') p.add (magic ? "IY" : "EH");
            else if (ch == 'i') p.add (magic ? "AY" : "IH");
            else if (ch == 'o') p.add (magic ? "OW" : (i == n - 1 ? "OW" : "AA"));
            else                p.add (magic ? "UW" : "AH");
            ++i;
            continue;
        }
        switch (ch)
        {
            case 'b': p.add ("B"); break;
            case 'c': p.add (juce::String ("eiy").containsChar (at (i + 1)) ? "S" : "K"); break;
            case 'd': p.add ("D"); break;
            case 'f': p.add ("F"); break;
            case 'g': p.add (at (i + 1) == 'e' && i + 2 == n ? "JH" : "G"); break;
            case 'h': if (isV (at (i + 1))) p.add ("HH"); break;
            case 'j': p.add ("JH"); break;
            case 'k': p.add ("K"); break;
            case 'l': p.add ("L"); break;
            case 'm': p.add ("M"); break;
            case 'n': p.add ("N"); break;
            case 'p': p.add ("P"); break;
            case 'q': p.add ("K"); break;
            case 'r': p.add ("R"); break;
            case 's': p.add (i > 0 && i == n - 1 && ! juce::String ("ptkf").containsChar (at (i - 1)) ? "Z" : "S"); break;
            case 't': p.add ("T"); break;
            case 'v': p.add ("V"); break;
            case 'w': p.add ("W"); break;
            case 'x': p.add ("K"); p.add ("S"); break;
            case 'y': p.add ("Y"); break;
            case 'z': p.add ("Z"); break;
            default: break;
        }
        // Doubled consonants are one sound.
        i += (i + 1 < n && at (i + 1) == ch && ! isV (ch)) ? 2 : 1;
    }
    return p;
}

void Lyricist::parse (const juce::String& text, LyricSheet& sheet, LyricDisplay& display) const
{
    sheet.count = 0;
    display.syllables.clear();
    display.startsWord.clear();

    auto add = [&] (const Syllable& s, const juce::String& shown, bool wordStart)
    {
        if (sheet.count >= LyricSheet::kMaxSyllables)
            return;
        sheet.syllables[(size_t) sheet.count++] = s;
        display.syllables.add (shown);
        display.startsWord.add (wordStart);
    };

    juce::StringArray tokens;
    tokens.addTokens (text.replaceCharacters (",.;:!?\"()\r\n\t", "             "), " ", "");
    tokens.removeEmptyStrings();
    for (int t = 0; t < tokens.size(); ++t)
    {
        auto token = tokens[t];
        if (token.containsOnly ("-_~"))
        {
            Syllable hold;
            hold.hold = true;
            add (hold, "~", false);
            continue;
        }

        // [AA M EH N]: phones typed directly.
        juce::StringArray phones;
        juce::String shownWord = token.removeCharacters ("-");
        if (token.startsWithChar ('['))
        {
            juce::String spec = token.substring (1);
            while (! spec.containsChar (']') && t + 1 < tokens.size())
                spec << " " << tokens[++t];
            spec = spec.upToFirstOccurrenceOf ("]", false, false);
            phones.addTokens (spec.toUpperCase(), " ", "");
            phones.removeEmptyStrings();
            shownWord = spec.toLowerCase().removeCharacters (" ");
        }
        else
            phones = phonesFor (token);
        if (phones.isEmpty())
            continue;

        // Syllables: one per vowel; consonants between vowels go to the next syllable when they can start it.
        juce::Array<int> nuclei;
        for (int i = 0; i < phones.size(); ++i)
            if (isVowelPhone (phones[i]))
                nuclei.add (i);

        if (nuclei.isEmpty())
        {
            // "mm", "hmm": a hum.
            Syllable s;
            s.vowel = shapeForChoice (5);
            for (auto& ph : phones)
            {
                const int c = consonantId (ph);
                if (c >= 0 && c != cM && c != cN && c != cNG && s.numOnset < 4)
                    s.onset[s.numOnset++] = (uint8_t) c;
            }
            add (s, shownWord, true);
            continue;
        }

        juce::Array<Syllable> syl;
        for (int k = 0; k < nuclei.size(); ++k)
        {
            Syllable s;
            mapVowel (phones[nuclei[k]], s.vowel, s.hasOffglide, s.offglide);
            syl.add (s);
        }
        auto addCons = [] (std::array<uint8_t, 4>& list, uint8_t& count, const juce::String& ph)
        {
            const int c = consonantId (ph);
            if (c >= 0 && count < 4)
                list[count++] = (uint8_t) c;
        };
        for (int i = 0; i < nuclei[0]; ++i)
            addCons (syl.getReference (0).onset, syl.getReference (0).numOnset, phones[i]);
        for (int k = 0; k + 1 < nuclei.size(); ++k)
        {
            const int from = nuclei[k] + 1, to = nuclei[k + 1];
            int split = from;
            while (split < to && ! legalOnset (phones, split, to))
                ++split;
            for (int i = from; i < split; ++i)
                addCons (syl.getReference (k).coda, syl.getReference (k).numCoda, phones[i]);
            for (int i = split; i < to; ++i)
                addCons (syl.getReference (k + 1).onset, syl.getReference (k + 1).numOnset, phones[i]);
        }
        for (int i = nuclei.getLast() + 1; i < phones.size(); ++i)
            addCons (syl.getReference (syl.size() - 1).coda, syl.getReference (syl.size() - 1).numCoda, phones[i]);

        // Display pieces: the user's own hyphens when they match, otherwise split the letters.
        juce::StringArray pieces;
        pieces.addTokens (token, "-", "");
        pieces.removeEmptyStrings();
        if (pieces.size() != syl.size() || token.startsWithChar ('['))
            pieces = splitLetters (shownWord, syl.size());
        for (int k = 0; k < syl.size(); ++k)
            add (syl[k], pieces[k], k == 0);
    }

    // A melisma sings on the vowel before it; that syllable's ending (diphthong, final consonants) waits
    // for the last note of the melisma, as a choir sings it.
    for (int i = 0; i < sheet.count; ++i)
    {
        auto& s = sheet.syllables[(size_t) i];
        if (! s.hold)
            continue;
        if (i == 0)
        {
            s.vowel = shapeForChoice (2);
            continue;
        }
        auto& prev = sheet.syllables[(size_t) i - 1];
        s.vowel = prev.vowel;
        s.hasOffglide = prev.hasOffglide;
        s.offglide = prev.offglide;
        s.coda = prev.coda;
        s.numCoda = prev.numCoda;
        prev.hasOffglide = false;
        prev.numCoda = 0;
    }
}
} // namespace sunday

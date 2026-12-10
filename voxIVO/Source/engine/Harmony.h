// voxIVO — ARMONÍA. Todo lo musical, sin audio: tonalidad, nota objetivo y acorde.
//
//  · La melodía (la nota que cantas, ya afinada a la tonalidad) va SIEMPRE arriba: se entiende la letra y la
//    melodía no cambia. Las demás voces se colocan por debajo.
//  · Cada grado de la escala tiene un acorde fijo de la familia más segura de la tonalidad, el que mejor
//    encaja con los beats habituales: en mayor I · IV · V, en menor i · iv · VI · VII. Nunca disminuidos.
//  · Una voz a un semitono por debajo de la melodía (choque de segunda menor) baja una octava: el color del
//    acorde se mantiene y no hay roce.
//  · Mientras DETECT aún escucha la tonalidad, sólo se usan quintas y octavas (válidas en cualquier tonalidad):
//    nunca suena un acorde equivocado.
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <string>

namespace voxivo
{
enum class Voices { solo = 0, triad = 1, seventh = 2, rich = 3 };

// Lista corta de notas de tamaño fijo: el acorde se calcula en el hilo de audio sin reservar memoria
struct NoteList
{
    std::array<int, 16> d {};
    int n = 0;
    void push_back (int x) { if (n < 16) d[(size_t) n++] = x; }
    int size() const { return n; }
    bool empty() const { return n == 0; }
    int& operator[] (int i) { return d[(size_t) i]; }
    int operator[] (int i) const { return d[(size_t) i]; }
    int* begin() { return d.data(); }
    int* end() { return d.data() + n; }
    const int* begin() const { return d.data(); }
    const int* end() const { return d.data() + n; }
    int front() const { return d[0]; }
    void insertFront (int x) { if (n >= 16) return; for (int i = n; i > 0; --i) d[(size_t) i] = d[(size_t) i - 1]; d[0] = x; ++n; }
    void eraseAt (int i) { for (int j = i; j < n - 1; ++j) d[(size_t) j] = d[(size_t) j + 1]; --n; }
    void sortUnique() { std::sort (begin(), end()); n = (int) (std::unique (begin(), end()) - begin()); }
    bool contains (int x) const { for (int i = 0; i < n; ++i) if (d[(size_t) i] == x) return true; return false; }
    bool operator== (const NoteList& o) const { if (n != o.n) return false; for (int i = 0; i < n; ++i) if (d[(size_t) i] != o.d[(size_t) i]) return false; return true; }
    bool operator!= (const NoteList& o) const { return ! (*this == o); }
};

struct Key
{
    int root = 0;        // 0 = C … 11 = B
    bool minor = false;
    bool operator== (const Key& o) const { return root == o.root && minor == o.minor; }
};

inline const std::array<int, 7>& scaleSteps (bool minor)
{
    static const std::array<int, 7> maj { 0, 2, 4, 5, 7, 9, 11 }, min { 0, 2, 3, 5, 7, 8, 10 };
    if (minor) return min;
    return maj;
}

inline int pc (int midi) { return ((midi % 12) + 12) % 12; }

// Grado (0..6) de una clase de nota en la tonalidad, o −1 si no pertenece
inline int degreeOf (int pitchClass, const Key& k)
{
    const auto& s = scaleSteps (k.minor);
    for (int d = 0; d < 7; ++d) if (pc (k.root + s[(size_t) d]) == pitchClass) return d;
    return -1;
}

// Nota de la escala más cercana a una altura (midi con decimales). Con empate, la de abajo.
inline int nearestScaleNote (double midi, const Key& k)
{
    const int base = (int) std::floor (midi);
    int best = base; double bestD = 1e9;
    for (int n = base - 2; n <= base + 3; ++n)
        if (degreeOf (pc (n), k) >= 0)
        {
            const double d = std::abs (midi - n);
            if (d < bestD - 1e-9) { bestD = d; best = n; }
        }
    return best;
}

// Acorde para cada grado de la melodía (grado de la raíz del acorde)
inline int chordRootDegree (int melodyDegree, bool minor)
{
    //                         1  2  3  4  5  6  7
    static const int maj[7] { 0, 4, 0, 3, 0, 3, 4 };   // I V I IV I IV V
    static const int min[7] { 0, 6, 0, 3, 0, 5, 6 };   // i VII i iv i VI VII
    const int* table = minor ? &min[0] : &maj[0];   // (con «cond ? arrayA : arrayB»[i] GCC 13 devuelve 0: se evita)
    return table[std::clamp (melodyDegree, 0, 6)];
}

struct Chord
{
    NoteList notes;           // midi, de grave a agudo; la última es la melodía
    int root = 0;             // clase de nota de la raíz
    int quality = 0;          // 0 mayor, 1 menor, 2 quinta (sin tercera: tonalidad aún desconocida), 3 sólo la nota
    bool seventh = false, maj7 = false, add9 = false;
    int melody = 60;
    int rootDegree = -1;      // grado de la escala de la raíz (−1: sin tonalidad o SOLO)
    bool operator== (const Chord& o) const { return notes == o.notes; }
};

// Clases de nota del acorde diatónico de tres o cuatro notas sobre un grado
inline NoteList diatonicChord (int rootDegree, const Key& k, bool withSeventh, bool withNinth)
{
    const auto& s = scaleSteps (k.minor);
    NoteList out;
    auto at = [&] (int step) { return pc (k.root + s[(size_t) ((rootDegree + step) % 7)]); };
    out.push_back (at (0)); out.push_back (at (2)); out.push_back (at (4));
    if (withSeventh) out.push_back (at (6));
    if (withNinth) out.push_back (at (1));
    return out;
}

// Voces interiores: bajando desde la melodía, las notas del acorde que no son la melodía (sin duplicarla)
inline NoteList voicesBelow (int melody, const NoteList& pcs, int count)
{
    NoteList v;
    for (int n = melody - 1; v.size() < count && n > melody - 36; --n)
        if (pc (n) != pc (melody) && pcs.contains (pc (n))) v.push_back (n);
    std::sort (v.begin(), v.end());
    return v;
}

// Sin roces: una voz a un semitono de la de arriba (o a un tono justo bajo la melodía o en la zona grave, donde
// emborrona) baja una octava; si así quedaría demasiado grave, se quita (el acorde suena limpio, no turbio)
inline void spreadClusters (NoteList& v, int melody)
{
    for (int pass = 0; pass < 6; ++pass)
    {
        v.sortUnique();
        bool changed = false;
        for (int i = v.size() - 1; i >= 0; --i)
        {
            const bool top = i == v.size() - 1;
            const int above = top ? melody : v[i + 1];
            const int gap = above - v[i];
            if (gap <= 1 || (gap == 2 && (top || v[i] < 55)))
            {
                v[i] -= 12;
                if (v[i] < 43) v.eraseAt (i);
                changed = true;
                break;
            }
        }
        if (! changed) break;
    }
    v.sortUnique();
}

// ¿La nota (clase de nota) pertenece al acorde diatónico sobre ese grado? (con la séptima si se usa)
// Con withNinth también vale la novena (si es mayor: Fm con Sol arriba es Fm9 y suena bien; Do con Re♭ rasca).
inline bool chordHas (int rootDegree, const Key& k, bool withSeventh, int pitchClass, bool withNinth = false)
{
    if (rootDegree < 0) return false;
    if (diatonicChord (rootDegree, k, withSeventh, false).contains (pc (pitchClass))) return true;
    if (! withNinth) return false;
    const auto n = diatonicChord (rootDegree, k, false, true);
    return n[3] == pc (pitchClass) && pc (n[3] - n[0]) == 2;
}

// keepRootDegree: el acorde que suena ahora. Si la nota nueva pertenece a él, el acorde SE MANTIENE (sólo se
// mueven las voces): así cambia como en una canción, cuando la melodía sale del acorde, no en cada nota.
inline Chord buildChord (int melody, const Key& k, bool keyKnown, Voices voices, int keepRootDegree = -1)
{
    Chord c;
    c.melody = melody;
    if (voices == Voices::solo)
    {
        c.notes.push_back (melody); c.root = pc (melody); c.quality = 3;
        return c;
    }
    if (! keyKnown)
    {
        // tonalidad aún sin confirmar: quinta y octava por debajo (encajan con cualquier acorde que tenga esa nota)
        c.root = pc (melody); c.quality = 2;
        if (voices == Voices::rich) c.notes.push_back (melody - 24);
        if (voices != Voices::triad) c.notes.push_back (melody - 12);
        c.notes.push_back (melody - 5);
        c.notes.push_back (melody);
        return c;
    }
    int deg = degreeOf (pc (melody), k);
    if (deg < 0) deg = degreeOf (pc (nearestScaleNote (melody, k)), k);
    const bool sev = voices == Voices::seventh || voices == Voices::rich;
    const int rd = chordHas (keepRootDegree, k, sev, melody, sev) ? keepRootDegree : chordRootDegree (deg, k.minor);
    c.rootDegree = rd;
    const auto pcs = diatonicChord (rd, k, sev, false);
    c.root = pcs[0];
    c.quality = ((pcs[1] - pcs[0] + 12) % 12) == 3 ? 1 : 0;
    auto v = voicesBelow (melody, pcs, sev ? 3 : 2);
    spreadClusters (v, melody);
    // la séptima mayor a novena menor (o semitono) de otra voz rasca: esa nota de color se quita
    auto dropRubs = [&] (int colorPc)
    {
        for (int i = v.size() - 1; i >= 0; --i)
        {
            if (pc (v[i]) != colorPc) continue;
            bool rub = (melody - v[i]) % 12 == 1;
            for (int y : v) if (y != v[i] && std::abs (y - v[i]) % 12 == 1) rub = true;
            if (rub) v.eraseAt (i);
        }
    };
    if (sev) dropRubs (pcs[3]);
    if (sev)
    {
        // el nombre dice lo que suena: «7» sólo si la séptima ha quedado en el acorde (o es la melodía)
        bool has7 = pc (melody) == pcs[3];
        for (int x : v) if (pc (x) == pcs[3]) has7 = true;
        c.seventh = has7;
        c.maj7 = has7 && ((pcs[3] - pcs[0] + 12) % 12) == 11;
    }
    // novena donde no roce con ninguna voz (en 7TH sustituye a una séptima que rascaba: «add9»)
    const int ninthPc = diatonicChord (rd, k, false, true)[3];
    if (pc (melody) == ninthPc) c.add9 = true;   // la melodía es la novena del acorde que se mantiene
    auto placeNinth = [&]
    {
        if (c.add9 || pc (melody) == ninthPc) return;
        for (int n9 = melody - 3; n9 > melody - 24; --n9)
        {
            if (pc (n9) != ninthPc) continue;
            bool ok = (melody - n9) % 12 != 1;
            for (int x : v) if (std::abs (x - n9) <= 2 || std::abs (x - n9) % 12 == 1) ok = false;
            if (ok && n9 >= 50) { v.push_back (n9); c.add9 = true; v.sortUnique(); }
            return;
        }
    };
    if (voices == Voices::seventh && ! c.seventh) placeNinth();
    if (voices == Voices::rich)
    {
        // RICH: novena y bajo en la raíz por debajo de todo
        placeNinth();
        std::sort (v.begin(), v.end());
        const int lowest = v.empty() ? melody : v.front();
        int bass = lowest - 5; while (pc (bass) != c.root) --bass;
        while (bass < 36 && bass + 12 <= lowest - 3) bass += 12;
        if (bass >= 31) v.insertFront (bass);
        // siempre el mismo número de voces (bajo + 3 + melodía): si sobra una, se quita una nota doblada de en medio;
        // si falta (la novena o la séptima no cabían limpias), se dobla la quinta o la fundamental en un hueco.
        // Así el pad no gana ni pierde cuerpo entre acordes.
        constexpr int richSize = 5;
        while (v.size() + 1 > richSize)
        {
            int drop = -1;
            for (int i = v.size() - 1; i >= 1 && drop < 0; --i)   // el bajo (0) no se toca
            {
                int same = pc (v[i]) == pc (melody) ? 1 : 0;
                for (int j = 0; j < v.size(); ++j) if (j != i && pc (v[j]) == pc (v[i])) ++same;
                if (same > 0) drop = i;
            }
            if (drop < 0) break;
            v.eraseAt (drop);
        }
        for (int fill = 0; fill < 3 && v.size() + 1 < richSize; ++fill)
        {
            bool placed = false;
            for (int which : { 2, 0, 1 })
            {
                for (int n = melody - 3; n >= 43 && ! placed; --n)
                {
                    if (pc (n) != pcs[which] || n == melody) continue;
                    const int room = n < 52 ? 5 : 3;   // abajo, más separación (si no, emborrona)
                    bool ok = (melody - n) % 12 != 1;
                    for (int x : v) if (x == n || std::abs (x - n) < room || std::abs (x - n) % 12 == 1) ok = false;
                    if (ok) { v.push_back (n); v.sortUnique(); placed = true; }
                }
                if (placed) break;
            }
            if (! placed) break;
        }
    }
    v.push_back (melody);
    c.notes = v;
    return c;
}

// ------------------------------------------------------------------------------------------- nombres
inline const char* noteName (int pitchClass)
{
    static const char* n[12] = { "C", "D\xe2\x99\xad", "D", "E\xe2\x99\xad", "E", "F", "G\xe2\x99\xad", "G", "A\xe2\x99\xad", "A", "B\xe2\x99\xad", "B" };
    return n[pc (pitchClass)];
}
// «Fm» + «7» (la extensión va aparte para dibujarla más pequeña)
inline std::pair<std::string, std::string> chordName (const Chord& c)
{
    std::string base = noteName (c.root), ext;
    if (c.quality == 1) base += "m";
    if (c.quality == 2) ext = "5";
    if (c.seventh) ext = c.maj7 ? "maj7" : "7";
    if (c.add9) ext += c.seventh ? "(9)" : "add9";
    return { base, ext };
}

// ------------------------------------------------------------------------------------------- tonalidad
// Krumhansl-Kessler. Recibe cuánto tiempo (segundos) se ha cantado cada clase de nota.
struct KeyGuess { Key key; float score = -2.0f, margin = 0.0f; };

inline KeyGuess guessKey (const std::array<float, 12>& hist)
{
    static const float maj[12] = { 6.35f, 2.23f, 3.48f, 2.33f, 4.38f, 4.09f, 2.52f, 5.19f, 2.39f, 3.66f, 2.29f, 2.88f };
    static const float min[12] = { 6.33f, 2.68f, 3.52f, 5.38f, 2.60f, 3.53f, 2.54f, 4.75f, 3.98f, 2.69f, 3.34f, 3.17f };
    auto corr = [&] (const float* prof, int r)
    {
        float mx = 0, mp = 0;
        for (int i = 0; i < 12; ++i) { mx += hist[(size_t) ((i + r) % 12)]; mp += prof[i]; }
        mx /= 12; mp /= 12;
        float num = 0, dx = 0, dp = 0;
        for (int i = 0; i < 12; ++i)
        {
            const float a = hist[(size_t) ((i + r) % 12)] - mx, b = prof[i] - mp;
            num += a * b; dx += a * a; dp += b * b;
        }
        return dx > 0 && dp > 0 ? num / std::sqrt (dx * dp) : -1.0f;
    };
    float sc[2][12];
    KeyGuess g;
    for (int m = 0; m < 2; ++m)
        for (int r = 0; r < 12; ++r)
        {
            sc[m][r] = corr (m ? &min[0] : &maj[0], r);
            if (sc[m][r] > g.score) { g.score = sc[m][r]; g.key = { r, m == 1 }; }
        }
    // la relativa (mismas notas) no cuenta como «segunda opción»: da los mismos acordes
    const Key rel = g.key.minor ? Key { (g.key.root + 3) % 12, false } : Key { (g.key.root + 9) % 12, true };
    float second = -2.0f;
    for (int m = 0; m < 2; ++m)
        for (int r = 0; r < 12; ++r)
        {
            const Key me { r, m == 1 };
            if (me == g.key || me == rel) continue;
            second = std::max (second, sc[m][r]);
        }
    g.margin = g.score - second;
    return g;
}
} // namespace voxivo

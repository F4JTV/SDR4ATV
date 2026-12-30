// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Kristijonas Adomaitis and OnAir contributors
//
// Modified for SDR4ATV (2026): the functions of fec_proto.h that OnAir gets from
// its Rust crate (rust/onair_fec), translated to C++ so that SDR4ATV needs no
// Rust compiler. Same algorithms, same results (tests/fec_golden.cpp compares
// both). Only what the television receivers use: the Reed-Solomon code of DVB,
// the BCH codes and the LDPC tables of DVB-S2 and DVB-T2.
#include "dect2/fec/fec_proto.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <new>

namespace dect2::fecp {

// ---- Reed-Solomon RS(204,188), t = 8, roots alpha^0 .. alpha^15, field 0x11D --
namespace {

constexpr int kR = 16;

struct Gf256 {
    uint8_t exp[512], log[256];
    Gf256()
    {
        std::memset(log, 0, sizeof log);
        unsigned x = 1;
        for (int i = 0; i < 255; i++) {
            exp[i] = uint8_t(x);
            log[x] = uint8_t(i);
            x <<= 1;
            if (x & 0x100)
                x ^= 0x11D;
        }
        for (int i = 255; i < 512; i++)
            exp[i] = exp[i - 255];
    }
    uint8_t mul(uint8_t a, uint8_t b) const { return a && b ? exp[log[a] + log[b]] : uint8_t(0); }
    uint8_t inv(uint8_t a) const { return a ? exp[255 - log[a]] : uint8_t(0); }
};

const Gf256& gf()
{
    static const Gf256 g;
    return g;
}

// rows[v][j] = v * g_(R-1-j), g(x) = x^R + g_(R-1) x^(R-1) + ... + g_0
struct RsRows {
    uint8_t rows[256][kR];
    RsRows()
    {
        const Gf256& f = gf();
        uint8_t p[33] = { 1 };
        for (int i = 0; i < kR; i++) { // multiply by (x + alpha^i)
            uint8_t n[33] = {};
            for (int j = 0; j <= i; j++) {
                n[j + 1] ^= p[j];
                n[j] ^= f.mul(p[j], f.exp[i]);
            }
            std::memcpy(p, n, sizeof p);
        }
        for (int v = 0; v < 256; v++)
            for (int j = 0; j < kR; j++)
                rows[v][j] = f.mul(uint8_t(v), p[kR - 1 - j]);
    }
};

const RsRows& rsRows()
{
    static const RsRows r;
    return r;
}

// Remainder of the k first bytes of w (then the R following ones) modulo g(x)
void rsRemainder(const uint8_t* w, int n, uint8_t* rem)
{
    const RsRows& t = rsRows();
    uint8_t b[255 + 32] = {};
    std::memcpy(b, w, size_t(n));
    const int k = n - kR;
    for (int i = 0; i < k; i++) {
        const uint8_t fb = b[i];
        if (!fb)
            continue;
        const uint8_t* row = t.rows[fb];
        for (int j = 0; j < kR; j++)
            b[i + 1 + j] ^= row[j];
    }
    std::memcpy(rem, b + k, kR);
}

// False when the word is a codeword; otherwise the syndromes S_i = r(alpha^i)
bool rsSyndromes(const uint8_t* w, int n, uint8_t* s)
{
    const Gf256& f = gf();
    uint8_t rem[kR];
    rsRemainder(w, n, rem);
    if (std::all_of(rem, rem + kR, [](uint8_t x) { return x == 0; }))
        return false;
    for (int i = 0; i < kR; i++) {
        uint8_t a = 0;
        for (int j = 0; j < kR; j++)
            a = uint8_t(f.mul(a, f.exp[i]) ^ rem[j]);
        s[i] = a;
    }
    return true;
}

int rsDecode(uint8_t* r, int n)
{
    const Gf256& f = gf();
    uint8_t s[kR];
    if (!rsSyndromes(r, n, s))
        return 0;
    // Berlekamp-Massey
    std::array<uint8_t, 33> c{}, bb{};
    c[0] = bb[0] = 1;
    int l = 0, m = 1;
    uint8_t b = 1;
    for (int i = 0; i < kR; i++) {
        uint8_t d = s[i];
        for (int j = 1; j <= l; j++)
            d ^= f.mul(c[size_t(j)], s[i - j]);
        if (!d) {
            m++;
            continue;
        }
        const std::array<uint8_t, 33> t = c;
        const uint8_t coef = f.mul(d, f.inv(b));
        for (int j = 0; j <= kR && j + m <= kR; j++)
            c[size_t(j + m)] ^= f.mul(coef, bb[size_t(j)]);
        if (2 * l <= i) {
            l = i + 1 - l;
            bb = t;
            b = d;
            m = 1;
        } else {
            m++;
        }
    }
    if (l > kR / 2)
        return -1;
    // Chien search: an error at power p (byte n-1-p) when C(alpha^-p) = 0
    int pos[kR / 2], cnt = 0;
    for (int p = 0; p < n; p++) {
        const uint8_t x = f.exp[(255 - p) % 255];
        uint8_t v = 0;
        for (int i = l; i >= 0; i--)
            v = uint8_t(f.mul(v, x) ^ c[size_t(i)]);
        if (v == 0) {
            if (cnt >= kR / 2)
                return -1;
            pos[cnt++] = p;
        }
    }
    if (cnt != l)
        return -1;
    // Forney
    uint8_t om[kR];
    for (int i = 0; i < kR; i++) {
        uint8_t a = 0;
        for (int j = 0; j <= std::min(i, l); j++)
            a ^= f.mul(c[size_t(j)], s[i - j]);
        om[i] = a;
    }
    for (int q = 0; q < cnt; q++) {
        const int p = pos[q];
        const uint8_t xp = f.exp[p % 255], xi = f.exp[(255 - p) % 255];
        uint8_t num = 0;
        for (int i = kR - 1; i >= 0; i--)
            num = uint8_t(f.mul(num, xi) ^ om[i]);
        uint8_t den = 0;
        for (int i = 1; i <= l; i += 2)
            den ^= f.mul(c[size_t(i)], f.exp[((255 - p) * (i - 1)) % 255]);
        if (!den)
            return -1;
        r[n - 1 - p] ^= f.mul(f.mul(num, xp), f.inv(den));
    }
    uint8_t s2[kR];
    return rsSyndromes(r, n, s2) ? -1 : cnt;
}

} // namespace

void rs204Encode(const uint8_t* in, uint8_t* out)
{
    uint8_t w[204] = {};
    std::memcpy(w, in, 188);
    uint8_t rem[kR];
    rsRemainder(w, 204, rem); // of data * x^16
    std::memmove(out, in, 188);
    std::memcpy(out + 188, rem, kR);
}

int rs204Decode(uint8_t* r) { return rsDecode(r, 204); }

// ---- Binary BCH codes of DVB-S2 / DVB-T2 -------------------------------------
namespace {

constexpr int kW = 3;     // words of the shift register: at most 16 * 12 bits
constexpr int kMaxT = 12;

// EN 302 755, tables 6a and 6b: minimal polynomials, coefficient of x^0 first
const uint8_t kNormal[12][17] = {
    { 1, 0, 1, 1, 0, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1 }, { 1, 1, 0, 0, 1, 1, 1, 0, 1, 0, 0, 0, 0, 0, 0, 0, 1 },
    { 1, 0, 1, 1, 1, 1, 0, 1, 1, 1, 1, 1, 0, 0, 0, 0, 1 }, { 1, 0, 1, 0, 1, 0, 1, 0, 0, 1, 0, 1, 1, 0, 1, 0, 1 },
    { 1, 1, 1, 1, 0, 1, 0, 0, 1, 1, 1, 1, 1, 0, 0, 0, 1 }, { 1, 0, 1, 0, 1, 1, 0, 1, 1, 1, 1, 0, 1, 1, 1, 1, 1 },
    { 1, 0, 1, 0, 0, 1, 1, 0, 1, 1, 1, 1, 0, 1, 0, 1, 1 }, { 1, 1, 1, 0, 0, 1, 1, 0, 1, 1, 0, 0, 1, 1, 1, 0, 1 },
    { 1, 0, 0, 0, 0, 1, 0, 1, 0, 1, 1, 1, 0, 0, 0, 0, 1 }, { 1, 1, 1, 0, 0, 1, 0, 1, 1, 0, 1, 0, 1, 1, 1, 0, 1 },
    { 1, 0, 1, 1, 0, 1, 0, 0, 0, 1, 0, 1, 1, 1, 0, 0, 1 }, { 1, 1, 0, 0, 0, 1, 1, 1, 0, 1, 0, 1, 1, 0, 0, 0, 1 },
};
const uint8_t kShort[12][15] = {
    { 1, 1, 0, 1, 0, 1, 0, 0, 0, 0, 0, 0, 0, 0, 1 }, { 1, 0, 0, 0, 0, 0, 1, 0, 1, 0, 0, 1, 0, 0, 1 },
    { 1, 1, 1, 0, 0, 0, 1, 0, 0, 1, 1, 0, 0, 0, 1 }, { 1, 0, 0, 0, 1, 0, 0, 1, 1, 0, 1, 0, 1, 0, 1 },
    { 1, 0, 1, 0, 1, 0, 1, 0, 1, 1, 0, 1, 0, 1, 1 }, { 1, 0, 0, 1, 0, 0, 0, 1, 1, 1, 0, 0, 0, 1, 1 },
    { 1, 0, 1, 0, 0, 1, 1, 1, 0, 0, 1, 1, 0, 1, 1 }, { 1, 0, 0, 0, 0, 1, 0, 0, 1, 1, 1, 1, 0, 0, 1 },
    { 1, 1, 1, 1, 0, 0, 0, 0, 0, 1, 1, 0, 0, 0, 1 }, { 1, 0, 0, 1, 0, 0, 1, 0, 0, 1, 0, 1, 1, 0, 1 },
    { 1, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 1, 1, 0, 1 }, { 1, 1, 1, 1, 0, 1, 1, 1, 1, 0, 1, 0, 0, 1, 1 },
};

struct BchCtx {
    int t, deg, words;
    uint32_t nField;       // 2^m - 1
    uint16_t exp[65535];   // alpha^i
    uint16_t log[65536];
    uint64_t gw[kW];       // generator without its highest term
    uint64_t mask;         // of the highest word
    uint64_t tab[256][kW]; // (v(x) * x^deg) mod g(x)

    void init(bool shortFrame, int tt)
    {
        const int m = shortFrame ? 14 : 16;
        const uint32_t prim = shortFrame ? 0x402B : 0x1002D;
        t = tt;
        deg = m * tt;
        words = (deg + 63) / 64;
        nField = (1u << m) - 1;
        std::memset(log, 0, sizeof log);
        std::memset(exp, 0, sizeof exp);
        uint32_t x = 1;
        for (uint32_t i = 0; i < nField; i++) {
            exp[i] = uint16_t(x);
            log[x] = uint16_t(i);
            x <<= 1;
            if (x & (1u << m))
                x ^= prim;
        }
        uint8_t g[256] = { 1 };
        int glen = 1;
        for (int k = 0; k < tt; k++) {
            uint8_t out[256] = {};
            for (int i = 0; i < glen; i++)
                if (g[i])
                    for (int j = 0; j <= m; j++)
                        out[i + j] ^= shortFrame ? kShort[k][j] : kNormal[k][j];
            glen += m;
            std::memcpy(g, out, sizeof g);
        }
        std::memset(gw, 0, sizeof gw);
        for (int i = 0; i < deg; i++)
            if (g[i])
                gw[i >> 6] |= uint64_t(1) << (i & 63);
        mask = (deg & 63) ? (uint64_t(1) << (deg & 63)) - 1 : ~uint64_t(0);
        for (int v = 0; v < 256; v++) {
            uint64_t r[kW] = {};
            for (int b = 7; b >= 0; b--)
                stepBit(r, uint64_t(v >> b) & 1);
            for (int i = 0; i < deg; i++)
                stepBit(r, 0);
            std::memcpy(tab[v], r, sizeof r);
        }
    }

    uint32_t mul(uint32_t a, uint32_t b) const
    {
        if (!a || !b)
            return 0;
        uint32_t i = uint32_t(log[a]) + log[b];
        if (i >= nField)
            i -= nField;
        return exp[i];
    }

    void stepBit(uint64_t* r, uint64_t bit) const
    {
        const uint64_t top = (r[(deg - 1) >> 6] >> ((deg - 1) & 63)) & 1;
        for (int w = words - 1; w > 0; w--)
            r[w] = (r[w] << 1) | (r[w - 1] >> 63);
        r[0] = (r[0] << 1) | bit;
        r[words - 1] &= mask;
        if (top)
            for (int w = 0; w < words; w++)
                r[w] ^= gw[w];
    }

    void stepByte(uint64_t* r, uint64_t byte) const
    {
        const int hb = deg - 8, hw = hb >> 6, ho = hb & 63;
        uint64_t v = r[hw] >> ho;
        if (ho > 56 && hw + 1 < words)
            v |= r[hw + 1] << (64 - ho);
        const uint64_t* tt = tab[v & 0xFF];
        for (int w = words - 1; w > 0; w--)
            r[w] = (r[w] << 8) | (r[w - 1] >> 56);
        r[0] = (r[0] << 8) | byte;
        r[words - 1] &= mask;
        for (int w = 0; w < words; w++)
            r[w] ^= tt[w];
    }

    // (bits, then 'zeros' zero bits) mod g(x)
    void remainder(const uint8_t* bits, size_t n, int zeros, uint64_t* r) const
    {
        std::memset(r, 0, sizeof(uint64_t) * kW);
        size_t i = 0;
        for (; i + 8 <= n; i += 8) {
            uint64_t byte = 0;
            for (int j = 0; j < 8; j++)
                byte = (byte << 1) | (bits[i + size_t(j)] & 1);
            stepByte(r, byte);
        }
        for (; i < n; i++)
            stepBit(r, bits[i] & 1);
        for (int z = 0; z < zeros / 8; z++)
            stepByte(r, 0);
        for (int z = 0; z < zeros % 8; z++)
            stepBit(r, 0);
    }
};

} // namespace

Bch::Bch(bool shortFrame, int t) : deg_((shortFrame ? 14 : 16) * t)
{
    if (t < 1 || t > kMaxT) {
        std::fprintf(stderr, "fec: BCH t = %d is not supported\n", t);
        std::abort();
    }
    rsctx_.assign(sizeof(BchCtx) / 8 + 1, 0);
    (new (rsctx_.data()) BchCtx)->init(shortFrame, t);
}

void Bch::encode(std::vector<uint8_t>& bits, int k) const
{
    const BchCtx& c = *reinterpret_cast<const BchCtx*>(rsctx_.data());
    const size_t kk = k < 0 ? 0 : std::min(size_t(k), bits.size());
    bits.resize(kk + size_t(deg_));
    uint64_t r[kW];
    c.remainder(bits.data(), kk, deg_, r);
    for (int i = 0; i < deg_; i++) {
        const int p = deg_ - 1 - i;
        bits[kk + size_t(i)] = uint8_t((r[p >> 6] >> (p & 63)) & 1);
    }
}

int Bch::decode(std::vector<uint8_t>& bits) const
{
    const BchCtx& ctx = *reinterpret_cast<const BchCtx*>(rsctx_.data());
    const size_t n = bits.size();
    const int t = ctx.t;
    const uint32_t nf = ctx.nField;
    uint64_t rem[kW];
    ctx.remainder(bits.data(), n, 0, rem);
    if (!(rem[0] | rem[1] | rem[2]))
        return 0;
    // syndromes S_1 .. S_2t
    uint32_t s[2 * kMaxT + 1] = {};
    for (int j = 1; j <= 2 * t; j++) {
        uint32_t a = 0, e = 0;
        for (int i = 0; i < ctx.deg; i++) {
            if ((rem[i >> 6] >> (i & 63)) & 1)
                a ^= ctx.exp[e];
            e += uint32_t(j);
            if (e >= nf)
                e -= nf;
        }
        s[j] = a;
    }
    // Berlekamp-Massey
    const int csz = 2 * t + 2;
    std::array<uint32_t, 2 * kMaxT + 2> c{}, bb{};
    c[0] = bb[0] = 1;
    int l = 0, mm = 1;
    uint32_t b = 1;
    for (int nn = 0; nn < 2 * t; nn++) {
        uint32_t d = s[nn + 1];
        for (int i = 1; i <= l; i++)
            d ^= ctx.mul(c[size_t(i)], s[nn + 1 - i]);
        if (!d) {
            mm++;
            continue;
        }
        const auto tmp = c;
        const uint32_t coef = ctx.mul(d, ctx.exp[(nf - ctx.log[b]) % nf]);
        for (int i = 0; i + mm < csz; i++)
            if (bb[size_t(i)])
                c[size_t(i + mm)] ^= ctx.mul(coef, bb[size_t(i)]);
        if (2 * l <= nn) {
            l = nn + 1 - l;
            bb = tmp;
            b = d;
            mm = 1;
        } else {
            mm++;
        }
    }
    if (l > t)
        return -1;
    // Chien search, in blocks of positions, one coefficient after the other
    size_t pos[kMaxT];
    int cnt = 0, nt = 0;
    uint32_t ex[kMaxT + 1], st[kMaxT + 1];
    for (int i = 0; i <= l; i++)
        if (c[size_t(i)]) {
            ex[nt] = ctx.log[c[size_t(i)]];
            st[nt++] = (nf - uint32_t(i)) % nf;
        }
    constexpr size_t kBlock = 256;
    for (size_t p0 = 0; p0 < n; p0 += kBlock) {
        const size_t len = std::min(kBlock, n - p0);
        uint16_t acc[kBlock] = {};
        for (int k = 0; k < nt; k++) {
            uint32_t e = ex[k];
            const uint32_t step = st[k];
            for (size_t q = 0; q < len; q++) {
                acc[q] ^= ctx.exp[e];
                e += step;
                if (e >= nf)
                    e -= nf;
            }
            ex[k] = e;
        }
        for (size_t q = 0; q < len; q++)
            if (!acc[q]) {
                if (cnt < kMaxT)
                    pos[cnt] = p0 + q;
                cnt++;
            }
    }
    if (cnt != l)
        return -1;
    for (int i = 0; i < cnt; i++)
        bits[n - 1 - pos[i]] ^= 1;
    return l;
}

// ---- LDPC parity-check tables --------------------------------------------------
bool ldpcBuild(int k, int n, const std::vector<std::vector<int>>& rows, LdpcTables& t)
{
    t = LdpcTables();
    constexpr int kGroup = 360;
    if (k < 0 || n <= k || (n - k) / kGroup == 0)
        return false;
    const int m = n - k, q = m / kGroup;
    size_t total = 0;
    for (const auto& r : rows) {
        total += r.size();
        for (int a : r)
            if (a < 0)
                return false;
    }
    t.m = m;
    t.q = q;
    // layers: address modulo q, in the order of the table
    t.layerStart.assign(size_t(q) + 1, 0);
    for (const auto& r : rows)
        for (int a : r)
            t.layerStart[size_t(a % q) + 1]++;
    for (int l = 0; l < q; l++)
        t.layerStart[size_t(l) + 1] += t.layerStart[size_t(l)];
    t.layerGroup.resize(total);
    t.layerShift.resize(total);
    std::vector<int> cursor(t.layerStart.begin(), t.layerStart.end() - 1);
    for (size_t g = 0; g < rows.size(); g++)
        for (int a : rows[g]) {
            const size_t at = size_t(cursor[size_t(a % q)]++);
            t.layerGroup[at] = int(g);
            t.layerShift[at] = a / q;
        }
    // information edges, in the order group, bit, address
    t.encP.reserve(total * kGroup);
    t.encD.reserve(total * kGroup);
    int bit = 0;
    for (const auto& r : rows)
        for (int c = 0; c < kGroup; c++, bit++)
            for (int a : r) {
                t.encP.push_back((a + c * q) % m);
                t.encD.push_back(bit);
            }
    // variables of every check: information edges first, then the zig-zag pair
    t.chkStart.assign(size_t(m) + 1, 0);
    for (int p : t.encP)
        t.chkStart[size_t(p) + 1]++;
    for (int j = 0; j < m; j++)
        t.chkStart[size_t(j) + 1] += t.chkStart[size_t(j)] + (j > 0 ? 2 : 1);
    t.chkVar.resize(size_t(t.chkStart[size_t(m)]));
    cursor.assign(t.chkStart.begin(), t.chkStart.end() - 1);
    for (size_t e = 0; e < t.encP.size(); e++)
        t.chkVar[size_t(cursor[size_t(t.encP[e])]++)] = t.encD[e];
    for (int j = 0; j < m; j++) {
        t.chkVar[size_t(cursor[size_t(j)]++)] = k + j;
        if (j > 0)
            t.chkVar[size_t(cursor[size_t(j)]++)] = k + j - 1;
    }
    return true;
}

} // namespace dect2::fecp

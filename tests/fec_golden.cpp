// SPDX-License-Identifier: GPL-3.0-or-later
//
// Compares the C++ error-correction functions (src/third_party/onair/core/src/
// fec/fec_proto_cpp.cpp) with the Rust crate they were translated from
// (OnAir, rust/onair_fec, built as a static library). Developer test, not part
// of the build.
#include "dect2/fec/fec_proto.h"

#include <cstdio>
#include <cstring>
#include <random>
#include <string>

extern "C" {
bool onair_fec_rs_encode(int32_t, const uint8_t*, size_t, uint8_t*, size_t);
int32_t onair_fec_rs_decode(int32_t, uint8_t*, size_t);
size_t onair_fec_bch_ctx_size(void);
bool onair_fec_bch_init(uint8_t*, size_t, uint32_t, int32_t);
bool onair_fec_bch_encode(const uint8_t*, uint8_t*, size_t, size_t);
int32_t onair_fec_bch_decode(const uint8_t*, uint8_t*, size_t);
bool onair_fec_ldpc_dims(size_t, size_t, size_t, size_t*);
struct Out {
    int32_t* cs; size_t ncs; int32_t* cv; size_t ncv; int32_t* ep; size_t nep; int32_t* ed; size_t ned;
    int32_t* ls; size_t nls; int32_t* lg; size_t nlg; int32_t* lh; size_t nlh;
};
bool onair_fec_ldpc_build(size_t, size_t, const uint32_t*, size_t, const int32_t*, size_t, Out*);
}

using namespace dect2::fecp;

static long bad = 0, done = 0;
static void check(bool ok, const char* what)
{
    done++;
    if (!ok && bad++ < 10)
        std::printf("DIFFERENT: %s\n", what);
}

int main()
{
    std::mt19937 rng(1);
    for (int it = 0; it < 200000; it++) {
        uint8_t in[188], a[204], b[204];
        for (auto& x : in)
            x = uint8_t(rng());
        rs204Encode(in, a);
        onair_fec_rs_encode(0, in, 188, b, 204);
        check(!std::memcmp(a, b, 204), "RS encoder");
        const int errors = int(rng() % 12);
        for (int e = 0; e < errors; e++)
            a[rng() % 204] ^= uint8_t(rng());
        std::memcpy(b, a, 204);
        const int ra = rs204Decode(a), rb = onair_fec_rs_decode(0, b, 204);
        check(ra == rb && !std::memcmp(a, b, 204), "RS decoder");
    }
    for (int sh = 0; sh < 2; sh++)
        for (int t = 1; t <= 12; t++) {
            Bch mine(sh, t);
            std::vector<uint64_t> ctx(onair_fec_bch_ctx_size() / 8 + 1);
            onair_fec_bch_init(reinterpret_cast<uint8_t*>(ctx.data()), ctx.size() * 8, uint32_t(sh), t);
            for (int it = 0; it < 60; it++) {
                const int k = sh ? 3072 + int(rng() % 11000) : 16008 + int(rng() % 42000);
                std::vector<uint8_t> a(size_t(k), 0), b;
                for (auto& x : a)
                    x = uint8_t(rng() & 1);
                b = a;
                mine.encode(a, k);
                b.resize(a.size());
                onair_fec_bch_encode(reinterpret_cast<uint8_t*>(ctx.data()), b.data(), b.size(), size_t(k));
                check(a == b, "BCH encoder");
                const int errors = int(rng() % 16);
                for (int e = 0; e < errors; e++)
                    a[rng() % a.size()] ^= 1;
                b = a;
                const int ra = mine.decode(a);
                const int rb = onair_fec_bch_decode(reinterpret_cast<uint8_t*>(ctx.data()), b.data(), b.size());
                check(ra == rb && a == b, "BCH decoder");
            }
        }
    for (int it = 0; it < 60; it++) {
        const int n = it & 1 ? 16200 : 64800;
        const int groups = 1 + int(rng() % uint32_t(n / 360 - 2)), k = groups * 360, m = n - k;
        std::vector<std::vector<int>> rows(static_cast<size_t>(groups));
        std::vector<uint32_t> len;
        std::vector<int32_t> addrs;
        for (auto& r : rows) {
            r.resize(1 + rng() % 13);
            for (auto& x : r)
                x = int(rng() % uint32_t(m));
            len.push_back(uint32_t(r.size()));
            addrs.insert(addrs.end(), r.begin(), r.end());
        }
        LdpcTables a;
        const bool ok = ldpcBuild(k, n, rows, a);
        size_t d[5];
        check(ok && onair_fec_ldpc_dims(size_t(k), size_t(n), addrs.size(), d), "LDPC dimensions");
        LdpcTables b;
        b.m = int(d[0]);
        b.q = int(d[1]);
        b.chkStart.resize(d[0] + 1); b.chkVar.resize(d[4]); b.encP.resize(d[3]); b.encD.resize(d[3]);
        b.layerStart.resize(d[1] + 1); b.layerGroup.resize(addrs.size()); b.layerShift.resize(addrs.size());
        Out o{ b.chkStart.data(), b.chkStart.size(), b.chkVar.data(), b.chkVar.size(), b.encP.data(), b.encP.size(),
               b.encD.data(), b.encD.size(), b.layerStart.data(), b.layerStart.size(), b.layerGroup.data(),
               b.layerGroup.size(), b.layerShift.data(), b.layerShift.size() };
        onair_fec_ldpc_build(size_t(k), size_t(n), len.data(), len.size(), addrs.data(), addrs.size(), &o);
        check(a.m == b.m && a.q == b.q && a.chkStart == b.chkStart && a.chkVar == b.chkVar && a.encP == b.encP &&
                  a.encD == b.encD && a.layerStart == b.layerStart && a.layerGroup == b.layerGroup &&
                  a.layerShift == b.layerShift, "LDPC tables");
    }
    std::printf("%ld comparisons, %ld different\n", done, bad);
    return bad != 0;
}

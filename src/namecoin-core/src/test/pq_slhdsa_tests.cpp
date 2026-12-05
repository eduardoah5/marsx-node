// Copyright (c) 2026 The MarsX developers
// Distributed under the MIT software license, see the accompanying
// file COPYING or https://opensource.org/license/mit/.

#include <slhdsa_sha2_128s.h>

#include <boost/test/unit_test.hpp>

#include <cstdint>
#include <fstream>
#include <optional>
#include <string>
#include <vector>

#ifndef SLHDSA_ACVP_PATH
#error SLHDSA_ACVP_PATH must point at the trimmed NIST SLH-DSA-SHA2-128s vector file
#endif

using U8 = std::uint8_t;

namespace {

struct Case {
    std::string kind;
    int tg{-1};
    int tc{-1};
    int expect{-1};
    std::string iface;
    std::string prehash;
    int deterministic{-1};
    std::vector<U8> pk;
    std::vector<U8> sk;
    std::vector<U8> sk_seed;
    std::vector<U8> sk_prf;
    std::vector<U8> pk_seed;
    std::vector<U8> msg;
    std::vector<U8> ctx;
    std::vector<U8> sig;
    bool saw_msg{false};
    bool saw_ctx{false};
};

int HexVal(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

std::optional<std::vector<U8>> DecodeHex(const std::string& hex)
{
    if (hex.size() % 2 != 0) return std::nullopt;
    std::vector<U8> out(hex.size() / 2);
    for (std::size_t i = 0; i < out.size(); ++i) {
        const int hi = HexVal(hex[i * 2]);
        const int lo = HexVal(hex[i * 2 + 1]);
        if (hi < 0 || lo < 0) return std::nullopt;
        out[i] = static_cast<U8>((hi << 4) | lo);
    }
    return out;
}

void SetField(Case& c, const std::string& key, const std::string& val)
{
    const auto bin = DecodeHex(val);
    BOOST_REQUIRE(bin.has_value());
    if (key == "pk") c.pk = *bin;
    else if (key == "sk") c.sk = *bin;
    else if (key == "skSeed") c.sk_seed = *bin;
    else if (key == "skPrf") c.sk_prf = *bin;
    else if (key == "pkSeed") c.pk_seed = *bin;
    else if (key == "message") {
        c.msg = *bin;
        c.saw_msg = true;
    } else if (key == "context") {
        c.ctx = *bin;
        c.saw_ctx = true;
    } else if (key == "signature") c.sig = *bin;
    else BOOST_FAIL("unknown vector field " << key);
}

std::vector<Case> LoadVectors()
{
    std::ifstream in(SLHDSA_ACVP_PATH);
    BOOST_REQUIRE_MESSAGE(in, "cannot open " << SLHDSA_ACVP_PATH);
    std::vector<Case> cases;
    Case cur;
    bool in_case = false;
    std::string line;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty() || line[0] == '#') continue;
        if (!in_case) {
            std::string rest = line;
            const auto sp = rest.find(' ');
            cur = Case{};
            cur.kind = sp == std::string::npos ? rest : rest.substr(0, sp);
            BOOST_REQUIRE(cur.kind == "SIGVER" || cur.kind == "SIGGEN" || cur.kind == "KEYGEN");
            std::string header = sp == std::string::npos ? std::string{} : rest.substr(sp + 1);
            while (!header.empty()) {
                const auto cut = header.find(' ');
                const std::string tok = cut == std::string::npos ? header : header.substr(0, cut);
                header = cut == std::string::npos ? std::string{} : header.substr(cut + 1);
                const auto eq = tok.find('=');
                BOOST_REQUIRE(eq != std::string::npos);
                const std::string key = tok.substr(0, eq);
                const std::string val = tok.substr(eq + 1);
                if (key == "tg") cur.tg = std::stoi(val);
                else if (key == "tc") cur.tc = std::stoi(val);
                else if (key == "expect") cur.expect = std::stoi(val);
                else if (key == "iface") cur.iface = val;
                else if (key == "prehash") cur.prehash = val;
                else if (key == "deterministic") cur.deterministic = std::stoi(val);
                else BOOST_FAIL("unknown header key " << key);
            }
            in_case = true;
            continue;
        }
        if (line == "end") {
            cases.push_back(std::move(cur));
            in_case = false;
            continue;
        }
        const auto eq = line.find('=');
        BOOST_REQUIRE(eq != std::string::npos);
        SetField(cur, line.substr(0, eq), line.substr(eq + 1));
    }
    BOOST_REQUIRE(!in_case);
    return cases;
}

const U8* BytesOrNull(const std::vector<U8>& v)
{
    return v.empty() ? nullptr : v.data();
}

} // namespace

BOOST_AUTO_TEST_SUITE(pq_slhdsa_tests)

BOOST_AUTO_TEST_CASE(acvp_sha2_128s)
{
    const std::vector<Case> cases = LoadVectors();
    int key_n = 0, key_ok = 0;
    int gen_n = 0, gen_ok = 0;
    int ver_n = 0, ver_ok = 0, ver_pass = 0, ver_fail = 0;

    for (const Case& c : cases) {
        if (c.kind == "KEYGEN") {
            ++key_n;
            BOOST_REQUIRE_EQUAL(c.sk_seed.size(), 16);
            BOOST_REQUIRE_EQUAL(c.sk_prf.size(), 16);
            BOOST_REQUIRE_EQUAL(c.pk_seed.size(), 16);
            BOOST_REQUIRE_EQUAL(c.pk.size(), SLHDSA_SHA2_128S_PUBLICKEY_BYTES);
            BOOST_REQUIRE_EQUAL(c.sk.size(), SLHDSA_SHA2_128S_SECRETKEY_BYTES);
            std::vector<U8> seed;
            seed.insert(seed.end(), c.sk_seed.begin(), c.sk_seed.end());
            seed.insert(seed.end(), c.sk_prf.begin(), c.sk_prf.end());
            seed.insert(seed.end(), c.pk_seed.begin(), c.pk_seed.end());
            BOOST_REQUIRE_EQUAL(seed.size(), SLHDSA_SHA2_128S_SEED_BYTES);
            std::vector<U8> pk(SLHDSA_SHA2_128S_PUBLICKEY_BYTES);
            std::vector<U8> sk(SLHDSA_SHA2_128S_SECRETKEY_BYTES);
            const int rc = slhdsa_sha2_128s_seed_keypair(pk.data(), sk.data(), seed.data());
            const bool ok = rc == 0 && pk == c.pk && sk == c.sk;
            if (ok) ++key_ok;
            else BOOST_TEST_MESSAGE("keyGen mismatch tg=" << c.tg << " tc=" << c.tc << " rc=" << rc);
        } else if (c.kind == "SIGGEN") {
            ++gen_n;
            BOOST_REQUIRE_EQUAL(c.deterministic, 1);
            BOOST_REQUIRE_EQUAL(c.iface, "external");
            BOOST_REQUIRE_EQUAL(c.prehash, "pure");
            BOOST_REQUIRE(c.saw_msg);
            BOOST_REQUIRE(c.saw_ctx);
            BOOST_REQUIRE_EQUAL(c.sk.size(), SLHDSA_SHA2_128S_SECRETKEY_BYTES);
            BOOST_REQUIRE_EQUAL(c.sig.size(), SLHDSA_SHA2_128S_SIGNATURE_BYTES);
            BOOST_REQUIRE_LE(c.ctx.size(), 255);
            std::vector<U8> sig(SLHDSA_SHA2_128S_SIGNATURE_BYTES);
            size_t siglen = 0;
            const int rc = slhdsa_sha2_128s_sign(
                sig.data(), &siglen,
                BytesOrNull(c.msg), c.msg.size(),
                BytesOrNull(c.ctx), c.ctx.size(),
                c.sk.data(),
                nullptr);
            const bool match = rc == 0 && siglen == SLHDSA_SHA2_128S_SIGNATURE_BYTES && sig == c.sig;
            if (!match) {
                BOOST_TEST_MESSAGE("sigGen mismatch tg=" << c.tg << " tc=" << c.tc << " rc=" << rc << " siglen=" << siglen);
                continue;
            }
            std::vector<U8> pk(c.sk.end() - SLHDSA_SHA2_128S_PUBLICKEY_BYTES, c.sk.end());
            const int vrc = slhdsa_sha2_128s_verify(
                sig.data(), sig.size(),
                BytesOrNull(c.msg), c.msg.size(),
                BytesOrNull(c.ctx), c.ctx.size(),
                pk.data());
            if (vrc == 0) ++gen_ok;
            else BOOST_TEST_MESSAGE("sigGen verify mismatch tg=" << c.tg << " tc=" << c.tc);
        } else if (c.kind == "SIGVER") {
            ++ver_n;
            BOOST_REQUIRE_EQUAL(c.iface, "external");
            BOOST_REQUIRE_EQUAL(c.prehash, "pure");
            BOOST_REQUIRE(c.saw_msg);
            BOOST_REQUIRE(c.saw_ctx);
            BOOST_REQUIRE(c.expect == 0 || c.expect == 1);
            BOOST_REQUIRE_EQUAL(c.pk.size(), SLHDSA_SHA2_128S_PUBLICKEY_BYTES);
            // Negative ACVP cases include signatures one byte short or long.
            // The verifier rejects a length other than 7856 before reading it.
            BOOST_REQUIRE(!c.sig.empty());
            BOOST_REQUIRE_LE(c.ctx.size(), 255);
            if (c.expect == 1) ++ver_pass;
            else ++ver_fail;
            const int rc = slhdsa_sha2_128s_verify(
                c.sig.data(), c.sig.size(),
                BytesOrNull(c.msg), c.msg.size(),
                BytesOrNull(c.ctx), c.ctx.size(),
                c.pk.data());
            if ((rc == 0) == (c.expect == 1)) ++ver_ok;
            else BOOST_TEST_MESSAGE("sigVer mismatch tg=" << c.tg << " tc=" << c.tc << " rc=" << rc << " expect=" << c.expect);
        } else {
            BOOST_FAIL("unexpected record");
        }
    }

    BOOST_CHECK_EQUAL(key_n, 10);
    BOOST_CHECK_EQUAL(key_ok, 10);
    BOOST_CHECK_EQUAL(gen_n, 7);
    BOOST_CHECK_EQUAL(gen_ok, 7);
    BOOST_CHECK_EQUAL(ver_n, 14);
    BOOST_CHECK_EQUAL(ver_ok, 14);
    BOOST_CHECK_EQUAL(ver_pass, 2);
    BOOST_CHECK_EQUAL(ver_fail, 12);
    BOOST_TEST_MESSAGE("SLH-DSA-SHA2-128s ACVP keyGen " << key_ok << "/" << key_n
                       << " sigGen " << gen_ok << "/" << gen_n
                       << " sigVer " << ver_ok << "/" << ver_n
                       << " (pass " << ver_pass << " fail " << ver_fail << ")");
}

BOOST_AUTO_TEST_SUITE_END()

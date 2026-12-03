// Copyright (c) 2026 The MarsX developers
// Distributed under the MIT software license, see the accompanying
// file COPYING or https://opensource.org/license/mit/.

#include <pq/mldsa65.h>

#include <boost/test/unit_test.hpp>

#include <algorithm>
#include <cstdint>
#include <fstream>
#include <map>
#include <optional>
#include <string>
#include <vector>

#ifndef MLDSA65_ACVP_PATH
#error MLDSA65_ACVP_PATH must point at the trimmed NIST ML-DSA-65 vector file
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
    int extmu{-1};
    int deterministic{-1};
    std::string hashalg;
    std::vector<U8> pk;
    std::vector<U8> sk;
    std::vector<U8> seed;
    std::vector<U8> msg;
    std::vector<U8> ctx;
    std::vector<U8> sig;
    std::vector<U8> mu;
    std::vector<U8> ph;
    std::vector<U8> rnd;
    bool saw_msg{false};
    bool saw_mu{false};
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

int HashId(const std::string& name)
{
    static const std::map<std::string, int> ids{
        {"SHA2-224", pq::MLDSA65_PREHASH_SHA2_224},
        {"SHA2-256", pq::MLDSA65_PREHASH_SHA2_256},
        {"SHA2-384", pq::MLDSA65_PREHASH_SHA2_384},
        {"SHA2-512", pq::MLDSA65_PREHASH_SHA2_512},
        {"SHA2-512/224", pq::MLDSA65_PREHASH_SHA2_512_224},
        {"SHA2-512/256", pq::MLDSA65_PREHASH_SHA2_512_256},
        {"SHA3-224", pq::MLDSA65_PREHASH_SHA3_224},
        {"SHA3-256", pq::MLDSA65_PREHASH_SHA3_256},
        {"SHA3-384", pq::MLDSA65_PREHASH_SHA3_384},
        {"SHA3-512", pq::MLDSA65_PREHASH_SHA3_512},
        {"SHAKE-128", pq::MLDSA65_PREHASH_SHAKE_128},
        {"SHAKE-256", pq::MLDSA65_PREHASH_SHAKE_256},
    };
    const auto it = ids.find(name);
    BOOST_REQUIRE(it != ids.end());
    return it->second;
}

void SetField(Case& c, const std::string& key, const std::string& val)
{
    if (key == "hashAlg") {
        c.hashalg = val;
        return;
    }
    const auto bin = DecodeHex(val);
    BOOST_REQUIRE(bin.has_value());
    if (key == "pk") c.pk = *bin;
    else if (key == "sk") c.sk = *bin;
    else if (key == "seed") c.seed = *bin;
    else if (key == "message") {
        c.msg = *bin;
        c.saw_msg = true;
    } else if (key == "context") c.ctx = *bin;
    else if (key == "signature") c.sig = *bin;
    else if (key == "mu") {
        c.mu = *bin;
        c.saw_mu = true;
    } else if (key == "ph") c.ph = *bin;
    else if (key == "rnd") c.rnd = *bin;
    else BOOST_FAIL("unknown vector field " << key);
}

std::vector<Case> LoadVectors()
{
    std::ifstream in(MLDSA65_ACVP_PATH);
    BOOST_REQUIRE_MESSAGE(in, "cannot open " << MLDSA65_ACVP_PATH);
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
                else if (key == "extmu") cur.extmu = val == "na" ? -1 : std::stoi(val);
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

bool VerifyCase(const Case& c, std::span<const U8> pk, std::span<const U8> sig)
{
    if (c.iface == "external" && c.prehash == "pure") {
        return pq::mldsa65_verify(pk, c.msg, sig, c.ctx);
    }
    if (c.iface == "external" && c.prehash == "preHash") {
        if (c.hashalg == "SHAKE-256") return pq::mldsa65_verify_prehash_shake256(pk, c.msg, sig, c.ctx);
        return pq::mldsa65_verify_prehash(pk, c.ph, sig, c.ctx, HashId(c.hashalg));
    }
    if (c.iface == "internal" && c.extmu == 1) return pq::mldsa65_verify_mu(pk, c.mu, sig);
    if (c.iface == "internal" && c.extmu == 0) return pq::mldsa65_verify_internal_message(pk, c.msg, sig);
    BOOST_FAIL("unhandled verify case");
    return false;
}

bool SignCase(const Case& c, std::span<U8> sig, bool deterministic, std::span<const U8> rnd)
{
    if (c.iface == "external" && c.prehash == "pure") {
        if (deterministic) return pq::mldsa65_sign_deterministic(sig, c.msg, c.ctx, c.sk);
        return pq::mldsa65_sign(sig, c.msg, c.ctx, rnd, c.sk);
    }
    if (c.iface == "external" && c.prehash == "preHash") {
        if (c.hashalg == "SHAKE-256") {
            if (deterministic) return pq::mldsa65_sign_prehash_shake256_deterministic(sig, c.msg, c.ctx, c.sk);
            return pq::mldsa65_sign_prehash_shake256(sig, c.msg, c.ctx, rnd, c.sk);
        }
        if (deterministic) return pq::mldsa65_sign_prehash_deterministic(sig, c.ph, c.ctx, c.sk, HashId(c.hashalg));
        return pq::mldsa65_sign_prehash(sig, c.ph, c.ctx, rnd, c.sk, HashId(c.hashalg));
    }
    if (c.iface == "internal" && c.extmu == 1) {
        if (deterministic) return pq::mldsa65_sign_mu_deterministic(sig, c.mu, c.sk);
        return pq::mldsa65_sign_mu(sig, c.mu, rnd, c.sk);
    }
    if (c.iface == "internal" && c.extmu == 0) {
        if (deterministic) return pq::mldsa65_sign_internal_message_deterministic(sig, c.msg, c.sk);
        return pq::mldsa65_sign_internal_message(sig, c.msg, rnd, c.sk);
    }
    BOOST_FAIL("unhandled sign case");
    return false;
}

} // namespace

BOOST_AUTO_TEST_SUITE(pq_mldsa65_tests)

BOOST_AUTO_TEST_CASE(acvp_through_wrapper)
{
    const std::vector<Case> cases = LoadVectors();
    int sigver_n = 0, sigver_ok = 0, sigver_pass = 0, sigver_fail = 0;
    int key_n = 0, key_ok = 0;
    int det_n = 0, det_ok = 0, rnd_n = 0, rnd_ok = 0, other_n = 0;
    int rt_n = 0, rt_ok = 0;

    for (const Case& c : cases) {
        if (c.kind == "SIGVER") {
            ++sigver_n;
            BOOST_REQUIRE_EQUAL(c.pk.size(), pq::MLDSA65_PUBLICKEY_BYTES);
            BOOST_REQUIRE_EQUAL(c.sig.size(), pq::MLDSA65_SIGNATURE_BYTES);
            const bool got = VerifyCase(c, c.pk, c.sig);
            if (c.expect == 1) ++sigver_pass;
            else ++sigver_fail;
            if (got == (c.expect == 1)) ++sigver_ok;
            else BOOST_TEST_MESSAGE("sigVer mismatch tg=" << c.tg << " tc=" << c.tc);
        } else if (c.kind == "KEYGEN") {
            ++key_n;
            std::vector<U8> pk(pq::MLDSA65_PUBLICKEY_BYTES), sk(pq::MLDSA65_SECRETKEY_BYTES);
            const bool ok = pq::mldsa65_keypair(pk, sk, c.seed) && pk == c.pk && sk == c.sk;
            if (ok) ++key_ok;
            else BOOST_TEST_MESSAGE("keyGen mismatch tg=" << c.tg << " tc=" << c.tc);
        } else if (c.kind == "SIGGEN") {
            std::vector<U8> sig(pq::MLDSA65_SIGNATURE_BYTES);
            const bool deterministic = c.deterministic == 1;
            const bool have_rnd = c.rnd.size() == pq::MLDSA65_RND_BYTES;
            const bool exact = deterministic || have_rnd;
            if (deterministic) ++det_n;
            else if (have_rnd) ++rnd_n;
            else ++other_n;
            static const std::vector<U8> fallback(pq::MLDSA65_RND_BYTES, 0x7e);
            const std::vector<U8>& rnd = have_rnd ? c.rnd : fallback;
            BOOST_REQUIRE(SignCase(c, sig, deterministic, rnd));
            if (exact) {
                const bool match = sig == c.sig;
                if (match) {
                    if (deterministic) ++det_ok;
                    else ++rnd_ok;
                } else {
                    BOOST_TEST_MESSAGE("sigGen mismatch tg=" << c.tg << " tc=" << c.tc);
                }
                if (!match) continue;
            }
            std::vector<U8> pk(pq::MLDSA65_PUBLICKEY_BYTES);
            BOOST_REQUIRE(pq::mldsa65_pk_from_sk(pk, c.sk));
            ++rt_n;
            if (VerifyCase(c, pk, sig)) ++rt_ok;
            else BOOST_TEST_MESSAGE("sigGen roundtrip mismatch tg=" << c.tg << " tc=" << c.tc);
        } else {
            BOOST_FAIL("unexpected record");
        }
    }

    BOOST_CHECK_EQUAL(sigver_n, 60);
    BOOST_CHECK_EQUAL(sigver_ok, 60);
    BOOST_CHECK_EQUAL(sigver_pass, 12);
    BOOST_CHECK_EQUAL(sigver_fail, 48);
    BOOST_CHECK_EQUAL(key_n, 25);
    BOOST_CHECK_EQUAL(key_ok, 25);
    BOOST_CHECK_EQUAL(det_n, 60);
    BOOST_CHECK_EQUAL(det_ok, 60);
    BOOST_CHECK_EQUAL(rnd_n, 60);
    BOOST_CHECK_EQUAL(rnd_ok, 60);
    BOOST_CHECK_EQUAL(other_n, 0);
    BOOST_CHECK_EQUAL(rt_n, 120);
    BOOST_CHECK_EQUAL(rt_ok, 120);
    BOOST_TEST_MESSAGE("wrapper NIST totals sigVer " << sigver_ok << "/" << sigver_n
                       << " keyGen " << key_ok << "/" << key_n
                       << " sigGen det " << det_ok << "/" << det_n
                       << " rnd " << rnd_ok << "/" << rnd_n
                       << " roundtrip " << rt_ok << "/" << rt_n);
}

BOOST_AUTO_TEST_CASE(wrapper_roundtrip_and_negative)
{
    const std::vector<U8> seed(pq::MLDSA65_SEED_BYTES, 0x11);
    const std::vector<U8> rnd(pq::MLDSA65_RND_BYTES, 0x22);
    const std::vector<U8> msg{'m', 'a', 'r', 's', 'x'};
    const std::vector<U8> ctx{'c', 't', 'x'};
    std::vector<U8> pk(pq::MLDSA65_PUBLICKEY_BYTES), sk(pq::MLDSA65_SECRETKEY_BYTES);
    std::vector<U8> sig(pq::MLDSA65_SIGNATURE_BYTES), sig_d(pq::MLDSA65_SIGNATURE_BYTES);
    BOOST_CHECK(pq::mldsa65_keypair(pk, sk, seed));
    const std::vector<U8> sk_before = sk;
    BOOST_CHECK(pq::mldsa65_sign(sig, msg, ctx, rnd, sk));
    BOOST_CHECK(sk == sk_before);
    BOOST_CHECK(pq::mldsa65_verify(pk, msg, sig, ctx));
    BOOST_CHECK(pq::mldsa65_sign_deterministic(sig_d, msg, ctx, sk));
    BOOST_CHECK(pq::mldsa65_verify(pk, msg, sig_d, ctx));
    BOOST_CHECK(sig != sig_d);

    BOOST_CHECK(!pq::mldsa65_verify(std::span<const U8>(pk.data(), pk.size() - 1), msg, sig, ctx));
    BOOST_CHECK(!pq::mldsa65_verify(pk, msg, std::span<const U8>(sig.data(), sig.size() - 1), ctx));
    std::vector<U8> long_ctx(256, 0x61);
    std::fill(sig.begin(), sig.end(), static_cast<U8>(0x5a));
    BOOST_CHECK(!pq::mldsa65_sign(sig, msg, long_ctx, rnd, sk));
    BOOST_CHECK(std::all_of(sig.begin(), sig.end(), [](U8 b) { return b == 0; }));
    BOOST_CHECK(!pq::mldsa65_keypair(pk, sk, std::span<const U8>(seed.data(), seed.size() - 1)));
    BOOST_CHECK(!pq::mldsa65_sign(sig_d, msg, ctx, std::span<const U8>(rnd.data(), 0), sk_before));
}

BOOST_AUTO_TEST_SUITE_END()

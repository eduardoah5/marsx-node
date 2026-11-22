// Copyright (c) 2013-present The Bitcoin Core developers
// Distributed under the MIT software license, see the accompanying
// file COPYING or http://www.opensource.org/licenses/mit-license.php.

#include <boost/test/unit_test.hpp>

#include <clientversion.h>
#include <key.h>
#include <key_io.h>
#include <streams.h>
#include <test/util/setup_common.h>
#include <util/strencodings.h>

#include <string>
#include <vector>

namespace {

struct TestDerivation {
    std::string pub;
    std::string prv;
    unsigned int nChild;
};

struct TestVector {
    std::string strHexMaster;
    std::vector<TestDerivation> vDerive;

    explicit TestVector(std::string strHexMasterIn) : strHexMaster(strHexMasterIn) {}

    TestVector& operator()(std::string pub, std::string prv, unsigned int nChild) {
        vDerive.emplace_back();
        TestDerivation &der = vDerive.back();
        der.pub = pub;
        der.prv = prv;
        der.nChild = nChild;
        return *this;
    }
};

TestVector test1 =
  TestVector("000102030405060708090a0b0c0d0e0f")
    ("MpubBLHVnqToDZrYrUjCpnbs5dHzrNQmtnRimEYHAG73ssTPtmJDuwwdticcUXRyXjzStL6wzjrTPzDoPuGs2Zj8LaviN9b33gTwfRzREh6hzdh",
     "MprvPQzq8ESFhCRdJyc4WPCSkm4eKLFjFCAvc6Hrr1L8BUBpyethTG8iycbWx7hoXz9JPGD97GjR8S7jpi2azyPmnw7L7QPouKtXaBEfWk5G6w3",
     0x80000000)
    ("MpubBNYunYmGJpyY15rv2YUVxfQ7BBy8GrujSqyB8MVAr4egG3bQLBUj1ry2FnzgH3tytYPWryPt8dHtNJEzybTWQUPSZnPHxzNABN7yYNQ72sA",
     "MprvPTGF7wjinTYcTajmi955doAke9p5dGewHhikp6iF9fP7LwBssVfp6kwvjP48whXG6K6qUa4HWnxcYU4JeZfxb1BrBH4x9HbRHBsWwvrSqCe",
     1)
    ("MpubBQj2zLK9hXrbqXuMkoNNZQHmEZxEGte2PAe1idFynhStVb6Y3yu2yRsFfsTFgzcKrG1ZePqzFDnMxbypSvdQ68DNrzE9SdNRp6ekqMB1NAb",
     "MprvPVSNKjHcBARgJ2nDSPxxEY4QhXoBdJPEE2PbQNV46JBKaUh1bJ684KrA9SFCYdJJYPrXHPeibVv2gQaXmuTwNAgHh42gD3NGwzBtUkQB93R",
     0x80000002)
    ("MpubBTLK2s91QQi1hhhT1PmjvQKuTipkYSE1ihsgxxZ8xZpKuSHerjjTssRBDte68s3eCn7JFmpbdAMLQw87A2Aw9aNDStCHXaS7XnZtvXDVBqo",
     "MprvPY3eNG7Tt3H6ACaJgzNKbY6YvgfhtqyDZZdGehnDGAYkzKt8Q3vYxmQ5hUTpWroo3rsusrbe1ujvucKHMvP8VG7x3fbEMycDZFw77NjgmSM",
     2)
    ("MpubBVZhsJFxatNznBBAheypouVDYY7VB2YDABkzDv5cH1NwGXv1vWRq5St6uDdUYfCNg6EUPnJYfuFSyMU7FKc8sAqUMfkUMmKwYUUk59M1nEC",
     "MprvPaH3ChER4Wx5Eg42PFaQV3Fs1VxSXSHR13WZufJgac7NMRWVTpcvALs1NnsGyXDE7f1cVmqCvjC6NoDjZLvUgehzSugKv4RviEQGcsRutbN",
     1000000000)
    ("MpubBXHULysCi1mCJWxcpCYZ7cVDLmgnzXMExS9YUCTkV5mRyfKQSvgVLZ3AY3YRPvH69nX1u8EMD6x3Zms8MB6yiRzbEDAZAEuaMS6fKJAYjUB",
     "MprvPbzogNqfBeLGm1qUVo98nkFrojXkLw6SoHu89wgpngVs4YuszEsaRT251eeUtSLJj4QsH8p9mmjDNyE76QwCocMXnQSZ2yBdzZxdN1rTpHW",
     0);

TestVector test2 =
  TestVector("fffcf9f6f3f0edeae7e4e1dedbd8d5d2cfccc9c6c3c0bdbab7b4b1aeaba8a5a29f9c999693908d8a8784817e7b7875726f6c696663605d5a5754514e4b484542")
    ("MpubBLHVnqToDZrYr6EXvwg9Xq1m6ZZCaQgYSpL1TCqsrFaGBkKR66iaKcnCpdWxEzMQntLjuQWco4j47h169keHUVvfE5nVtAxbyofXWdmnV4i",
     "MprvPQzq8ESFhCRdJb7PcYGjCxnQZXQ9vpRkHg5b8x4x9rJhGdutdQufQWm7JBUriVhPdJxZrZBsQY9vvEkh3PnUQJS6ZpU43foG9RrtshMLcSU",
     0)
    ("MpubBPZF4Z9khagdNMpq4j42bdRHTXJTHPApzz5Nd1sKvfSDsimPfN4eUTMTQ6Ur35Mr1CpumdWNC9a2GrRn2uLhp6awW8XAnX6z7HnBwuuFmmg",
     "MprvPUGaPx8DBDFhprhgkKecGmBvvV9Qdnv2qqpxJm6QEGAexcMsCgFjZMLMsgkfMZYE2yCPkZbbqha4GkPWbgHXLXbVZzt7S9y1GqmTF1DFPFE",
     0xFFFFFFFF)
    ("MpubBQiJKABH5UrjYE31VB3g4y6qrGXMpsLX699uYQn6aQCcL1zrHFUxgX941UixnoxwnikTRUMyVMzcwXJ7ooppYF3a3D9E9FMzyg3nnhzpq2w",
     "MprvPVRdeZ9jZ7RoziusAmeFk6sVKENKBH5ivzuVEA1Aszw3QubKpZg3mR7xV3Ee5pGhwCXHXaoEti5Ahz8HL3teuq33zj7TCfhG4d6z1N1toQP",
     1)
    ("MpubBTXGjBADF89vdqi9YqCF2v35BoPrw4FnQaemPUSRtHZ3zqs1am1faRXRrGv6agfENuD1G7TD8VJT2KZ8iiFmoaWUdVM5MnoCuSik34hWSbd",
     "MprvPYEc4a8fikj16Lb1ERnpi3oiemEpHTzzFSQM5DfWBtHV5jTV85CkfKWLKqSG7XUQF9szGssdJFkP2guSNwR2vJrM8VeG3mfeYRXiV6QSPu9",
     0xFFFFFFFE)
    ("MpubBUhJe96ZrX7dvnwkHK1nQRjG6XsDz2tHSHNevC8qj3pJTCBwgRwg6wtXUw3bn4BgLLre4cWvB6dJfxiXQbNHWwCvuPfZv5tcmfoKa4HEJAa",
     "MprvPZQdyY52L9giPHpbxucN5ZVuZViBLSdVH98EbwMv2eYjY5nRDk8mBqsRxYAejwrgnjAgahecgdKxqozottKXc9XWxSBaByhGt1YEYsr8zN5",
     2)
    ("MpubBW4LbaK5NhRsg48e1P9UPB7EVbQLEMoN6SzYKyVLMqftXPXWr4sSHWqXZL7sudYNrQ4sLY2L4oeJAPn2Eh4BqC4WYZVerTBMSxzWEk1MSej",
     "MprvPamfvyHXrKzx8Z1Vgyk44JssxZFHamYZwJk81iiQfSQKcH7zPP4XNQpS2wqetxwkq32QsTHS8jAetMtKdCgkf8GEmHh5FPpzaNsndRaDcpc",
     0);

TestVector test3 =
  TestVector("4b381541583be4423346c643850da4b320e46a87ae3d2a4e6da11eba819cd4acba45d239319ac14f863b8d5ab5a0d0c64d2e8a1e7d1457df2e5a3c51c73235be")
    ("MpubBLHVnqToDZrYq9ghTLAwjpGnyCtJLGqpAA6ZrVsS7wf49zYgkExYGt1jJd3w4aw3xy6bjQPdBjYuYzdzzTgitqaoMKgicjQSmXBE3AZxgtA",
     "MprvPQzq8ESFhCRdHeZZ8vmXQx3SSAjFggb211r9YF6WRYPVEt9AHZ9dMmzdnBD2fWvii1dKRUsyJxteGtN1GpvuBmwM672hF79ES9XFXdhg1My",
      0x80000000)
    ("MpubBNehXoHvtwDu2gn6gUWSo52TfZVgV8FiZeLWfjZH4FaRR1g9KjjQMLoScLtSnwXoALbSWN9N2gkQBTaLvhcuU5rk2RdcAauFFhY8hYmkp8o",
     "MprvPTN2sCGPNZnyVBexN572UCo78XLdqXzvQW66MUnMMrJrVuGcs3vVSEnM5wZP1UFeAAGjSRfqxhX6vS19r3WewY8yXEwjzGR3ZAUuV38wsmJ",
      0);

TestVector test4 =
  TestVector("3ddd5602285899a946114506157c7997e5444528f3003f6134712147db19b678")
    ("MpubBLHVnqToDZrYsDCGJ4XkYZjgbSUUFXFZQHnyEEZ1zUVjztN1x9ZJV6ZpzkJc62X7YWE9t5cp8WKeMsR8QfhdyhSi7jyoB3NFg7rT7yTwKb6",
     "MprvPQzq8ESFhCRdKi57yf8LDhWL4QKRbvzmF9YYuyn6J5EB5mxVVTkPZzYjULV9gFKuHUawXfm7FJ6QutzHvvBpGbbjbLtjHz2tiHPQHjJU8f8",
     0x80000000)
    ("MpubBPScBDaTbKxzW6DPvPTXYxqT3NMjxpn79bQdaCizdvZiVRR8WUz2d9FBALaN7etExbzWq81RjSFtto7C7TA351VkA4Qm3rTdivQVvQdnoPw",
     "MprvPU9wWcYv4xY4xb6Fbz47E6c6WLChKEXJzTADFwx4wXJ9aK1c3oB7i3E5dtQPj4WGFTcP4EwLZkCVrZBPYHrTHEUfSjCQVuUthYRD2bceeWP",
     0x80000001)
    ("MpubBRaHqCyU741bBF534fNReqRJDJXpTkUuoXTTLxFCJ7fAGWjeNyTjrGD44HLtxqWvYPbsitwYBtbssHS6a3yBnJS7VrFp1awabLmPytTXWWL",
     "MprvPWHdAbwvagafdjwtkFy1KyBwgGNmpAE7ePD32hUGbiPbMQL7vHepwABxXrNUnTY6LE1VEqmJLPJNZX16wDoaZcwth4uRbwjDZDxu8EVwSkt",
     0);

const std::vector<std::string> TEST5 = {
    "MpubBLHVnqToDZrYq8dfKpFfDxkPtHoCfBE7MW7wiNA1Potomf2kfJc3VsUQ1qUZGcLCcjw2bSpJauZKXdbAKY5gukTUTpfLmMCNnf2VfywrZso",
    "MprvPQzq8ESFhCRdHdWX1QrEu6X3MFeA1ayKCMsXQ7P5hQdErYdECco8amTJVdfH1psAC4BCos6vmDG1fPnSDjwUwrNCuZsui1PYLyX9DxLG5no",
    "MpubBLHVnqToDZrYq8dfKpFfDxkPtHoCfBE7MW7wiNA1Potomf2kfJc3VsUQ1yFXyY8L2Sdw8j98DE3KLuzFyzYZWZpycNwmjwwxmH43ePxuPRd",
    "MprvPQzq8ESFhCRdHdWX1QrEu6X3MFeA1ayKCMsXQ7P5hQdErYdECco8amTJVe2PQVYf3BC4qkvJvDY6xoPLMyZJq6RWdLAPuo56WH1oCi5KkUo",
    "MpubBLHVnqToDZrYq8dfKpFfDxkPtHoCfBE7MW7wiNA1Potomf2kfJc3VsUQ1sRJSqnEUAcFjGQ1VVBKUxBwEehQZTJMFTjT1VtGnK2tAXgYj81",
    "MprvPQzq8ESFhCRdHdWX1QrEu6X3MFeA1ayKCMsXQ7P5hQdErYdECco8amTJVYC9soCZUuAPSJBCCUg76qb1cdi9syttGQx5BM1QXJzdiraCiWh",
    "MprvPR1FwxvM6HsvMqcSfg7J5XwGugWekshTgdvc6VRNptFD3skeKw7o3DaMv4mDoR5aG4Tgc9sVbzcj8VSuVKcyK5wvvncwyJCmSRfxzgaroHY",
    "MpubBLHvcZwtcfJquLjaz5WiQQAdSifhQTxFqnB2QkCJXHWmxzAAncvhxKbTSXQEgimsoubbQWbkNKKr2Ur2dZTGi8fbLdQGaG9fWkF7S2YgGXJ",
    "MprvPQzq8ESFkzSn9HVn9fPkAtCen7FiYSPsb4Y3AYVuCkg93hSLXqzPATVYDhFiUqR19NfkNtCcJXp3JCFmTCRB4tXEGdTV37PBZUEQgtd7twz",
    "MpubBLHVnqToHMshgncvU4oAVkS1K9QmC2efkCnTUoGpu9whxoqrzXoJ5ZWdk9tjN97JhDofBEvs4rXACBetbSFUTwEtgUEoe5L5dnoZ8MfEDXw",
    "DMwo58pR1QLEFihHiXPVykYB6fJmsTeHvyTp7hRThAtCX8CvYzgPcn8XnmdfHGMQzT7ayAmfo4z3gY5KfbrZWZ6St24UVf2Qgo6oujFktLHdHY4",
    "DMwo58pR1QLEFihHiXPVykYB6fJmsTeHvyTp7hRThAtCX8CvYzgPcn8XnmdfHPmHJiEDXkTiJTVV9rHEBUem2mwVbbNfvT2MTcAqj3nesx8uBf9",
    "MprvPQzq8ESFhCRdHdWX1QrEu6X3MFeA1ayKCMsXQ7P5hQdErYdECco8amTJVWFQhZkXdUVAJUbVHu479WzEhX6SEH41UmsxwCKWXezFCuWz3VX",
    "MprvPQzq8ESFhCRdHdWX1QrEu6X3MFeA1ayKCMsXQ7P5hQdErYdECco8amTJVYC9soCZUuAPSJBCCUg76qaw5mMFLxe6ohh5vVJ5q1yFw8wNA3v",
    "MpubBLHVnqToDZrYq8dfKpFfDxkPtHoCfBE7MW7wiNA1Potomf2kfJc3VsUQ1uN3d5EGKbHUs5yiQ4oKSGni9mK8DA9E36oZFeaAmy3GefgKCpc",
    "xprv9s21ZrQH143K3QTDL4LXw2F7HEK3wJUD2nW2nRk4stbPy6cq3jPPqjiChkVvvNKmPGJxWUtg6LnF5kejMRNNU3TGtRBeJgk33yuGBxrMPHL"
};

void RunTest(const TestVector& test)
{
    std::vector<std::byte> seed{ParseHex<std::byte>(test.strHexMaster)};
    CExtKey key;
    CExtPubKey pubkey;
    key.SetSeed(seed);
    pubkey = key.Neuter();
    for (const TestDerivation &derive : test.vDerive) {
        unsigned char data[74];
        key.Encode(data);
        pubkey.Encode(data);

        // Test private key
        BOOST_CHECK(EncodeExtKey(key) == derive.prv);
        BOOST_CHECK(DecodeExtKey(derive.prv) == key); //ensure a base58 decoded key also matches

        // Test public key
        BOOST_CHECK(EncodeExtPubKey(pubkey) == derive.pub);
        BOOST_CHECK(DecodeExtPubKey(derive.pub) == pubkey); //ensure a base58 decoded pubkey also matches

        // Derive new keys
        CExtKey keyNew;
        BOOST_CHECK(key.Derive(keyNew, derive.nChild));
        CExtPubKey pubkeyNew = keyNew.Neuter();
        if (!(derive.nChild & 0x80000000)) {
            // Compare with public derivation
            CExtPubKey pubkeyNew2;
            BOOST_CHECK(pubkey.Derive(pubkeyNew2, derive.nChild));
            BOOST_CHECK(pubkeyNew == pubkeyNew2);
        }
        key = keyNew;
        pubkey = pubkeyNew;
    }
}

}  // namespace

BOOST_FIXTURE_TEST_SUITE(bip32_tests, BasicTestingSetup)

BOOST_AUTO_TEST_CASE(bip32_test1) {
    RunTest(test1);
}

BOOST_AUTO_TEST_CASE(bip32_test2) {
    RunTest(test2);
}

BOOST_AUTO_TEST_CASE(bip32_test3) {
    RunTest(test3);
}

BOOST_AUTO_TEST_CASE(bip32_test4) {
    RunTest(test4);
}

BOOST_AUTO_TEST_CASE(bip32_test5) {
    for (const auto& str : TEST5) {
        auto dec_extkey = DecodeExtKey(str);
        auto dec_extpubkey = DecodeExtPubKey(str);
        BOOST_CHECK_MESSAGE(!dec_extkey.key.IsValid(), "Decoding '" + str + "' as xprv should fail");
        BOOST_CHECK_MESSAGE(!dec_extpubkey.pubkey.IsValid(), "Decoding '" + str + "' as xpub should fail");
    }
}

BOOST_AUTO_TEST_CASE(bip32_max_depth) {
    CExtKey key_parent{DecodeExtKey(test1.vDerive[0].prv)}, key_child;
    CExtPubKey pubkey_parent{DecodeExtPubKey(test1.vDerive[0].pub)}, pubkey_child;

    // We can derive up to the 255th depth..
    for (auto i = 0; i++ < 255;) {
        BOOST_CHECK(key_parent.Derive(key_child, 0));
        std::swap(key_parent, key_child);
        BOOST_CHECK(pubkey_parent.Derive(pubkey_child, 0));
        std::swap(pubkey_parent, pubkey_child);
    }

    // But trying to derive a non-existent 256th depth will fail!
    BOOST_CHECK(key_parent.nDepth == 255 && pubkey_parent.nDepth == 255);
    BOOST_CHECK(!key_parent.Derive(key_child, 0));
    BOOST_CHECK(!pubkey_parent.Derive(pubkey_child, 0));
}

BOOST_AUTO_TEST_SUITE_END()

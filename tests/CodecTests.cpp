#include "Check.hpp"
#include "Codec.hpp"

#include <filesystem>

namespace {

std::filesystem::path Folder() {
    return TemplatesFolder("LogicSandbox");
}

} // namespace

// Every template of the encoder and the decoder is built, and each is saved only with no two wires
// from different outputs touching (codec::Save), down to the gates.
TEST(TheEncoderAndTheDecoderAreBuiltWithoutCrossings) {
    CHECK(codec::BuildEvery(Folder()));
    for (const std::string_view name : codec::kNames) {
        CHECK(std::filesystem::exists(Folder() / (std::string(name) + ".json")));
    }
    Rig rig;
    const codec::Demo demo = codec::BuildDemo(rig, Folder(), 5);
    CHECK(demo.encoder && demo.decoder);
    CHECK(crossbar::Crossings(rig.world) == 0);
}

// From each key to its digit: the keypad's one-hot outputs into the encoder, the encoder's bits on the
// four lights, and the decoder's segments on the display. With no key pressed, the bits are 0.
TEST(EachKeyShowsItsDigit) {
    CHECK(codec::BuildEvery(Folder()));
    Rig rig;
    codec::Demo demo = codec::BuildDemo(rig, Folder(), -1);
    CHECK(demo.encoder && demo.decoder);
    adder::Settle(rig, [] { return 0; });
    CHECK(codec::Bits(demo) == 0);
    for (int digit = 0; digit <= 9; ++digit) {
        demo.keypad.Get<Piece>().value = digit;
        adder::Mark(demo.keypad);
        adder::Settle(rig, [] { return 0; });
        CHECK(codec::Bits(demo) == digit);
        CHECK(codec::Segments(rig, demo) == codec::kSegments[static_cast<std::size_t>(digit)]);
    }
}

// The encoder's chip: ten inputs, D0..D9, and four outputs, B0..B3; the decoder's: four in, B0..B3,
// and seven out, a..g, as their ports are labelled.
TEST(TheCodecChipsHaveTheirPorts) {
    CHECK(codec::BuildEvery(Folder()));
    Rig rig;
    const pixie::Entity encoder = adder::Place(rig, codec::kEncoder, Folder(), pxPoint(0.0, 0.0));
    const pixie::Entity decoder = adder::Place(rig, codec::kDecoder, Folder(), pxPoint(0.0, 800.0));
    CHECK(encoder && decoder);
    for (int d = 0; d <= 9; ++d) {
        CHECK(adder::PinOf(rig, encoder, std::format("D{}", d), true) == d);
    }
    for (int bit = 0; bit < 4; ++bit) {
        CHECK(adder::PinOf(rig, encoder, std::format("B{}", bit), false) == bit);
        CHECK(adder::PinOf(rig, decoder, std::format("B{}", bit), true) == bit);
    }
    for (int segment = 0; segment < 7; ++segment) {
        CHECK(adder::PinOf(rig, decoder, std::string(1, static_cast<char>('a' + segment)), false) == segment);
    }
}

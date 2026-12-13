// The small parts that need neither the managers nor a running clock.
#include "Host.h"
#include "Test.h"
#include "managers/ButtonPress.h"
#include "managers/Photocell.h"
#include "utilities/Canvas.h"
#include "utilities/Crc32.h"
#include "utilities/LogBuffer.h"
#include "utilities/Numbers.h"
#include "utilities/Rtttl.h"
#include "utilities/Sha.h"
#include "utilities/Text.h"
#include "utilities/Url.h"

TEST(partsHashes) {
    // printf abc | sha1sum, sha256sum, and gzip's CRC
    const auto hex = [](const auto& digest) { return Text::toHex(digest.data(), digest.size()); };
    CHECK_EQUAL(hex(sha1("abc")), "a9993e364706816aba3e25717850c26c9cd0d89d");
    CHECK_EQUAL(hex(sha256("abc")), "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
    CHECK_EQUAL(hex(sha1("")), "da39a3ee5e6b4b0d3255bfef95601890afd80709");
    // Around the block size of 64 bytes, where the padding needs another block.
    CHECK_EQUAL(hex(sha1(std::string(55, 'a'))), "c1c8bbdc22796e28c0e15163d20899b65621d65a");
    CHECK_EQUAL(hex(sha1(std::string(56, 'a'))), "c2db330f6083854c99d4b5bfb6e8f29f201be699");
    CHECK_EQUAL(
        hex(sha256(std::string(64, 'a'))),
        "ffe054fe7ae0cb6dc65c3af9b61d5209f439851db43d0ba5997337df154668eb");
    CHECK_EQUAL(crc32(0, reinterpret_cast<const uint8_t*>("123456789"), 9), 0xcbf43926u);
}

TEST(partsUrl) {
    Url url;
    CHECK(Url::parse("https://jane:pw@ns.example:8443/api/v1?token=x#end", url));
    CHECK(url.https);
    CHECK_EQUAL(url.host, "ns.example");
    CHECK_EQUAL(url.port, 8443);
    CHECK_EQUAL(url.target, "/api/v1?token=x");
    CHECK(Url::parse("http://ns.example", url));
    CHECK(!url.https);
    CHECK_EQUAL(url.port, 80);
    CHECK(!Url::parse("ns.example", url));
    CHECK(!Url::parse("ftp://ns.example/", url));
    CHECK(!Url::parse("https://", url));
    CHECK_EQUAL(Url::encode("a b+c&d=e@f-g_h.i~j"), "a%20b%2Bc%26d%3De%40f-g_h.i~j");
}

TEST(partsMelodies) {
    const Melody melody = parseRtttl("name:d=4,o=5,b=125:c,8a#6,p,2g.,16f#");
    CHECK_EQUAL(melody.size(), 5u);
    CHECK_EQUAL(melody.at(0).frequency, 523);
    CHECK_EQUAL(static_cast<int>(melody.at(0).milliseconds), 480);
    CHECK_EQUAL(melody.at(1).frequency, 1865);
    CHECK_EQUAL(static_cast<int>(melody.at(1).milliseconds), 240);
    CHECK_EQUAL(melody.at(2).frequency, 0);
    CHECK_EQUAL(static_cast<int>(melody.at(3).milliseconds), 1440);
    CHECK_EQUAL(static_cast<int>(melody.at(4).milliseconds), 120);
    CHECK(parseRtttl("").empty());
    CHECK(parseRtttl("name").empty());
    CHECK(parseRtttl("name:d=4").empty());
}

TEST(partsButtonPress) {
    ButtonPress button(1000, ButtonPress::LongPress::ON_RELEASE);
    CHECK(button.update(false, 0) == ButtonEvent::NONE);
    CHECK(button.update(true, 10) == ButtonEvent::NONE);
    CHECK(button.update(false, 30) == ButtonEvent::NONE);  // too short to be a press
    button.update(true, 100);
    CHECK(button.update(false, 200) == ButtonEvent::CLICK);
    button.update(true, 1000);
    CHECK(button.update(true, 2100) == ButtonEvent::NONE);
    CHECK(button.update(false, 2110) == ButtonEvent::LONG_PRESS);
    // The main loop was held up for 5 s: nobody knows when the button was let go, so it is a click.
    button.update(true, 3000);
    CHECK(button.update(false, 8000) == ButtonEvent::CLICK);

    ButtonPress repeating(500, ButtonPress::LongPress::REPEATS_WHILE_HELD);
    repeating.update(true, 0);
    CHECK(repeating.update(true, 499) == ButtonEvent::NONE);
    CHECK(repeating.update(true, 500) == ButtonEvent::LONG_PRESS);
    CHECK(repeating.update(true, 900) == ButtonEvent::NONE);
    CHECK(repeating.update(true, 1000) == ButtonEvent::LONG_PRESS);
    CHECK(repeating.update(false, 1100) == ButtonEvent::NONE);
    // The time wraps around after 49 days.
    repeating.update(true, 0xffffff00u);
    CHECK(repeating.update(false, 0x00000040u) == ButtonEvent::CLICK);
}

TEST(partsLogBufferKeepsTheNewest) {
    for (int i = 0; i < 5000; i++) {
        LogBuffer::append("line " + std::to_string(i) + "\n");
    }
    const std::string log = LogBuffer::get("heading\n");
    CHECK_EQUAL(log.substr(0, 8), "heading\n");
    CHECK(log.find("line 0\n") == std::string::npos);
    CHECK_EQUAL(log.substr(log.size() - 10), "line 4999\n");
}

TEST(partsCanvasStaysInside) {
    Canvas canvas;
    for (int y = -3; y < MATRIX_HEIGHT + 3; y++) {
        for (int x = -3; x < MATRIX_WIDTH + 3; x++) {
            canvas.drawPixel(x, y, 0xffff);
        }
    }
    canvas.fillRect(-5, -5, 100, 100, 0xf800);
    for (const Rgb& pixel : canvas.pixels()) {
        CHECK(pixel.r == 255 && pixel.g == 0 && pixel.b == 0);
    }
    canvas.clear();
    CHECK(canvas.pixels()[0].r == 0);
}

TEST(partsText) {
    CHECK_EQUAL(Text::trim(" \t a b\r\n"), "a b");
    CHECK_EQUAL(Text::trim("  "), "");
    CHECK(Text::startsWith("CARE_PARTNER_OUS", "CARE_PARTNER"));
    CHECK(!Text::startsWith("CARE", "CARE_PARTNER"));
}

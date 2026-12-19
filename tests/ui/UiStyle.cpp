#include "TestSupport.h"

TEST_CASE("shared style carries the panel palette") {
    using namespace fb::ui;
    CHECK(mint == juce::Colour{0xff63ebc1});
    CHECK(amber == juce::Colour{0xffffb24f});
    CHECK(trackName(2) == "Drum 08");
    CHECK(columnX(0) == 116);
    CHECK(columnX(4) == 322);
}

#pragma once
#include <juce_graphics/juce_graphics.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include <limits>
#include <string>
#include <vector>

namespace fb::test {

struct RecordedText {
    juce::String text;
    juce::Rectangle<int> area;
    bool fitted = false;
    juce::Font font{juce::FontOptions{}};
    float deviceHeight = 0.f;
    float horizontalScale = 1.f;
    bool clipped = false;
    bool truncated = false;
    int glyphCount = 0;
    int expectedGlyphs = 0;
    juce::String debug;
    juce::Rectangle<int> clipUser;
    juce::Rectangle<int> clipDevice;
};

class RecordingContext final : public juce::LowLevelGraphicsContext {
public:
    RecordingContext(int width, int height) : frame(1) {
        clip.add({0, 0, width, height});
    }

    void expectText(const juce::String& text, juce::Rectangle<int> area, bool fitted) {
        pendingText = text;
        pendingArea = area;
        pendingFitted = fitted;
        pending = true;
    }

    std::vector<RecordedText> texts;

    bool isVectorDevice() const override { return false; }
    void setOrigin(juce::Point<int> delta) override {
        if (onlyTranslated) offset += delta;
        else complex = juce::AffineTransform::translation(delta).followedBy(complex);
    }
    void addTransform(const juce::AffineTransform& t) override {
        if (onlyTranslated && t.isOnlyTranslation()) {
            const int tx = int(t.getTranslationX() * 256.0f);
            const int ty = int(t.getTranslationY() * 256.0f);
            if (((tx | ty) & 0xf8) == 0) {
                offset += juce::Point<int>(tx >> 8, ty >> 8);
                return;
            }
        }
        complex = onlyTranslated ? t.translated(offset.toFloat()) : t.followedBy(complex);
        onlyTranslated = false;
    }
    float getPhysicalPixelScaleFactor() const override {
        return onlyTranslated ? 1.f : std::sqrt(std::abs(complex.getDeterminant()));
    }
    bool clipToRectangle(const juce::Rectangle<int>& r) override {
        pending = false;
        auto d = deviceRect(r);
        clip.clipTo(d);
        empty = clip.isEmpty();
        return !empty;
    }
    bool clipToRectangleList(const juce::RectangleList<int>& list) override {
        pending = false;
        juce::RectangleList<int> converted;
        for (auto& r : list) converted.add(deviceRect(r));
        clip.clipTo(converted);
        empty = clip.isEmpty();
        return !empty;
    }
    void excludeClipRectangle(const juce::Rectangle<int>& r) override {
        pending = false;
        clip.subtract(deviceRect(r));
        empty = clip.isEmpty();
    }
    void clipToPath(const juce::Path&, const juce::AffineTransform&) override {}
    void clipToImageAlpha(const juce::Image&, const juce::AffineTransform&) override {}
    bool clipRegionIntersects(const juce::Rectangle<int>& r) override {
        if (empty) return false;
        auto d = deviceRect(r);
        return clip.intersectsRectangle(d);
    }
    juce::Rectangle<int> getClipBounds() const override {
        if (empty || clip.isEmpty()) return {};
        const auto device = clip.getBounds().toFloat();
        const auto user = device.transformedBy(currentTransform().inverted());
        return user.getSmallestIntegerContainer();
    }
    bool isClipEmpty() const override { return empty || clip.isEmpty(); }
    void saveState() override {
        State s;
        s.onlyTranslated = onlyTranslated; s.offset = offset; s.complex = complex;
        s.clip = clip; s.empty = empty; s.font = font; s.opacity = opacity;
        stack.push_back(std::move(s));
    }
    void restoreState() override {
        if (stack.empty()) return;
        auto s = std::move(stack.back()); stack.pop_back();
        onlyTranslated = s.onlyTranslated; offset = s.offset; complex = s.complex;
        clip = s.clip; empty = s.empty; font = s.font; opacity = s.opacity;
    }
    void beginTransparencyLayer(float o) override { opacity *= o; }
    void endTransparencyLayer() override { opacity /= 1.f; }
    void setFill(const juce::FillType&) override { pending = false; }
    void setOpacity(float o) override { opacity = o; }
    void setInterpolationQuality(juce::Graphics::ResamplingQuality) override {}
    void fillRect(const juce::Rectangle<int>&, bool) override { pending = false; }
    void fillRect(const juce::Rectangle<float>&) override { pending = false; }
    void fillRectList(const juce::RectangleList<float>&) override { pending = false; }
    void fillPath(const juce::Path&, const juce::AffineTransform&) override { pending = false; }
    void drawImage(const juce::Image&, const juce::AffineTransform&) override { pending = false; }
    void drawLine(const juce::Line<float>&) override { pending = false; }
    void setFont(const juce::Font& f) override { font = f; }
    const juce::Font& getFont() override { return font; }
    uint64_t getFrameId() const override { return frame; }

    void drawGlyphs(juce::Span<const uint16_t> glyphs,
                    juce::Span<const juce::Point<float>> positions,
                    const juce::AffineTransform& t) override {
        if (glyphs.empty() || isClipEmpty()) return;
        RecordedText rec;
        if (pending) {
            rec.text = pendingText;
            rec.area = pendingArea;
            rec.fitted = pendingFitted;
            pending = false;
        }
        rec.font = font;
        rec.clipUser = getClipBounds();
        rec.clipDevice = clip.isEmpty() ? juce::Rectangle<int>{} : clip.getBounds();
        rec.glyphCount = int(glyphs.size());
        const auto current = currentTransform();
        rec.deviceHeight = font.getHeight() * std::sqrt(std::abs(current.getDeterminant()));
        rec.horizontalScale = font.getHorizontalScale();
        rec.expectedGlyphs = rec.glyphCount;
        if (rec.text.isNotEmpty()) {
            juce::GlyphArrangement full;
            full.addLineOfText(font, rec.text, 0.f, 0.f);
            rec.expectedGlyphs = full.getNumGlyphs();
            if (rec.glyphCount != rec.expectedGlyphs)
                rec.truncated = true;
        }
        auto* typeface = font.getTypefacePtr().get();
        const auto bounds = clip.isEmpty() ? juce::Rectangle<int>{} : clip.getBounds();
        const auto padded = bounds.toFloat().expanded(0.75f);
        bool anyInside = false, anyOutside = false;
        for (size_t i = 0; i < glyphs.size(); ++i) {
            if (typeface == nullptr) break;
            const auto gb = typeface->getGlyphBounds(font.getMetricsKind(), int(glyphs[i]));
            if (gb.isEmpty()) continue;
            const auto pos = positions[i];
            const auto glyphT = juce::AffineTransform::scale(font.getHeight() * font.getHorizontalScale(),
                                                             font.getHeight())
                                    .followedBy(juce::AffineTransform::translation(pos.x, pos.y))
                                    .followedBy(t).followedBy(current);
            const auto db = gb.transformedBy(glyphT);
            bool inside = padded.contains(db);
            if (inside) {
                for (auto p : {db.getTopLeft(), db.getTopRight(), db.getBottomLeft(), db.getBottomRight(), db.getCentre()}) {
                    if (!clip.containsPoint(int(std::floor(p.x)), int(std::floor(p.y)))) {
                        inside = false;
                        break;
                    }
                }
            }
            const auto clippedBounds = db.getIntersection(padded);
            if (clippedBounds.getWidth() > 0.5f && clippedBounds.getHeight() > 0.5f)
                anyInside = true;
            if (!inside) {
                anyOutside = true;
                rec.debug << " outside " << db.toString();
            }
        }
        if (!anyInside && anyOutside) return;
        rec.clipped = anyInside && anyOutside;
        texts.push_back(std::move(rec));
    }

private:
    struct State {
        bool onlyTranslated = true;
        juce::Point<int> offset;
        juce::AffineTransform complex;
        juce::RectangleList<int> clip;
        bool empty = false;
        juce::Font font{juce::FontOptions{}};
        float opacity = 1.f;
    };
    juce::AffineTransform currentTransform() const {
        return onlyTranslated ? juce::AffineTransform::translation(offset.toFloat()) : complex;
    }
    juce::Rectangle<int> deviceRect(const juce::Rectangle<int>& r) const {
        if (onlyTranslated) return r + offset;
        const auto f = r.toFloat().transformedBy(complex);
        const int x = int(std::floor(f.getX()));
        const int y = int(std::floor(f.getY()));
        const int right = int(std::ceil(f.getRight()));
        const int bottom = int(std::ceil(f.getBottom()));
        return {x, y, right - x, bottom - y};
    }
    uint64_t frame = 1;
    bool onlyTranslated = true;
    juce::Point<int> offset;
    juce::AffineTransform complex;
    juce::RectangleList<int> clip;
    bool empty = false;
    juce::Font font{juce::FontOptions{}};
    float opacity = 1.f;
    std::vector<State> stack;
    juce::String pendingText;
    juce::Rectangle<int> pendingArea;
    bool pendingFitted = false, pending = false;
};

} // namespace fb::test

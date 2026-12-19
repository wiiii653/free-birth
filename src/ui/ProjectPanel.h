#pragma once
#include "UiStyle.h"
#include "export/Wave.h"
#include <functional>

namespace fb {
class ProjectPanel final : public juce::Component {
public:
    struct Actions {
        std::function<void()> onNew, onOpen, onSave, onSaveAs, onExport;
    };
    explicit ProjectPanel(Actions actions);
    void paint(juce::Graphics&) override;
    void resized() override;
    void setProject(const juce::String& fileName, bool dirty, const juce::String& message);
    void setExporting(bool running, int progress);
    Wave exportOptions() const;
    bool barsEnabled() const { return bars.isEnabled(); }
    int exportBars() const { return bars.getSelectedId(); }
    void updateSongBars(bool song, const juce::String& text, int& patternBars);
    void triggerNew() { empty.triggerClick(); }
    void triggerOpen() { open.triggerClick(); }
    void triggerSave() { save.triggerClick(); }
    void triggerSaveAs() { saveAs.triggerClick(); }
    void triggerExport() { bounce.triggerClick(); }
    void focusSave() { save.grabKeyboardFocus(); }
private:
    ui::Style style;
    juce::TextButton empty{"New"}, open{"Open"}, save{"Save"}, saveAs{"Save as"};
    juce::ComboBox rate, depth, bars;
    juce::TextButton tail{"Tail"}, bounce{"Export WAV"};
    juce::String shownFile, shownMessage;
    bool shownDirty = false;
};
}

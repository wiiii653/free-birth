#include "sequencer/PatternEditor.h"
#include <doctest/doctest.h>

TEST_CASE("pattern history groups slider gestures and reverses clear and restore") {
    fb::Pattern data;
    fb::PatternEditor editor(data);
    const auto first = data.get(0);
    auto step = first;
    editor.beginDrag();
    for (int i = 0; i < 10; ++i) {
        ++step.note;
        editor.edit(0, step);
    }
    editor.endDrag();
    editor.undo();
    CHECK(data.get(0) == first);
    CHECK_FALSE(editor.canUndo());
    editor.redo();
    CHECK(data.get(0) == step);
    editor.clear();
    for (int i = 0; i < 16; ++i)
        CHECK(data.get(i) == fb::Step{});
    editor.undo();
    CHECK(data.get(0) == step);
    editor.restore();
    CHECK_FALSE(editor.canRedo());
    CHECK(data.get(0) == first);
    editor.undo();
    CHECK(data.get(0) == step);
}

TEST_CASE("history has a fixed limit and a new edit replaces the redo branch") {
    fb::Pattern data;
    fb::PatternEditor editor(data);
    auto step = data.get(3);
    for (int i = 0; i < 150; ++i) {
        step.slide = !step.slide;
        editor.edit(3, step);
    }
    for (int i = 0; i < 128; ++i) {
        REQUIRE(editor.canUndo());
        editor.undo();
    }
    CHECK_FALSE(editor.canUndo());
    CHECK(editor.canRedo());
    editor.clear();
    CHECK_FALSE(editor.canRedo());
}

TEST_CASE("undo during a drag starts a new group for the rest of the gesture") {
    fb::Pattern data;
    fb::PatternEditor editor(data);
    auto step = data.get(0);
    const auto original = step;
    editor.beginDrag();
    ++step.note;
    editor.edit(0, step);
    editor.undo();
    CHECK(data.get(0) == original);
    for (int i = 0; i < 5; ++i) {
        ++step.note;
        editor.edit(0, step);
    }
    editor.endDrag();
    CHECK_FALSE(editor.canRedo());
    editor.undo();
    CHECK_FALSE(editor.canUndo());
    CHECK(data.get(0) == original);
}

TEST_CASE("pattern labels cover four banks on four pattern pages") {
    CHECK(fb::Pattern::slots == 16);
    CHECK(fb::Pattern::label(0) == "A");
    CHECK(fb::Pattern::label(3) == "D");
    CHECK(fb::Pattern::label(4) == "A2");
    CHECK(fb::Pattern::label(14) == "C4");
    CHECK(fb::Pattern::label(15) == "D4");
    CHECK(fb::Pattern::label(-1).empty());
    CHECK(fb::Pattern::label(16).empty());
}

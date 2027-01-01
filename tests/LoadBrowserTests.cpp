#include "Check.hpp"
#include "Rig.hpp"
#include "LoadBrowser.hpp"

namespace {
pxPoint Middle(pxRect rect) { return {rect.x + rect.width * 0.5, rect.y + rect.height * 0.5}; }

std::vector<SaveInfo> Circuits(int count) {
    std::vector<SaveInfo> saves;
    for (int index = 0; index < count; ++index) {
        SaveInfo save;
        save.name = "circuit " + std::to_string(index);
        save.shelf = "circuits";
        save.whole = true;
        saves.push_back(save);
    }
    return saves;
}
}

TEST(LoadBrowserClassifiesContentIndependentlyOfNestingAndFolders) {
    SaveInfo save;
    save.shelf = "templates";
    CHECK(LoadBrowser::GroupOf(save) == LoadGroup::Chips);
    save.shelf = "chips";
    CHECK(LoadBrowser::GroupOf(save) == LoadGroup::Chips);
    save.device = true;
    CHECK(LoadBrowser::GroupOf(save) == LoadGroup::Devices);
    save.whole = true;
    CHECK(LoadBrowser::GroupOf(save) == LoadGroup::Circuits);
    save.bundle = true;
    CHECK(LoadBrowser::GroupOf(save) == LoadGroup::Packages);
}

TEST(LoadBrowserScrollsClipsAndHitsTheSameVisibleRows) {
    LoadBrowser browser;
    browser.SetSaves(Circuits(80));
    CHECK(browser.SaveRect(0).has_value() && !browser.SaveRect(79));
    const auto original = *browser.SaveRect(0);
    browser.Scroll(-1);
    CHECK(browser.FirstRow() == 3 && !browser.SaveRect(0));
    CHECK(browser.Press(Middle(original)) == 3);
    const auto view = browser.Viewport();
    CHECK(!browser.Press({view.x + 20, view.y + view.height + 2}));
    for (std::size_t index = 0; index < browser.Saves().size(); ++index) {
        if (const auto rect = browser.SaveRect(index)) {
            CHECK(view.Contains({rect->x, rect->y}) && view.Contains({rect->x + rect->width, rect->y + rect->height}));
        }
    }
    browser.Scroll(-1000000);
    CHECK(browser.SaveRect(79).has_value());
    const auto last = browser.FirstRow();
    browser.Scroll(1);
    CHECK(browser.FirstRow() < last);
    browser.Scroll(1000000);
    CHECK(browser.FirstRow() == 0);
    for (int index = 0; index < 4; ++index) browser.Scroll(-0.1);
    CHECK(browser.FirstRow() == 1);
}

TEST(LoadBrowserKeepsCodexCopiesInAnExplicitGroup) {
    auto saves = Circuits(1);
    SaveInfo copy;
    copy.name = "codex: modular calculator";
    copy.bundle = true;
    copy.whole = true;
    saves.push_back(copy);
    LoadBrowser browser;
    browser.SetSaves(std::move(saves));
    CHECK(LoadBrowser::GroupOf(copy) == LoadGroup::Codex);
    CHECK(browser.GroupRect(LoadGroup::Codex).has_value());
    CHECK(browser.Expanded(LoadGroup::Codex));
    CHECK(browser.Press(Middle(*browser.SaveRect(1))) == 1);
    browser.Press(Middle(*browser.GroupRect(LoadGroup::Codex)));
    CHECK(!browser.SaveRect(1));
    CHECK(browser.SaveRect(0).has_value());
}

TEST(LoadBrowserPagesDragsAndClampsOnResizeAndCollapse) {
    LoadBrowser browser;
    auto saves = Circuits(80);
    saves.push_back(SaveInfo{});
    saves.push_back(SaveInfo{});
    browser.SetSaves(saves);
    pixie::Input input;
    input.SetKey(static_cast<int>(pixie::Key::PageDown), true);
    browser.Input(input);
    CHECK(browser.FirstRow() == browser.VisibleRows());
    input.EndUpdate();
    input.SetKey(static_cast<int>(pixie::Key::Home), true);
    browser.Input(input);
    CHECK(browser.FirstRow() == 0);
    input.EndUpdate();
    input.SetMouseButton(0, true);
    browser.Press(Middle(browser.Thumb()));
    const auto track = browser.Scrollbar();
    input.SetCursor({track.x + 1, track.y + track.height});
    browser.Input(input);
    CHECK(browser.FirstRow() == browser.Rows().size() - browser.VisibleRows());
    input.SetMouseButton(0, false);
    browser.Input(input);
    CHECK(browser.GroupRect(LoadGroup::Chips).has_value());
    browser.Press(Middle(*browser.GroupRect(LoadGroup::Chips)));
    browser.ScrollToEnd();
    CHECK(browser.Expanded(LoadGroup::Chips) && browser.SaveRect(81).has_value());
    browser.Press(Middle(*browser.GroupRect(LoadGroup::Chips)));
    CHECK(!browser.Expanded(LoadGroup::Chips));
    CHECK(browser.FirstRow() <= browser.Rows().size() - browser.VisibleRows());
    browser.SetViewport({1280, 5000});
    CHECK(browser.FirstRow() == 0 && browser.SaveRect(0).has_value());
    browser.SetViewport({100, 100});
    CHECK(browser.VisibleRows() == 0 && !browser.SaveRect(0));
    CHECK(browser.Bounds().x >= 0 && browser.Bounds().x + browser.Bounds().width <= 100);
    CHECK(browser.Bounds().y + browser.Bounds().height <= 100);
    CHECK(!browser.Press(Middle(browser.Bounds())));
    browser.SetViewport({20, 720});
    CHECK(!browser.SaveRect(0) && !browser.Press({0, 180}));
}

TEST(LoadBrowserCapturesCameraAndEditingWithoutPlacingOnDismiss) {
    Rig rig;
    const auto piece = rig.Place(PieceKind::Power, {0.0, 0.0});
    rig.PressWithControl(pixie::Key::O);
    rig.Game().SetSaves(Circuits(80));
    const double zoom = rig.camera.Zoom();
    const auto position = piece.Get<pixie::Transform2D>().position;
    rig.input.SetCursor(Middle(rig.Game().GetLoadBrowser().Bounds()));
    rig.input.AddScroll({0, -2});
    rig.Frame();
    CHECK(rig.camera.Zoom() == zoom && rig.Game().GetLoadBrowser().FirstRow() == 6);
    rig.Press(pixie::Key::Delete);
    rig.Press(pixie::Key::R);
    rig.Press(pixie::Key::Space);
    rig.PressWithControl(pixie::Key::N);
    CHECK(piece.IsAlive() && piece.Get<pixie::Transform2D>().position == position);
    CHECK(!rig.Game().GetPanel().Paused() && rig.Game().IsLoadMenuOpen());
    rig.Click({1200, 650});
    CHECK(!rig.Game().IsLoadMenuOpen() && rig.world.Registry().view<const Piece>().size() == 1);
}

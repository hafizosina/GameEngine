// UI Lab: the app definition, its screens in order and its --selftest script.
// Steps run one per frame (LabScript); screen numbers in go() are 0-based.
#include "UiLabTests.hpp"
#include "LabScript.hpp"
#include "input/InputManager.hpp"
#include "ui/UISystem.hpp"
#include "ui/core/UICanvas.hpp"
#include "ui/widgets/UIRadialMenu.hpp"
#include <cmath>
#include <memory>
#include <string>

namespace Zhenzhu {

namespace {
enum { kDown = LabScript::kDown, kMove = LabScript::kMove, kUp = LabScript::kUp };
} // namespace

std::vector<std::unique_ptr<LabTest>> MakeUiLabTests() {
    std::vector<std::unique_ptr<LabTest>> t;
    t.push_back(MakeDeviceTest());
    t.push_back(MakeButtonTest());
    t.push_back(MakeMultiTouchTest());
    t.push_back(MakeJoystickTest());
    t.push_back(MakeRadialTest());
    t.push_back(MakeScrollSliderTest());
    t.push_back(MakeLayoutTest());
    t.push_back(MakeTextTest());
    t.push_back(MakeSliceTest());
    t.push_back(MakeDragDropTest());
    t.push_back(MakeScreensTest());
    t.push_back(MakeTogglesBarsTest());
    t.push_back(MakeTabsCarouselTest());
    t.push_back(MakeBigListTest());
    t.push_back(MakeHudTest());
    t.push_back(MakeTranslationsTest());
    return t;
}

LabApp MakeUiLabApp() {
    LabApp app;
    app.title     = "Zhenzhu UI Lab";
    app.slug      = "uilab";
    app.logcatTag = "ZhenzhuUILab";
    app.envPrefix = "UILAB";
    app.makeTests = MakeUiLabTests;
    app.selfTest  = BuildUiLabSelfTest;
    return app;
}

void BuildUiLabSelfTest(LabScript& L) {
    auto wait  = [&L](int frames) { L.Wait(frames); };
    auto at    = [&L](std::function<void()> fn) { L.At(std::move(fn)); };
    auto go    = [&L](int i) { L.Go(i); };
    auto down  = [&L](int id, std::string node, Vec2 off = {}) { L.Down(id, node, off); };
    auto move  = [&L](int id, std::string node, Vec2 off) { L.Move(id, node, off); };
    auto up    = [&L](int id, std::string node, Vec2 off = {}) { L.Up(id, node, off); };
    auto shot  = [&L](std::string file) { L.Shot(file); };      // UILAB_SHOTS=1
    auto drag  = [&L](int id, std::string from, std::string to) { L.Drag(id, from, to); };
    // State a few steps share (they run after this function has returned).
    struct State { Vec2 dragStart{}; std::string tapRow; };
    auto st = std::make_shared<State>();

    // 2. Buttons
    go(1);
    down(0, "Tap me"); wait(2); up(0, "Tap me"); wait(3);
    at([&L] { L.Expect("tap clicks once", "Tap me clicks", "1"); });
    down(0, "Tap me"); wait(2); move(0, "Tap me", { 0.f, 260.f }); wait(2); up(0, "Tap me", { 0.f, 260.f }); wait(3);
    at([&L] { L.Expect("slide-off does not click", "Tap me clicks", "1"); });
    at([&L] { L.Expect("slide-off counted as cancel", "slide-off cancels", "1"); });
    down(0, "A"); down(1, "B"); wait(3);
    at([&L] { L.Expect("A and B held at the same time", "A+B together", "1"); });
    up(1, "B"); wait(1); up(0, "A"); wait(3);
    down(0, "Hold me"); wait(45); up(0, "Hold me"); wait(3);
    at([&L] { L.Expect("long press fires", "long presses", "1"); });
    at([&L] { L.Expect("long press is not also a click", "Hold me clicks (short taps)", "0"); });
    down(0, "Disabled"); wait(2); up(0, "Disabled"); wait(3);
    at([&L] { L.Expect("disabled never clicks", "disabled clicks (must be 0)", "0"); });

    // 3. Multi-touch: 5 fingers, lift out of order
    go(2);
    for (int i = 0; i < 5; ++i) {
        float x = -300.f + 150.f * (float)i;
        at([&L, i, x] { Rect r = L.Area()->ScreenRect();
                          L.Touch(10 + i, kDown, { r.x + r.w * 0.5f + x, r.y + r.h * 0.5f }); });
    }
    wait(3);
    at([&L] { L.Expect("5 fingers tracked", "max fingers at once", "5"); });
    for (int id : { 12, 10, 14 })
        at([&L, id] { Rect r = L.Area()->ScreenRect();
                        L.Touch(id, kUp, { r.x + r.w * 0.5f - 300.f + 150.f * (float)(id - 10), r.y + r.h * 0.5f }); });
    wait(3);
    at([&L] { L.Expect("right fingers remain after out-of-order lifts", "fingers on pad now", "11,13"); });
    for (int id : { 11, 13 })
        at([&L, id] { Rect r = L.Area()->ScreenRect();
                        L.Touch(id, kUp, { r.x + r.w * 0.5f - 300.f + 150.f * (float)(id - 10), r.y + r.h * 0.5f }); });
    wait(3);
    at([&L] { L.Expect("pad empty after all lifts", "fingers on pad now", "-"); });

    // 4. Joystick + buttons
    go(3);
    down(0, "joy_zone"); wait(2); move(0, "joy_zone", { 120.f, 0.f }); wait(3);
    at([&L] { L.Expect("stick full right", "current axis", "1.00, 0.00"); });
    at([&L] { L.Expect("axis published to InputManager", "InputManager axis 'lab_move'", "1.00, 0.00"); });
    down(1, "FIRE"); wait(2); up(1, "FIRE"); wait(3);
    at([&L] { L.Expect("FIRE works while stick held", "FIRE while stick held", "1"); });
    at([&L] { L.Expect("stick unaffected by FIRE finger", "current axis", "1.00, 0.00"); });
    move(0, "joy_zone", { 0.f, -120.f }); wait(3);
    at([&L] { L.Expect("stick follows its own finger", "current axis", "0.00, -1.00"); });
    up(0, "joy_zone", { 0.f, -120.f }); wait(3);
    at([&L] { L.Expect("stick resets on release", "current axis", "0.00, 0.00"); });
    at([&L] { L.Expect("no finger switching", "stick switched finger (must be 0)", "0"); });
    // Gameplay "free" pointers (fire / aim in the game): the stick finger is never free; a tap on
    // empty space is, and aim goes to it.
    const Vec2 kEmpty = { 0.f, -250.f };      // above FIRE, below the readout
    down(0, "joy_zone");
    at([&L] { Vec2 a; auto& P = L.Env().input->Pointers();
                L.ExpectTrue("stick finger is not a free press", !P.FreePressed(), "");
                L.ExpectTrue("aim ignores the stick finger",
                           !P.FreeAimScreenPos(a) || P.HasMouse(), "aim found a pointer"); });
    down(1, "FIRE", kEmpty);
    at([&L, kEmpty] { Vec2 sp, a; auto& P = L.Env().input->Pointers();
                        Vec2 want = (L.CenterOf("FIRE") + kEmpty) * L.Env().ui->GetScale();
                        L.ExpectTrue("tap on empty space is a free press", P.FreePressed(&sp), "");
                        bool aimOk = P.FreeAimScreenPos(a) && std::fabs(a.x - want.x) < 1.f
                                                           && std::fabs(a.y - want.y) < 1.f;
                        L.ExpectTrue("aim goes to the free finger", aimOk,
                                   "aim " + std::to_string((int)a.x) + "," + std::to_string((int)a.y)
                                   + " want " + std::to_string((int)want.x) + "," + std::to_string((int)want.y)); });
    up(1, "FIRE", kEmpty); up(0, "joy_zone"); wait(3);

    // 5. Radial menu. Angles: 0 = up, clockwise; a full ring centres option 0 on "up",
    //    so 6 options sit every 60° — aim at slice centres, never at an edge.
    go(4);
    const Vec2 kPotion = { 103.9f, 60.f };    // 120° at 120 units → option 2 "Potion"
    down(0, "ring"); wait(3); move(0, "ring", kPotion); wait(3);
    at([&L] { auto* r = dynamic_cast<UIRadialMenu*>(L.Find("ring"));
                L.ExpectTrue("ring opens and highlights the slice under the finger",
                           r && r->IsOpen() && r->Highlighted() == 2,
                           "highlight " + std::to_string(r ? r->Highlighted() : -9) + ", want 2"); });
    up(0, "ring", kPotion); wait(3);
    at([&L] { L.Expect("release picks that option", "last", "picked Potion"); });
    const Vec2 kMap = { -103.9f, -60.f };     // 300° → option 5 "Map" (disabled)
    down(0, "ring"); wait(3); move(0, "ring", kMap); wait(2); up(0, "ring", kMap); wait(3);
    at([&L] { L.Expect("disabled option is never picked", "pick Map (disabled, must be 0)", "0"); });
    down(0, "ring"); wait(3); move(0, "ring", { 10.f, 5.f }); wait(2); up(0, "ring", { 10.f, 5.f }); wait(3);
    at([&L] { std::string c = L.StatOf("cancels");
                L.ExpectTrue("release in centre cancels", c == "2", "cancels = " + c + " (disabled slot + centre), want 2"); });
    down(0, "fan"); wait(2); up(0, "fan"); wait(3);
    at([&L] { L.Expect("quick tap is a tap", "taps", "1"); });
    // The fan spans 200°..340° (opens to the left of the right-edge button); 270° = "Left".
    down(0, "fan"); wait(25); move(0, "fan", { -120.f, 0.f }); wait(3); up(0, "fan", { -120.f, 0.f }); wait(3);
    at([&L] { L.Expect("edge fan picks the middle option", "edge pick Left", "1"); });

    // 6. Scroll: dragging from a row scrolls and never clicks it; a tap clicks
    go(5);
    // Row positions change while scrolling: keep the finger path relative to where it started.
    at([&L, st] { st->dragStart = L.CenterOf("Row 2"); L.Touch(0, kDown, st->dragStart); });
    for (int i = 1; i <= 6; ++i)
        at([&L, st, i] { L.Touch(0, kMove, st->dragStart + Vec2{ 0.f, -40.f * (float)i }); });
    at([&L, st] { L.Touch(0, kUp, st->dragStart + Vec2{ 0.f, -240.f }); });
    wait(60);
    at([&L] { L.Expect("drag did not click the row", "row clicks", "0"); });
    at([&L] { std::string s = L.StatOf("max scroll (units)");
                L.ExpectTrue("list scrolled", s.rfind("0 ", 0) != 0, s); });
    // Tap a row that is fully visible now.
    at([&L, st] {
        Rect list = L.Find("list")->ScreenRect();
        st->tapRow.clear();
        for (int i = 1; i <= 30 && st->tapRow.empty(); ++i) {
            std::string n = "Row " + std::to_string(i);
            Rect r = L.Find(n)->ScreenRect();
            if (r.y >= list.y && r.y + r.h <= list.y + list.h) st->tapRow = n;
        }
        L.ExpectTrue("a row is visible", !st->tapRow.empty(), st->tapRow);
    });
    at([&L, st] { if (!st->tapRow.empty()) L.Touch(0, kDown, L.CenterOf(st->tapRow)); }); wait(2);
    at([&L, st] { if (!st->tapRow.empty()) L.Touch(0, kUp, L.CenterOf(st->tapRow)); }); wait(3);
    at([&L] { L.Expect("tap clicks a row", "row clicks", "1"); });

    // 9. Texture fill: textures load, mode buttons switch, textured buttons click
    go(8);
    at([&L] { L.Expect("starts on 9-slice", "mode", "nine_slice"); });
    down(0, "mode_Tile"); wait(2); up(0, "mode_Tile"); wait(3);
    at([&L] { L.Expect("mode button switches", "mode", "tile"); });
    at([&L] { L.Expect("debug slice texture loaded", "texture slice_debug", "48x48"); });
    at([&L] { L.Expect("gold slice texture loaded", "texture panel_gold", "96x96"); });
    down(0, "Play"); wait(2); up(0, "Play"); wait(3);
    at([&L] { L.Expect("textured button clicks", "Play clicks", "1"); });

    // 10. Drag & drop
    go(9);
    drag(0, "item_Sword", "slot_weapon");
    at([&L] { L.Expect("drop into an accepting slot", "weapon slot", "Sword"); });
    drag(0, "item_Gem", "slot_weapon");
    at([&L] { L.Expect("wrong kind is refused", "returned", "1"); });
    at([&L] { L.Expect("refused item does not land", "weapon slot", "Sword"); });
    drag(0, "item_Bow", "slot_weapon");
    at([&L] { L.Expect("full one-item slot swaps", "weapon slot", "Bow"); });
    at([&L] { L.Expect("swap counted", "swaps", "1"); });
    // Two fingers, two potions, at the same time.
    down(0, "item_Potion"); down(1, "item_Potion2"); wait(2);
    move(0, "item_Potion", { 30.f, 0.f }); move(1, "item_Potion2", { 30.f, 0.f }); wait(2);
    at([&L] { L.Touch(0, kMove, L.CenterOf("slot_belt")); L.Touch(1, kMove, L.CenterOf("slot_belt") + Vec2{ 40.f, 0.f }); }); wait(2);
    at([&L] { L.Touch(0, kUp, L.CenterOf("slot_belt")); L.Touch(1, kUp, L.CenterOf("slot_belt") + Vec2{ 40.f, 0.f }); }); wait(4);
    at([&L] { L.Expect("two fingers drag at once", "max at once", "2"); });
    at([&L] { L.Expect("both potions on the belt", "belt", "2"); });
    drag(0, "item_Bomb", "slot_trash");
    at([&L] { L.Expect("trash removes the item", "trashed", "1"); });

    // 11. Screens & popups
    go(10);
    at([&L] { L.Expect("starts at one screen", "screen depth", "1"); });
    down(0, "push_slide_1"); wait(2); up(0, "push_slide_1"); wait(25);
    at([&L] { L.Expect("push adds a screen", "screen depth", "2"); });
    at([&L] { L.Expect("pushed screen is on top", "top screen", "Screen 2"); });
    at([&L] { L.Back(); }); wait(25);
    at([&L] { L.Expect("Back pops the screen", "screen depth", "1"); });
    at([&L] { L.Expect("Back stays on this test", "screen depth", "1"); L.ExpectTrue("Back does not leave the test", L.Current() == 10, "current " + std::to_string(L.Current())); });
    down(0, "open_confirm"); wait(2); up(0, "open_confirm"); wait(20);
    shot("confirm");
    at([&L] { L.Expect("Confirm opens a popup", "popups open", "1"); });
    down(0, "dlg_yes"); wait(2); up(0, "dlg_yes"); wait(20);
    at([&L] { L.Expect("Confirm returns yes", "last result", "yes"); });
    at([&L] { L.Expect("popup closed after answer", "popups open", "0"); });
    down(0, "push_slide_1"); wait(2); up(0, "push_slide_1"); wait(6);
    shot("slide_mid");
    wait(19);
    down(0, "open_alert"); wait(2); up(0, "open_alert"); wait(20);
    at([&L] { L.Back(); }); wait(20);
    at([&L] { L.Expect("Back closes the popup first", "popups open", "0"); });
    at([&L] { L.Expect("...and leaves the screen", "screen depth", "2"); });
    down(0, "open_choice"); wait(2); up(0, "open_choice"); wait(20);
    at([&L] { L.Touch(0, kDown, { 30.f, 30.f }); }); wait(2);
    at([&L] { L.Touch(0, kUp,   { 30.f, 30.f }); }); wait(20);
    at([&L] { L.Expect("backdrop tap cancels", "last result", "choice cancelled"); });
    down(0, "open_locked"); wait(2); up(0, "open_locked"); wait(20);
    at([&L] { L.Back(); }); wait(20);
    at([&L] { L.Expect("locked popup ignores Back", "popups open", "1"); });
    down(0, "dlg_ok"); wait(2); up(0, "dlg_ok"); wait(20);
    at([&L] { L.Expect("locked popup closes by its button", "popups open", "0"); });
    for (int i = 0; i < 5; ++i) { down(0, "toast_one"); wait(1); up(0, "toast_one"); wait(2); }
    wait(10);
    shot("toasts");
    at([&L] { L.Expect("at most 3 toasts at once", "toasts on screen", "3"); });

    // 12. Toggles & bars
    go(11);
    down(0, "tg_Music"); wait(2); up(0, "tg_Music"); wait(3);
    at([&L] { L.Expect("tap turns a switch off", "music", "off"); });
    down(0, "tg_Hard mode"); wait(2); move(0, "tg_Hard mode", { 0.f, 200.f }); wait(2); up(0, "tg_Hard mode", { 0.f, 200.f }); wait(3);
    at([&L] { L.Expect("slide-off does not toggle", "hard mode", "off"); });
    down(0, "Hit"); wait(2); up(0, "Hit"); wait(70);
    at([&L] { L.Expect("Hit lowers HP", "hp", "85/100"); });
    at([&L] { L.Expect("HP bar reaches the value", "hp drawn", "85"); });

    // 13. Tabs & carousel
    go(12);
    down(0, "tab_About"); wait(2); up(0, "tab_About"); wait(3);
    at([&L] { L.Expect("tab switches", "tab", "1"); });
    down(0, "tab_Carousel"); wait(2); up(0, "tab_Carousel"); wait(3);
    // Swipe left starting ON the Play button: page changes, Play must not fire.
    down(0, "play_1"); wait(2);
    move(0, "play_1", { -40.f, 0.f }); wait(1);
    move(0, "play_1", { -250.f, 0.f }); wait(1);
    up(0, "play_1", { -420.f, 0.f }); wait(45);
    at([&L] { L.Expect("swipe goes to the next page", "page", "1"); });
    at([&L] { L.Expect("swiping over Play does not press it", "plays", "0"); });
    down(0, "carousel_dots", { 13.f, 0.f }); wait(2); up(0, "carousel_dots", { 13.f, 0.f }); wait(45);
    at([&L] { L.Expect("dot tap jumps to page 3", "page", "2"); });
    down(0, "shop_list"); wait(2);
    move(0, "shop_list", { 0.f, -40.f }); wait(1);
    move(0, "shop_list", { 0.f, -220.f }); wait(1);
    up(0, "shop_list", { 0.f, -220.f }); wait(30);
    at([&L] { L.ExpectTrue("vertical drag scrolls the inner list", std::atof(L.StatOf("shop list scroll").c_str()) > 50.f, "scroll " + L.StatOf("shop list scroll")); });
    at([&L] { L.Expect("...and the page stays", "page", "2"); });
    at([&L] { L.Expect("...and no item was bought", "shop buys", "0"); });

    // 14. Big list
    go(13);
    at([&L] { L.ExpectTrue("only visible rows are built", std::atoi(L.StatOf("list nodes created").c_str()) <= 20, L.StatOf("list nodes created")); });
    down(0, "Jump to 500"); wait(2); up(0, "Jump to 500"); wait(4);
    at([&L] { int f = std::atoi(L.StatOf("list first visible").c_str());
                L.ExpectTrue("jump shows row 500", f >= 490 && f <= 500, "first visible " + std::to_string(f)); });
    down(0, "big_list"); wait(2); up(0, "big_list"); wait(3);
    at([&L] { L.ExpectTrue("tap reports the row under the finger", L.StatOf("last row tapped").rfind("#50", 0) == 0, L.StatOf("last row tapped")); });
    at([&L] { L.ExpectTrue("still few nodes after jumping", std::atoi(L.StatOf("list nodes created").c_str()) <= 20, L.StatOf("list nodes created")); });

    // 15. HUD
    go(14);
    down(0, "cd_dash"); wait(2); up(0, "cd_dash"); wait(3);
    at([&L] { L.Expect("cooldown button clicks", "dash used", "1"); });
    at([&L] { L.Expect("cooldown starts", "dash cooling", "yes"); });
    down(0, "cd_dash"); wait(2); up(0, "cd_dash"); wait(3);
    at([&L] { L.Expect("tap during cooldown is blocked", "dash used", "1"); });
    at([&L] { L.Expect("blocked tap counted", "dash taps blocked", "1"); });
    for (int i = 0; i < 3; ++i) { down(0, "badge_plus"); wait(1); up(0, "badge_plus"); wait(2); }
    at([&L] { L.Expect("badge counts", "badge", "3"); });
    down(0, "badge_clear"); wait(1); up(0, "badge_clear"); wait(2);
    at([&L] { L.Expect("badge hides at 0", "badge", "hidden"); });
    down(0, "tap_area"); down(1, "tap_area", { 80.f, 40.f }); wait(2);
    up(0, "tap_area"); up(1, "tap_area", { 80.f, 40.f }); wait(4);
    shot("hud");
    at([&L] { L.Expect("each tap floats a text", "floating texts", "2"); });

    // 16. Translations & text
    go(15);
    at([&L] { L.Expect("English text from the language file", "title", "Translations"); });
    down(0, "lang_id"); wait(2); up(0, "lang_id"); wait(3);
    at([&L] { L.Expect("ID switches every label", "title", "Terjemahan"); });
    at([&L] { L.Expect("parameters survive the switch", "coins text", "Kamu punya 120 koin"); });
    at([&L] { L.Expect("missing key falls back to English", "fallback", "This line exists only in English (fallback)"); });
    down(0, "lang_en"); wait(2); up(0, "lang_en"); wait(3);
    at([&L] { L.Expect("back to English", "title", "Translations"); });
    down(0, "width_slider", { 170.f, 0.f }); wait(2);
    move(0, "width_slider", { 0.f, 0.f }); wait(1);
    move(0, "width_slider", { -170.f, 0.f }); wait(2);
    up(0, "width_slider", { -170.f, 0.f }); wait(4);
    shot("text");
    at([&L] { L.ExpectTrue("narrow box shrinks the font", std::atoi(L.StatOf("shrink font (one line)").c_str()) < 30,
                           L.StatOf("shrink font (one line)")); });
    at([&L] { L.ExpectTrue("wrapped box shrinks too", std::atoi(L.StatOf("shrink font (wrapped)").c_str()) < 30,
                           L.StatOf("shrink font (wrapped)")); });

}

} // namespace Zhenzhu

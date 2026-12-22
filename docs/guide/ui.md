# UI System

A retained UI tree built for touch first: every finger is tracked by id and **owned by one control**,
so a joystick, two buttons and a radial menu can all be used at the same time. The mouse is one more
pointer (id `-1`), so the same code runs on desktop.

Test app: `apps/uilab` (see [UI Lab](#ui-lab-test-app)) shows every widget with instructions and a
report export.

---

## Coordinates: UI units, full screen

The UI is **not** drawn inside the letterboxed 1280×720 game image. It is a second pass, drawn at the
device's native resolution after the game view:

```
Renderer2D::Begin → Scene::Render (world, letterboxed) → End
Renderer2D::BeginUI(scale) → Scene::RenderUI (UI)      → EndUI → Present
```

- **UI units:** screen height is always `layout.referenceHeight` (720) units; the width follows the
  device aspect (1280 on 16:9, 1600 on 20:9). `UISystem::GetScale()` = device px per unit.
- Pointer positions handed to widgets are already in UI units.
- Text is drawn from a font loaded at `typography.fontBaseSize` (64 px) with mipmaps, so it stays sharp
  when scaled.
- **Safe area** (notch / camera hole / system bars): direct children of a `UICanvas` are placed inside
  it. A child with `ignoreSafeArea = true` gets the full screen (backgrounds, edge decorations).

---

## A screen in a scene

```cpp
class PauseScene : public Scene {
    UICanvas m_Canvas;
    void Update(float dt) override {
        auto* ui = ServiceLocator::Get<UISystem>();
        m_Canvas.Update(ui->MakeContext(ServiceLocator::Get<Renderer2D>(),
                                        ServiceLocator::Get<InputManager>()), dt);
    }
    void Render() override {}                     // no world
    void RenderUI() override {                    // UI pass
        auto* ui = ServiceLocator::Get<UISystem>();
        m_Canvas.Render(ui->MakeContext(ServiceLocator::Get<Renderer2D>(),
                                        ServiceLocator::Get<InputManager>()));
    }
};

// OnEnter
auto* panel = m_Canvas.Add<UIPanel>();
panel->anchor           = Anchor::Center;
panel->size             = { 420.f, 520.f };
panel->useLayout        = true;
panel->layout.direction = FlexDirection::Column;
panel->layout.spacing   = 16.f;
panel->layout.padding   = 24.f;
panel->layout.align     = Align::Stretch;

panel->Add<UILabel>("Paused")->fontSize = 34;
auto* resume = panel->Add<UIButton>("Resume");
resume->size    = { 0.f, 64.f };
resume->onClick = [] { /* … */ };
```

`UICanvas::Update` does, in order: layout → pointer dispatch → widget `Update` → posted callbacks.
Callbacks (`onClick`, `onSelect`, …) are **posted** and run after dispatch, so a callback may rebuild the
tree or switch scenes safely.

---

## Placement

| | How | Example |
|---|---|---|
| Preset anchor | `anchor = Anchor::BottomRight; position = {-24, -24}; size = {…}` | HUD corner button |
| Custom anchors (RectTransform) | `SetAnchors(min, max, pivot)` + `margin` | `SetAnchors({0,0},{0.5f,1},{0,0})` = left half |
| Stretch | `SetStretch(inset)` | fill the parent minus an inset |

With `min == max` the node has a fixed `size`, placed at the anchor point plus `position`, aligned by
`pivot` (0..1). With `min != max` that axis stretches between the anchors, inset by `margin`.

**Flex layout** (`useLayout = true` on the parent) stacks children instead:

| Field | Values |
|---|---|
| `layout.direction` | `Row`, `Column` |
| `layout.spacing`, `layout.padding` | units; padding is `Edges` (one value, `{h, v}` or `{l, t, r, b}`) |
| `layout.justify` | `Start`, `Center`, `End`, `SpaceBetween`, `SpaceAround`, `SpaceEvenly` |
| `layout.align` | cross axis: `Start`, `Center`, `End`, `Stretch` |
| `layout.wrap` | flow onto new lines |
| child `grow` | share of the free space along the main axis |
| child `alignSelf` | overrides `layout.align` |
| child `ignoreLayout` | placed by its own anchors instead |
| `fitContent` | the node's preferred size is its content's size |

A size of `0` on a stretched / grown axis means "let the layout decide".
In a non-wrapping container a child is never wider (column) or taller (row) than the container on the
cross axis: a 560-wide label in a 480-wide column gets 480 and wraps or shrinks there.

---

## Input model

| Concept | What it does |
|---|---|
| `interactable` | node receives pointer events (`OnPointerDown/Move/Up/Cancel`) |
| `blocksInput` | node swallows fingers that land on it (panels do by default), so they don't reach the game or controls below |
| capture | the node whose `OnPointerDown` returns `true` owns that finger until it lifts; every later event for that id goes only to it |
| bubbling | Down goes to the front-most hit node, then up its parents until one accepts |
| stealing | an ancestor may take a finger mid-gesture (`InterceptPointer`): a `UIScrollView` does after `touch.slop` of vertical drag; the child gets `OnPointerCancel` (so scrolling never clicks a row) |
| `HitTest` | rect by default; buttons grow their hit area to `touch.minSize`, round widgets test a circle |
| focus | a tapped focusable node (text field) gets `OnFocusChanged(true)`; a tap on empty space clears it |

Game code that also reads touches: fingers owned by the UI have an owner
(`InputManager::Pointers().IsCaptured(id)`); `TouchBind` tap zones already ignore them.

Several canvases (HUD + popup): `Update` the front-most first. A finger captured by one canvas is
ignored by the others.

---

## Widgets

**Vibration.** Touch widgets buzz once on press — button, toggle, joystick, slider, text input, drag item
(at pick-up when it has a `dragDelay`, and again on a drop); the radial menu when it opens, with a faint
tick per option. Only while vibration is on (theme `touch.haptics`, **off by default**); `haptic = false`
turns one widget off.

| Widget | Use | Notable fields / callbacks |
|---|---|---|
| `UIPanel` | background / container | `backgroundColor`, `backgroundTexture` + `fill` (see [Textures](#textures-fill-modes)), `cornerRadius`, `drawBorder` |
| `UILabel` | text | `fontSize`, `color`, `alignX/Y`, `wrap`, `autoSize` |
| `UIImage` | texture by asset id | `fill` (any [fill mode](#textures-fill-modes), default Stretch), `tint` |
| `UIButton` | tap target | `onClick`, `onLongPress`, `repeatInterval`, `toggle` + `onToggle`, `circular`, `onHeldChanged`, textures + sounds by asset id. Sliding off and releasing does not click. A label too long for the button (other languages) shrinks to half size at most, then breaks into two lines if the button is tall enough, then is cut with "…". |
| `UISlider` | value `min..max` | `step`, `onChange`; follows only its own finger |
| `UIScrollView` | vertical list | drag, fling with momentum, wheel; children laid out by its flex settings |
| `UITextInput` | text field | `onChange`, `onSubmit`; desktop: keyboard; Android: a native dialog with the soft keyboard |
| `UIJoystick` | virtual stick | `mode` Floating (appears under the thumb anywhere in its rect) / Fixed, `radius`, `deadzone`, `axisName` (published to `InputManager`), `onChange`, `haptic` |
| `UIRadialMenu` | press → ring → slide → release picks | `options` (label, enabled), `startAngle` (0 = up, clockwise), `arc` (fan), `openDelay` (> 0 lets a quick tap be `onTap`), `openAt` Trigger / Finger, `onSelect(i)`, `onCancel` (release in the centre), `onHighlight` |

| `UIDragItem` | something to pick up | `kind`, `label`, `color`, `texture`, `dragDelay` (long press, for items in a scroll view), `onDragStart`, `onDragEnd(zone or nullptr)` |
| `UIDropZone` | where items can land (a `UIPanel`) | `accepts` (kinds, empty = any), `capacity` (0 = unlimited), `swapWhenFull`, `takeItem`, `deleteItem` (trash), `canAccept`, `onDrop(item, from)` |

### Drag and drop

An item lifts once the finger moves past `touch.slop` (or after `dragDelay` held still), follows
that finger on top of everything, and leaves a faded copy in its slot. Zones under it light green
(it fits) or red (it doesn't). Released over an accepting zone, the item moves into it after the
callbacks (a full one-item zone swaps, if the other item may go back where this one came from);
released anywhere else, it slides back. Each finger drags its own item. While an item is dragged
it keeps its finger (`UINode::LocksPointer`): a parent scroll view cannot take it.

```cpp
auto* slot = row->Add<UIDropZone>();          // 96×96, centres its item
slot->accepts = { "weapon" };
auto* sword = bag->Add<UIDragItem>("Sword", "weapon");
slot->onDrop = [](UIDragItem& item, UIDropZone* from) { /* equip item.label */ };
```

### Textures (fill modes)

`UIPanel::fill`, `UIButton::fill` and `UIImage::fill` are a `TextureFill`:

| Mode (`"fill"` in JSON) | Result |
|---|---|
| `stretch` | whole texture stretched to the box |
| `contain` / `cover` | aspect kept: fits inside with bands / fills the box, overflow cropped (`align`) |
| `center` | own size × `scale`, placed by `align`, cropped by the box |
| `tile` | repeated at size × `scale`; last row and column cut |
| `nine_slice` | corners fixed, edges stretch, centre fills (`border` in texture px, `scale`) |
| `nine_slice_tiled` | same, but edges and centre repeat |
| `three_slice_h` / `three_slice_v` | caps keep their shape (scaled to the bar's thickness), middle stretches |

`scale` is UI units per texture pixel (0.5 for art drawn at 2×). A box smaller than its borders
shrinks the borders proportionally. JSON keys: `fill`, `slice` (`n`, `[h, v]` or `[l, t, r, b]`),
`textureScale`, `fillAlign`, `tint`, `sliceCenter`. Textures use point filtering (pixel art) unless
their `assets.json` entry sets `"filter": "bilinear"` or `"trilinear"`; smooth UI art wants bilinear.

### Joystick → named actions

`UIJoystick` publishes its axis every frame with `InputManager::SetVirtualAxis(axisName, axis)`. Touch
binds in `keybinds.json` read it, so gameplay code keeps using actions:

```json
{ "action": "move_left", "keyboard": "A", "touch": "joystick_x_negative" }
{ "action": "aim_up",    "touch": "aim:y_negative" }
```

`joystick_*` reads the axis `move`; `<axis>:x_negative` reads any named axis.

### Radial menu example

```cpp
auto* items = hud.Add<UIRadialMenu>();
items->label      = "Items";
items->options    = { {"Sword"}, {"Bow"}, {"Potion"}, {"Bomb"} };
items->size       = { 110.f, 110.f };
items->SetAnchors({1, 1}, {1, 1}, {1, 1});
items->position   = { -40.f, -40.f };
items->startAngle = 270.f;   // fan opening up-left from the corner
items->arc        = 90.f;
items->onSelect   = [](int i) { /* use item i */ };
```

With a full ring, option 0 is centred on `startAngle`. The ring is moved only as far as needed to stay
on screen; a fan is kept clear only on the sides it actually opens to.

---

## JSON layouts

Screens can be described in a file and built with `UILayoutLoader`:

```cpp
UILayoutLoader loader;
auto root = loader.Load("game/config/ui/pause.json");   // FileSystem: works inside the APK
root->Find<UIButton>("resume")->onClick = [] { /* … */ };
m_Canvas.AddChild(std::move(root));
```

```json
{
  "type": "panel", "name": "menu", "anchor": "center", "size": [420, 520],
  "layout": { "direction": "column", "spacing": 16, "padding": 24, "align": "stretch" },
  "children": [
    { "type": "label",  "text": "Paused", "fontSize": 34 },
    { "type": "button", "name": "resume", "label": "Resume", "size": [0, 64] }
  ]
}
```

- Types: `node`, `panel`, `label`, `button`, `image`, `slider`, `scroll`, `text_input`, `joystick`,
  `radial` (drag items and zones are built in code). A game adds its own with `loader.Register("minimap", factory)`.
- Common keys (every type): `name`, `anchor` (`top_left` … `bottom_right`, `center`, `fill`),
  `anchorMin`, `anchorMax`, `pivot`, `stretch`, `position`, `size` (0 = keep default), `minSize`,
  `margin`, `visible`, `enabled`, `grow`, `alignSelf`, `ignoreLayout`, `ignoreSafeArea`, `blocksInput`,
  `clip`, `fitContent`, `layout {direction, spacing, padding, justify, align, wrap}`, `children`.
- Colours: `"#RRGGBB"`, `"#RRGGBBAA"` or `[r, g, b, a]`. Insets: `n`, `[h, v]` or `[l, t, r, b]`.
- Per-type keys: see the constructor in `engine/ui/layout/UILayoutLoader.cpp`.

Example covering all layout features: `apps/uilab/config/ui/layout_test.json`.

---

## Theme

`config/ui_theme.json`, read by `ThemeDB` → `UITheme`:

| Key | Meaning |
|---|---|
| `colors.*` | primary, primaryHover, primaryPress, background, surface, textPrimary, textSecondary, danger, success, warning |
| `typography.fontId`, `fontBaseSize` | font asset id; size it is rasterised at |
| `typography.sizeSmall/Normal/Large/Title` | font sizes in UI units (widgets use Normal when `fontSize = 0`) |
| `shape.cornerRadius` | default corner radius |
| `touch.minSize` | smallest touch target (units); small buttons get a larger hit area |
| `touch.slop` | movement (units) before a press becomes a drag |
| `touch.longPressTime` | seconds |
| `touch.haptics` | vibrate on presses (Android); **default `false`** — `AndroidBridge::SetHapticsEnabled` at run time |
| `layout.referenceHeight` | UI units in the screen height (720) |

---

## UI Lab (test app)

```bash
scons app=uilab && ./build/UILab              # desktop, mouse
./build/UILab --selftest                      # synthetic multi-touch, 88 checks → uilab-selftest.txt
UILAB_SCREEN=4 ./build/UILab                  # open screen 5 directly
bash scripts/build-android.sh debug uilab     # APK: com.zhenzhu.uilab, label "UI Lab"
```

The UI Lab tests **only** the UI / touch framework (`engine/ui`, `engine/input` pointers,
`engine/text`). Animation has its own lab app, the **Anim Lab** (`apps/animlab`,
[animation.md](animation.md#anim-lab-test-app)), so each framework is tested on its own. The two
apps share only the lab harness in `apps/labkit/` (screen frame, verdicts, report, summary screen,
`LabScript` self-test steps); neither includes the other.

Seventeen screens: device & safe area, buttons, multi-touch, joystick + buttons, radial menu, scroll +
slider, JSON layout, text input, texture fill modes, drag & drop, screens & popups, toggles & bars,
tabs & carousel, big list, HUD, translations, summary. `UILAB_FILL_MODE=<0..8>`
opens the texture screen on one mode (screenshots). Each has *what to do / what should happen*, **Works / Broken** buttons
and live measurements. The summary exports a Markdown report (device, verdicts, measurements, last 300
pointer events, engine warnings) through the Android share sheet and saves it to Downloads (plus the
app's external files dir for `adb pull`). Every verdict and pointer event also goes to logcat:
`adb logcat -s ZhenzhuUILab`.

`--selftest` injects fingers through `PointerTracker::PushRaw`, the same entry the Android input hook
uses, so it exercises the real dispatch and widgets; exit code = number of failed checks.

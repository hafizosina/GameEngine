# Assets & Config

---

## Adding Assets

### Step 1 — Register in `game/config/assets.json`

```json
{
  "assets": [
    {
      "id":          "tex.my.sprite",
      "type":        "TEXTURE",
      "real":        "assets/textures/my_sprite.png",
      "placeholder": "assets/placeholder/tex_my_sprite.png"
    }
  ]
}
```

Paths under `"real"` and `"placeholder"` are relative to `game/`. Type must be uppercase:
`TEXTURE`, `FONT`, `SOUND`, `MUSIC`, `DATA`.

### Step 2 — Add constant to `game/src/assets/AssetIDs.hpp`

This file is yours — edit it freely. The engine does not own or include it.

```cpp
namespace Zhenzhu::Assets {
    constexpr const char* TEX_MY_SPRITE = "tex.my.sprite";
}
```

### Step 3 — Use it

```cpp
#include "assets/AssetIDs.hpp"

auto* rm = ServiceLocator::Get<ResourceManager>();
TextureHandle tex = rm->LoadTexture(Assets::TEX_MY_SPRITE);   // store this, e.g. in a Sprite
Vec2 size = renderer->GetTextureSize(tex);                    // or rm->GetTextureInfo(tex)
renderer->DrawTexture(tex, dest);
```

The engine auto-detects whether the real file exists or falls back to the placeholder. You never
need to check this yourself.

### Texture handles

`LoadTexture` returns a `TextureHandle` (`engine/resources/Handle.hpp`): a slot index plus a
generation, 8 bytes, copy it freely. The same ID returns the same handle until it is unloaded. Game
code never sees raylib's `Texture2D`; `Renderer2D`'s draw functions take the handle and resolve it
at draw time.

| Situation | What the handle draws |
|---|---|
| loaded | the texture |
| asset missing / file unreadable | `rm->FallbackTexture()`: the shared magenta/black checker (a permanent handle) |
| unloaded (`Unload`, `UnloadUnused`, `Clear`) | stale: the fallback, with one warning per handle. Never the texture that later reuses the GPU id or the slot |
| null (`TextureHandle{}`) | the fallback, one warning (tile layers skip a null tileset instead) |
| reloaded (`rm->ReloadTexture(id)`) | the new pixels: the slot is reused in place, so existing handles stay valid |

`rm->IsAlive(h)` tells whether a handle still points at its texture. The store behind it is
`ResourceSlots<T, Tag>` (`engine/resources/ResourceSlots.hpp`): a slot vector + free list, where
removing bumps the slot's generation. It is generic: fonts, sounds and music still go by value
today and can move onto `Handle<FontTag>` etc. the same way.

`LoadTextureAsync(id, [](TextureHandle h) { ... })` works the same, the callback gets the handle.

### Placeholder generation — SplashScene

Missing assets are baked to `assets/placeholder/` during `SplashScene` by the
game-provided `TextureBaker` and `SoundComposer` classes in `game/src/dev/`.

```cpp
// game/src/scenes/SplashScene.cpp — already wired
tracker->RegisterTextureBaker(TextureBaker::BakePlaceholder);
tracker->RegisterSoundBaker  (SoundComposer::BakePlaceholder);
tracker->BakeMissing();           // bake only MISSING assets (default)
tracker->BakeMissing(true);       // force-rebake ALL assets
```

### Asset types

| JSON `"type"` | Load function | Return type |
|---|---|---|
| `"TEXTURE"` | `rm->LoadTexture(id)` | `TextureHandle` |
| `"FONT"` | `rm->LoadFont(id)` | `Font` |
| `"SOUND"` | `rm->LoadSound(id)` | `Sound` |
| `"MUSIC"` | `rm->LoadMusic(id)` | `Music` |
| `"DATA"` | `rm->LoadJson(id)` | `nlohmann::json` |

---

## Config & Data

All game values live in `game/config/`. Never hardcode speeds, sizes, or colours.

### Reading `game_config.json`

```json
{
  "player": { "speed": 160.0, "maxHp": 100 },
  "enemy":  { "speed": 80.0,  "aggroRange": 200.0 }
}
```

```cpp
auto* cfg = &ServiceLocator::Get<DataManager>()->gameConfig;

float speed = cfg->GetFloat("player.speed");       // 160.0
int   maxHp = cfg->GetInt  ("player.maxHp");       // 100
float aggro = cfg->GetFloat("enemy.aggroRange");   // 200.0
```

### DataManager accessors

| Member | JSON file | Purpose |
|---|---|---|
| `settings` | `game/config/settings.json` | Window size, audio volumes |
| `keybinds` | `game/config/keybinds.json` | Action → key mappings |
| `theme` | `game/config/ui_theme.json` | UI colors, font sizes |
| `gameConfig` | `game/config/game_config.json` | All game-specific tuning |
| `assets` | `game/config/assets.json` | Asset registry |
| `scenes` | `game/config/scenes.json` | Scene registry |

### Hot reload (debug only)

Press **F5** at runtime — the engine re-reads all config JSON files immediately.  
Useful for tweaking values without restarting.

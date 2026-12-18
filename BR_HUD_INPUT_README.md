# HUD и ввод — архитектура (Black Russia)

Источник: 1510 декомпилированных функций из трёх адресных кластеров и
заголовки-реконструкции `hud_input_system.hpp/.cpp`.

## Кластеры в бинарнике

| Подсистема | Диапазон адресов | Исходный модуль |
|---|---|---|
| CPad | `0xc1e000..0xc21000` | `src/core/Pad.cpp` |
| HUD ViewModels | `0x11e0000..0x1240000` | `src/gui/screens/Hud/*`, `src/gui/components/*` |
| TouchInterface | `0x1970000..0x1990000` | `src/touchinterface/core/TouchInterface.cpp` |

## Ключевые функции с именами

| Адрес | Что |
|---|---|
| `0xc1eb34` | `CPad` sample, assertion `Cannot sample pad input during fixed update` |
| `0xc20620` | `CPad::EndFixedUpdate was not called` |
| `0xc206ac` | `Gameplay pad state must advance on a physics step` / `BeginFixedUpdate` |
| `0x011ed848` | `HudButtonVM.cpp` |
| `0x01201640`, `0x0120239c` | `Definition for AimMeleeButton with id [...] already exists` |
| `0x01201790` | `Found incorrect name for param progressMode ... aimOrMeleeButton` |
| `0x01203a6c`, `0x01203b8c` | `_HUD invalid element visible/id` |
| `0x01211540` | `HudScreen.xaml.cpp` |
| `0x012179ac`, `0x0121d678` | `HudViewModel.cpp` (`call only when screen is opened`) |
| `0x0123ddc4` | `HudLayerVM.cpp` — `can't get HudLayerButton with index %d` |
| `0x015d37e4` | `HudVisibility.cpp` — `HudHideGuard::SetHidden` |
| `0x0198683c`, `0x0198cc58`, `0x0198e3a8`, `0x0198ed28`, `0x0198f158` | крупные методы `TouchInterface` |

## Строки-подсказки

```
progressMode != EAimAndMeleeButtonProgressMode::NONE || progressModeName == "none"
Used unsupported progressMode for AimAndMeleeButtonDefinition in file HudButtonVM.cpp
Found incorrect name for param progressMode - [%s]. See aimOrMeleeButton definition
JoystickStates            (heatSystem.json)
HudLayerButtonVM / HudLayerIconButtonVM / HudLayerVM / RaceModeHudLayerVM
CLIMB_jump, BIKEv_jumponR/L, CAR_jumpin_LHS, Swim_jumpout  (animation names)
```

## Поток ввода

```
Noesis UI touch events
  -> CTouchInterface::onTouchDown/Move/Up
      -> JoystickState move/look (deadzone)
      -> AimAndMeleeButtonDefinition.progressMode -> AimAndMeleeButtonState.progress
      -> jump latch
  -> HudViewModel::update(dt)
      -> CPad::sample(PadState)  [запрещено внутри fixed update]
      -> CPad::beginFixedUpdate / physics step / endFixedUpdate
      -> gameplay PadState
  -> CGame / CPlayerPed -> TaskJump, aim, melee, fire
```

## Файлы

- `*.c` — сырые 1510 декомпилированных функций
- `index.csv` — адрес / размер / подсказки
- `hud_input_system.hpp/.cpp` — читаемая C++-модель (компилируется `g++ -std=c++17`)
- `HUD_INPUT.md` — таблица всех функций

# SDL controller and saved bindings

The optional executable loads the same settings file as the legacy game. SDL keyboard events translate to the saved desktop key codes, including modifiers, function keys, navigation and keypad keys. All seven mouse buttons use the existing mouse binding numbers.

One SDL-mapped game controller is active at a time. Its controls feed the binding table as equivalent keys, so rebinding a key changes the corresponding pad control too.

| Control | Input |
|---|---|
| Left stick | W/A/S/D beyond 12000 axis units |
| Right stick | Relative look, dead zone 8000, up to 800 units/second |
| Left / right trigger | Right / left mouse |
| A / B / X / Y | Space / C / R / F |
| Left / right stick click | Shift / 3 |
| Left / right shoulder | Q / E |
| D-pad up / down / left / right | 1 / 2 / 4 / 5 |

SDL joysticks without a game-controller mapping are unsupported. Start, guide, back, paddles, touch and motion controls have no bindings. Physical controller hardware was not exercised.

Run `make ogre-input-test`. The SDL virtual controller check exercised hotplug, forward movement, crouch, fire and look. Unplugging released crouch and fire and stopped look while preserving W on the keyboard. The same run exercised function, keypad, navigation, modifier, Tab and seventh mouse button rebindings alongside the P04 focus and capture checks.

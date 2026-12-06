# Remington 870 aimed view

![Remington aimed at the brick wall on Estate](remington-ads.jpg)

Captured in the running legacy GPU renderer on macOS at frame 45. The aim point sits at the centre of the frame. The receiver, hand and visible wood stay below that point, leaving the wall above it visible. The image is scaled down from the game capture.

```sh
make all
build/fpsgame --screenshot remington.png --layout 5 --seed 3 --primary 3 --aim --outside --time 0 --weather 0 --frames 45
```

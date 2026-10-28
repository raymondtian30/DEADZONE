package com.fpsgame;

import com.fpsgame.render.GameHud;

/**
 * Base shell for the FPS game.  The Swing windowing code has been removed;
 * libGDX (via {@link GdxGame}) now provides the window, game loop, and input.
 * GameShell remains as a thin intermediate subclass of {@link GameHud} so that
 * existing subclasses (FPSGame, GdxGame) keep working.
 */
public class GameShell extends GameHud {

    public GameShell() {
    }
}

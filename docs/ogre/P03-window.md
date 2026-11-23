# SDL-owned Metal window

The optional executable creates one resizable high-DPI SDL2 window. Its Cocoa content view is the parent of OGRE's Metal view. SDL pumps events, OGRE presents the compositor output and the renderer shuts down before the SDL parent and video subsystem. Initialization failures follow the same ownership order.

The live Metal drawable was 2400 × 1600 at startup. Resizing the Cocoa content area to 740 × 480 produced a 1480 × 960 drawable, independently reported by the CAMetalLayer and the OGRE texture. Performing the native close action stopped rendering, unloaded the plugin and returned status 0. Posting native Cocoa become-key and resign-key notifications to the actual window produced SDL focus gained, lost and regained events.

On the unlocked desktop, a native window driver activated Finder, then reactivated the Metal application. Cocoa reported the game key window before transfer, Finder frontmost with the game no longer key, and the game key again after return. SDL reported focus gained, lost and gained. The same run resized the drawable and closed the window through Cocoa; the executable returned 0 after Metal and SDL shutdown.

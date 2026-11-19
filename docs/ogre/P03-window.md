# SDL-owned Metal window

The optional executable creates one resizable high-DPI SDL2 window. Its Cocoa content view is the parent of OGRE's Metal view. SDL pumps events, OGRE presents the compositor output and the renderer shuts down before the SDL parent and video subsystem. Initialization failures follow the same ownership order.

The live Metal drawable was 2400 × 1600 at startup. Resizing the Cocoa content area to 740 × 480 produced a 1480 × 960 drawable, independently reported by the CAMetalLayer and the OGRE texture. Performing the native close action stopped rendering, unloaded the plugin and returned status 0. Posting native Cocoa become-key and resign-key notifications to the actual window produced SDL focus gained, lost and regained events.

The desktop was locked during the check. Both windows reported keyWindow=false during an attempted transfer to a second native window. The remaining interactive check is to start the executable on an unlocked desktop, switch focus to another application and back, and confirm both transitions before closing it.

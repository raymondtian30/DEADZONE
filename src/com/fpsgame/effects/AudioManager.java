package com.fpsgame.effects;

import java.io.File;
import java.util.concurrent.ConcurrentHashMap;
import javax.sound.sampled.*;

/**
 * Manages loading and playing audio files (gunshot.wav, gun-reload.wav).
 * Uses separate threads to avoid blocking the game loop.
 * Supports multiple concurrent sounds.
 */
public class AudioManager {
    private final String assetsPath;
    private final ConcurrentHashMap<String, Clip> clipCache = new ConcurrentHashMap<>();

    public AudioManager(String assetsPath) {
        this.assetsPath = assetsPath;
        preloadSounds();
    }

    private void preloadSounds() {
        loadClip("gunshot", "gunshot.wav");
        loadClip("reload", "gun-reload.wav");
    }

    private void loadClip(String key, String filename) {
        File audioFile = new File(assetsPath, filename);
        if (!audioFile.exists()) {
            System.err.println("Audio file not found: " + audioFile.getAbsolutePath());
            return;
        }

        try {
            try (AudioInputStream audioStream = AudioSystem.getAudioInputStream(audioFile)) {
                Clip clip = AudioSystem.getClip();
                clip.open(audioStream);
                clipCache.put(key, clip);
            }
            System.out.println("Loaded audio: " + filename);
        } catch (Exception e) {
            System.out.println("Using system audio for: " + filename);
        }
    }

    /**
     * Play a gunshot sound. Non-blocking (runs in a separate thread).
     */
    public void playGunshot() {
        playSound("gunshot");
    }

    /**
     * Play a reload sound. Non-blocking (runs in a separate thread).
     */
    public void playReload() {
        playSound("reload");
    }

    public boolean hasSound(String key) {
        return clipCache.containsKey(key);
    }

    /**
     * Play any cached audio clip by key. Non-blocking.
     */
    private void playSound(String key) {
        Clip clip = clipCache.get(key);
        if (clip == null) {
            System.err.println("Sound not found: " + key);
            return;
        }

        new Thread(() -> {
            try {
                synchronized (clip) {
                    clip.stop();
                    clip.setFramePosition(0);
                    clip.start();
                }
            } catch (Exception e) {
                System.err.println("Error playing sound: " + key);
                e.printStackTrace();
            }
        }, "audio-" + key).start();
    }

    /**
     * Stop all currently playing sounds.
     */
    public void stopAll() {
        for (Clip clip : clipCache.values()) {
            try {
                if (clip.isRunning()) {
                    clip.stop();
                }
            } catch (Exception ignored) {
            }
        }
    }

    /**
     * Cleanup resources. Call when exiting the game.
     */
    public void dispose() {
        stopAll();
        for (Clip clip : clipCache.values()) {
            try {
                clip.close();
            } catch (Exception ignored) {
            }
        }
        clipCache.clear();
    }
}

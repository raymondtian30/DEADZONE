package com.badlogic.gdx.utils;
import java.io.*;

/**
 * SharedLibraryLoader implementation: extracts the libGDX native library for the
 * current platform from the natives jar on the classpath and loads it.
 */
public class SharedLibraryLoader {
    public static boolean isMac = System.getProperty("os.name").toLowerCase().contains("mac");
    public static boolean isWindows = System.getProperty("os.name").toLowerCase().contains("windows");
    public static boolean isLinux = System.getProperty("os.name").toLowerCase().contains("linux");
    public static boolean isIos = System.getProperty("os.name").toLowerCase().contains("ios");
    public static boolean isAndroid = false;
    public static boolean isARM = System.getProperty("os.arch").toLowerCase().startsWith("arm") && !System.getProperty("os.arch").toLowerCase().contains("64");
    public static boolean is64Bit = System.getProperty("os.arch").contains("64") || System.getProperty("os.arch").contains("arm");

    public void load(String libName) {
        if ("gdx".equals(libName)) {
            String fileName;
            String arch = System.getProperty("os.arch").toLowerCase();
            if (isAndroid) return;
            else if (isIos) fileName = "libgdx.dylib";
            if (isMac) fileName = arch.contains("arm") || arch.equals("aarch64") ? "libgdxarm64.dylib" : "libgdx64.dylib";
            else if (isWindows) fileName = is64Bit ? "gdx64.dll" : "gdx.dll";
            else if (isLinux) fileName = isARM ? (is64Bit ? "libgdxarm64.so" : "libgdxarm.so") : (is64Bit ? "libgdx64.so" : "libgdx32.so");
            else return;

            File dir = new File(System.getProperty("java.io.tmpdir"), "gdx_natives_" + System.getProperty("user.name"));
            dir.mkdirs();
            File nativeFile = new File(dir, fileName);
            try (InputStream in = SharedLibraryLoader.class.getResourceAsStream("/" + fileName)) {
                if (in == null) {
                    System.loadLibrary("gdx");
                    return;
                }
                copyFile(in, nativeFile);
                System.load(nativeFile.getAbsolutePath());
            } catch (UnsatisfiedLinkError e) {
                throw e;
            } catch (IOException e) {
                throw new RuntimeException("Unable to extract libGDX native: " + fileName, e);
            }
        } else {
            System.loadLibrary(libName);
        }
    }

    private void copyFile(InputStream in, File out) throws IOException {
        try (FileOutputStream fos = new FileOutputStream(out)) {
            byte[] buffer = new byte[8192];
            int n;
            while ((n = in.read(buffer)) != -1) fos.write(buffer, 0, n);
        }
    }
}

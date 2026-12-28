/* SPDX-License-Identifier: GPL-3.0-or-later */
package org.mibtube.hmi;

import de.vw.mib.desktop.internal.common.ServiceManager;
import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;

/**
 * Runs the native program through start.sh and goes back to HOME when it ends. It is a separate process: a crash there
 * only brings the menu back. All waiting is done on a worker thread, never on the HMI's.
 */
final class Native {
    /** The program closes itself when this file appears (RAM). */
    static final String STOP = "/tmp/mibtube.stop";
    private static final String PATH =
        "PATH=/proc/boot:/bin:/usr/bin:/sbin:/usr/sbin:/mnt/app/armle/bin:/mnt/app/armle/usr/bin";
    /** Set by MenuHook: the folder with start.sh and the program. */
    static File dir;
    private static boolean running;

    private Native() {
    }

    static synchronized void start() {
        if (running) {
            return;
        }
        final File script = new File(dir, "start.sh");
        if (!script.exists()) {
            UiLog.log("NATIVE_MISSING", script.getPath());
            Screens.backToHome();
            return;
        }
        running = true;
        new File(STOP).delete();
        Thread worker = new Thread(new Runnable() {
            public void run() {
                work(script.getPath());
            }
        }, "MIBTube");
        worker.setDaemon(true);
        worker.start();
    }

    private static void work(String script) {
        try {
            UiLog.log("NATIVE_START");
            TouchRelay.start();
            Process process = Runtime.getRuntime().exec(new String[] {"/bin/sh", script},
                new String[] {PATH, "MIBTUBE_LANGUAGE=".concat(language())});
            process.getErrorStream().close();       // start.sh writes the log to a file
            sound(process);
            UiLog.log("NATIVE_END", String.valueOf(process.waitFor()));
        } catch (Throwable error) {
            UiLog.log("NATIVE_FAILED", error);
        }
        TouchRelay.stop();
        ended();
        Screens.backToHome();
    }

    /**
     * The program asks for the sound with '+' and gives it back with '-'; the answers are in Sound. It repeats '+' until
     * the first answer: shortly after the start of the HMI the sound service is not there yet. Ends with the program.
     */
    private static void sound(Process process) throws IOException {
        InputStream in = process.getInputStream();
        try {
            for (int c = in.read(); c >= 0; c = in.read()) {
                Sound sound = Sound.get();
                if (sound != null && c == '+') {
                    sound.request(process.getOutputStream());
                } else if (sound != null && c == '-') {
                    sound.release();
                }
            }
        } finally {
            Sound sound = Sound.get();
            if (sound != null) {
                sound.release();
            }
            in.close();
            process.getOutputStream().close();
        }
    }

    /** What the menus speak: "uk_UA", "en_GB"; "" when that cannot be found out. */
    private static String language() {
        try {
            String now = ServiceManager.configurationManager.getCurrentGuiLanguage();
            boolean good = now != null && now.length() <= 8;
            for (int i = 0; good && i < now.length(); i++) {
                char c = now.charAt(i);
                good = c == '_' || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
            }
            UiLog.log("LANGUAGE", good ? now : "?");
            return good ? now : "";
        } catch (Throwable error) {
            UiLog.log("LANGUAGE_FAILED", error);
            return "";
        }
    }

    private static synchronized void ended() {
        running = false;
    }

    static synchronized void stop() {
        if (!running) {
            return;
        }
        try {
            new FileOutputStream(STOP).close();
            UiLog.log("NATIVE_STOP_ASKED");
        } catch (Throwable error) {
            UiLog.log("NATIVE_STOP_FAILED", error);
        }
    }
}

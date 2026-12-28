/* SPDX-License-Identifier: GPL-3.0-or-later */
package org.mibtube.hmi;

import de.vw.mib.view.internal.AbstractViewHandler;
import de.vw.mib.widgets.models.ViewModel;
import java.io.File;
import java.io.FileOutputStream;
import java.io.PrintWriter;
import java.io.StringWriter;
import java.util.Hashtable;

/**
 * Entry points called from the factory AbstractViewHandler (tools/PatchMenuHook.java), from mib2h-settings. Every view
 * of the HMI passes through them. Two are ours: the HOME grid (gets the tile) and our own screen (OwnView, AppPage).
 * Each call site in the factory class is also wrapped in catch (Throwable) by the patcher.
 *
 *   init(boolean) start-> attach      activate() end -> refresh      deinit(), destroy() end -> detach
 *   fatalError()  start-> failure
 *
 * Switches: /eso/mibtube/OFF keeps the factory menu; /tmp/mibtube-off (RAM) does so until the next start and is set by
 * itself after a lifecycle error. Without the folder /eso/mibtube nothing is changed.
 *
 * unit/guard.sh counts the starts of the HMI with this jar in STARTS and leaves the jar out after three that did not get
 * as far as alive(): a menu that has shown its views for a minute.
 */
public final class MenuHook {
    static String offSwitch = "/tmp/mibtube-off";
    private static final Hashtable PAGES = new Hashtable();
    private static final Hashtable TILES = new Hashtable();
    private static boolean disabled;
    private static final String STARTS = "/mnt/ota/mibtube/starts";
    private static final long PROVEN_MS = 60000;
    private static boolean counted;

    private MenuHook() {
    }

    /** The first view is there: when the HMI still runs a minute later, this start was a good one. */
    private static void alive() {
        if (counted) {
            return;
        }
        counted = true;
        Thread wait = new Thread(new Runnable() {
            public void run() {
                try {
                    Thread.sleep(PROVEN_MS);
                    UiLog.log("GOOD_START", String.valueOf(new File(STARTS).delete()));
                } catch (Throwable error) {
                    UiLog.log("GOOD_START_FAILED", error);
                }
            }
        }, "MIBTubeStart");
        wait.setDaemon(true);
        wait.start();
    }

    /** eso/mibtube beside eso/hmi, or null when the HMI start option is missing. */
    static File home() {
        String resources = System.getProperty("de.vw.mib.resources.directory");
        if (resources == null || resources.length() == 0) {
            return null;
        }
        File eso = new File(resources);         // eso/hmi/lsd/Resources
        for (int i = 0; i < 3 && eso != null; i++) {
            eso = eso.getParentFile();
        }
        return eso == null ? null : new File(eso, "mibtube");
    }

    public static void attach(AbstractViewHandler handler) {
        try {
            alive();
            ViewModel view = handler.getView();
            if (view == null || PAGES.containsKey(handler) || TILES.containsKey(handler)) {
                return;
            }
            boolean home = HomeTile.isHome(view);
            if (!home && !OwnView.isOurs(handler)) {
                return;
            }
            File dir = allowed();
            if (dir == null) {
                if (!home) {
                    Screens.backToHome();
                }
                return;
            }
            long started = System.currentTimeMillis();
            if (home) {
                OwnView.rememberHome(handler);
                HomeTile tile = new HomeTile(view, new File(dir, "tile.png").getPath());
                tile.attach();
                TILES.put(handler, tile);
                Sound.get();
                UiLog.log("HOME_TILE_MS", String.valueOf(System.currentTimeMillis() - started));
                return;
            }
            Native.dir = dir;
            attachPage(handler, view);
            UiLog.log("ATTACH_MS", String.valueOf(System.currentTimeMillis() - started));
        } catch (Throwable error) {
            UiLog.log("ATTACH_FAILED view stays factory:", error);
        }
    }

    /** A page that can't be built must not leave the owner on the bare copy of the setup screen: back to HOME. */
    private static void attachPage(AbstractViewHandler handler, ViewModel view) {
        try {
            AppPage page = new AppPage(view);
            page.attach();
            PAGES.put(handler, page);
        } catch (Throwable error) {
            UiLog.log("PAGE_FAILED back to HOME:", error);
            Screens.backToHome();
        }
    }

    /** Our folder, or null (with the reason in the log) when we are switched off. */
    private static File allowed() {
        if (disabled || new File(offSwitch).exists()) {
            UiLog.log("OFF_SWITCH view stays factory");
            return null;
        }
        File dir = home();
        if (dir == null || !dir.isDirectory() || new File(dir, "OFF").exists()) {
            UiLog.log("OFF view stays factory:", String.valueOf(dir));
            return null;
        }
        return dir;
    }

    public static void refresh(AbstractViewHandler handler) {
        if (PAGES.isEmpty()) {
            return;
        }
        try {
            AppPage page = (AppPage) PAGES.get(handler);
            if (page != null) {
                page.activated();
                MenuKey.arm();
            }
        } catch (Throwable error) {
            UiLog.log("REFRESH_FAILED", error);
        }
    }

    public static void detach(AbstractViewHandler handler) {
        if (!TILES.isEmpty()) {
            try {
                HomeTile tile = (HomeTile) TILES.remove(handler);
                if (tile != null) {
                    tile.detach();
                }
            } catch (Throwable error) {
                UiLog.log("HOME_TILE_DETACH_FAILED", error);
            }
        }
        if (PAGES.isEmpty()) {
            return;
        }
        try {
            AppPage page = (AppPage) PAGES.remove(handler);
            if (page != null) {
                MenuKey.disarm();
                page.detach();
            }
        } catch (Throwable error) {
            UiLog.log("DETACH_FAILED", error);
        }
    }

    /**
     * A lifecycle error in a view that has our page: no page again until the next start, and the stack in the log.
     * The page is NOT detached here: the factory fatalError only logs and the lifecycle goes on, and View.deInit must
     * still find our page, popup and entry clones (with our clone factory) in the tree. The end-of-deinit and
     * end-of-destroy hooks detach it as usual.
     */
    public static void failure(AbstractViewHandler handler, RuntimeException error) {
        try {
            if (!PAGES.containsKey(handler) && !TILES.containsKey(handler)) {
                return;
            }
            turnOff();
            StringWriter text = new StringWriter();
            error.printStackTrace(new PrintWriter(text));
            UiLog.log("VIEW_LIFECYCLE_FAILURE page off until restart:", text.toString());
        } catch (Throwable ignored) {
            // diagnostics only
        }
    }

    /** No page in any view attached from now on, and none until the next unit start (the RAM off switch). */
    static void turnOff() {
        disabled = true;
        try {
            FileOutputStream marker = new FileOutputStream(offSwitch);
            marker.close();
        } catch (Throwable ignored) {
            // the flag above still holds for this HMI run
        }
    }
}

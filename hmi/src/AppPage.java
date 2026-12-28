/* SPDX-License-Identifier: GPL-3.0-or-later */
package org.mibtube.hmi;

import de.vw.mib.widgets.models.ButtonModel;
import de.vw.mib.widgets.models.ContainerModel;
import de.vw.mib.widgets.models.ViewModel;
import de.vw.mib.widgets.models.WidgetModel;

/**
 * The HMI's own screen under MIBTube: the copied factory screen (OwnView) with all its widgets hidden and disabled.
 * The native program draws on top of it. The HMI gets every touch too, and here nothing can react to it.
 */
final class AppPage {
    private final WidgetModel[] parts;
    private final boolean[] visible;
    private final boolean[] enabled;
    private boolean attached;

    AppPage(ViewModel view) {
        WidgetModel[] kids = view.getChildren();
        parts = kids == null ? new WidgetModel[0] : kids;
        visible = new boolean[parts.length];
        enabled = new boolean[parts.length];
        for (int i = 0; i < parts.length; i++) {
            visible[i] = parts[i].is_visible();
            enabled[i] = parts[i].is_enabled();
        }
    }

    void attach() {
        attached = true;
        blank();
        UiLog.log(new StringBuffer("PAGE_ATTACHED hidden=").append(parts.length).toString());
    }

    private void blank() {
        for (int i = 0; i < parts.length; i++) {
            parts[i].set_visible(false);
            parts[i].set_enabled(false);
        }
    }

    /** The screen is up: blank it again (the factory may have refreshed it) and start the program. */
    void activated() {
        if (!attached) {
            return;
        }
        blank();
        UiLog.log("PAGE_SHOWN");
        Native.start();
    }

    /** The factory takes the screen away, for whatever reason: the program goes with it. */
    void detach() {
        Native.stop();
        attached = false;
        for (int i = 0; i < parts.length; i++) {
            parts[i].set_visible(visible[i]);
            parts[i].set_enabled(enabled[i]);
        }
        UiLog.log("PAGE_DETACHED");
    }

    // ---- widget tree look-ups (from mib2h-settings SettingsPage) ----

    static WidgetModel findId(WidgetModel root, int id) {
        if (root.get_targetId() == id) {
            return root;
        }
        if (root instanceof ContainerModel) {
            WidgetModel[] children = ((ContainerModel) root).getChildren();
            for (int i = 0; children != null && i < children.length; i++) {
                WidgetModel result = findId(children[i], id);
                if (result != null) {
                    return result;
                }
            }
        }
        return null;
    }

    static ButtonModel findButtonOf(WidgetModel root) {
        if (root instanceof ButtonModel) {
            return (ButtonModel) root;
        }
        if (root instanceof ContainerModel) {
            WidgetModel[] children = ((ContainerModel) root).getChildren();
            for (int i = 0; children != null && i < children.length; i++) {
                ButtonModel result = findButtonOf(children[i]);
                if (result != null) {
                    return result;
                }
            }
        }
        return null;
    }
}

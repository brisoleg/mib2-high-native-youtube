/* SPDX-License-Identifier: GPL-3.0-or-later */
package org.mibtube.hmi;

import de.vw.mib.asl.framework.internal.framework.ServiceManager;
import de.vw.mib.genericevents.AbstractTarget;
import de.vw.mib.genericevents.EventGeneric;
import java.io.OutputStream;
import java.lang.reflect.Field;

/**
 * The native program's sound, asked for the way the factory media player does it: event 4000002 to the HMI's sound
 * service, which talks to the audio manager and sets the route. We use the entertainment connection of MirrorLink
 * (240, device MPL3): it has its own route in the HMI, so the media player's one is left alone. Without a started
 * connection the audio driver refuses our samples, so a phone call or the radio always wins.
 *
 * To the program go letters: W = the request is on its way, A = we are heard, P = not now (a call),
 * L = another source has the sound: the user must press play again.
 */
final class Sound extends AbstractTarget {
    static final int CONNECTION = 240;                      // CL_ENT_AMP_MIRRORLINK
    private static final int SILENCE = 9;                   // CL_FCT_AMP_ENT_SUPPRESSION
    private static final int SET_CONNECTION = 4000002;
    private static final int STOPPED = 4000015;             // int connection
    private static final int STARTED = 4000024;             // int connection
    private static final int AUDIBLE = 4000043;             // boolean: a MirrorLink entertainment connection is heard
    private static final int ANSWER = 100001;
    private static final int SOUND_TARGET = 1390004;        // we run in the same task
    private static Sound instance;

    private OutputStream program;
    private boolean wanted;
    private boolean audible;
    private int before = -1;                                // the entertainment source to give the sound back to
    private int lastOther = -1;

    private Sound() throws Exception {
        setEventContext(ServiceManager.eventMain);
        getEventDispatcher().registerTarget(this, getEventDispatcher().getTaskId(SOUND_TARGET));
        addObservers(new int[] {STARTED, STOPPED, AUDIBLE});
    }

    /** From the HOME grid on, so that the source playing before MIBTube is known. */
    static synchronized Sound get() {
        if (instance == null) {
            try {
                if (ServiceManager.eventMain.getEventDispatcher().getTaskId(SOUND_TARGET) == null) {
                    return null;                            // the HMI is still starting its sound service
                }
                instance = new Sound();
                UiLog.log("SOUND_READY");
            } catch (Throwable error) {
                UiLog.log("SOUND_UNAVAILABLE", error);
            }
        }
        return instance;
    }

    synchronized void request(OutputStream answers) {
        program = answers;
        tell('W');
        if (wanted && audible) {
            tell('A');
            return;
        }
        if (!wanted) {
            int now = current();
            before = now > 0 && now != CONNECTION ? now : lastOther;
        }
        wanted = true;
        UiLog.log("SOUND_REQUEST before=", String.valueOf(before));
        connect(CONNECTION);
    }

    /** Gives the sound back, unless another source has taken it already. */
    synchronized void release() {
        program = null;
        if (!wanted) {
            return;
        }
        wanted = false;
        audible = false;
        UiLog.log("SOUND_RELEASE to=", String.valueOf(before));
        connect(before > 0 ? before : SILENCE);
    }

    private void connect(int connection) {
        EventGeneric event = getEventFactory().newEvent(SET_CONNECTION);
        event.setInt(0, connection);
        event.setBoolean(1, false);                         // fade in by itself
        event.setBoolean(2, true);
        event.setSenderEventId(ANSWER);
        sendSafe(event);
    }

    public void gotEvent(EventGeneric event) {
        try {
            handle(event);
        } catch (Throwable error) {
            UiLog.log("SOUND_EVENT_FAILED", error);
        }
    }

    private synchronized void handle(EventGeneric event) throws Exception {
        int id = event.getReceiverEventId();
        if (id == ANSWER) {
            UiLog.log("SOUND_ANSWER", String.valueOf(event.getResult()));
        } else if (id == STARTED) {
            int connection = event.getInt(0);
            if (connection == CONNECTION) {
                heard(true);
            } else if (entertainment(connection)) {         // radio, media: they have the sound now
                lastOther = connection;
                lost();
            }
        } else if (id == STOPPED && event.getInt(0) == CONNECTION) {
            lost();
        } else if (id == AUDIBLE) {
            heard(event.getBoolean(0));
        }
    }

    private void lost() {
        if (wanted) {
            wanted = false;                                 // nothing to give back any more
            audible = false;
            tell('L');
        }
    }

    private void heard(boolean now) {
        if (!wanted || audible == now) {
            return;
        }
        audible = now;
        tell(now ? 'A' : 'P');
    }

    private void tell(char what) {
        UiLog.log("SOUND_TELL", String.valueOf(what));
        try {
            if (program != null) {
                program.write(what);
                program.flush();
            }
        } catch (Throwable error) {
            UiLog.log("SOUND_TELL_FAILED", error);          // the program is gone
        }
    }

    private static boolean entertainment(int connection) {
        return connection != SILENCE && de.vw.mib.asl.internal.sound.SoundUtil.isEntSource(connection);
    }

    /** The active entertainment connection as the HMI knows it, or -1. */
    private static int current() {
        try {
            Field field = Class.forName("de.vw.mib.asl.internal.sound.HsmSoundConnectionHandling")
                    .getDeclaredField("currentEntConnection");
            field.setAccessible(true);
            int connection = field.getInt(null);
            return connection > 0 && entertainment(connection) ? connection : -1;
        } catch (Throwable error) {
            UiLog.log("SOUND_CURRENT_UNKNOWN", error);
            return -1;
        }
    }
}

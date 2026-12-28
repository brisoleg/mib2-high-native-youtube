/* SPDX-License-Identifier: GPL-3.0-or-later */
package org.mibtube.hmi;

import de.vw.mib.asl.framework.api.dsiproxy.DSIProxy;
import de.vw.mib.asl.framework.api.dsiproxy.DSIProxyFactory;
import de.vw.mib.asl.framework.internal.framework.ServiceManager;
import de.vw.mib.asl.internal.system.abtfeatures.DsiKeyPanelListenerAdapter;
import java.io.InputStream;
import java.io.OutputStream;
import java.net.InetAddress;
import java.net.ServerSocket;
import java.net.Socket;
import java.util.Vector;
import org.dsi.ifc.keypanel.DSIKeyPanel;

/**
 * Hands the HMI's own touches to the native program over 127.0.0.1. On a real unit nothing listens on the RCC's port
 * 21402 (it exists in the emulator), and an unknown client must not try its luck with the RCC's root process. The
 * program keeps speaking the same protocol (src/touch.c); this is its peer. Coordinates stay in panel units, 640x320.
 *
 * The panel ends a short touch with TAP and a long one with RELEASE; the program only knows PRESS, DRAG and RELEASE.
 * Seen in the car: a quick movement comes as FLICK between the DRAGs of one touch.
 * The HMI's thread only puts events into a list: a stuck program can never hold up the menu.
 */
final class TouchRelay extends DsiKeyPanelListenerAdapter implements Runnable {
    static final int PORT = 21402;
    private static final int TAP = 1, DOUBLETAP = 2, RELEASE = 3, PRESS = 4, DRAG = 5, FLICK = 6, PRESS2 = 8;
    private static final int ATTR_GESTURE2 = 20;
    private static final int MAX_WAITING = 256;
    private static final int MAX_LOGGED = 200;
    private static TouchRelay instance;

    private final Vector events = new Vector();
    private ServerSocket server;
    private Socket client;
    private boolean open;
    private boolean down;
    private int lastX, lastY, logged;

    private TouchRelay() {
    }

    /** Before the program starts. Without it the program still runs, only without touches. */
    static synchronized void start() {
        try {
            if (instance == null) {
                TouchRelay relay = new TouchRelay();
                relay.subscribe();
                instance = relay;
            }
            instance.listen();
        } catch (Throwable error) {
            UiLog.log("TOUCH_RELAY_FAILED", error);
        }
    }

    static synchronized void stop() {
        if (instance != null) {
            instance.shut();
        }
    }

    /** Like the factory's AbstractInputDevice; once, for the life of the HMI. */
    private void subscribe() throws Exception {
        int panel = ServiceManager.configManagerDiag.getSystemKeyPanelInstance();
        DSIProxy proxy = DSIProxyFactory.getDSIProxyAPI().getDSIProxy();
        DSIKeyPanel keys = (DSIKeyPanel) proxy.getService(null, Class.forName("org.dsi.ifc.keypanel.DSIKeyPanel"), panel);
        proxy.addResponseListener(null, Class.forName("org.dsi.ifc.keypanel.DSIKeyPanelListener"), panel, this);
        keys.setNotification(new int[] {ATTR_GESTURE2}, this);
        UiLog.log("TOUCH_SUBSCRIBED panel=", String.valueOf(panel));
    }

    private void listen() throws Exception {
        shut();
        synchronized (events) {
            events.removeAllElements();
            down = false;
            logged = 0;
            server = new ServerSocket(PORT, 1, InetAddress.getByName("127.0.0.1"));
            open = true;
        }
        Thread worker = new Thread(this, "MIBTubeTouch");
        worker.setDaemon(true);
        worker.start();
    }

    private void shut() {
        ServerSocket s;
        Socket c;
        synchronized (events) {
            open = false;
            s = server;
            c = client;
            server = null;
            client = null;
            events.notifyAll();
        }
        try {
            if (c != null) {
                c.close();
            }
        } catch (Throwable ignored) {
            // already closed
        }
        try {
            if (s != null) {
                s.close();
            }
        } catch (Throwable ignored) {
            // already closed
        }
    }

    public void run() {
        ServerSocket mine;
        synchronized (events) {
            mine = server;
        }
        if (mine == null) {
            return;
        }
        try {
            Socket s = mine.accept();
            synchronized (events) {
                if (server != mine) {
                    s.close();
                    return;
                }
                client = s;
            }
            s.setTcpNoDelay(true);
            serve(mine, s);
        } catch (Throwable error) {
            synchronized (events) {
                if (server != mine) {
                    return;                             // closed by shut(): the normal end
                }
            }
            UiLog.log("TOUCH_RELAY_ENDED", error);
        }
    }

    private void serve(ServerSocket mine, Socket s) throws Exception {
        InputStream in = s.getInputStream();
        OutputStream out = s.getOutputStream();
        skip(in);                                       // its hello
        send(out, new byte[] {1, 0});
        skip(in);                                       // ready
        skip(in);                                       // which service
        send(out, new byte[] {13, 0, 0, 0, 1, 0, 0});   // connected, stub 1
        skip(in);
        skip(in);                                       // subscribed
        UiLog.log("TOUCH_CLIENT_READY");
        while (true) {
            int[] e;
            synchronized (events) {
                while (server == mine && events.isEmpty()) {
                    events.wait();
                }
                if (server != mine) {
                    return;
                }
                e = (int[]) events.elementAt(0);
                events.removeElementAt(0);
            }
            send(out, message(e[0], e[1], e[2]));
        }
    }

    /** The service's updateGesture2 as src/touch.c reads it. */
    static byte[] message(int action, int x, int y) {
        byte[] m = new byte[46];
        m[0] = 6;
        m[2] = 1;                                       // REPLY_STUB
        m[4] = 42;                                      // UPDATE_GESTURE2
        put(m, 5, 13);                                  // keyboard: the touch screen
        put(m, 9, action);
        put(m, 13, 1);                                  // fingers
        put(m, 18, x);
        put(m, 22, y);
        m[45] = 1;                                      // valid
        return m;
    }

    private static void put(byte[] m, int at, int v) {
        m[at] = (byte) (v >> 24);
        m[at + 1] = (byte) (v >> 16);
        m[at + 2] = (byte) (v >> 8);
        m[at + 3] = (byte) v;
    }

    private static void send(OutputStream out, byte[] body) throws Exception {
        byte[] all = new byte[body.length + 4];
        put(all, 0, body.length);
        System.arraycopy(body, 0, all, 4, body.length);
        out.write(all);
        out.flush();
    }

    private static void skip(InputStream in) throws Exception {
        int n = 0;
        for (int i = 0; i < 4; i++) {
            n = n << 8 | next(in);
        }
        if (n < 0 || n > 4096) {
            throw new IllegalStateException(new StringBuffer("message of ").append(n).append(" bytes").toString());
        }
        while (n-- > 0) {
            next(in);
        }
    }

    private static int next(InputStream in) throws Exception {
        int c = in.read();
        if (c < 0) {
            throw new IllegalStateException("the program closed the connection");
        }
        return c;
    }

    public void updateGesture2(int panel, int gesture, int fingers, boolean flag, int x, int y, int p1, int p2, int time,
            int valid) {
        try {
            synchronized (events) {
                if (!open || (valid & 0x80) != 0) {
                    return;
                }
                if (logged < MAX_LOGGED) {
                    logged++;
                    UiLog.log(new StringBuffer("TOUCH panel=").append(panel).append(" g=").append(gesture).append(" n=")
                            .append(fingers).append(" x=").append(x).append(" y=").append(y).append(" p=").append(p1)
                            .append(',').append(p2).append(" t=").append(time).toString());
                }
                translate(gesture, x, y);
                events.notifyAll();
            }
        } catch (Throwable error) {
            UiLog.log("TOUCH_EVENT_FAILED", error);
        }
    }

    void translate(int gesture, int x, int y) {
        switch (gesture) {
            case PRESS:
                if (down) {
                    add(RELEASE, lastX, lastY);
                }
                press(x, y);
                break;
            case DRAG:
            case FLICK:                                 // a fast part of the same movement, with its place
                if (!down) {
                    press(x, y);
                } else {
                    lastX = x;
                    lastY = y;
                    add(DRAG, x, y);
                }
                break;
            case TAP:
            case DOUBLETAP:
                if (!down) {
                    press(x, y);
                }
                release();
                break;
            case RELEASE:
            case PRESS2:                                // a second finger: nothing here uses it
                if (down) {
                    release();
                }
                break;
            default:                                    // zoom, rotate
                break;
        }
    }

    private void press(int x, int y) {
        down = true;
        lastX = x;
        lastY = y;
        add(PRESS, x, y);
    }

    private void release() {
        down = false;
        add(RELEASE, lastX, lastY);
    }

    private void add(int action, int x, int y) {
        if (events.size() >= MAX_WAITING) {
            events.removeAllElements();                 // nobody reads: forget the old ones, but never a held finger
            if (action != PRESS) {
                action = RELEASE;
                down = false;
            }
        }
        events.addElement(new int[] {action, x, y});
    }
}

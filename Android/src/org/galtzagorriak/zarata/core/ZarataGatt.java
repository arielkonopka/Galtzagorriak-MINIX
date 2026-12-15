package org.galtzagorriak.zarata.core;

import java.util.UUID;

/** GATT layout of the Zarata service (see docs/PROTOCOL.md). */
public final class ZarataGatt {
    public static final UUID SERVICE = UUID.fromString("ba01039a-98e4-40f2-af9f-2fe0b22d48fb");
    public static final UUID STREAM = UUID.fromString("6357f401-a949-4adb-88bc-0b2a5b2e75d6");
    public static final UUID CONTROL = UUID.fromString("2fbc51e5-85c6-46cf-969b-6206900a186d");
    public static final UUID SHOW = UUID.fromString("807794ba-86b8-4ee7-930f-b1358a1f5a81");
    /** Standard Client Characteristic Configuration descriptor. */
    public static final UUID CCCD = UUID.fromString("00002902-0000-1000-8000-00805f9b34fb");
    public static final int WANTED_MTU = 247;
    /** The most data bytes of one SHOW bitmap write the Flipper takes (its ZG_CHUNK): a longer value is refused. */
    public static final int SHOW_CHUNK = 64;
    public static final int SCREEN_W = 128;
    public static final int SCREEN_H = 64;
    public static final int HINT_MAX = 20;

    private ZarataGatt() {}
}

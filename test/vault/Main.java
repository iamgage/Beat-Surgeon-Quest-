package com.beatgames.beatsaber;
public class Main extends android.app.Activity {
    static { System.loadLibrary("vaulttest"); }
    static native void run();
    @Override protected void onCreate(android.os.Bundle b) { super.onCreate(b); run(); }
}

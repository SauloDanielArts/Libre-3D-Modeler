// Libre 3D Modeler
// Copyright (C) 2026  Libre 3D Modeler contributors

package org.libre3dmodeler.android;

import android.content.Context;
import android.os.SystemClock;
import android.view.InputDevice;
import android.view.MotionEvent;
import android.view.View;

import org.libsdl.app.SDLActivity;
import org.libsdl.app.SDLSurface;

import java.util.HashSet;
import java.util.Set;

// SDL's view, with fingers and styluses sent to the native gesture code
// (she/sdl2/she.cpp) instead of becoming a mouse. A mouse stays a mouse.
// Palm rejection: a contact larger than a finger, a contact that the system
// cancels as a palm, and fingers that land while the stylus is near the screen
// are ignored.
public class L3DSurface extends SDLSurface {
    private static final int DOWN = 0, MOVE = 1, UP = 2, CANCEL = 3;
    private static final int FINGER = 0, PEN = 1, ERASER = 2, PEN_BUTTON = 3;
    private static final int FLAG_CANCELED = 0x20;   // MotionEvent.FLAG_CANCELED (API 33)
    private static final float PALM_MM = 16;         // a contact wider than this is a palm
    private static final long PEN_NEAR_MS = 600;     // fingers stay ignored this long after the stylus leaves

    private final float mPalmPx;
    private final Set<Integer> mIgnored = new HashSet<>();
    private boolean mPenHover = false;
    private long mPenLast = -PEN_NEAR_MS;

    public L3DSurface(Context context) {
        super(context);
        mPalmPx = PALM_MM * context.getResources().getDisplayMetrics().xdpi / 25.4f;
        // a stylus that hovers moves the pointer (brush preview); the rest goes to SDL
        final View.OnGenericMotionListener sdl = L3DActivity.sdlMotionListener();
        setOnGenericMotionListener((v, event) -> {
            if (isPen(event, 0)) {
                switch (event.getActionMasked()) {
                    case MotionEvent.ACTION_HOVER_ENTER:
                    case MotionEvent.ACTION_HOVER_MOVE:
                        mPenHover = true;
                        mPenLast = SystemClock.uptimeMillis();
                        L3DActivity.nativeTouch(MOVE, event.getPointerId(0), kind(event, 0), event.getX(0), event.getY(0), 0);
                        return true;
                    case MotionEvent.ACTION_HOVER_EXIT:
                        mPenHover = false;
                        mPenLast = SystemClock.uptimeMillis();
                        return true;
                    default:
                        break;
                }
            }
            return sdl != null && sdl.onGenericMotion(v, event);
        });
    }

    private static boolean isPen(MotionEvent e, int i) {
        int tool = e.getToolType(i);
        return tool == MotionEvent.TOOL_TYPE_STYLUS || tool == MotionEvent.TOOL_TYPE_ERASER;
    }

    private static int kind(MotionEvent e, int i) {
        int tool = e.getToolType(i);
        if (tool == MotionEvent.TOOL_TYPE_ERASER)
            return ERASER;
        if (tool != MotionEvent.TOOL_TYPE_STYLUS)
            return FINGER;
        int buttons = MotionEvent.BUTTON_STYLUS_PRIMARY | MotionEvent.BUTTON_SECONDARY;
        return (e.getButtonState() & buttons) != 0 ? PEN_BUTTON : PEN;
    }

    private static boolean isMouse(MotionEvent e) {
        return e.getToolType(0) == MotionEvent.TOOL_TYPE_MOUSE
            || e.getSource() == InputDevice.SOURCE_MOUSE
            || e.getSource() == (InputDevice.SOURCE_MOUSE | InputDevice.SOURCE_TOUCHSCREEN);
    }

    private boolean penNear() {
        return mPenHover || SystemClock.uptimeMillis() - mPenLast < PEN_NEAR_MS;
    }

    private boolean isPalm(MotionEvent e, int i) {
        return e.getToolType(i) == MotionEvent.TOOL_TYPE_FINGER && e.getTouchMajor(i) > mPalmPx;
    }

    private static void send(MotionEvent e, int type, int i) {
        float p = Math.min(1f, e.getPressure(i));
        L3DActivity.nativeTouch(type, e.getPointerId(i), kind(e, i), e.getX(i), e.getY(i), p);
    }

    private void down(MotionEvent e, int i) {
        if (isPen(e, i)) {
            mPenLast = SystemClock.uptimeMillis();
            send(e, DOWN, i);
        }
        else if (penNear() || isPalm(e, i))
            mIgnored.add(e.getPointerId(i));
        else
            send(e, DOWN, i);
    }

    private void up(MotionEvent e, int i) {
        if (mIgnored.remove(e.getPointerId(i)))
            return;
        if (isPen(e, i))
            mPenLast = SystemClock.uptimeMillis();
        // the system cancels a contact that it found to be a palm
        send(e, (e.getFlags() & FLAG_CANCELED) != 0 ? CANCEL : UP, i);
    }

    @Override
    public boolean onTouch(View v, MotionEvent event) {
        if (isMouse(event))
            return super.onTouch(v, event);
        switch (event.getActionMasked()) {
            case MotionEvent.ACTION_DOWN:
                mIgnored.clear();
                down(event, 0);
                break;
            case MotionEvent.ACTION_POINTER_DOWN:
                down(event, event.getActionIndex());
                break;
            case MotionEvent.ACTION_MOVE:
                for (int i = 0; i < event.getPointerCount(); i++) {
                    int id = event.getPointerId(i);
                    if (mIgnored.contains(id))
                        continue;
                    if (isPalm(event, i)) {
                        // a finger that grows into a palm stops here
                        mIgnored.add(id);
                        send(event, CANCEL, i);
                    }
                    else {
                        if (isPen(event, i))
                            mPenLast = SystemClock.uptimeMillis();
                        send(event, MOVE, i);
                    }
                }
                break;
            case MotionEvent.ACTION_UP:
            case MotionEvent.ACTION_POINTER_UP:
                up(event, event.getActionIndex());
                break;
            case MotionEvent.ACTION_CANCEL:
                for (int i = 0; i < event.getPointerCount(); i++)
                    if (!mIgnored.contains(event.getPointerId(i)))
                        send(event, CANCEL, i);
                mIgnored.clear();
                break;
            default:
                break;
        }
        return true;
    }
}

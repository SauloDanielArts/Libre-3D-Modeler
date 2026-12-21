// Libre 3D Modeler
// Copyright (C) 2026  Libre 3D Modeler contributors

package org.libre3dmodeler.android;

import android.app.Activity;
import android.graphics.Color;
import android.graphics.drawable.GradientDrawable;
import android.util.TypedValue;
import android.view.Gravity;
import android.view.KeyEvent;
import android.view.View;
import android.view.ViewGroup;
import android.widget.FrameLayout;
import android.widget.LinearLayout;
import android.widget.RelativeLayout;
import android.widget.TextView;

import org.libsdl.app.SDLActivity;

// A small bar of keys for a device without a keyboard: Shift, Ctrl and Alt stay
// held until tapped again; the others are one key press each. The arrow folds
// the bar. The bar is at the right edge when the screen is wide, and at the
// bottom edge when it is tall (a phone held upright). The SDL view gets a
// margin of the bar size, so the bar does not cover the app.
final class KeyBar {
    private static final int BG = 0xCC23203A;
    private static final int ON = 0xFF6EDCEB;

    private final Activity mActivity;
    private final ViewGroup mParent;
    private final LinearLayout mBar;
    private final LinearLayout mKeys;
    private final TextView mFold;
    private View mSdlView;
    private boolean mOpen = true;
    private boolean mBottom = false;

    private KeyBar(Activity activity, ViewGroup parent) {
        mActivity = activity;
        mParent = parent;
        mBar = new LinearLayout(activity);
        GradientDrawable bg = new GradientDrawable();
        bg.setColor(BG);
        bg.setCornerRadius(dp(8));
        mBar.setBackground(bg);
        mBar.setPadding(dp(3), dp(3), dp(3), dp(3));

        mKeys = new LinearLayout(activity);
        mFold = key("›");
        mFold.setOnClickListener(v -> {
            mOpen = !mOpen;
            mKeys.setVisibility(mOpen ? View.VISIBLE : View.GONE);
            updateFold();
        });
        mBar.addView(mFold);
        mBar.addView(mKeys);
        latch("Shift", KeyEvent.KEYCODE_SHIFT_LEFT);
        latch("Ctrl", KeyEvent.KEYCODE_CTRL_LEFT);
        latch("Alt", KeyEvent.KEYCODE_ALT_LEFT);
        press("Esc", KeyEvent.KEYCODE_ESCAPE, false);
        press("Tab", KeyEvent.KEYCODE_TAB, false);
        press("Del", KeyEvent.KEYCODE_FORWARD_DEL, false);
        press("↶", KeyEvent.KEYCODE_Z, true);   // undo (Ctrl+Z)
        press("↷", KeyEvent.KEYCODE_Y, true);   // redo (Ctrl+Y)
        TextView kb = key("⌨");
        kb.setOnClickListener(v -> SDLActivity.showTextInput(0, 0, 1, 1));
        mKeys.addView(kb);

        View sdlView = parent.getChildCount() > 0 ? parent.getChildAt(0) : null;
        if (sdlView != null && sdlView.getLayoutParams() instanceof ViewGroup.MarginLayoutParams)
            mSdlView = sdlView;
        parent.setBackgroundColor(Color.BLACK);
        parent.addView(mBar);
        place(isTall(parent.getWidth(), parent.getHeight(), activity));

        // the SDL view leaves room for the bar
        mBar.addOnLayoutChangeListener((v, l, t, r, b, ol, ot, or, ob) -> updateMargin());
        // after a rotation the bar moves to the other edge
        parent.addOnLayoutChangeListener((v, l, t, r, b, ol, ot, or, ob) -> {
            boolean bottom = isTall(r - l, b - t, mActivity);
            if (bottom != mBottom)
                v.post(() -> place(bottom));
        });
    }

    static void attach(Activity activity, ViewGroup parent) {
        new KeyBar(activity, parent);
    }

    private static boolean isTall(int w, int h, Activity activity) {
        if (w <= 0 || h <= 0) {
            w = activity.getResources().getDisplayMetrics().widthPixels;
            h = activity.getResources().getDisplayMetrics().heightPixels;
        }
        return h > w;
    }

    // puts the bar at the bottom edge (bottom) or at the right edge
    private void place(boolean bottom) {
        mBottom = bottom;
        int dir = bottom ? LinearLayout.HORIZONTAL : LinearLayout.VERTICAL;
        mBar.setOrientation(dir);
        mKeys.setOrientation(dir);
        // upright phones are narrow: smaller keys, so that all fit in one row
        for (int i = 0; i < mBar.getChildCount() + mKeys.getChildCount(); i++) {
            View k = i < mBar.getChildCount() ? mBar.getChildAt(i) : mKeys.getChildAt(i - mBar.getChildCount());
            if (k instanceof TextView)
                ((TextView) k).setMinWidth(dp(bottom ? 34 : 44));
        }
        updateFold();

        ViewGroup.MarginLayoutParams lp;
        if (mParent instanceof RelativeLayout) {
            RelativeLayout.LayoutParams rlp = new RelativeLayout.LayoutParams(
                ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT);
            rlp.addRule(bottom ? RelativeLayout.ALIGN_PARENT_BOTTOM : RelativeLayout.ALIGN_PARENT_RIGHT);
            rlp.addRule(bottom ? RelativeLayout.CENTER_HORIZONTAL : RelativeLayout.CENTER_VERTICAL);
            lp = rlp;
        } else {
            lp = new FrameLayout.LayoutParams(
                ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT,
                bottom ? Gravity.BOTTOM | Gravity.CENTER_HORIZONTAL : Gravity.RIGHT | Gravity.CENTER_VERTICAL);
        }
        if (bottom)
            lp.bottomMargin = dp(4);
        else
            lp.rightMargin = dp(4);
        mBar.setLayoutParams(lp);
        updateMargin();
    }

    private void updateFold() {
        if (mBottom)
            mFold.setText(mOpen ? "▾" : "▴");
        else
            mFold.setText(mOpen ? "›" : "‹");
    }

    private void updateMargin() {
        if (mSdlView == null || mBar.getWidth() == 0)
            return;
        ViewGroup.MarginLayoutParams slp = (ViewGroup.MarginLayoutParams) mSdlView.getLayoutParams();
        int right = mBottom ? 0 : mBar.getWidth() + dp(8);
        int bottom = mBottom ? mBar.getHeight() + dp(8) : 0;
        if (slp.rightMargin != right || slp.bottomMargin != bottom) {
            slp.rightMargin = right;
            slp.bottomMargin = bottom;
            mSdlView.post(() -> mSdlView.setLayoutParams(slp));
        }
    }

    private int dp(float v) {
        return Math.round(TypedValue.applyDimension(TypedValue.COMPLEX_UNIT_DIP, v,
            mActivity.getResources().getDisplayMetrics()));
    }

    private TextView key(String label) {
        TextView t = new TextView(mActivity);
        t.setText(label);
        t.setTextColor(Color.WHITE);
        t.setTextSize(TypedValue.COMPLEX_UNIT_SP, 13);
        t.setGravity(Gravity.CENTER);
        t.setMinWidth(dp(44));
        t.setMinHeight(dp(36));
        t.setPadding(dp(4), dp(2), dp(4), dp(2));
        // the keys must not take the focus from SDL's view (it receives the keyboard)
        t.setFocusable(false);
        return t;
    }

    // a modifier: down on the first tap, up on the next
    private void latch(String label, final int keyCode) {
        final TextView t = key(label);
        final boolean[] held = { false };
        t.setOnClickListener(v -> {
            held[0] = !held[0];
            if (held[0])
                SDLActivity.onNativeKeyDown(keyCode);
            else
                SDLActivity.onNativeKeyUp(keyCode);
            t.setTextColor(held[0] ? ON : Color.WHITE);
        });
        mKeys.addView(t);
    }

    // a key press, with Ctrl when ctrl is true
    private void press(String label, final int keyCode, final boolean ctrl) {
        TextView t = key(label);
        t.setOnClickListener(v -> {
            if (ctrl) SDLActivity.onNativeKeyDown(KeyEvent.KEYCODE_CTRL_RIGHT);
            SDLActivity.onNativeKeyDown(keyCode);
            SDLActivity.onNativeKeyUp(keyCode);
            if (ctrl) SDLActivity.onNativeKeyUp(KeyEvent.KEYCODE_CTRL_RIGHT);
        });
        mKeys.addView(t);
    }
}

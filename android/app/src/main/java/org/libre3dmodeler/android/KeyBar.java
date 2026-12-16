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

// A small bar of keys at the right edge of the screen, for a tablet without a
// keyboard: Shift, Ctrl and Alt stay held until tapped again; the others are
// one key press each. The arrow at the top folds the bar. The SDL view gets a
// right margin of the bar width, so the bar does not cover the app.
final class KeyBar {
    private static final int BG = 0xCC23203A;
    private static final int ON = 0xFF6EDCEB;

    private final Activity mActivity;
    private final LinearLayout mBar;
    private final LinearLayout mKeys;
    private boolean mOpen = true;

    private KeyBar(Activity activity, ViewGroup parent) {
        mActivity = activity;
        mBar = new LinearLayout(activity);
        mBar.setOrientation(LinearLayout.VERTICAL);
        GradientDrawable bg = new GradientDrawable();
        bg.setColor(BG);
        bg.setCornerRadius(dp(8));
        mBar.setBackground(bg);
        mBar.setPadding(dp(3), dp(3), dp(3), dp(3));

        mKeys = new LinearLayout(activity);
        mKeys.setOrientation(LinearLayout.VERTICAL);
        final TextView fold = key("›");
        fold.setOnClickListener(v -> {
            mOpen = !mOpen;
            mKeys.setVisibility(mOpen ? View.VISIBLE : View.GONE);
            fold.setText(mOpen ? "›" : "‹");
        });
        mBar.addView(fold);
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

        if (parent instanceof RelativeLayout) {
            RelativeLayout.LayoutParams lp = new RelativeLayout.LayoutParams(
                ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT);
            lp.addRule(RelativeLayout.ALIGN_PARENT_RIGHT);
            lp.addRule(RelativeLayout.CENTER_VERTICAL);
            lp.rightMargin = dp(4);
            parent.addView(mBar, lp);
        } else {
            FrameLayout.LayoutParams lp = new FrameLayout.LayoutParams(
                ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT,
                Gravity.RIGHT | Gravity.CENTER_VERTICAL);
            lp.rightMargin = dp(4);
            parent.addView(mBar, lp);
        }

        parent.setBackgroundColor(Color.BLACK);
        final View sdlView = parent.getChildCount() > 1 ? parent.getChildAt(0) : null;
        if (sdlView != null && sdlView.getLayoutParams() instanceof ViewGroup.MarginLayoutParams) {
            mBar.addOnLayoutChangeListener((v, l, t, r, b, ol, ot, or, ob) -> {
                ViewGroup.MarginLayoutParams slp = (ViewGroup.MarginLayoutParams) sdlView.getLayoutParams();
                int margin = (r - l) + dp(8);
                if (slp.rightMargin != margin) {
                    slp.rightMargin = margin;
                    sdlView.post(() -> sdlView.setLayoutParams(slp));
                }
            });
        }
    }

    static void attach(Activity activity, ViewGroup parent) {
        new KeyBar(activity, parent);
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

package com.revc.game;

import android.content.Context;
import android.graphics.Canvas;
import android.os.Build;
import android.os.Handler;
import android.os.Looper;
import android.view.DisplayCutout;
import android.view.MotionEvent;
import android.view.View;
import android.view.WindowInsets;

/**
 * The on-screen touch controls.
 *
 * Everything about them -- the layout, the artwork and the hit-testing --
 * lives in the engine (src/renderer/TouchControlsRender.cpp), which draws
 * them in the same pass as the rest of the HUD. This class is only a thin
 * forwarder: it captures the pointer events, hands them to the engine and
 * gets out of the way.
 *
 * That way the controls are part of the game image rather than an Android
 * view floating above it: they end up in screenshots, they cannot drift out
 * of sync with the HUD's own scaling, and they cost no extra surface.
 *
 * The layout follows Black Russia's own touch interface (class
 * CTouchInterface in libblackrussia-client.so): a right-hand cluster of
 * round buttons on an H/11 grid, a floating movement joystick that spawns
 * under the finger, and a camera pad that responds to a drag anywhere that
 * is not a button. The artwork is BR's own, taken from the .btx archives.
 */
public class TouchControlsView extends View {

    /** One pointer event: kind 0 = down, 1 = move, 2 = up. */
    private static native void nativeOnPointer(int id, float x, float y, int kind);
    private static native void nativeOnLayout(int width, int height,
                                               int safeLeft, int safeTop,
                                               int safeRight, int safeBottom);
    /** True (and cleared) when the player tapped the chat button. */
    private static native boolean nativeTakeChatRequest();
    private static native boolean nativeIsControllerConnected();
    /** Hides the on-screen controls while a real gamepad is connected. */
    private static native void nativeSetEnabled(boolean enabled);

    /** Notified when the player taps the chat button. */
    public interface ChatListener {
        void onChatRequested();
    }

    private ChatListener chatListener;

    public void setChatListener(ChatListener listener) {
        this.chatListener = listener;
    }

    private int safeLeft, safeTop, safeRight, safeBottom;
    private boolean layoutSent;

    private final Handler poller = new Handler(Looper.getMainLooper());
    private final Runnable poll = new Runnable() {
        @Override
        public void run() {
            // A real gamepad takes over the controls; hide ours so they do
            // not fight with it.
            boolean controllerConnected;
            try {
                controllerConnected = nativeIsControllerConnected();
            } catch (UnsatisfiedLinkError e) {
                controllerConnected = false;
            }
            boolean shouldShow = !controllerConnected;
            if (shouldShow != (getVisibility() == VISIBLE)) {
                setVisibility(shouldShow ? VISIBLE : GONE);
            }
            // The engine draws the controls, so it has to know about this
            // too -- otherwise they would stay on the screen.
            try {
                nativeSetEnabled(shouldShow);
            } catch (UnsatisfiedLinkError ignored) {
            }

            // The chat box lives here (it needs an editable text field);
            // the engine only tells us that it was asked for.
            try {
                if (nativeTakeChatRequest() && chatListener != null) {
                    chatListener.onChatRequested();
                }
            } catch (UnsatisfiedLinkError ignored) {
            }

            poller.postDelayed(this, 100);
        }
    };

    public TouchControlsView(Context context) {
        super(context);
        // The engine draws the controls; this view must not paint anything
        // itself, but it still has to receive the touch events.
        setWillNotDraw(true);
        setClickable(true);

        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.P) {
            setOnApplyWindowInsetsListener((v, insets) -> {
                applyCutoutInsets(insets);
                return insets;
            });
        }
    }

    private void applyCutoutInsets(WindowInsets insets) {
        DisplayCutout cutout = insets.getDisplayCutout();
        int left = 0, top = 0, right = 0, bottom = 0;
        if (cutout != null) {
            left = cutout.getSafeInsetLeft();
            top = cutout.getSafeInsetTop();
            right = cutout.getSafeInsetRight();
            bottom = cutout.getSafeInsetBottom();
        }
        if (left != safeLeft || top != safeTop || right != safeRight || bottom != safeBottom) {
            safeLeft = left;
            safeTop = top;
            safeRight = right;
            safeBottom = bottom;
            sendLayout();
        }
    }

    private void sendLayout() {
        if (getWidth() == 0 || getHeight() == 0)
            return;
        try {
            nativeOnLayout(getWidth(), getHeight(), safeLeft, safeTop, safeRight, safeBottom);
            layoutSent = true;
        } catch (UnsatisfiedLinkError ignored) {
        }
    }

    @Override
    protected void onAttachedToWindow() {
        super.onAttachedToWindow();
        poller.postDelayed(poll, 500);
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.P) {
            WindowInsets insets = getRootWindowInsets();
            if (insets != null) applyCutoutInsets(insets);
        }
    }

    @Override
    protected void onDetachedFromWindow() {
        super.onDetachedFromWindow();
        poller.removeCallbacks(poll);
    }

    @Override
    protected void onSizeChanged(int w, int h, int oldw, int oldh) {
        super.onSizeChanged(w, h, oldw, oldh);
        sendLayout();
    }

    @Override
    protected void onDraw(Canvas canvas) {
        // Nothing: the engine draws the controls.
    }

    @Override
    public boolean onTouchEvent(MotionEvent event) {
        int action = event.getActionMasked();
        int actionIndex = event.getActionIndex();

        switch (action) {
            case MotionEvent.ACTION_DOWN:
            case MotionEvent.ACTION_POINTER_DOWN:
                forward(event.getPointerId(actionIndex), event.getX(actionIndex),
                        event.getY(actionIndex), 0);
                break;
            case MotionEvent.ACTION_MOVE:
                for (int i = 0; i < event.getPointerCount(); i++) {
                    forward(event.getPointerId(i), event.getX(i), event.getY(i), 1);
                }
                break;
            case MotionEvent.ACTION_UP:
            case MotionEvent.ACTION_POINTER_UP:
                forward(event.getPointerId(actionIndex), event.getX(actionIndex),
                        event.getY(actionIndex), 2);
                break;
            case MotionEvent.ACTION_CANCEL:
                // Release everything: the engine keeps track of the pointers
                // that are down, so tell it about each of them.
                for (int i = 0; i < event.getPointerCount(); i++) {
                    forward(event.getPointerId(i), event.getX(i), event.getY(i), 2);
                }
                break;
            default:
                break;
        }
        return true;
    }

    private void forward(int id, float x, float y, int kind) {
        if (!layoutSent)
            sendLayout();
        try {
            nativeOnPointer(id, x, y, kind);
        } catch (UnsatisfiedLinkError ignored) {
        }
    }
}

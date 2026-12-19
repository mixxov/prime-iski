package com.revc.game;

import android.content.Context;
import android.graphics.Color;
import android.graphics.drawable.GradientDrawable;
import android.text.Editable;
import android.text.TextWatcher;
import android.view.Gravity;
import android.view.View;
import android.view.inputmethod.EditorInfo;
import android.view.inputmethod.InputMethodManager;
import android.widget.EditText;
import android.widget.FrameLayout;
import android.widget.ImageButton;
import android.widget.LinearLayout;

/**
 * The Black Russia chat input.
 *
 * The BR client (com.blackhub.bronline) shows the chat as a Compose overlay:
 * a text field plus a send button, opened from the chat icon in the HUD.
 *
 * Here the message log itself is drawn by the engine (src/renderer/BRChat.cpp)
 * so it sits behind/above the game like a proper HUD element; this view only
 * provides the input, which is what Android is good at.
 *
 * The wire format matches the BR client exactly, so the same packets can be
 * exchanged with a BR server:
 *
 *   send    -> {"t":2,"tx":"the text"}
 *   receive -> {"t":2,"tx":[{"text":"...","type":1|2|3,"name":"..."}]}
 */
public class ChatOverlayView extends FrameLayout {

    private static native void nativeChatOpen();
    private static native void nativeChatClose();
    private static native void nativeChatSetText(String text);
    private static native String nativeChatGetText();
    private static native void nativeChatSend(String text);
    private static native boolean nativeChatHandlePacket(String packet);
    private static native int nativeChatMessageCount();

    private EditText input;
    private ImageButton sendButton;
    private LinearLayout bar;
    private boolean open;

    /** Builds the packet the BR server expects for an outgoing message. */
    public static String buildSendPacket(String text) {
        return "{\"t\":2,\"tx\":\"" + escapeJson(text) + "\"}";
    }

    /** Builds the packet the BR client would receive for our own message. */
    public static String buildLocalPacket(String text) {
        return "{\"t\":2,\"tx\":[{\"text\":\"" + escapeJson(text) + "\",\"type\":1,\"name\":\"\"}]}";
    }

    public static String escapeJson(String s) {
        if (s == null) return "";
        StringBuilder sb = new StringBuilder(s.length() + 8);
        for (int i = 0; i < s.length(); i++) {
            char c = s.charAt(i);
            switch (c) {
                case '"':  sb.append("\\\""); break;
                case '\\': sb.append("\\\\"); break;
                case '\n': sb.append("\\n"); break;
                case '\r': sb.append("\\r"); break;
                case '\t': sb.append("\\t"); break;
                default:
                    if (c < 0x20) {
                        sb.append(String.format("\\u%04x", (int) c));
                    } else {
                        sb.append(c);
                    }
            }
        }
        return sb.toString();
    }

    public ChatOverlayView(Context context) {
        super(context);
        setWillNotDraw(false);

        bar = new LinearLayout(context);
        bar.setOrientation(LinearLayout.HORIZONTAL);
        bar.setGravity(Gravity.CENTER_VERTICAL);

        GradientDrawable bg = new GradientDrawable();
        bg.setColor(0xCC101010);
        bg.setCornerRadius(28f);
        bg.setStroke(2, 0x55FFFFFF);
        bar.setBackground(bg);

        LayoutParams barLp = new LayoutParams(
                LayoutParams.MATCH_PARENT, dp(52));
        barLp.gravity = Gravity.BOTTOM | Gravity.START;
        barLp.leftMargin = dp(14);
        barLp.rightMargin = dp(14);
        barLp.bottomMargin = dp(10);

        input = new EditText(context);
        input.setHint("Чат...");
        input.setTextColor(Color.WHITE);
        input.setHintTextColor(0x88FFFFFF);
        input.setTextSize(16f);
        input.setSingleLine(true);
        input.setBackgroundColor(Color.TRANSPARENT);
        input.setImeOptions(EditorInfo.IME_ACTION_SEND);
        LinearLayout.LayoutParams inLp =
                new LinearLayout.LayoutParams(0, LayoutParams.MATCH_PARENT, 1f);
        inLp.leftMargin = dp(14);
        inLp.rightMargin = dp(6);
        bar.addView(input, inLp);

        sendButton = new ImageButton(context);
        sendButton.setImageResource(R.drawable.ic_phone);
        sendButton.setBackgroundColor(Color.TRANSPARENT);
        sendButton.setContentDescription("Отправить");
        sendButton.setOnClickListener(v -> send());
        LinearLayout.LayoutParams sendLp =
                new LinearLayout.LayoutParams(dp(44), LayoutParams.MATCH_PARENT);
        sendLp.rightMargin = dp(4);
        bar.addView(sendButton, sendLp);

        addView(bar, barLp);
        setVisibility(GONE);

        input.setOnEditorActionListener((v, actionId, event) -> {
            if (actionId == EditorInfo.IME_ACTION_SEND) {
                send();
                return true;
            }
            return false;
        });

        input.addTextChangedListener(new TextWatcher() {
            @Override public void beforeTextChanged(CharSequence s, int a, int b, int c) { }
            @Override public void onTextChanged(CharSequence s, int a, int b, int c) { }
            @Override public void afterTextChanged(Editable s) {
                // Keep the native side in sync so the in-game text preview
                // shows what is being typed even if the input loses focus.
                nativeChatSetText(s.toString());
            }
        });

        input.setOnFocusChangeListener((v, hasFocus) -> {
            if (!hasFocus) hideKeyboard();
        });
    }

    private int dp(int v) {
        return (int) (v * getResources().getDisplayMetrics().density + 0.5f);
    }

    private void hideKeyboard() {
        InputMethodManager imm =
                (InputMethodManager) getContext().getSystemService(Context.INPUT_METHOD_SERVICE);
        if (imm != null) imm.hideSoftInputFromWindow(getWindowToken(), 0);
    }

    /** Opens the chat input and focuses the text field. */
    public void openChat() {
        if (open) return;
        open = true;
        setVisibility(VISIBLE);
        nativeChatOpen();
        input.setText(nativeChatGetText());
        input.setSelection(input.getText().length());
        input.requestFocus();
        InputMethodManager imm =
                (InputMethodManager) getContext().getSystemService(Context.INPUT_METHOD_SERVICE);
        if (imm != null) {
            imm.showSoftInput(input, InputMethodManager.SHOW_IMPLICIT);
        }
    }

    /** Closes the chat input and hides the keyboard. */
    public void closeChat() {
        if (!open) return;
        open = false;
        setVisibility(GONE);
        nativeChatClose();
        hideKeyboard();
    }

    public boolean isOpen() {
        return open;
    }

    private void send() {
        String text = input.getText().toString().trim();
        if (text.isEmpty()) {
            closeChat();
            return;
        }
        // Show it locally right away, like the BR client does.
        nativeChatSend(text);
        input.setText("");
        closeChat();
    }

    /**
     * Feeds a packet coming from the server into the engine.
     *
     * @return true when the packet was understood.
     */
    public boolean handlePacket(String packet) {
        return nativeChatHandlePacket(packet);
    }

    public int messageCount() {
        return nativeChatMessageCount();
    }
}

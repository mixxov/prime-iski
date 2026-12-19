//
// JNI bridge for the Black Russia chat.
//
// The Android UI (ChatOverlayView.java) owns the text input and calls into
// the engine here:
//
//   nativeChatOpen()          -> opens the chat input
//   nativeChatClose()         -> closes it
//   nativeChatSetText(s)      -> updates the text being typed
//   nativeChatSend(s)         -> sends a message
//   nativeChatGetText()       -> returns the text being typed
//   nativeChatHandlePacket(s) -> feeds a raw BR chat packet into the engine
//
// The engine keeps the message log and draws it inside the game HUD, so the
// chat lives in the game itself rather than in an Android overlay.
//

#if defined ANDROID

#include <jni.h>
#include <string>

#include "AndroidMain.h"
#include "BRChat.h"

extern "C" JNIEXPORT void JNICALL
Java_com_revc_game_ChatOverlayView_nativeChatOpen(JNIEnv *env, jobject obj)
{
	brchat::SetInputOpen(true);
}

extern "C" JNIEXPORT void JNICALL
Java_com_revc_game_ChatOverlayView_nativeChatClose(JNIEnv *env, jobject obj)
{
	brchat::SetInputOpen(false);
}

extern "C" JNIEXPORT void JNICALL
Java_com_revc_game_ChatOverlayView_nativeChatSetText(JNIEnv *env, jobject obj, jstring text)
{
	const char *s = text ? env->GetStringUTFChars(text, nullptr) : nullptr;
	brchat::SetInputText(s ? std::string(s) : std::string());
	if (s)
		env->ReleaseStringUTFChars(text, s);
}

extern "C" JNIEXPORT jstring JNICALL
Java_com_revc_game_ChatOverlayView_nativeChatGetText(JNIEnv *env, jobject obj)
{
	return env->NewStringUTF(brchat::GetInputText().c_str());
}

extern "C" JNIEXPORT void JNICALL
Java_com_revc_game_ChatOverlayView_nativeChatSend(JNIEnv *env, jobject obj, jstring text)
{
	const char *s = text ? env->GetStringUTFChars(text, nullptr) : nullptr;
	if (s) {
		// The message is shown locally right away, exactly like the BR
		// client does (it optimistically appends its own message).
		brchat::AddMessage(brchat::MessageType::Mine, "", s);
		env->ReleaseStringUTFChars(text, s);
	}
	brchat::SetInputOpen(false);
	brchat::SetInputText("");
}

extern "C" JNIEXPORT jboolean JNICALL
Java_com_revc_game_ChatOverlayView_nativeChatHandlePacket(JNIEnv *env, jobject obj, jstring packet)
{
	const char *s = packet ? env->GetStringUTFChars(packet, nullptr) : nullptr;
	bool ok = false;
	if (s) {
		ok = brchat::HandlePacket(std::string(s));
		env->ReleaseStringUTFChars(packet, s);
	}
	return ok ? JNI_TRUE : JNI_FALSE;
}

extern "C" JNIEXPORT jint JNICALL
Java_com_revc_game_ChatOverlayView_nativeChatMessageCount(JNIEnv *env, jobject obj)
{
	return (jint)brchat::GetMessages().size();
}

#endif // ANDROID

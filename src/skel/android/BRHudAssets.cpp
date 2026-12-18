//
// JNI bridge that hands BR .btx artwork to TouchControlsView.java.
//
// The Java layer never sees PNGs: it asks for a texture by name, we decode
// the KTX/btx straight from the mounted .bpc archives (br_bitmap.cpp) and
// return width, height and ARGB pixels.
//

#if defined ANDROID

#include <jni.h>
#include <vector>

#include "br_bitmap.h"

extern "C" JNIEXPORT jintArray JNICALL
Java_com_revc_game_TouchControlsView_nativeDecodeBtx(JNIEnv *env, jclass cls, jstring jname)
{
	if (!jname)
		return nullptr;
	const char *name = env->GetStringUTFChars(jname, nullptr);
	if (!name)
		return nullptr;

	int w = 0, h = 0;
	std::vector<uint32_t> pixels;
	const bool ok = br::DecodeBtxArgb(name, &w, &h, pixels);
	env->ReleaseStringUTFChars(jname, name);
	if (!ok || w <= 0 || h <= 0)
		return nullptr;

	const jsize count = 2 + jsize(pixels.size());
	jintArray out = env->NewIntArray(count);
	if (!out)
		return nullptr;
	jint header[2] = { w, h };
	env->SetIntArrayRegion(out, 0, 2, header);
	env->SetIntArrayRegion(out, 2, jsize(pixels.size()),
	                       reinterpret_cast<const jint *>(pixels.data()));
	return out;
}

#endif
